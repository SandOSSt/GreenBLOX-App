"use strict";

const assert = require("node:assert/strict");
const { EventEmitter } = require("node:events");
const fs = require("node:fs");
const os = require("node:os");
const path = require("node:path");
const Module = require("node:module");

const launcherRoot = path.resolve(__dirname, "..");
const packageConfig = JSON.parse(fs.readFileSync(path.join(launcherRoot, "package.json"), "utf8"));
const engineResource = packageConfig.build.extraResources.find(
  (entry) => entry.to === "native/GreenBloxNativeEngine.exe",
);
assert.ok(engineResource, "the native engine is included in packaged resources");
assert.ok(
  fs.existsSync(path.resolve(launcherRoot, engineResource.from)),
  "the native engine build exists before packaging",
);
for (const license of ["Luau-LICENSE.txt", "Lua-LICENSE.txt"]) {
  const resource = packageConfig.build.extraResources.find(
    (entry) => entry.to === `native/licenses/${license}`,
  );
  assert.ok(resource, `${license} is included in packaged native resources`);
  assert.ok(
    fs.existsSync(path.resolve(launcherRoot, resource.from)),
    `${license} source exists`,
  );
}
const tempRoot = fs.mkdtempSync(path.join(os.tmpdir(), "greenblox-native-launch-"));
const originalResourcesPath = Object.getOwnPropertyDescriptor(process, "resourcesPath");
const originalDevServerUrl = process.env.GB_DEV_SERVER_URL;
process.env.GB_DEV_SERVER_URL = "http://127.0.0.1:5173";
const handlers = new Map();
const appWindows = [];
const openedLogs = [];
const studioMessages = [];
const studioInputEvents = [];
const primaryDisplay = {
  bounds: { x: 0, y: 0, width: 2560, height: 1440 },
  scaleFactor: 1.5,
};
let cursorPoint = { x: 0, y: 0 };
let deferNextBrowserLoad = false;
const studioWebContents = {
  isDestroyed: () => false,
  send: (channel, payload) => studioMessages.push({ channel, payload }),
  sendInputEvent: (input) => studioInputEvents.push(input),
};
const studioWindow = new EventEmitter();
studioWindow.isDestroyed = () => false;
studioWindow.isVisible = () => true;
studioWindow.isMinimized = () => false;
studioWindow.isFocused = () => true;
studioWindow.title = "GreenBlox Studio";
studioWindow.getTitle = () => studioWindow.title;
studioWindow.setTitle = (title) => { studioWindow.title = title; };
studioWindow.getBounds = () => ({ x: 30, y: 20, width: 800, height: 600 });
let studioContentBounds = { x: 30, y: 50, width: 800, height: 570 };
studioWindow.getContentBounds = () => studioContentBounds;
studioWindow.webContents = studioWebContents;
studioWindow.getNativeWindowHandle = () => {
  const handle = Buffer.alloc(8);
  handle.writeBigUInt64LE(1234n);
  return handle;
};
class FakeBrowserWindow extends EventEmitter {
  constructor(options) {
    super();
    this.title = options.title || "";
    this.visible = options.show !== false || (!options.parent && options.frame !== false);
    this.minimized = false;
    this.focusable = options.focusable !== false;
    this.focused = this.focusable;
    this.destroyed = false;
    this.options = options;
    this.operations = [];
    this.messages = [];
    this.contentBounds = { x: 80, y: 80, width: 1280, height: 720 };
    this.bounds = { x: 80, y: 50, width: 1280, height: 750 };
    const webContents = new EventEmitter();
    webContents.id = appWindows.length + 1;
    webContents.isDestroyed = () => this.destroyed;
    webContents.loading = false;
    webContents.isLoading = () => webContents.loading;
    webContents.send = (channel, payload) => this.messages.push({ channel, payload });
    webContents.setWindowOpenHandler = () => {};
    Object.defineProperty(this, "webContents", {
      get: () => {
        if (this.destroyed) throw new TypeError("Object has been destroyed");
        return webContents;
      },
    });
    appWindows.push(this);
  }
  isDestroyed() { return this.destroyed; }
  isVisible() { return this.visible; }
  isFocused() { return this.focused; }
  isMinimized() { return this.minimized; }
  getNativeWindowHandle() {
    const handle = Buffer.alloc(8);
    handle.writeBigUInt64LE(5678n);
    return handle;
  }
  getTitle() { return this.title; }
  setTitle(title) { this.title = title; }
  getBounds() { return this.bounds; }
  getContentBounds() { return this.contentBounds; }
  setBounds(bounds) { this.bounds = bounds; }
  setAlwaysOnTop(value, level) {
    this.alwaysOnTop = value;
    this.alwaysOnTopLevel = level;
    this.operations.push("alwaysOnTop");
  }
  setIgnoreMouseEvents(ignore, options) {
    this.ignoreMouseEvents = ignore;
    this.mouseEventOptions = options;
  }
  setFocusable(value) { this.focusable = value; }
  loadURL(url) {
    this.loadedUrl = url;
    this.webContents.loading = true;
    const finishLoad = () => {
      this.webContents.loading = false;
      this.webContents.emit("did-finish-load");
    };
    if (deferNextBrowserLoad) {
      deferNextBrowserLoad = false;
      this.finishLoad = finishLoad;
    } else {
      queueMicrotask(finishLoad);
    }
    return Promise.resolve();
  }
  show() { this.visible = true; }
  showInactive() {
    this.visible = true;
    this.operations.push("showInactive");
  }
  hide() { this.visible = false; }
  restore() { this.minimized = false; this.visible = true; }
  focus() { this.focused = true; }
  close() {
    this.destroyed = true;
    this.emit("closed");
  }
}
let spawned = null;
let nextSpawnError = false;
let holdNextNativeReady = false;
let nextChildPid = 10000;
const app = {
  isPackaged: false,
  getAppPath: () => launcherRoot,
  getPath: () => tempRoot,
  requestSingleInstanceLock: () => true,
  whenReady: () => Promise.resolve(),
  setAsDefaultProtocolClient: () => {},
  on: () => {},
  quit: () => {},
};
const electron = {
  app,
  BrowserWindow: FakeBrowserWindow,
  screen: {
    getDisplayMatching: () => primaryDisplay,
    getAllDisplays: () => [primaryDisplay],
    getPrimaryDisplay: () => primaryDisplay,
    getCursorScreenPoint: () => cursorPoint,
  },
  session: { defaultSession: { setPermissionRequestHandler: () => {} } },
  ipcMain: {
    handle: (name, handler) => handlers.set(name, handler),
    on: (name, handler) => handlers.set(name, handler),
  },
  shell: {
    openExternal: () => {},
    openPath: async (filePath) => {
      openedLogs.push(filePath);
      return "";
    },
  },
  nativeTheme: {},
};
const originalLoad = Module._load;
Module._load = function (request, parent, isMain) {
  if (request === "electron") return electron;
  if (request === "child_process") {
    return {
      ...originalLoad.call(this, request, parent, isMain),
      spawn: (...args) => {
        const child = new EventEmitter();
        child.pid = nextChildPid++;
        child.stdout = new EventEmitter();
        child.stderr = new EventEmitter();
        child.stdin = new EventEmitter();
        child.stdin.destroyed = false;
        child.stdin.writes = [];
        child.stdin.write = (value) => {
          child.stdin.writes.push(value);
          return true;
        };
        child.kill = () => {
          child.killed = true;
          return true;
        };
        const holdNativeReady = holdNextNativeReady;
        holdNextNativeReady = false;
        spawned = { args, child };
        queueMicrotask(() => {
          if (nextSpawnError) {
            nextSpawnError = false;
            child.emit("error", new Error("simulated spawn failure"));
          } else {
            child.emit("spawn");
            if (!holdNativeReady) {
              child.stdout.emit("data", Buffer.from("GB_NATIVE_READY\n"));
            }
          }
        });
        return child;
      },
    };
  }
  if (request === "./studioWindow.cjs") {
    return {
      openStudioWindow: () => studioWindow,
      closeStudioWindow: () => {},
      getStudioWindow: () => studioWindow,
      isStudioWebContents: (webContents) =>
        webContents === studioWebContents || webContents?.testTrusted === true,
    };
  }
  return originalLoad.call(this, request, parent, isMain);
};

async function main() {
  try {
    require(path.join(launcherRoot, "electron", "main.cjs"));
  } finally {
    Module._load = originalLoad;
  }

  const launch = handlers.get("gb:launch-native-project");
  assert.equal(typeof launch, "function", "native project IPC handler is registered");
  await new Promise((resolve) => setImmediate(resolve));
  const launcherWindow = appWindows[0];
  assert.ok(launcherWindow, "the desktop launcher window is created after Electron is ready");
  assert.deepEqual(
    await launch({}, { title: "World", sceneData: { rootEntities: [] } }, "https://studio.example:4443"),
    { ok: false, error: "Нативный движок можно запустить только из GreenBlox." },
    "untrusted renderers cannot start the native engine",
  );
  const trustedEvent = { sender: studioWebContents };
  assert.deepEqual(
    await launch(trustedEvent, { title: "Invalid" }, "http://127.0.0.1:3001"),
    { ok: false, error: "Выбранный проект не содержит корректную сцену Studio." },
  );
  assert.equal(spawned, null, "invalid project must not start a process");
  assert.equal(
    (await launch(trustedEvent, { title: "World", sceneData: { rootEntities: [] } }, "file:///tmp")).ok,
    false,
    "non-HTTP API origins must be rejected",
  );
  assert.equal(
    (await launch(trustedEvent, { title: "World", sceneData: { rootEntities: [] } }, "https://studio.example", {
      multiplayer: true,
    })).ok,
    false,
    "multiplayer must not silently launch without an account token",
  );
  assert.equal(
    (await launch(trustedEvent, { title: "World", sceneData: { rootEntities: [] } }, "https://studio.example", {
      authToken: "invalid\r\ntoken",
    })).ok,
    false,
    "account tokens cannot inject process environment variables",
  );
  assert.equal(
    (await launch(trustedEvent, { title: "World", sceneData: { rootEntities: [] } }, "https://studio.example", {
      nativeSettings: { fieldOfView: 121 },
    })).ok,
    false,
    "native graphics settings outside their supported range must be rejected",
  );

  const embeddedGame = {
    title: "Embedded Game",
    sceneData: { rootEntities: [{ id: "ground" }] },
  };
  holdNextNativeReady = true;
  let embeddedLaunchResult;
  const embeddedLaunch = launch(
    { sender: launcherWindow.webContents },
    embeddedGame,
    "https://studio.example:4443",
    {
      placeRevision: "2026-12-02T12:00:00.000Z",
      nativeSettings: { fpsCounter: true, displayMode: "borderless" },
    },
  ).then((result) => {
    embeddedLaunchResult = result;
    return result;
  });
  for (let attempt = 0; attempt < 200 && !spawned; attempt += 1) {
    await new Promise((resolve) => setTimeout(resolve, 10));
  }
  assert.ok(spawned, "the native process should spawn");
  assert.equal(embeddedLaunchResult, undefined, "launch waits for Native Engine readiness, not process spawn");
  assert.equal(
    spawned.child.stdin.writes[0],
    "B 120 120 1920 1080 0\n",
    "the embedded game remains hidden until its scene is ready",
  );
  assert.equal(
    spawned.args[2].env.GREENBLOX_PLACE_REVISION,
    "2026-12-02T12:00:00.000Z",
    "the place revision is passed to the Native Engine",
  );
  spawned.child.stdout.emit("data", Buffer.from("GB_NATIVE_READY\n"));
  assert.deepEqual(await embeddedLaunch, { ok: true });
  assert.deepEqual(
    spawned.args[1].slice(1),
    ["--embedded-parent=5678", "--embedded-overlay", "--play"],
    "launcher games use an owned borderless overlay window rather than a Chromium child",
  );
  assert.equal(spawned.args[2].env.GREENBLOX_GRAPHICS_QUALITY, "medium");
  assert.equal(
    spawned.args[2].env.GREENBLOX_NATIVE_HUD_OVERLAY,
    "1",
    "launcher games use the React HUD overlay instead of the legacy Native Engine HUD",
  );
  assert.equal(spawned.args[2].env.GREENBLOX_NATIVE_FPS_LIMIT, "60");
  assert.equal(spawned.args[2].env.GREENBLOX_NATIVE_VSYNC, "1");
  assert.equal(spawned.args[2].env.GREENBLOX_NATIVE_FPS_COUNTER, "1");
  assert.equal(spawned.args[2].env.GREENBLOX_NATIVE_FULLSCREEN, "1");
  assert.equal(
    spawned.child.stdin.writes[1],
    "B 120 120 1920 1080 1\n",
    "native game bounds become visible after the scene is ready",
  );
  deferNextBrowserLoad = true;
  spawned.child.stdout.emit("data", Buffer.from("GBX_HUD_BOUNDS 120 120 1920"));
  spawned.child.stdout.emit(
    "data",
    Buffer.from(' 1080 1\nGBX_HUD_STATE {"title":"Embedded Game","sessionId":"","players":[],"messages":[]}\n'),
  );
  await new Promise((resolve) => setImmediate(resolve));
  const nativeHudWindow = appWindows[1];
  assert.ok(nativeHudWindow, "native engine output creates a dedicated HUD window");
  assert.match(nativeHudWindow.loadedUrl, /#native-hud$/, "the HUD window loads the native HUD route");
  assert.equal(nativeHudWindow.options.parent, undefined, "the HUD has an independent z-order above the native window");
  assert.equal(nativeHudWindow.alwaysOnTop, true, "the HUD is kept above the Direct3D game overlay");
  assert.equal(nativeHudWindow.alwaysOnTopLevel, "screen-saver");
  assert.equal(nativeHudWindow.webContents.isLoading(), true, "the HUD renderer can still be loading when native events arrive");
  spawned.child.stdout.emit("data", Buffer.from("GBX_HUD_KEY Escape\n"));
  assert.equal(
    nativeHudWindow.messages.some((message) => message.channel === "gb:native-hud-key"),
    false,
    "Escape is queued instead of being lost while the HUD renderer loads",
  );
  nativeHudWindow.finishLoad();
  await new Promise((resolve) => setImmediate(resolve));
  assert.equal(nativeHudWindow.visible, true, "the HUD is shown after its renderer finishes loading");
  assert.ok(
    nativeHudWindow.operations.lastIndexOf("alwaysOnTop") >
      nativeHudWindow.operations.lastIndexOf("showInactive"),
    "the HUD is raised above the game after it is shown",
  );
  assert.equal(
    nativeHudWindow.messages[0]?.channel,
    "gb:native-hud-state",
    "the latest native state is delivered when the HUD renderer is ready",
  );
  assert.ok(
    nativeHudWindow.messages.some(
      (message) => message.channel === "gb:native-hud-key" && message.payload === "Escape",
    ),
    "queued Escape reaches the HUD after the renderer becomes ready",
  );
  spawned.child.stdout.emit("data", Buffer.from("GBX_HUD_BOUNDS 40000 120 1920 1080 0\n"));
  assert.equal(nativeHudWindow.visible, true, "invalid native bounds do not accidentally hide the HUD");
  launcherWindow.focused = false;
  launcherWindow.emit("blur");
  assert.equal(nativeHudWindow.visible, true, "the HUD stays visible while the native game owns focus");
  spawned.child.stdout.emit("data", Buffer.from("GBX_HUD_BOUNDS 120 120 1920 1080 0\n"));
  assert.equal(nativeHudWindow.visible, false, "the HUD hides when the native game reports inactive bounds");
  spawned.child.stdout.emit("data", Buffer.from("GBX_HUD_BOUNDS 120 120 1920 1080 1\n"));
  assert.equal(nativeHudWindow.visible, true, "the HUD returns when the native game reports active bounds");
  launcherWindow.focused = true;
  launcherWindow.emit("focus");
  assert.equal(nativeHudWindow.visible, true, "the HUD returns when GreenBlox regains focus");

  spawned.child.stdout.emit("data", Buffer.from("GBX_HUD_KEY Slash\n"));
  assert.ok(
    nativeHudWindow.messages.some(
      (message) => message.channel === "gb:native-hud-key" && message.payload === "Slash",
    ),
    "native slash is forwarded to the HUD renderer",
  );
  assert.equal(nativeHudWindow.focusable, false, "forwarding Escape does not steal focus before the menu opens");
  assert.equal(nativeHudWindow.focused, false, "the native game keeps keyboard focus until the HUD reports an open menu");
  const reportHudHitAreas = handlers.get("gb:native-hud-hit-areas");
  reportHudHitAreas(
    { sender: nativeHudWindow.webContents },
    { areas: [{ x: 8, y: 8, width: 40, height: 40 }], captureKeyboard: true },
  );
  assert.equal(nativeHudWindow.focusable, true, "the HUD becomes focusable when the menu requests keyboard capture");
  assert.equal(nativeHudWindow.focused, true, "the HUD only receives focus after it reports interactive menu areas");
  cursorPoint = { x: 100, y: 100 };
  await new Promise((resolve) => setTimeout(resolve, 60));
  assert.equal(nativeHudWindow.ignoreMouseEvents, false, "the HUD accepts clicks over a reported hit area");
  cursorPoint = { x: 300, y: 300 };
  await new Promise((resolve) => setTimeout(resolve, 60));
  assert.equal(nativeHudWindow.ignoreMouseEvents, true, "the HUD remains click-through outside interactive areas");

  launcherWindow.contentBounds = { x: 100, y: 120, width: 1000, height: 600 };
  launcherWindow.bounds = { x: 100, y: 90, width: 1000, height: 630 };
  launcherWindow.emit("move");
  assert.equal(
    spawned.child.stdin.writes[2],
    "B 150 180 1500 900 1\n",
    "the owned game window follows launcher movement and resizing",
  );
  launcherWindow.minimized = true;
  launcherWindow.emit("minimize");
  assert.equal(spawned.child.stdin.writes[3], "B 150 180 1500 900 0\n");
  launcherWindow.minimized = false;
  launcherWindow.emit("restore");
  assert.equal(spawned.child.stdin.writes[4], "B 150 180 1500 900 1\n");
  const nativeHudCommand = handlers.get("gb:native-hud-command");
  assert.deepEqual(
    nativeHudCommand({ sender: nativeHudWindow.webContents }, {
      type: "settings",
      shadows: true,
      showFps: false,
      sensitivity: 0.0018,
      cameraMode: "first",
      controlScheme: "arrows",
      fullscreen: true,
      quality: 7,
      clouds: false,
    }),
    { ok: true },
    "native in-game settings are sent to the engine",
  );
  assert.equal(
    spawned.child.stdin.writes[5],
    "S 1 0 0.0018 first arrows 1 7 0\n",
    "all supported in-game settings use the native HUD command protocol",
  );
  assert.deepEqual(
    nativeHudCommand({ sender: nativeHudWindow.webContents }, {
      type: "settings",
      shadows: true,
      showFps: false,
      sensitivity: 0.0018,
      cameraMode: "classic",
      controlScheme: "keyboard",
      fullscreen: false,
      quality: 11,
      clouds: true,
    }),
    { ok: false, error: "Эта команда Native Engine не поддерживается." },
    "out-of-range quality settings are rejected instead of being sent to the engine",
  );
  spawned.child.stdout.emit("data", Buffer.from("GBX_HUD_BOUNDS 120 120 1920 1080 0\n"));
  assert.equal(
    nativeHudWindow.visible,
    true,
    "the interactive HUD stays visible while its menu owns focus",
  );
  nativeHudWindow.focused = false;
  nativeHudWindow.emit("blur");
  assert.equal(
    nativeHudWindow.visible,
    false,
    "the HUD hides when the engine is inactive and its menu loses focus",
  );
  const embeddedGamePath = spawned.args[1][0];
  assert.doesNotThrow(
    () => spawned.child.emit("close", 0, null),
    "closing the Native Engine disposes its HUD without accessing destroyed BrowserWindow state",
  );
  assert.equal(nativeHudWindow.destroyed, true, "the Native HUD window closes with its game");
  await new Promise((resolve) => setTimeout(resolve, 20));
  assert.equal(fs.existsSync(embeddedGamePath), false, "embedded game projects are cleaned up on exit");
  assert.equal(launcherWindow.title, "GreenBlox", "the launcher title is restored when its game exits");

  const project = {
    title: "Native IPC Integration",
    sceneData: {
      rootEntities: [{ id: "ground" }],
      environment: {
        playerEquipment: {
          version: 1,
          items: [
            { id: 101, type: "hat", data: { attach: "head", shape: "crown" } },
            { id: 202, type: "gear", data: { attach: "rightArm", gearType: "sword" } },
          ],
        },
      },
    },
  };
  const cleanExitEvents = [];
  const trustedRuntimeSender = {
    testTrusted: true,
    isDestroyed: () => false,
    send: (channel, payload) => cleanExitEvents.push({ channel, payload }),
  };
  assert.deepEqual(
    await launch({
      sender: trustedRuntimeSender,
    }, project, "https://studio.example:4443", {
      authToken: "test.native.token",
      placeId: "catalog:test-map",
      multiplayer: true,
      quality: "low",
      shadows: false,
      nativeSettings: {
        fpsLimit: "30",
        vsync: false,
        antiAliasing: false,
        fieldOfView: 90,
        bloom: false,
        ambientOcclusion: false,
        brightness: 120,
        particleEffects: false,
      },
    }),
    { ok: true },
  );
  assert.ok(spawned);
  assert.deepEqual(
    spawned.args[1].slice(1),
    ["--embedded-parent=1234", "--embedded-overlay", "--play"],
    "Studio Play embeds the game in the Studio window",
  );
  assert.equal(studioWindow.title, "Native IPC Integration - GreenBlox");
  assert.equal(
    spawned.child.stdin.writes[0],
    "B 45 75 1200 855 0\n",
    "Studio game bounds stay hidden until Native Engine readiness",
  );
  assert.equal(
    spawned.child.stdin.writes[1],
    "B 45 75 1200 855 1\n",
    "Studio game bounds become visible after Native Engine readiness",
  );
  spawned.child.stdout.emit(
    "data",
    Buffer.from('GBX_HUD_BOUNDS 45 75 1200 855 1\nGBX_HUD_STATE {"title":"Native IPC Integration","sessionId":"","players":[],"messages":[]}\n'),
  );
  await new Promise((resolve) => setImmediate(resolve));
  const studioHudWindow = appWindows[2];
  assert.ok(studioHudWindow, "Studio Native Engine output creates the game HUD");
  assert.equal(studioHudWindow.options.parent, undefined, "the Studio HUD is independent of the native window owner");
  assert.equal(studioHudWindow.visible, true, "the Studio HUD is shown after loading");
  studioContentBounds = { x: 40, y: 60, width: 900, height: 650 };
  studioWindow.emit("resize");
  assert.equal(
    spawned.child.stdin.writes[2],
    "B 60 90 1350 975 1\n",
    "the embedded game follows Studio resizing",
  );
  assert.equal(
    spawned.args[0],
    path.resolve(launcherRoot, "..", "GreenBloxNativeEngine", "build", "GreenBloxNativeEngine.exe"),
  );
  assert.equal(spawned.args[1][3], "--play", "native game launch should open directly in player mode");
  assert.equal(spawned.args[2].env.GREENBLOX_STUDIO_URL, "https://studio.example:4443");
  assert.equal(spawned.args[2].env.GREENBLOX_AUTH_TOKEN, "test.native.token");
  assert.equal(spawned.args[2].env.GREENBLOX_PLACE_ID, "catalog:test-map");
  assert.equal(spawned.args[2].env.GREENBLOX_MULTIPLAYER, "1");
  assert.equal(spawned.args[2].env.GREENBLOX_GRAPHICS_QUALITY, "low");
  assert.equal(spawned.args[2].env.GREENBLOX_GRAPHICS_SHADOWS, "0");
  assert.equal(spawned.args[2].env.GREENBLOX_NATIVE_FPS_LIMIT, "30");
  assert.equal(spawned.args[2].env.GREENBLOX_NATIVE_VSYNC, "0");
  assert.equal(spawned.args[2].env.GREENBLOX_NATIVE_ANTIALIASING, "0");
  assert.equal(spawned.args[2].env.GREENBLOX_NATIVE_FOV, "90");
  assert.equal(spawned.args[2].env.GREENBLOX_NATIVE_BLOOM, "0");
  assert.equal(spawned.args[2].env.GREENBLOX_NATIVE_AMBIENT_OCCLUSION, "0");
  assert.equal(spawned.args[2].env.GREENBLOX_NATIVE_BRIGHTNESS, "120");
  assert.equal(spawned.args[2].env.GREENBLOX_NATIVE_PARTICLES, "0");
  const projectPath = spawned.args[1][0];
  const launchedProject = JSON.parse(fs.readFileSync(projectPath, "utf8"));
  assert.deepEqual(launchedProject, project);
  assert.equal(
    launchedProject.sceneData.environment.playerEquipment.items.length,
    2,
    "native project launch preserves multiple equipped avatar slots",
  );

  spawned.child.emit("close", 0, null);
  await new Promise((resolve) => setTimeout(resolve, 20));
  assert.equal(fs.existsSync(projectPath), false, "temporary project is removed when the game exits");
  assert.equal(cleanExitEvents.length, 1, "a normal exit is reported so the launcher can return to its home screen");
  assert.equal(cleanExitEvents[0].channel, "gb:native-engine-exit");
  assert.equal(cleanExitEvents[0].payload.exitCode, 0);
  assert.equal(cleanExitEvents[0].payload.signal, null);
  assert.equal(cleanExitEvents[0].payload.logPath, undefined, "a clean exit does not attach a crash log");
  assert.equal(studioWindow.title, "GreenBlox Studio", "Studio's original title is restored on exit");
  assert.equal(studioHudWindow.destroyed, true, "the Studio HUD closes when the game exits");

  const defaultSettingsSender = {
    testTrusted: true,
    isDestroyed: () => false,
    send: () => {},
  };
  await launch({ sender: defaultSettingsSender }, project, "https://studio.example:4443");
  assert.equal(spawned.args[2].env.GREENBLOX_GRAPHICS_QUALITY, "medium");
  assert.equal(spawned.args[2].env.GREENBLOX_NATIVE_FPS_LIMIT, "60");
  assert.equal(spawned.args[2].env.GREENBLOX_NATIVE_VSYNC, "1");
  spawned.child.emit("close", 0, null);
  await new Promise((resolve) => setTimeout(resolve, 20));

  const runtimeExitEvents = [];
  const runtimeSender = {
    testTrusted: true,
    isDestroyed: () => false,
    send: (channel, payload) => runtimeExitEvents.push({ channel, payload }),
  };
  await launch({ sender: runtimeSender }, project, "https://studio.example:4443");
  const crashedProjectPath = spawned.args[1][0];
  const engineLogPath = spawned.args[2].env.GREENBLOX_NATIVE_ERROR_LOG;
  assert.ok(engineLogPath, "native engine receives a dedicated diagnostic log path");
  spawned.child.stderr.emit("data", Buffer.from("simulated native crash output"));
  spawned.child.emit("close", 7, null);
  for (let attempt = 0; attempt < 50 && runtimeExitEvents.length === 0; attempt += 1) {
    await new Promise((resolve) => setTimeout(resolve, 10));
  }
  assert.equal(fs.existsSync(crashedProjectPath), false, "crashed launch also removes its temporary project");
  assert.equal(runtimeExitEvents.length, 1, "abnormal exit is reported exactly once");
  assert.equal(runtimeExitEvents[0].channel, "gb:native-engine-exit");
  assert.equal(runtimeExitEvents[0].payload.exitCode, 7);
  assert.equal(runtimeExitEvents[0].payload.logPath, engineLogPath);
  assert.match(fs.readFileSync(engineLogPath, "utf8"), /simulated native crash output/);
  const openNativeLog = handlers.get("gb:open-native-engine-log");
  assert.deepEqual(
    await openNativeLog({}, path.basename(engineLogPath)),
    { ok: true },
    "the renderer can reveal a diagnostic log created by the native launcher",
  );
  assert.deepEqual(openedLogs, [engineLogPath]);
  assert.equal(
    (await openNativeLog({}, "..\\outside.log")).ok,
    false,
    "the diagnostic-log IPC rejects paths outside its managed log directory",
  );

  nextSpawnError = true;
  assert.deepEqual(
    await launch(trustedEvent, project, "https://studio.example:4443"),
    { ok: false, error: "Не удалось запустить нативный движок: simulated spawn failure" },
    "failure before spawn is returned through the launch promise",
  );
  assert.equal(runtimeExitEvents.length, 1, "a failed spawn is not also reported as a runtime crash");

  const packagedResources = path.join(tempRoot, "packaged-resources");
  const packagedEngine = path.join(packagedResources, "native", "GreenBloxNativeEngine.exe");
  fs.mkdirSync(path.dirname(packagedEngine), { recursive: true });
  fs.writeFileSync(packagedEngine, "");
  Object.defineProperty(process, "resourcesPath", {
    configurable: true,
    value: packagedResources,
  });
  app.isPackaged = true;
  assert.deepEqual(
    await launch(trustedEvent, project, "https://studio.example:4443"),
    { ok: true },
  );
  assert.equal(spawned.args[0], packagedEngine, "packaged launcher uses its bundled engine path");
  spawned.child.emit("close", 0, null);
  await new Promise((resolve) => setTimeout(resolve, 20));
  assert.equal(fs.existsSync(spawned.args[1][0]), false, "packaged launch cleans up its project file");

  const startNativePreview = handlers.get("gb:start-native-preview");
  const updateNativePreview = handlers.get("gb:update-native-preview");
  const updateNativePreviewBounds = handlers.get("gb:native-preview-bounds");
  const updateNativePreviewCamera = handlers.get("gb:native-preview-camera");
  const updateNativePreviewSelection = handlers.get("gb:native-preview-selection");
  const updateNativePreviewTool = handlers.get("gb:native-preview-tool");
  const stopNativePreview = handlers.get("gb:stop-native-preview");
  const previewProject = {
    title: "Embedded Preview",
    sceneData: { rootEntities: [{ id: "latest-entity" }] },
  };
  const previewBounds = { x: 20, y: 30, width: 900, height: 600, visible: true };
  assert.deepEqual(
    await startNativePreview({ sender: {} }, previewProject, "https://studio.example", previewBounds),
    { ok: false, error: "Запуск Native Preview разрешён только окну Studio." },
    "only the Studio BrowserWindow may request an embedded preview",
  );
  assert.deepEqual(
    await startNativePreview(
      { sender: studioWebContents },
      previewProject,
      "https://studio.example",
      { ...previewBounds, width: -1 },
    ),
    { ok: false, error: "Не удалось определить область Native Preview." },
  );
  assert.deepEqual(
    await startNativePreview({ sender: studioWebContents }, previewProject, "https://studio.example", previewBounds),
    { ok: true },
  );
  assert.equal(spawned.args[1][1], "--embedded-parent=1234");
  assert.equal(spawned.args[1][2], "--studio-edit");
  assert.equal(spawned.args[2].stdio[0], "pipe");
  assert.match(spawned.child.stdin.writes[0], /^B 20 30 900 600 1\n$/);
  const previewPath = spawned.args[1][0];
  assert.deepEqual(JSON.parse(fs.readFileSync(previewPath, "utf8")), previewProject);
  updateNativePreviewBounds({ sender: studioWebContents }, {
    x: 25, y: 35, width: 800, height: 500, scaleFactor: 2, visible: true,
  });
  assert.match(spawned.child.stdin.writes[1], /^B 25 35 800 500 1\n$/);
  updateNativePreviewCamera({ sender: {} }, {
    position: { x: 1, y: 2, z: 3 }, yaw: 0.4, pitch: -0.2,
  });
  assert.equal(spawned.child.stdin.writes.length, 2, "untrusted senders cannot control the native camera");
  updateNativePreviewCamera({ sender: studioWebContents }, {
    position: { x: 1, y: 2, z: 3 }, yaw: 0.4, pitch: -0.2,
  });
  assert.equal(spawned.child.stdin.writes[2], "C 1 2 3 0.4 -0.2\n");
  updateNativePreviewSelection({ sender: {} }, ["wrong-window"]);
  updateNativePreviewTool({ sender: studioWebContents }, "unsupported");
  assert.equal(spawned.child.stdin.writes.length, 3, "invalid editor updates are rejected");
  updateNativePreviewSelection({ sender: studioWebContents }, ["first", "primary"]);
  assert.equal(spawned.child.stdin.writes[3], "S 7072696d617279\n");
  updateNativePreviewTool({ sender: studioWebContents }, "move");
  assert.equal(spawned.child.stdin.writes[4], "G move\n");
  spawned.child.stdout.emit(
    "data",
    Buffer.from("GB_INPUT mouseDown 50 70 left 1 0 1 0 0\nGB_LOAD_ERROR 1 626164207363656e65\n"),
  );
  assert.deepEqual(studioInputEvents[0], {
    type: "mouseDown",
    x: 25,
    y: 35,
    modifiers: ["shift", "leftbuttondown"],
    button: "left",
    clickCount: 1,
  });
  assert.ok(
    studioMessages.some((message) =>
      message.channel === "gb:native-preview-load" &&
      message.payload.error === "bad scene"),
    "native scene-load errors are reported to the Studio window",
  );
  const updatedProject = { ...previewProject, title: "Updated Preview" };
  assert.deepEqual(
    await updateNativePreview({ sender: {} }, updatedProject),
    { ok: false, error: "Обновлять Native Editor может только окно Studio." },
  );
  assert.deepEqual(
    await updateNativePreview({ sender: studioWebContents }, updatedProject),
    { ok: true },
  );
  assert.deepEqual(JSON.parse(fs.readFileSync(previewPath, "utf8")), updatedProject);
  assert.match(spawned.child.stdin.writes[5], /^L 1 /);
  updateNativePreviewBounds({ sender: {} }, {
    x: 0, y: 0, width: 1, height: 1, visible: true,
  });
  assert.equal(spawned.child.stdin.writes.length, 6, "untrusted senders cannot resize the embedded engine");
  assert.deepEqual(
    await stopNativePreview({ sender: {} }),
    { ok: false, error: "Остановить Native Preview может только окно Studio." },
  );
  studioWindow.emit("closed");
  assert.equal(spawned.child.stdin.writes[6], "Q\n");
  assert.deepEqual(await stopNativePreview({ sender: studioWebContents }), { ok: true });
  assert.equal(spawned.child.stdin.writes.length, 7, "a repeated stop does not duplicate shutdown commands");
  spawned.child.emit("close", 0, null);
  for (let attempt = 0; attempt < 50 && !studioMessages.some((message) => message.channel === "gb:native-preview-exit"); attempt += 1) {
    await new Promise((resolve) => setTimeout(resolve, 10));
  }
  assert.equal(fs.existsSync(previewPath), false, "embedded preview removes its temporary project");
  assert.ok(
    studioMessages.some((message) =>
      message.channel === "gb:native-preview-exit" && message.payload.exitCode === 0),
    "preview process completion is forwarded to the Studio window",
  );
  console.log("Native-engine Launcher IPC integration passed.");
}

main()
  .catch((error) => {
    console.error(error);
    process.exitCode = 1;
  })
  .finally(() => {
    Module._load = originalLoad;
    if (originalDevServerUrl === undefined) {
      delete process.env.GB_DEV_SERVER_URL;
    } else {
      process.env.GB_DEV_SERVER_URL = originalDevServerUrl;
    }
    if (originalResourcesPath) {
      Object.defineProperty(process, "resourcesPath", originalResourcesPath);
    } else {
      delete process.resourcesPath;
    }
    fs.rmSync(tempRoot, { recursive: true, force: true });
  });
