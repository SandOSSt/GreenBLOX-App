"use strict";

/**
 * Electron entry point for the GreenBlox desktop launcher.
 *
 * Responsibilities:
 *   1. Serve the built single-file bundle (dist/) over loopback HTTP.
 *   2. Create the application window and load that bundle.
 *   3. Persist the user's chosen backend address (the "connect screen" value)
 *      to config.json in the per-user app data directory.
 *   4. Launch native game projects through a narrow, validated IPC bridge.
 *
 * Everything else (routing, the connect screen, the game) lives in the web app
 * in src/ — this file is deliberately thin.
 */

const {
  app,
  BrowserWindow,
  ipcMain,
  safeStorage,
  screen,
  session,
  shell,
  nativeTheme,
} = require("electron");
const { spawn } = require("child_process");
const fs = require("fs");
const path = require("path");
const { randomUUID } = require("crypto");
const { StringDecoder } = require("string_decoder");
const { startStaticServer } = require("./staticServer.cjs");
const { parseGameLaunchUrl } = require("./gameProtocol.cjs");
const {
  openStudioWindow,
  closeStudioWindow,
  getStudioWindow,
  isStudioWebContents,
} = require("./studioWindow.cjs");

const APP_TITLE = "GreenBlox";
const WINDOW_BACKGROUND = "#242729";
const CONFIG_FILE_NAME = "config.json";
const ACCOUNT_FILE_NAME = "account.enc";
const NATIVE_LOG_MAX_BYTES = 256 * 1024;
const NATIVE_LOG_MAX_FILES = 10;
const NATIVE_OUTPUT_TAIL_BYTES = 64 * 1024;

// When set, the renderer loads this URL instead of the bundled dist/. Used by
// `npm run electron:dev`, which points at the running Vite dev server so the
// desktop shell can be developed with hot reload. It can be supplied either
// through the environment or as `--dev-server=<url>` on the command line (the
// npm script uses the flag form).
const DEV_SERVER_FLAG = "--dev-server=";
function resolveDevServerUrl() {
  const fromEnv = (process.env.GB_DEV_SERVER_URL || "").trim();
  if (fromEnv) return fromEnv;
  const fromArgv = process.argv.find((arg) => arg.startsWith(DEV_SERVER_FLAG));
  return fromArgv ? fromArgv.slice(DEV_SERVER_FLAG.length).trim() : "";
}
const DEV_SERVER_URL = resolveDevServerUrl();

let mainWindow = null;
let staticServer = null;
const activeNativeEngineLogs = new Set();
let activeNativePreview = null;
let nativePreviewStarting = false;
let pendingGameLaunchRequests = [];
let rendererStartUrl = "";
let appUpdater = null;
let appUpdateState = { status: "idle" };
const nativeHudSessions = new Map();
const nativeHudByWebContents = new Map();

function publishAppUpdateState(state) {
  appUpdateState = { ...state, updatedAt: Date.now() };
  if (mainWindow && !mainWindow.isDestroyed() && !mainWindow.webContents.isDestroyed()) {
    mainWindow.webContents.send("gb:app-update", appUpdateState);
  }
}

function initializeAppUpdater() {
  if (!app.isPackaged || process.env.PORTABLE_EXECUTABLE_DIR) return;
  try {
    const { autoUpdater } = require("electron-updater");
    appUpdater = autoUpdater;
    autoUpdater.autoDownload = true;
    autoUpdater.autoInstallOnAppQuit = true;
    autoUpdater.allowPrerelease = false;
    autoUpdater.on("checking-for-update", () => publishAppUpdateState({ status: "checking" }));
    autoUpdater.on("update-available", (info) => publishAppUpdateState({
      status: "available",
      version: info.version,
    }));
    autoUpdater.on("update-not-available", () => publishAppUpdateState({
      status: "not-available",
      version: app.getVersion(),
    }));
    autoUpdater.on("download-progress", (progress) => publishAppUpdateState({
      status: "downloading",
      version: appUpdateState.version,
      percent: Math.max(0, Math.min(100, Number(progress.percent) || 0)),
    }));
    autoUpdater.on("update-downloaded", (info) => publishAppUpdateState({
      status: "downloaded",
      version: info.version,
    }));
    autoUpdater.on("error", (error) => {
      console.error("[GreenBlox] app update failed:", error);
      publishAppUpdateState({ status: "error", message: error.message });
    });
    void autoUpdater.checkForUpdates().catch((error) => {
      console.error("[GreenBlox] could not check for app updates:", error);
      publishAppUpdateState({ status: "error", message: error.message });
    });
  } catch (error) {
    console.error("[GreenBlox] could not initialize app updater:", error);
    publishAppUpdateState({
      status: "error",
      message: error instanceof Error ? error.message : String(error),
    });
  }
}

function normalizeNativeHudBounds(values) {
  if (!Array.isArray(values) || values.length !== 5) return null;
  const [x, y, width, height, visible] = values;
  if (![x, y, width, height, visible].every(Number.isInteger) ||
      x < -32768 || y < -32768 || width < 0 || height < 0 ||
      x > 32768 || y > 32768 || width > 16384 || height > 16384) {
    return null;
  }
  return { x, y, width, height, visible: visible === 1 && width > 0 && height > 0 };
}

function nativePixelsToDip(bounds) {
  const displays = screen.getAllDisplays();
  const display = displays.find((candidate) => {
    const scale = candidate.scaleFactor || 1;
    const left = Math.round(candidate.bounds.x * scale);
    const top = Math.round(candidate.bounds.y * scale);
    const right = left + Math.round(candidate.bounds.width * scale);
    const bottom = top + Math.round(candidate.bounds.height * scale);
    return bounds.x >= left && bounds.x < right && bounds.y >= top && bounds.y < bottom;
  }) || screen.getPrimaryDisplay();
  const scale = display.scaleFactor || 1;
  return {
    x: Math.round(bounds.x / scale),
    y: Math.round(bounds.y / scale),
    width: Math.max(1, Math.round(bounds.width / scale)),
    height: Math.max(1, Math.round(bounds.height / scale)),
  };
}

function recordNativeHudDiagnostic(context, message) {
  if (!context.diagnosticPath) return;
  const entry = `native_hud ${new Date().toISOString()} ${message}\n`;
  void fs.promises.appendFile(context.diagnosticPath, entry, "utf8").catch((error) => {
    console.error("[GreenBlox] could not write Native HUD diagnostics:", error);
  });
}

function nativeHudMenuHasFocus(context) {
  const window = context.window;
  const hostWindow = context.hostWindow;
  return Boolean(
    context.keyboardCapture &&
    window && !window.isDestroyed() && window.isFocused() &&
    hostWindow && !hostWindow.isDestroyed() &&
    hostWindow.isVisible() && !hostWindow.isMinimized(),
  );
}

function syncNativeHudVisibility(context) {
  const window = context.window;
  if (!window || window.isDestroyed() || !context.bounds) return;
  if (!context.bounds.visible && !nativeHudMenuHasFocus(context)) {
    if (window.isVisible()) {
      window.hide();
      recordNativeHudDiagnostic(context, "overlay hidden by engine bounds");
    }
    return;
  }

  const dipBounds = nativePixelsToDip(context.bounds);
  window.setBounds(dipBounds);
  if (!window.isVisible()) {
    window.showInactive();
    recordNativeHudDiagnostic(context, "overlay shown");
  }
  window.setAlwaysOnTop(true, "screen-saver");
}

function updateNativeHudBounds(context, rawBounds) {
  const bounds = normalizeNativeHudBounds(rawBounds);
  if (!bounds) return;
  context.bounds = bounds;
  if (context.lastHudVisibility !== bounds.visible) {
    context.lastHudVisibility = bounds.visible;
    recordNativeHudDiagnostic(
      context,
      `engine bounds visible=${bounds.visible ? 1 : 0} rect=${bounds.x},${bounds.y},${bounds.width},${bounds.height}`,
    );
  }
  if (!bounds.visible) {
    syncNativeHudVisibility(context);
    if (!nativeHudMenuHasFocus(context)) return;
  }

  const dipBounds = nativePixelsToDip(bounds);
  if (!context.window || context.window.isDestroyed()) {
    const window = new BrowserWindow({
      ...dipBounds,
      frame: false,
      transparent: true,
      backgroundColor: "#00000000",
      resizable: false,
      movable: false,
      focusable: false,
      skipTaskbar: true,
      fullscreenable: false,
      autoHideMenuBar: true,
      show: false,
      webPreferences: {
        preload: path.join(__dirname, "preload.cjs"),
        contextIsolation: true,
        nodeIntegration: false,
        sandbox: false,
        backgroundThrottling: false,
      },
    });
    context.window = window;
    const webContents = window.webContents;
    const webContentsId = webContents.id;
    nativeHudByWebContents.set(webContentsId, context);
    window.setAlwaysOnTop(true, "screen-saver");
    window.setIgnoreMouseEvents(true, { forward: true });
    webContents.setWindowOpenHandler(() => ({ action: "deny" }));
    recordNativeHudDiagnostic(
      context,
      `overlay window created at ${dipBounds.x},${dipBounds.y},${dipBounds.width},${dipBounds.height}`,
    );
    webContents.once("did-finish-load", () => {
      if (webContents.isDestroyed()) return;
      recordNativeHudDiagnostic(context, "overlay renderer loaded");
      if (context.state) webContents.send("gb:native-hud-state", context.state);
      for (const key of context.pendingKeys.splice(0)) {
        webContents.send("gb:native-hud-key", key);
      }
      syncNativeHudVisibility(context);
    });
    webContents.on("did-fail-load", (_event, errorCode, errorDescription, url, isMainFrame) => {
      if (isMainFrame) {
        recordNativeHudDiagnostic(
          context,
          `renderer load failed code=${errorCode} description=${errorDescription} url=${url}`,
        );
        console.error(
          `[GreenBlox] Native HUD failed to load (${errorCode}): ${errorDescription} (${url})`,
        );
      }
    });
    webContents.on("render-process-gone", (_event, details) => {
      recordNativeHudDiagnostic(
        context,
        `renderer exited reason=${details.reason} exitCode=${details.exitCode}`,
      );
      console.error("[GreenBlox] Native HUD renderer exited:", details);
    });
    if (context.hostWindow && !context.hostWindow.isDestroyed()) {
      context.hostFocusHandler = () => syncNativeHudVisibility(context);
      context.hostWindow.on("focus", context.hostFocusHandler);
      context.hostWindow.on("blur", context.hostFocusHandler);
    }
    window.on("focus", () => syncNativeHudVisibility(context));
    window.on("blur", () => syncNativeHudVisibility(context));
    window.on("closed", () => {
      nativeHudByWebContents.delete(webContentsId);
      if (context.window === window) context.window = null;
    });
    void window.loadURL(`${rendererStartUrl}#native-hud`).catch((error) => {
      console.error("[GreenBlox] could not load Native HUD:", error);
    });
    context.hitTestTimer = setInterval(() => {
      if (!context.window || context.window.isDestroyed() || !context.bounds?.visible) return;
      const cursor = screen.getCursorScreenPoint();
      const currentBounds = context.window.getBounds();
      const x = cursor.x - currentBounds.x;
      const y = cursor.y - currentBounds.y;
      const interactive = context.hitAreas.some((area) =>
        x >= area.x && y >= area.y && x <= area.x + area.width && y <= area.y + area.height
      );
      if (interactive === context.mouseEnabled) return;
      context.mouseEnabled = interactive;
      context.window.setIgnoreMouseEvents(!interactive, { forward: true });
    }, 40);
  } else {
    context.window.setBounds(dipBounds);
    syncNativeHudVisibility(context);
  }
}

function handleNativeHudOutput(context, line) {
  if (line.startsWith("GBX_HUD_KEY ")) {
    const key = line.slice("GBX_HUD_KEY ".length).trim();
    if (key !== "Escape" && key !== "Slash") return;
    recordNativeHudDiagnostic(context, `key received=${key}`);
    if (context.window && !context.window.isDestroyed() && !context.window.webContents.isLoading()) {
      context.window.webContents.send("gb:native-hud-key", key);
    } else {
      context.pendingKeys.push(key);
      if (context.pendingKeys.length > 8) context.pendingKeys.shift();
    }
    return;
  }
  if (line.startsWith("GBX_HUD_BOUNDS ")) {
    const bounds = line.slice("GBX_HUD_BOUNDS ".length).trim().split(/\s+/).map(Number);
    updateNativeHudBounds(context, bounds);
    return;
  }
  if (!line.startsWith("GBX_HUD_STATE ")) return;
  try {
    const state = JSON.parse(line.slice("GBX_HUD_STATE ".length));
    if (!state || typeof state !== "object" || typeof state.title !== "string" ||
        typeof state.sessionId !== "string" || !Array.isArray(state.players) ||
        !Array.isArray(state.messages)) {
      throw new Error("Native HUD state has an invalid shape.");
    }
    context.state = { ...state, voiceEnabled: context.voiceEnabled };
    if (context.window && !context.window.isDestroyed() && !context.window.webContents.isLoading()) {
      context.window.webContents.send("gb:native-hud-state", context.state);
    }
  } catch (error) {
    console.error("[GreenBlox] could not parse Native HUD state:", error);
  }
}

function disposeNativeHudSession(context) {
  if (context.hitTestTimer) clearInterval(context.hitTestTimer);
  context.hitTestTimer = null;
  if (context.hostWindow && !context.hostWindow.isDestroyed()) {
    for (const eventName of context.hostBoundsEvents || []) {
      if (context.hostBoundsHandler) {
        context.hostWindow.removeListener(eventName, context.hostBoundsHandler);
      }
    }
    if (context.hostFocusHandler) {
      context.hostWindow.removeListener("focus", context.hostFocusHandler);
      context.hostWindow.removeListener("blur", context.hostFocusHandler);
    }
    if (context.hostClosedHandler) {
      context.hostWindow.removeListener("closed", context.hostClosedHandler);
    }
    if (context.originalHostTitle) {
      context.hostWindow.setTitle(context.originalHostTitle);
    }
  }
  if (context.window && !context.window.isDestroyed()) context.window.close();
  context.window = null;
  if (context.pid) nativeHudSessions.delete(context.pid);
}

function deliverGameLaunchRequest(request) {
  if (!request) return;
  if (!mainWindow || mainWindow.isDestroyed() || mainWindow.webContents.isLoading()) {
    pendingGameLaunchRequests.push(request);
    return;
  }
  mainWindow.webContents.send("gb:game-launch-request", request);
}

function flushPendingGameLaunchRequests() {
  if (!mainWindow || mainWindow.isDestroyed() || mainWindow.webContents.isLoading()) return;
  for (const request of pendingGameLaunchRequests) {
    mainWindow.webContents.send("gb:game-launch-request", request);
  }
  pendingGameLaunchRequests = [];
}

ipcMain.on("gb:native-hud-hit-areas", (event, payload) => {
  const context = nativeHudByWebContents.get(event.sender.id);
  if (!context || !payload || typeof payload !== "object" ||
      typeof payload.captureKeyboard !== "boolean" ||
      !Array.isArray(payload.areas) || payload.areas.length > 256) return;
  const areas = [];
  for (const area of payload.areas) {
    if (!area || typeof area !== "object") continue;
    const values = [area.x, area.y, area.width, area.height];
    if (values.some((value) => typeof value !== "number" || !Number.isFinite(value)) ||
        area.x < 0 || area.y < 0 || area.width <= 0 || area.height <= 0 ||
        area.x > 16384 || area.y > 16384 || area.width > 16384 || area.height > 16384) {
      continue;
    }
    areas.push({ x: area.x, y: area.y, width: area.width, height: area.height });
  }
  context.hitAreas = areas;
  if (context.keyboardCapture !== payload.captureKeyboard) {
    context.keyboardCapture = payload.captureKeyboard;
    recordNativeHudDiagnostic(
      context,
      `keyboard capture=${context.keyboardCapture ? 1 : 0} hitAreas=${areas.length}`,
    );
    if (context.window && !context.window.isDestroyed()) {
      context.window.setFocusable(context.keyboardCapture);
      if (context.keyboardCapture) context.window.focus();
    }
  }
});

ipcMain.handle("gb:native-hud-command", (event, command) => {
  const context = nativeHudByWebContents.get(event.sender.id);
  if (!context || !context.child || context.child.stdin.destroyed) {
    return { ok: false, error: "Нативная игра уже закрыта." };
  }
  if (!command || typeof command !== "object" || Array.isArray(command)) {
    return { ok: false, error: "Некорректная команда Native Engine." };
  }

  let line;
  if (command.type === "close") {
    line = "Q";
  } else if (command.type === "respawn") {
    line = "R";
  } else if (command.type === "menu" && typeof command.open === "boolean") {
    line = `M ${command.open ? 1 : 0}`;
  } else if (command.type === "settings" &&
      typeof command.shadows === "boolean" &&
      typeof command.showFps === "boolean" &&
      typeof command.sensitivity === "number" &&
      Number.isFinite(command.sensitivity) &&
      command.sensitivity >= 0.0006 && command.sensitivity <= 0.0042 &&
      ["classic", "free", "first"].includes(command.cameraMode) &&
      ["keyboard", "arrows", "mouse"].includes(command.controlScheme) &&
      typeof command.fullscreen === "boolean" &&
      Number.isInteger(command.quality) && command.quality >= 1 && command.quality <= 10 &&
      typeof command.clouds === "boolean") {
    line = `S ${command.shadows ? 1 : 0} ${command.showFps ? 1 : 0} ${command.sensitivity} ` +
      `${command.cameraMode} ${command.controlScheme} ${command.fullscreen ? 1 : 0} ` +
      `${command.quality} ${command.clouds ? 1 : 0}`;
  } else if (command.type === "teleport" &&
      [command.x, command.y, command.z].every((value) =>
        typeof value === "number" && Number.isFinite(value) && Math.abs(value) <= 1000000
      )) {
    line = `T ${command.x} ${command.y} ${command.z}`;
  } else if (command.type === "avatar" && command.colors &&
      typeof command.colors === "object" && !Array.isArray(command.colors)) {
    const keys = ["head", "torso", "leftArm", "rightArm", "leftLeg", "rightLeg", "shirt"];
    if (!keys.every((key) => typeof command.colors[key] === "string" && /^#[0-9a-f]{6}$/i.test(command.colors[key]))) {
      return { ok: false, error: "Некорректные цвета аватара." };
    }
    line = `A ${keys.map((key) => command.colors[key]).join(" ")}`;
  } else {
    return { ok: false, error: "Эта команда Native Engine не поддерживается." };
  }

  try {
    context.child.stdin.write(`${line}\n`);
    return { ok: true };
  } catch (error) {
    return { ok: false, error: `Не удалось передать команду движку: ${error.message}` };
  }
});

function queueGameLaunchUrl(rawUrl) {
  const parsed = parseGameLaunchUrl(rawUrl);
  if (!parsed) return false;
  if (parsed.kind === "open") {
    if (mainWindow && !mainWindow.isDestroyed()) {
      if (mainWindow.isMinimized()) mainWindow.restore();
      mainWindow.show();
      mainWindow.focus();
    }
    return true;
  }
  deliverGameLaunchRequest({ ...parsed, requestId: randomUUID() });
  if (mainWindow && !mainWindow.isDestroyed()) {
    if (mainWindow.isMinimized()) mainWindow.restore();
    mainWindow.show();
    mainWindow.focus();
  }
  return true;
}

function configFilePath() {
  return path.join(app.getPath("userData"), CONFIG_FILE_NAME);
}

function accountFilePath() {
  // The bundled renderer uses an OS-assigned loopback port, so localStorage's
  // origin changes between launches. Keep the durable token in OS-protected storage.
  return path.join(app.getPath("userData"), ACCOUNT_FILE_NAME);
}

function isMainRenderer(event) {
  return Boolean(
    mainWindow &&
    !mainWindow.isDestroyed() &&
    !mainWindow.webContents.isDestroyed() &&
    event.sender === mainWindow.webContents
  );
}

function normalizeSavedAccount(value) {
  if (!value || typeof value !== "object" || Array.isArray(value)) return null;
  if (typeof value.token !== "string" || value.token.length === 0 || value.token.length > 8192) {
    return null;
  }
  if (!value.session || typeof value.session !== "object" || Array.isArray(value.session)) {
    return null;
  }
  const serializedSession = JSON.stringify(value.session);
  if (!serializedSession || serializedSession.length > 64 * 1024) return null;
  return { token: value.token, session: JSON.parse(serializedSession) };
}

function readSavedAccount() {
  const filePath = accountFilePath();
  if (!fs.existsSync(filePath)) return { ok: true, account: null };
  if (!safeStorage.isEncryptionAvailable()) {
    return { ok: false, error: "Защищённое хранилище учётных записей недоступно." };
  }
  try {
    const encrypted = fs.readFileSync(filePath, "utf8");
    const decrypted = safeStorage.decryptString(Buffer.from(encrypted, "base64"));
    const account = normalizeSavedAccount(JSON.parse(decrypted));
    if (!account) throw new Error("Saved account data has an invalid format.");
    return { ok: true, account };
  } catch (error) {
    console.error("[GreenBlox] could not restore saved account:", error);
    return {
      ok: false,
      error: error instanceof Error ? error.message : String(error),
    };
  }
}

function readConfig() {
  try {
    const raw = fs.readFileSync(configFilePath(), "utf8");
    const parsed = JSON.parse(raw);
    return parsed && typeof parsed === "object" ? parsed : null;
  } catch {
    return null;
  }
}

function writeConfig(config) {
  if (!config || typeof config !== "object") return false;
  try {
    fs.mkdirSync(path.dirname(configFilePath()), { recursive: true });
    fs.writeFileSync(configFilePath(), JSON.stringify(config, null, 2), "utf8");
    return true;
  } catch {
    return false;
  }
}

async function limitNativeEngineLogs(logDirectory, currentLogPath) {
  try {
    const contents = await fs.promises.readFile(currentLogPath);
    if (contents.length > NATIVE_LOG_MAX_BYTES) {
      await fs.promises.writeFile(currentLogPath, contents.subarray(-NATIVE_LOG_MAX_BYTES));
    }
  } catch (error) {
    if (error.code !== "ENOENT") throw error;
  }

  const names = (await fs.promises.readdir(logDirectory)).filter(
    (name) => name.startsWith("native-engine-") && name.endsWith(".log"),
  );
  const files = await Promise.all(names.map(async (name) => ({
    path: path.join(logDirectory, name),
    modifiedAt: (await fs.promises.stat(path.join(logDirectory, name))).mtimeMs,
  })));
  files.sort((left, right) => left.modifiedAt - right.modifiedAt);
  const protectedPaths = new Set([...activeNativeEngineLogs, currentLogPath]);
  const staleFiles = files
    .filter((file) => !protectedPaths.has(file.path))
    .slice(0, Math.max(0, files.length - NATIVE_LOG_MAX_FILES));
  for (const file of staleFiles) {
    if (file.path !== currentLogPath) await fs.promises.unlink(file.path);
  }
}

function getNativeEnginePath() {
  return app.isPackaged
    ? path.join(process.resourcesPath, "native", "GreenBloxNativeEngine.exe")
    : path.resolve(app.getAppPath(), "..", "GreenBloxNativeEngine", "build", "GreenBloxNativeEngine.exe");
}

function getNativeWindowHandleArgument(window) {
  const handle = window.getNativeWindowHandle();
  const value = handle.length >= 8
    ? handle.readBigUInt64LE(0).toString()
    : String(handle.readUInt32LE(0));
  if (!value || value === "0") throw new Error("Native host window handle is empty.");
  return `--embedded-parent=${value}`;
}

function normalizeNativePreviewBounds(bounds) {
  if (!bounds || typeof bounds !== "object") return null;
  const values = [bounds.x, bounds.y, bounds.width, bounds.height];
  if (values.some((value) => !Number.isInteger(value) || value < 0)) return null;
  if (bounds.x > 32768 || bounds.y > 32768 ||
      bounds.width > 16384 || bounds.height > 16384) return null;
  const scaleFactor = Number.isFinite(bounds.scaleFactor) &&
    bounds.scaleFactor >= 0.5 && bounds.scaleFactor <= 8
    ? bounds.scaleFactor
    : 1;
  return {
    x: bounds.x,
    y: bounds.y,
    width: bounds.width,
    height: bounds.height,
    scaleFactor,
    visible: bounds.visible === true && bounds.width > 0 && bounds.height > 0,
  };
}

function writeEmbeddedNativeBounds(child, bounds) {
  if (!child.stdin || child.stdin.destroyed) return false;
  const command = `B ${bounds.x} ${bounds.y} ${bounds.width} ${bounds.height} ${bounds.visible ? 1 : 0}\n`;
  try {
    child.stdin.write(command);
    return true;
  } catch (error) {
    console.error("[GreenBlox] could not update embedded Native Engine bounds:", error);
    return false;
  }
}

function forwardNativePreviewInput(preview, line) {
  const parts = line.trim().split(/\s+/);
  if (parts.length !== 10 || parts[0] !== "GB_INPUT") return false;
  const [, nativeType, rawX, rawY, button, rawButtons, rawWheel, rawShift, rawControl, rawAlt] = parts;
  const type = {
    mouseMove: "mouseMove",
    mouseDown: "mouseDown",
    mouseUp: "mouseUp",
    mouseWheel: "mouseWheel",
  }[nativeType];
  const x = Number(rawX);
  const y = Number(rawY);
  const buttons = Number(rawButtons);
  const wheelDelta = Number(rawWheel);
  if (!type || !Number.isFinite(x) || !Number.isFinite(y) ||
      !Number.isInteger(buttons) || !Number.isFinite(wheelDelta)) return false;

  const scale = preview.bounds?.scaleFactor || 1;
  const modifiers = [];
  if (rawShift === "1") modifiers.push("shift");
  if (rawControl === "1") modifiers.push("control");
  if (rawAlt === "1") modifiers.push("alt");
  if (buttons & 1) modifiers.push("leftbuttondown");
  if (buttons & 2) modifiers.push("middlebuttondown");
  if (buttons & 4) modifiers.push("rightbuttondown");

  const input = {
    type,
    x: Math.round(x / scale),
    y: Math.round(y / scale),
    modifiers,
  };
  if (type === "mouseDown" || type === "mouseUp") {
    if (!["left", "middle", "right"].includes(button)) return false;
    input.button = button;
    input.clickCount = 1;
  } else if (type === "mouseWheel") {
    input.deltaX = 0;
    input.deltaY = wheelDelta;
    input.wheelTicksY = wheelDelta / 120;
    input.hasPreciseScrollingDeltas = false;
  }

  try {
    if (!preview.studioWindow.isDestroyed()) {
      preview.studioWindow.webContents.sendInputEvent(input);
      return true;
    }
  } catch (error) {
    console.error("[GreenBlox] could not forward Native Editor input:", error);
    if (!preview.inputErrorNotified && preview.studioSender && !preview.studioSender.isDestroyed()) {
      preview.inputErrorNotified = true;
      preview.studioSender.send("gb:native-preview-load", {
        ok: false,
        error: `Не удалось передать ввод в редактор Studio: ${error.message}`,
      });
    }
  }
  return false;
}

function handleNativePreviewOutput(preview, chunk) {
  preview.stdoutTail = appendNativeOutputTail(preview.stdoutTail, chunk);
  const combined = Buffer.concat([preview.stdoutPending, Buffer.from(chunk)]);
  const lines = combined.toString("utf8").split(/\r?\n/);
  preview.stdoutPending = Buffer.from(lines.pop() || "", "utf8");
  for (const line of lines) {
    if (line.startsWith("GB_INPUT ")) {
      forwardNativePreviewInput(preview, line);
      continue;
    }
    if (line.startsWith("GB_KEY ")) {
      const parts = line.trim().split(/\s+/);
      if (parts.length === 7 && ["rawKeyDown", "keyUp"].includes(parts[1]) &&
          /^[A-Za-z0-9]+$/.test(parts[2])) {
        const modifiers = [];
        if (parts[3] === "1") modifiers.push("shift");
        if (parts[4] === "1") modifiers.push("control");
        if (parts[5] === "1") modifiers.push("alt");
        try {
          if (!preview.studioWindow.isDestroyed()) {
            preview.studioWindow.webContents.sendInputEvent({
              type: parts[1],
              keyCode: parts[2],
              modifiers,
            });
          }
        } catch (error) {
          console.error("[GreenBlox] could not forward Native Editor keyboard input:", error);
        }
      }
      continue;
    }
    const loadResult = /^GB_LOAD_(OK|ERROR) (\d+)(?: ([0-9a-f]*))?$/.exec(line);
    if (!loadResult) continue;
    const ok = loadResult[1] === "OK";
    let error = "";
    if (!ok) {
      const encoded = loadResult[3] || "";
      error = /^[0-9a-f]*$/i.test(encoded)
        ? Buffer.from(encoded, "hex").toString("utf8")
        : "Нативный движок не смог обновить сцену.";
    }
    if (preview.studioSender && !preview.studioSender.isDestroyed()) {
      preview.studioSender.send("gb:native-preview-load", { ok, error });
    }
  }
}

function appendNativeOutputTail(current, chunk) {
  const combined = Buffer.concat([current, Buffer.from(chunk)]);
  return combined.length > NATIVE_OUTPUT_TAIL_BYTES
    ? combined.subarray(-NATIVE_OUTPUT_TAIL_BYTES)
    : combined;
}

function stopNativePreview(studioWindow) {
  const preview = activeNativePreview;
  if (!preview || (studioWindow && preview.studioWindow !== studioWindow)) return false;
  if (!preview.stopRequested) {
    preview.stopRequested = true;
    try {
      if (!preview.child.stdin || preview.child.stdin.destroyed) {
        preview.child.kill();
      } else {
        preview.child.stdin.write("Q\n");
      }
    } catch (error) {
      console.error("[GreenBlox] could not stop Native Preview gracefully:", error);
      preview.child.kill();
    }
    preview.stopTimer = setTimeout(() => {
      if (!preview.closed) preview.child.kill();
    }, 2000);
    preview.stopTimer.unref?.();
  }
  return true;
}

function distDirectory() {
  // Packaged: dist/ sits next to the app entry inside the asar bundle.
  // Unpackaged: the electron/ folder lives one level below the project root.
  return path.join(app.getAppPath(), "dist");
}

async function resolveStartUrl() {
  if (DEV_SERVER_URL) return DEV_SERVER_URL;

  const bundle = await startStaticServer(distDirectory());
  staticServer = bundle.server;
  return bundle.origin;
}

function createWindow(startUrl) {
  rendererStartUrl = startUrl;
  mainWindow = new BrowserWindow({
    width: 1440,
    height: 900,
    minWidth: 1024,
    minHeight: 640,
    backgroundColor: WINDOW_BACKGROUND,
    title: APP_TITLE,
    autoHideMenuBar: true,
    show: false,
    webPreferences: {
      preload: path.join(__dirname, "preload.cjs"),
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: false,
      // The in-game loop must keep running while the window is not focused —
      // background throttling would stutter multiplayer sync.
      backgroundThrottling: false,
    },
  });

  mainWindow.once("ready-to-show", () => mainWindow.show());
  mainWindow.webContents.once("did-finish-load", flushPendingGameLaunchRequests);
  mainWindow.on("closed", () => {
    mainWindow = null;
  });

  // External links (docs, Discord…) open in the system browser, never inside
  // the app shell.
  mainWindow.webContents.setWindowOpenHandler(({ url }) => {
    if (/^https?:/i.test(url)) void shell.openExternal(url);
    return { action: "deny" };
  });

  void mainWindow.loadURL(startUrl);
}

// ---- IPC: server config -----------------------------------------------------

ipcMain.handle("gb:load-config", () => readConfig());
ipcMain.handle("gb:get-saved-account", (event) => {
  if (!isMainRenderer(event)) {
    return { ok: false, error: "Доступ к сохранённому аккаунту запрещён." };
  }
  return readSavedAccount();
});
ipcMain.handle("gb:save-saved-account", (event, value) => {
  if (!isMainRenderer(event)) {
    return { ok: false, error: "Сохранение аккаунта разрешено только лаунчеру." };
  }
  const account = normalizeSavedAccount(value);
  if (!account) return { ok: false, error: "Получены некорректные данные аккаунта." };
  if (!safeStorage.isEncryptionAvailable()) {
    return { ok: false, error: "Защищённое хранилище учётных записей недоступно." };
  }
  const filePath = accountFilePath();
  const temporaryPath = `${filePath}.${process.pid}.tmp`;
  try {
    fs.mkdirSync(path.dirname(filePath), { recursive: true });
    const encrypted = safeStorage.encryptString(JSON.stringify(account));
    fs.writeFileSync(temporaryPath, encrypted.toString("base64"), "utf8");
    fs.renameSync(temporaryPath, filePath);
    return { ok: true };
  } catch (error) {
    console.error("[GreenBlox] could not save account:", error);
    if (fs.existsSync(temporaryPath)) {
      try {
        fs.unlinkSync(temporaryPath);
      } catch (cleanupError) {
        console.error("[GreenBlox] could not remove temporary account file:", cleanupError);
      }
    }
    return {
      ok: false,
      error: error instanceof Error ? error.message : String(error),
    };
  }
});
ipcMain.handle("gb:clear-saved-account", (event) => {
  if (!isMainRenderer(event)) {
    return { ok: false, error: "Удаление аккаунта разрешено только лаунчеру." };
  }
  try {
    const filePath = accountFilePath();
    if (fs.existsSync(filePath)) fs.unlinkSync(filePath);
    return { ok: true };
  } catch (error) {
    console.error("[GreenBlox] could not clear saved account:", error);
    return {
      ok: false,
      error: error instanceof Error ? error.message : String(error),
    };
  }
});
ipcMain.handle("gb:get-app-version", (event) => {
  if (!isMainRenderer(event)) {
    return { ok: false, error: "Информация о версии доступна только лаунчеру." };
  }
  return { ok: true, version: app.getVersion() };
});
ipcMain.handle("gb:get-app-update-state", (event) => {
  if (!mainWindow || event.sender !== mainWindow.webContents) return { status: "idle" };
  return appUpdateState;
});
ipcMain.handle("gb:check-app-update", (event) => {
  if (!mainWindow || event.sender !== mainWindow.webContents) {
    return { ok: false, error: "Проверка обновлений разрешена только лаунчеру." };
  }
  if (!appUpdater) return { ok: false, error: "Автообновление недоступно в этой сборке." };
  void appUpdater.checkForUpdates().catch((error) => {
    console.error("[GreenBlox] could not check for app updates:", error);
    publishAppUpdateState({ status: "error", message: error.message });
  });
  return { ok: true };
});
ipcMain.handle("gb:install-app-update", (event) => {
  if (!mainWindow || event.sender !== mainWindow.webContents) {
    return { ok: false, error: "Установка обновлений разрешена только лаунчеру." };
  }
  if (!appUpdater || appUpdateState.status !== "downloaded") {
    return { ok: false, error: "Обновление ещё не загружено." };
  }
  publishAppUpdateState({ ...appUpdateState, status: "installing" });
  appUpdater.quitAndInstall(true, true);
  return { ok: true };
});
ipcMain.handle("gb:take-game-launch-requests", () => {
  const requests = pendingGameLaunchRequests;
  pendingGameLaunchRequests = [];
  return requests;
});

ipcMain.handle("gb:save-config", (_event, config) => {
  const ok = writeConfig(config);
  return ok;
});

// ---- IPC: studio window -----------------------------------------------------

ipcMain.handle("gb:open-studio", (_event, url, avatarColors) => {
  const studio = openStudioWindow({
    url,
    avatarColors: avatarColors && typeof avatarColors === "object" ? avatarColors : null,
    parent: mainWindow && !mainWindow.isDestroyed() ? mainWindow : null,
  });
  return Boolean(studio);
});

ipcMain.handle("gb:launch-native-project", async (event, project, apiBase, launchOptions = {}) => {
  const isLauncherRenderer = Boolean(mainWindow) && event.sender === mainWindow.webContents;
  const isStudioRenderer = !isLauncherRenderer && isStudioWebContents(event.sender);
  if (!isLauncherRenderer && !isStudioRenderer) {
    return { ok: false, error: "Нативный движок можно запустить только из GreenBlox." };
  }
  const hostWindow = isLauncherRenderer ? mainWindow : getStudioWindow();
  if (!hostWindow || hostWindow.isDestroyed()) {
    return { ok: false, error: "Не удалось определить окно клиента для запуска игры." };
  }
  if (hostWindow && process.platform !== "win32") {
    return { ok: false, error: "Встраивание Native Engine в окно лаунчера доступно только в Windows." };
  }
  if (hostWindow && [...nativeHudSessions.values()].some((context) => context.hostWindow === hostWindow)) {
    return { ok: false, error: "Игра Native Engine уже запущена в GreenBlox." };
  }
  if (!project || typeof project !== "object" || typeof project.title !== "string" ||
      !project.sceneData || typeof project.sceneData !== "object" ||
      !Array.isArray(project.sceneData.rootEntities)) {
    return { ok: false, error: "Выбранный проект не содержит корректную сцену Studio." };
  }
  if (launchOptions === null || typeof launchOptions !== "object" || Array.isArray(launchOptions)) {
    return { ok: false, error: "Некорректные параметры запуска Native Engine." };
  }
  if (launchOptions.voiceEnabled !== undefined && typeof launchOptions.voiceEnabled !== "boolean") {
    return { ok: false, error: "Некорректная настройка голосового чата." };
  }

  const authToken = launchOptions.authToken;
  if (authToken !== undefined &&
      (typeof authToken !== "string" || authToken.length > 8192 || /[\u0000-\u001f\u007f]/.test(authToken))) {
    return { ok: false, error: "Некорректный токен аккаунта для мультиплеера." };
  }
  const placeId = typeof launchOptions.placeId === "string"
    ? launchOptions.placeId.trim()
    : Number.isInteger(project.id) && project.id > 0
      ? String(project.id)
      : "";
  if (placeId && (placeId.length > 128 || !(/^\d+$/.test(placeId) || /^catalog:[a-z0-9:_-]+$/i.test(placeId)))) {
    return { ok: false, error: "Некорректный идентификатор плейса." };
  }
  const joinCode = typeof launchOptions.joinCode === "string"
    ? launchOptions.joinCode.trim().toUpperCase()
    : "";
  if (joinCode && !/^[A-Z0-9]{6}$/.test(joinCode)) {
    return { ok: false, error: "Код сессии должен содержать 6 символов." };
  }
  const placeRevision = typeof launchOptions.placeRevision === "string"
    ? launchOptions.placeRevision.trim()
    : "";
  if (placeRevision.length > 64 || /[\r\n\u0000]/.test(placeRevision)) {
    return { ok: false, error: "Некорректная версия карты." };
  }
  const multiplayer = launchOptions.multiplayer === true || Boolean(joinCode);
  if (multiplayer && !authToken) {
    return { ok: false, error: "Войдите в аккаунт GreenBlox, чтобы подключиться к мультиплееру." };
  }
  const quality = ["low", "medium", "high", "ultra"].includes(launchOptions.quality)
    ? launchOptions.quality
    : "medium";
  const shadows = launchOptions.shadows;
  const nativeSettings = launchOptions.nativeSettings === undefined ? {} : launchOptions.nativeSettings;
  if (nativeSettings === null || typeof nativeSettings !== "object" || Array.isArray(nativeSettings)) {
    return { ok: false, error: "Некорректные графические настройки Native Engine." };
  }
  const {
    fpsLimit,
    vsync,
    antiAliasing,
    fpsCounter,
    displayMode,
    fieldOfView,
    bloom,
    ambientOcclusion,
    brightness,
    particleEffects,
  } = nativeSettings;
  if ((fpsLimit !== undefined && !["30", "60", "120", "unlimited"].includes(fpsLimit)) ||
      (vsync !== undefined && typeof vsync !== "boolean") ||
      (antiAliasing !== undefined && typeof antiAliasing !== "boolean") ||
      (fpsCounter !== undefined && typeof fpsCounter !== "boolean") ||
      (displayMode !== undefined &&
        !["windowed", "borderless", "fullscreen"].includes(displayMode)) ||
      (fieldOfView !== undefined &&
        (typeof fieldOfView !== "number" || !Number.isFinite(fieldOfView) ||
          fieldOfView < 55 || fieldOfView > 120)) ||
      (bloom !== undefined && typeof bloom !== "boolean") ||
      (ambientOcclusion !== undefined && typeof ambientOcclusion !== "boolean") ||
      (brightness !== undefined &&
        (typeof brightness !== "number" || !Number.isFinite(brightness) ||
          brightness < 60 || brightness > 140)) ||
      (particleEffects !== undefined && typeof particleEffects !== "boolean")) {
    return { ok: false, error: "Графические настройки Native Engine вне допустимых значений." };
  }

  let apiOrigin;
  try {
    const api = new URL(apiBase);
    if (!["http:", "https:"].includes(api.protocol) || api.username || api.password ||
        api.search || api.hash) {
      throw new Error("Недопустимый адрес Studio API.");
    }
    apiOrigin = api.origin;
  } catch (error) {
    return { ok: false, error: error instanceof Error ? error.message : "Недопустимый адрес Studio API." };
  }

  let projectJson;
  try {
    projectJson = JSON.stringify(project);
  } catch {
    return { ok: false, error: "Не удалось сериализовать проект Studio." };
  }
  if (Buffer.byteLength(projectJson, "utf8") > 256 * 1024 * 1024) {
    return { ok: false, error: "Проект превышает лимит размера нативного движка (256 МиБ)." };
  }

  const enginePath = app.isPackaged
    ? path.join(process.resourcesPath, "native", "GreenBloxNativeEngine.exe")
    : path.resolve(app.getAppPath(), "..", "GreenBloxNativeEngine", "build", "GreenBloxNativeEngine.exe");
  if (!fs.existsSync(enginePath)) {
    return { ok: false, error: "Нативный движок не установлен. Переустановите GreenBlox." };
  }
  let embeddedParentArgument = null;
  if (hostWindow) {
    try {
      embeddedParentArgument = getNativeWindowHandleArgument(hostWindow);
    } catch (error) {
      return {
        ok: false,
        error: `Не удалось подготовить игровое окно GreenBlox: ${error instanceof Error ? error.message : "неизвестная ошибка"}`,
      };
    }
  }

  const launchDirectory = path.join(app.getPath("userData"), "native-games");
  const projectPath = path.join(launchDirectory, `${randomUUID()}.json`);
  const logDirectory = path.join(launchDirectory, "logs");
  const engineLogPath = path.join(logDirectory, `native-engine-${Date.now()}-${randomUUID()}.log`);
  try {
    await fs.promises.mkdir(launchDirectory, { recursive: true });
    await fs.promises.mkdir(logDirectory, { recursive: true });
    await fs.promises.writeFile(projectPath, projectJson, { encoding: "utf8", flag: "wx" });
  } catch (error) {
    return {
      ok: false,
      error: `Не удалось подготовить проект для нативного движка: ${error instanceof Error ? error.message : "ошибка записи"}`,
    };
  }

  return await new Promise((resolve) => {
    let settled = false;
    let processStarted = false;
    let processError = null;
    let nativeEngineReady = false;
    let readinessTimer = null;
    let updateHostBounds = null;
    let stdoutTail = Buffer.alloc(0);
    let stderrTail = Buffer.alloc(0);
    let stdoutDecoder = new StringDecoder("utf8");
    let stdoutLineBuffer = "";
    const hudContext = {
      pid: null,
      child: null,
      voiceEnabled: launchOptions.voiceEnabled !== false,
      hostWindow,
      originalHostTitle: hostWindow ? hostWindow.getTitle() : "",
      hostBoundsEvents: [],
      hostBoundsHandler: null,
      hostClosedHandler: null,
      hostFocusHandler: null,
      window: null,
      bounds: null,
      state: null,
      pendingKeys: [],
      hitAreas: [],
      mouseEnabled: false,
      keyboardCapture: false,
      hitTestTimer: null,
      diagnosticPath: engineLogPath,
      lastHudVisibility: null,
    };
    const consumeHudOutput = (text) => {
      stdoutLineBuffer += text;
      if (stdoutLineBuffer.length > 1024 * 1024 && !stdoutLineBuffer.includes("\n")) {
        stdoutLineBuffer = "";
        console.error("[GreenBlox] discarded oversized Native HUD output line.");
        return;
      }
      let newlineIndex = stdoutLineBuffer.indexOf("\n");
      while (newlineIndex >= 0) {
        const line = stdoutLineBuffer.slice(0, newlineIndex).replace(/\r$/, "");
        stdoutLineBuffer = stdoutLineBuffer.slice(newlineIndex + 1);
        if (line === "GB_NATIVE_READY") {
          if (settled) {
            newlineIndex = stdoutLineBuffer.indexOf("\n");
            continue;
          }
          nativeEngineReady = true;
          if (readinessTimer) clearTimeout(readinessTimer);
          updateHostBounds?.();
          settled = true;
          resolve({ ok: true });
        } else if (line.length <= 1024 * 1024) {
          handleNativeHudOutput(hudContext, line);
        }
        newlineIndex = stdoutLineBuffer.indexOf("\n");
      }
    };
    const appendTail = (current, chunk) => {
      const combined = Buffer.concat([current, Buffer.from(chunk)]);
      return combined.length > NATIVE_OUTPUT_TAIL_BYTES
        ? combined.subarray(-NATIVE_OUTPUT_TAIL_BYTES)
        : combined;
    };
    const cleanup = () => {
      void fs.promises.unlink(projectPath).catch((error) => {
        if (error.code !== "ENOENT") console.error("[GreenBlox] could not remove temporary native project:", error);
      });
    };
    const engineArguments = [projectPath];
    if (embeddedParentArgument) {
      engineArguments.push(embeddedParentArgument);
      if (hostWindow) engineArguments.push("--embedded-overlay");
    }
    engineArguments.push("--play");
    const child = spawn(enginePath, engineArguments, {
      cwd: path.dirname(enginePath),
      windowsHide: Boolean(hostWindow),
      stdio: ["pipe", "pipe", "pipe"],
      env: {
        ...process.env,
        GREENBLOX_STUDIO_URL: apiOrigin,
        GREENBLOX_NATIVE_ERROR_LOG: engineLogPath,
        GREENBLOX_AUTH_TOKEN: authToken || "",
        GREENBLOX_PLACE_ID: placeId,
        GREENBLOX_PLACE_REVISION: placeRevision,
        GREENBLOX_JOIN_CODE: joinCode,
        GREENBLOX_MULTIPLAYER: multiplayer ? "1" : "0",
        GREENBLOX_NATIVE_HUD_OVERLAY: "1",
        GREENBLOX_GRAPHICS_QUALITY: quality,
        GREENBLOX_GRAPHICS_SHADOWS: typeof shadows === "boolean" ? (shadows ? "1" : "0") : "",
        GREENBLOX_NATIVE_FPS_LIMIT: fpsLimit ?? "60",
        GREENBLOX_NATIVE_VSYNC: vsync === undefined ? "1" : (vsync ? "1" : "0"),
        GREENBLOX_NATIVE_ANTIALIASING: antiAliasing === undefined ? "" : (antiAliasing ? "1" : "0"),
        GREENBLOX_NATIVE_FPS_COUNTER: fpsCounter === undefined ? "" : (fpsCounter ? "1" : "0"),
        GREENBLOX_NATIVE_FULLSCREEN:
          displayMode === undefined ? "" : (displayMode === "windowed" ? "0" : "1"),
        GREENBLOX_NATIVE_FOV: fieldOfView === undefined ? "" : String(fieldOfView),
        GREENBLOX_NATIVE_BLOOM: bloom === undefined ? "" : (bloom ? "1" : "0"),
        GREENBLOX_NATIVE_AMBIENT_OCCLUSION:
          ambientOcclusion === undefined ? "" : (ambientOcclusion ? "1" : "0"),
        GREENBLOX_NATIVE_BRIGHTNESS: brightness === undefined ? "" : String(brightness),
        GREENBLOX_NATIVE_PARTICLES:
          particleEffects === undefined ? "" : (particleEffects ? "1" : "0"),
      },
    });
    child.stdout?.on("data", (chunk) => {
      stdoutTail = appendTail(stdoutTail, chunk);
      consumeHudOutput(stdoutDecoder.write(chunk));
    });
    child.stderr?.on("data", (chunk) => {
      stderrTail = appendNativeOutputTail(stderrTail, chunk);
    });
    child.once("error", (error) => {
      processError = error;
      if (readinessTimer) clearTimeout(readinessTimer);
      cleanup();
      disposeNativeHudSession(hudContext);
      if (!settled) {
        settled = true;
        resolve({ ok: false, error: `Не удалось запустить нативный движок: ${error.message}` });
      } else {
        console.error("[GreenBlox] native engine process error:", error);
      }
    });
    child.once("spawn", () => {
      processStarted = true;
      readinessTimer = setTimeout(() => {
        if (settled) return;
        settled = true;
        child.kill();
        resolve({ ok: false, error: "Превышено время загрузки карты в Native Engine." });
      }, 120_000);
      hudContext.pid = child.pid;
      hudContext.child = child;
      nativeHudSessions.set(child.pid, hudContext);
      activeNativeEngineLogs.add(engineLogPath);
      if (hostWindow && !hostWindow.isDestroyed()) {
        hostWindow.setTitle(`${project.title} - GreenBlox`);
        updateHostBounds = () => {
          if (hostWindow.isDestroyed()) return;
          const bounds = hostWindow.getContentBounds();
          const scaleFactor = screen.getDisplayMatching(hostWindow.getBounds()).scaleFactor || 1;
          writeEmbeddedNativeBounds(child, {
            x: Math.round(bounds.x * scaleFactor),
            y: Math.round(bounds.y * scaleFactor),
            width: Math.max(1, Math.round(bounds.width * scaleFactor)),
            height: Math.max(1, Math.round(bounds.height * scaleFactor)),
            visible: nativeEngineReady && hostWindow.isVisible() && !hostWindow.isMinimized(),
          });
        };
        const hostBoundsEvents = [
          "move", "resize", "maximize", "unmaximize", "minimize", "restore", "show", "hide",
        ];
        hudContext.hostBoundsEvents = hostBoundsEvents;
        hudContext.hostBoundsHandler = updateHostBounds;
        for (const eventName of hostBoundsEvents) hostWindow.on(eventName, updateHostBounds);
        hudContext.hostClosedHandler = () => {
          try {
            if (child.stdin && !child.stdin.destroyed) child.stdin.write("Q\n");
          } catch (error) {
            console.error("[GreenBlox] could not stop Native Engine after closing its host window:", error);
            child.kill();
          }
        };
        hostWindow.once("closed", hudContext.hostClosedHandler);
        updateHostBounds();
      }
    });
    child.once("close", (code, signal) => {
      if (readinessTimer) clearTimeout(readinessTimer);
      consumeHudOutput(stdoutDecoder.end());
      if (stdoutLineBuffer.trim()) handleNativeHudOutput(hudContext, stdoutLineBuffer.trim());
      cleanup();
      disposeNativeHudSession(hudContext);
      activeNativeEngineLogs.delete(engineLogPath);
      if (!processStarted) return;
      const failed = Boolean(processError || code !== 0 || signal);
      if (!settled) {
        settled = true;
        const detail = stderrTail.length ? ` ${stderrTail.toString("utf8").slice(-500)}` : "";
        resolve({
          ok: false,
          error: `Native Engine завершился до окончания загрузки карты.${detail}`,
        });
      }

      void (async () => {
        let logSaved = false;
        try {
          if (failed) {
            const exitDescription = [
              `Native Engine exited at ${new Date().toISOString()}`,
              `Exit code: ${code === null ? "unknown" : code}`,
              `Signal: ${signal || "none"}`,
              processError ? `Process error: ${processError.message}` : "",
              stdoutTail.length ? `\nstdout:\n${stdoutTail.toString("utf8")}` : "",
              stderrTail.length ? `\nstderr:\n${stderrTail.toString("utf8")}` : "",
            ].filter(Boolean).join("\n");
            await fs.promises.appendFile(engineLogPath, `${exitDescription}\n`, "utf8");
          }
          logSaved = fs.existsSync(engineLogPath);
        } catch (error) {
          console.error("[GreenBlox] could not save native engine diagnostics:", error);
        }
        try {
          await limitNativeEngineLogs(logDirectory, engineLogPath);
        } catch (error) {
          console.error("[GreenBlox] could not limit native engine diagnostics:", error);
        }

        if (event.sender && !event.sender.isDestroyed()) {
          event.sender.send("gb:native-engine-exit", {
            exitCode: code,
            signal,
            logPath: failed && logSaved ? engineLogPath : undefined,
          });
        }
      })();
    });
  });
});

ipcMain.handle("gb:start-native-preview", async (event, project, apiBase, rawBounds) => {
  if (!isStudioWebContents(event.sender)) {
    return { ok: false, error: "Запуск Native Preview разрешён только окну Studio." };
  }
  const studio = getStudioWindow();
  if (!studio || process.platform !== "win32") {
    return { ok: false, error: "Встроенный Native Preview доступен только в Windows Studio." };
  }
  if (activeNativePreview || nativePreviewStarting) {
    return { ok: false, error: "Native Preview уже запущен." };
  }

  const bounds = normalizeNativePreviewBounds(rawBounds);
  if (!bounds) {
    return { ok: false, error: "Не удалось определить область Native Preview." };
  }
  if (!project || typeof project !== "object" || typeof project.title !== "string" ||
      !project.sceneData || typeof project.sceneData !== "object" ||
      !Array.isArray(project.sceneData.rootEntities)) {
    return { ok: false, error: "Выбранный проект не содержит корректную сцену Studio." };
  }

  let apiOrigin;
  try {
    const api = new URL(apiBase);
    if (!["http:", "https:"].includes(api.protocol) || api.username || api.password ||
        api.search || api.hash) {
      throw new Error("Недопустимый адрес Studio API.");
    }
    apiOrigin = api.origin;
  } catch (error) {
    return { ok: false, error: error instanceof Error ? error.message : "Недопустимый адрес Studio API." };
  }

  let projectJson;
  try {
    projectJson = JSON.stringify(project);
  } catch {
    return { ok: false, error: "Не удалось сериализовать проект Studio." };
  }
  if (Buffer.byteLength(projectJson, "utf8") > 256 * 1024 * 1024) {
    return { ok: false, error: "Проект превышает лимит размера нативного движка (256 МиБ)." };
  }

  const enginePath = getNativeEnginePath();
  if (!fs.existsSync(enginePath)) {
    return { ok: false, error: "Нативный движок не установлен. Переустановите GreenBlox." };
  }
  let nativeHandle;
  try {
    const handleBuffer = studio.getNativeWindowHandle();
    nativeHandle = handleBuffer.length >= 8
      ? handleBuffer.readBigUInt64LE(0).toString()
      : String(handleBuffer.readUInt32LE(0));
  } catch (error) {
    return {
      ok: false,
      error: `Не удалось получить окно Studio для встраивания: ${error instanceof Error ? error.message : "ошибка окна"}`,
    };
  }
  if (!nativeHandle || nativeHandle === "0") {
    return { ok: false, error: "Окно Studio не готово для встраивания Native Engine." };
  }

  nativePreviewStarting = true;
  try {
    const launchDirectory = path.join(app.getPath("userData"), "native-games");
    const logDirectory = path.join(launchDirectory, "logs");
    const projectPath = path.join(launchDirectory, `${randomUUID()}.json`);
    const engineLogPath = path.join(logDirectory, `native-engine-${Date.now()}-${randomUUID()}.log`);
    try {
      await fs.promises.mkdir(launchDirectory, { recursive: true });
      await fs.promises.mkdir(logDirectory, { recursive: true });
      await fs.promises.writeFile(projectPath, projectJson, { encoding: "utf8", flag: "wx" });
    } catch (error) {
      return {
        ok: false,
        error: `Не удалось подготовить проект для нативного движка: ${error instanceof Error ? error.message : "ошибка записи"}`,
      };
    }

    return await new Promise((resolve) => {
      let settled = false;
      let processStarted = false;
      let processError = null;
      if (studio.isDestroyed() || !isStudioWebContents(event.sender)) {
        void fs.promises.unlink(projectPath).catch((error) => {
          if (error.code !== "ENOENT") console.error("[GreenBlox] could not remove temporary preview project:", error);
        });
        resolve({ ok: false, error: "Окно Studio было закрыто до запуска Native Preview." });
        return;
      }
      let stderrTail = Buffer.alloc(0);
      const cleanup = () => {
        void fs.promises.unlink(projectPath).catch((error) => {
          if (error.code !== "ENOENT") console.error("[GreenBlox] could not remove temporary preview project:", error);
        });
      };
      const child = spawn(enginePath, [
        projectPath,
        `--embedded-parent=${nativeHandle}`,
        "--studio-edit",
      ], {
        cwd: path.dirname(enginePath),
        windowsHide: true,
        stdio: ["pipe", "pipe", "pipe"],
        env: {
          ...process.env,
          GREENBLOX_STUDIO_URL: apiOrigin,
          GREENBLOX_NATIVE_ERROR_LOG: engineLogPath,
        },
      });
      const preview = {
        child,
        studioWindow: studio,
        studioSender: event.sender,
        engineLogPath,
        logDirectory,
        projectPath,
        bounds,
        stdoutTail: Buffer.alloc(0),
        stdoutPending: Buffer.alloc(0),
        nextLoadSequence: 0,
        updateQueue: Promise.resolve(),
        inputErrorNotified: false,
        closed: false,
        stopRequested: false,
        stopTimer: null,
      };
      preview.onStudioClosed = () => stopNativePreview(studio);
      studio.once("closed", preview.onStudioClosed);
      child.stdin?.on("error", (error) => {
        if (!preview.stopRequested) {
          console.error("[GreenBlox] Native Preview control pipe failed:", error);
        }
      });
      child.stdout?.on("data", (chunk) => {
        handleNativePreviewOutput(preview, chunk);
      });
      child.stderr?.on("data", (chunk) => {
        stderrTail = appendNativeOutputTail(stderrTail, chunk);
      });
      child.once("error", (error) => {
        processError = error;
        if (!processStarted && !settled) {
          settled = true;
          cleanup();
          resolve({ ok: false, error: `Не удалось запустить нативный движок: ${error.message}` });
        }
      });
      child.once("spawn", () => {
        processStarted = true;
        activeNativePreview = preview;
        activeNativeEngineLogs.add(engineLogPath);
        if (studio.isDestroyed()) {
          settled = true;
          resolve({ ok: false, error: "Окно Studio было закрыто во время запуска Native Preview." });
          stopNativePreview(studio);
          return;
        }
        if (!writeEmbeddedNativeBounds(child, bounds)) {
          settled = true;
          resolve({ ok: false, error: "Не удалось связать Native Engine с окном Studio." });
          stopNativePreview(studio);
          return;
        }
        settled = true;
        resolve({ ok: true });
      });
      child.once("close", (code, signal) => {
        preview.closed = true;
        if (preview.stopTimer) clearTimeout(preview.stopTimer);
        if (activeNativePreview === preview) activeNativePreview = null;
        studio.removeListener("closed", preview.onStudioClosed);
        cleanup();
        activeNativeEngineLogs.delete(engineLogPath);
        if (!processStarted) {
          if (!settled) {
            settled = true;
            resolve({ ok: false, error: "Нативный движок завершился до запуска Native Preview." });
          }
          return;
        }

        void (async () => {
          let logSaved = false;
          const failed = Boolean(processError || code !== 0 || signal);
          try {
            if (failed) {
              const exitDescription = [
                `Native Preview exited at ${new Date().toISOString()}`,
                `Exit code: ${code === null ? "unknown" : code}`,
                `Signal: ${signal || "none"}`,
                processError ? `Process error: ${processError.message}` : "",
                preview.stdoutTail.length ? `\nstdout:\n${preview.stdoutTail.toString("utf8")}` : "",
                stderrTail.length ? `\nstderr:\n${stderrTail.toString("utf8")}` : "",
              ].filter(Boolean).join("\n");
              await fs.promises.appendFile(engineLogPath, `${exitDescription}\n`, "utf8");
            }
            logSaved = fs.existsSync(engineLogPath);
          } catch (error) {
            console.error("[GreenBlox] could not save Native Preview diagnostics:", error);
          }
          try {
            await limitNativeEngineLogs(logDirectory, engineLogPath);
          } catch (error) {
            console.error("[GreenBlox] could not limit Native Preview diagnostics:", error);
          }
          if (preview.studioSender && !preview.studioSender.isDestroyed()) {
            preview.studioSender.send("gb:native-preview-exit", {
              exitCode: code,
              signal,
              logPath: logSaved ? engineLogPath : undefined,
            });
          }
        })();
      });
    });
  } finally {
    nativePreviewStarting = false;
  }
});

ipcMain.handle("gb:update-native-preview", async (event, project) => {
  if (!isStudioWebContents(event.sender)) {
    return { ok: false, error: "Обновлять Native Editor может только окно Studio." };
  }
  const studio = getStudioWindow();
  const preview = activeNativePreview;
  if (!studio || !preview || preview.studioWindow !== studio ||
      preview.studioSender !== event.sender || preview.closed) {
    return { ok: false, error: "Native Editor не запущен." };
  }
  if (!project || typeof project !== "object" || typeof project.title !== "string" ||
      !project.sceneData || typeof project.sceneData !== "object" ||
      !Array.isArray(project.sceneData.rootEntities)) {
    return { ok: false, error: "Обновление не содержит корректную сцену Studio." };
  }

  let projectJson;
  try {
    projectJson = JSON.stringify(project);
  } catch {
    return { ok: false, error: "Не удалось сериализовать обновлённый проект Studio." };
  }
  if (Buffer.byteLength(projectJson, "utf8") > 256 * 1024 * 1024) {
    return { ok: false, error: "Проект превышает лимит размера нативного движка (256 МиБ)." };
  }
  if (/[\r\n]/.test(preview.projectPath)) {
    return { ok: false, error: "Путь проекта содержит неподдерживаемые символы." };
  }

  const update = preview.updateQueue.then(async () => {
    if (preview.closed || !preview.child.stdin || preview.child.stdin.destroyed) {
      return { ok: false, error: "Связь с Native Editor закрыта." };
    }
    const temporaryPath = `${preview.projectPath}.${randomUUID()}.tmp`;
    try {
      await fs.promises.writeFile(temporaryPath, projectJson, { encoding: "utf8", flag: "wx" });
      await fs.promises.rename(temporaryPath, preview.projectPath);
      const sequence = ++preview.nextLoadSequence;
      preview.child.stdin.write(`L ${sequence} ${preview.projectPath}\n`);
      return { ok: true };
    } catch (error) {
      await fs.promises.unlink(temporaryPath).catch((cleanupError) => {
        if (cleanupError.code !== "ENOENT") {
          console.error("[GreenBlox] could not remove temporary scene update:", cleanupError);
        }
      });
      console.error("[GreenBlox] could not synchronize Native Editor scene:", error);
      return { ok: false, error: `Не удалось обновить нативную сцену: ${error.message}` };
    }
  });
  preview.updateQueue = update.then(() => undefined, () => undefined);
  return await update;
});

ipcMain.on("gb:native-preview-bounds", (event, rawBounds) => {
  if (!isStudioWebContents(event.sender)) return;
  const studio = getStudioWindow();
  if (!studio || !activeNativePreview || activeNativePreview.studioWindow !== studio ||
      activeNativePreview.studioSender !== event.sender) return;
  const bounds = normalizeNativePreviewBounds(rawBounds);
  if (!bounds) return;
  activeNativePreview.bounds = bounds;
  writeEmbeddedNativeBounds(activeNativePreview.child, bounds);
});

ipcMain.on("gb:native-preview-camera", (event, rawPose) => {
  if (!isStudioWebContents(event.sender)) return;
  const studio = getStudioWindow();
  const preview = activeNativePreview;
  if (!studio || !preview || preview.studioWindow !== studio ||
      preview.studioSender !== event.sender || preview.closed ||
      !rawPose || typeof rawPose !== "object" || !rawPose.position ||
      typeof rawPose.position !== "object") return;
  const values = [
    rawPose.position.x,
    rawPose.position.y,
    rawPose.position.z,
    rawPose.yaw,
    rawPose.pitch,
  ];
  if (values.some((value) => !Number.isFinite(value))) return;
  const command = `C ${values.map((value) => String(value)).join(" ")}\n`;
  try {
    if (preview.child.stdin && !preview.child.stdin.destroyed) {
      preview.child.stdin.write(command);
    }
  } catch (error) {
    console.error("[GreenBlox] could not synchronize Native Editor camera:", error);
  }
});

ipcMain.on("gb:native-preview-selection", (event, rawSelection) => {
  if (!isStudioWebContents(event.sender)) return;
  const studio = getStudioWindow();
  const preview = activeNativePreview;
  if (!studio || !preview || preview.studioWindow !== studio ||
      preview.studioSender !== event.sender || preview.closed ||
      !Array.isArray(rawSelection)) return;
  const selectedIds = rawSelection.filter(
    (id) => typeof id === "string" && id.length > 0 && id.length <= 4096,
  );
  const selectedId = selectedIds[selectedIds.length - 1] || "";
  const encoded = selectedId ? Buffer.from(selectedId, "utf8").toString("hex") : "-";
  try {
    if (preview.child.stdin && !preview.child.stdin.destroyed) {
      preview.child.stdin.write(`S ${encoded}\n`);
    }
  } catch (error) {
    console.error("[GreenBlox] could not synchronize Native Editor selection:", error);
  }
});

ipcMain.on("gb:native-preview-tool", (event, mode) => {
  if (!isStudioWebContents(event.sender)) return;
  const studio = getStudioWindow();
  const preview = activeNativePreview;
  if (!studio || !preview || preview.studioWindow !== studio ||
      preview.studioSender !== event.sender || preview.closed ||
      !["select", "move", "rotate", "scale", "terrain", "paint_material", "ui_draw"].includes(mode)) return;
  try {
    if (preview.child.stdin && !preview.child.stdin.destroyed) {
      preview.child.stdin.write(`G ${mode}\n`);
    }
  } catch (error) {
    console.error("[GreenBlox] could not synchronize Native Editor tool:", error);
  }
});

ipcMain.handle("gb:stop-native-preview", (event) => {
  if (!isStudioWebContents(event.sender)) {
    return { ok: false, error: "Остановить Native Preview может только окно Studio." };
  }
  const studio = getStudioWindow();
  if (!studio || !activeNativePreview || activeNativePreview.studioWindow !== studio ||
      activeNativePreview.studioSender !== event.sender) {
    return { ok: true };
  }
  stopNativePreview(studio);
  return { ok: true };
});

ipcMain.handle("gb:open-native-engine-log", async (_event, logName) => {
  if (
    typeof logName !== "string" ||
    path.basename(logName) !== logName ||
    !/^native-engine-\d+-[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}\.log$/i.test(logName)
  ) {
    return { ok: false, error: "Некорректное имя журнала диагностики." };
  }

  const logPath = path.join(app.getPath("userData"), "native-games", "logs", logName);
  try {
    const logFile = await fs.promises.lstat(logPath);
    if (!logFile.isFile()) {
      return { ok: false, error: "Файл журнала диагностики не найден." };
    }
    const openError = await shell.openPath(logPath);
    if (openError) {
      return { ok: false, error: `Не удалось открыть журнал диагностики: ${openError}` };
    }
    return { ok: true };
  } catch (error) {
    return {
      ok: false,
      error: `Не удалось открыть журнал диагностики: ${error instanceof Error ? error.message : "ошибка доступа"}`,
    };
  }
});

// The studio window has no `window.opener`, so a login made inside the studio
// reaches us through studioPreload.cjs instead; relay it to the launcher so
// both windows end up on the same account (Roblox-style two-way link).
ipcMain.on("gb:focus-launcher", () => {
  if (!mainWindow || mainWindow.isDestroyed()) return;
  if (mainWindow.isMinimized()) mainWindow.restore();
  mainWindow.show();
  mainWindow.focus();
});

ipcMain.on("gb:studio-sync", (_event, payload) => {
  if (!payload || typeof payload.token !== "string" || !payload.token) return;
  if (!mainWindow || mainWindow.isDestroyed()) return;
  mainWindow.webContents.send("gb:studio-sync", payload);
  if (mainWindow.isMinimized()) mainWindow.restore();
});

// ---- Lifecycle --------------------------------------------------------------

const gotSingleInstanceLock = app.requestSingleInstanceLock();

if (!gotSingleInstanceLock) {
  app.quit();
} else {
  app.on("second-instance", (_event, commandLine) => {
    for (const argument of commandLine) {
      if (argument.startsWith("greenblox:")) {
        queueGameLaunchUrl(argument);
        break;
      }
    }
    if (!mainWindow) return;
    if (mainWindow.isMinimized()) mainWindow.restore();
    mainWindow.show();
    mainWindow.focus();
  });

  app.on("open-url", (event, url) => {
    event.preventDefault();
    queueGameLaunchUrl(url);
  });

  app.whenReady().then(async () => {
    nativeTheme.themeSource = "dark";
    const protocolArgs = app.isPackaged ? [] : [app.getAppPath()];
    app.setAsDefaultProtocolClient("greenblox", process.execPath, protocolArgs);
    let startUrl;
    try {
      startUrl = await resolveStartUrl();
    } catch (err) {
      // Failing to serve the bundle is fatal but must not be silent.
      // eslint-disable-next-line no-console
      console.error("[GreenBlox] failed to start static server:", err);
      app.quit();
      return;
    }
    const appOrigin = new URL(startUrl).origin;
    session.defaultSession.setPermissionRequestHandler((webContents, permission, callback, details) => {
      let requestingOrigin = "";
      try {
        requestingOrigin = new URL(details?.requestingUrl || webContents.getURL()).origin;
      } catch {
        callback(false);
        return;
      }
      callback(
        permission === "media" &&
        requestingOrigin === appOrigin &&
        details?.mediaTypes?.includes("audio") === true,
      );
    });
    createWindow(startUrl);
    initializeAppUpdater();
    const initialRequest = process.argv.find((argument) => argument.startsWith("greenblox:"));
    if (initialRequest) queueGameLaunchUrl(initialRequest);

    app.on("activate", () => {
      if (BrowserWindow.getAllWindows().length === 0) createWindow(startUrl);
    });
  });

  app.on("window-all-closed", () => {
    app.quit();
  });
}

app.on("will-quit", () => {
  closeStudioWindow();
  if (staticServer) {
    try {
      staticServer.close();
    } catch {
      /* already closed */
    }
    staticServer = null;
  }
});
