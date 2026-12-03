"use strict";

/**
 * Preload for the launcher's studio window.
 *
 * It does NOT expose Node to the studio page. It has two jobs:
 *
 *   1. Carry the reverse handshake: when the user logs in *inside* the studio,
 *      the studio posts `{ source: "greenblox-studio", type: "gb-account-sync",
 *      token, … }` to `window.opener`. An Electron BrowserWindow has no
 *      `window.opener`, so that message would be lost — here we listen for it on
 *      this window and forward it to the main process, which relays it to the
 *      launcher window.
 *   2. Tell the studio it runs inside the desktop app, so its account menu can
 *      focus the real launcher window instead of opening a browser tab.
 *
 * `window.addEventListener("message", …)` works from a preload even with
 * contextIsolation enabled: the listener lives in the isolated world but the
 * event is dispatched on the shared DOM window.
 */

const { contextBridge, ipcRenderer } = require("electron");

contextBridge.exposeInMainWorld("greenbloxStudioShell", {
  isDesktopStudio: true,
  /** Raise and focus the launcher window this studio was opened from. */
  focusLauncher: () => ipcRenderer.send("gb:focus-launcher"),
  launchNativeProject: (project, apiBase, options) =>
    ipcRenderer.invoke("gb:launch-native-project", project, apiBase, options),
  startNativePreview: (project, apiBase, bounds) =>
    ipcRenderer.invoke("gb:start-native-preview", project, apiBase, bounds),
  updateNativePreview: (project) =>
    ipcRenderer.invoke("gb:update-native-preview", project),
  updateNativePreviewCamera: (pose) =>
    ipcRenderer.send("gb:native-preview-camera", pose),
  updateNativePreviewSelection: (entityIds) =>
    ipcRenderer.send("gb:native-preview-selection", entityIds),
  updateNativePreviewTool: (mode) =>
    ipcRenderer.send("gb:native-preview-tool", mode),
  updateNativePreviewBounds: (bounds) =>
    ipcRenderer.send("gb:native-preview-bounds", bounds),
  stopNativePreview: () => ipcRenderer.invoke("gb:stop-native-preview"),
  onNativePreviewExit: (callback) => {
    const listener = (_event, payload) => callback(payload);
    ipcRenderer.on("gb:native-preview-exit", listener);
    return () => ipcRenderer.removeListener("gb:native-preview-exit", listener);
  },
  onNativePreviewLoad: (callback) => {
    const listener = (_event, payload) => callback(payload);
    ipcRenderer.on("gb:native-preview-load", listener);
    return () => ipcRenderer.removeListener("gb:native-preview-load", listener);
  },
});

window.addEventListener("message", (event) => {
  const data = event && event.data;
  if (!data || typeof data !== "object") return;
  if (data.source !== "greenblox-studio" || data.type !== "gb-account-sync") return;
  if (typeof data.token !== "string" || !data.token) return;

  ipcRenderer.send("gb:studio-sync", {
    token: data.token,
    name: typeof data.name === "string" ? data.name : "",
    email: typeof data.email === "string" ? data.email : "",
    avatarColor: typeof data.avatarColor === "string" ? data.avatarColor : "",
  });
});
