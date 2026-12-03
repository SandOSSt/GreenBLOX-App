import assert from "node:assert/strict";
import { spawn } from "node:child_process";
import { StringDecoder } from "node:string_decoder";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { createServer } from "vite";

const scriptDirectory = path.dirname(fileURLToPath(import.meta.url));
const launcherRoot = path.resolve(scriptDirectory, "..");
const enginePath = path.resolve(launcherRoot, "..", "GreenBloxNativeEngine", "build", "GreenBloxNativeEngine.exe");
assert.ok(fs.existsSync(enginePath), "build the Native Engine before running its HUD smoke test");

const temporaryDirectory = fs.mkdtempSync(path.join(os.tmpdir(), "greenblox-native-hud-"));
const projectPath = path.join(temporaryDirectory, "hud-test-project.json");
const logPath = path.join(temporaryDirectory, "native-engine.log");
const vite = await createServer({
  root: launcherRoot,
  configFile: path.join(launcherRoot, "vite.config.ts"),
  server: { middlewareMode: true, hmr: false },
  appType: "custom",
  logLevel: "error",
});

let child;
let closeResult;
let closeResolve;
const closed = new Promise((resolve) => {
  closeResolve = resolve;
});
const lines = [];
const stderr = new StringDecoder("utf8");
let stderrText = "";
let lineBuffer = "";
const stdoutDecoder = new StringDecoder("utf8");

function consumeOutput(chunk) {
  lineBuffer += stdoutDecoder.write(chunk);
  let newlineIndex = lineBuffer.indexOf("\n");
  while (newlineIndex >= 0) {
    lines.push(lineBuffer.slice(0, newlineIndex).replace(/\r$/, ""));
    lineBuffer = lineBuffer.slice(newlineIndex + 1);
    newlineIndex = lineBuffer.indexOf("\n");
  }
}

async function waitForExternalHudState(predicate, timeoutMs) {
  const deadline = Date.now() + timeoutMs;
  while (Date.now() < deadline) {
    const stateLine = [...lines].reverse().find((line) => line.startsWith("GBX_HUD_STATE "));
    if (stateLine) {
      const state = JSON.parse(stateLine.slice("GBX_HUD_STATE ".length));
      if (predicate(state)) return state;
    }
    if (closeResult) {
      throw new Error(`Native Engine exited before external HUD output (code ${closeResult.code}).`);
    }
    await new Promise((resolve) => setTimeout(resolve, 50));
  }
  const nativeLog = fs.existsSync(logPath) ? fs.readFileSync(logPath, "utf8") : "";
  throw new Error(
    `Timed out waiting for external HUD state.\nstdout: ${lines.slice(-20).join("\n")}\nstderr: ${stderrText.slice(-2000)}\nnative log: ${nativeLog.slice(-4000)}`,
  );
}

async function stopEngine() {
  if (!child || closeResult) return;
  child.kill();
  let timeout;
  try {
    await Promise.race([
      closed,
      new Promise((_, reject) => {
        timeout = setTimeout(() => reject(new Error("Native HUD smoke-test process did not stop.")), 5000);
      }),
    ]);
  } finally {
    clearTimeout(timeout);
  }
}

try {
  const { buildObby } = await vite.ssrLoadModule("/src/game/WorldBuilder.ts");
  const { nativeProjectFromWorld } = await vite.ssrLoadModule("/src/game/nativeProject.ts");
  const project = nativeProjectFromWorld("Native HUD Smoke Test", buildObby());
  fs.writeFileSync(projectPath, JSON.stringify(project), "utf8");
  await vite.close();

  // The Direct3D renderer does not initialize reliably when its GUI window is hidden.
  child = spawn(enginePath, [projectPath, "--play"], {
    cwd: path.dirname(enginePath),
    windowsHide: false,
    stdio: ["pipe", "pipe", "pipe"],
    env: {
      ...process.env,
      GREENBLOX_NATIVE_HUD_OVERLAY: "1",
      GREENBLOX_NATIVE_ERROR_LOG: logPath,
      GREENBLOX_NATIVE_FPS_LIMIT: "30",
      LOCALAPPDATA: temporaryDirectory,
      GREENBLOX_MULTIPLAYER: "0",
      GREENBLOX_JOIN_CODE: "",
      GREENBLOX_STUDIO_URL: "",
      GREENBLOX_AUTH_TOKEN: "",
      GREENBLOX_PLACE_ID: "",
    },
  });
  child.stdout.on("data", consumeOutput);
  child.stderr.on("data", (chunk) => { stderrText += stderr.write(chunk); });
  child.once("close", (code, signal) => {
    closeResult = { code, signal };
    closeResolve(closeResult);
  });

  await waitForExternalHudState(() => lines.some((line) => line.startsWith("GBX_HUD_BOUNDS ")), 30000);
  assert.ok(
    lines.some((line) => line.startsWith("GBX_HUD_BOUNDS ")),
    "Native Engine reports its bounds for the external React HUD",
  );
  assert.equal(
    lines.includes("GBX_NATIVE_HUD_RENDERED"),
    false,
    "Native Engine suppresses its legacy Direct2D HUD when the external overlay is enabled",
  );
  child.stdin.write("S 0 1 0.0022 first mouse 0 7 1\n");
  const updatedState = await waitForExternalHudState(
    (state) =>
      state.settings?.quality === 7 &&
      state.settings?.clouds === true &&
      state.settings?.shadows === false &&
      state.settings?.showFps === true &&
      Math.abs(state.settings?.sensitivity - 0.0022) < 0.000001 &&
      state.settings?.cameraMode === "first" &&
      state.settings?.controlScheme === "mouse" &&
      state.settings?.fullscreen === false,
    10000,
  );
  assert.equal(updatedState.settings.controlScheme, "mouse", "Native Engine applies click-to-move control mode");
  const savedSettings = fs.readFileSync(
    path.join(temporaryDirectory, "GreenBlox", "NativeEngineSettings.cfg"),
    "utf8",
  ).trim().split(/\s+/);
  assert.deepEqual(savedSettings.slice(0, 2), ["GBNATIVE_SETTINGS", "1"]);
  assert.deepEqual(savedSettings.slice(2, 4), ["0", "1"]);
  assert.ok(Math.abs(Number(savedSettings[4]) - 0.0022) < 0.000001);
  await stopEngine();
  assert.ok(closeResult, "the native HUD smoke-test process is stopped");
  console.log("Native HUD engine integration passed (React HUD bridge and live settings).");
} catch (error) {
  if (child && !closeResult) {
    child.kill();
    await Promise.race([closed, new Promise((resolve) => setTimeout(resolve, 2000))]);
  }
  if (fs.existsSync(logPath)) {
    const nativeLog = fs.readFileSync(logPath, "utf8");
    if (nativeLog) console.error(`Native Engine log:\n${nativeLog.slice(-4000)}`);
  }
  if (stderrText) console.error(stderrText.slice(-2000));
  throw error;
} finally {
  await vite.close().catch(() => {});
  if (!child || closeResult) fs.rmSync(temporaryDirectory, { recursive: true, force: true });
}
