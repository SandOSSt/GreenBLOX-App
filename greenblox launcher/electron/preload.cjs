"use strict";

/**
 * Preload for the GreenBlox desktop launcher.
 *
 * Exposes a tiny, explicit bridge to the renderer. It must match the
 * `DesktopBridge` type in src/config/server.ts:
 *
 *   window.greenbloxDesktop = {
 *     isDesktop: true,
 *     loadConfig(): Promise<{ apiBase?: string } | null>,
 *     saveConfig(config: { apiBase: string }): Promise<void>,
 *     openStudio(url, avatarColors?): Promise<boolean>,
 *     launchNativeProject(project, apiBase, options?): Promise<{ ok: boolean }>,
 *     openNativeEngineLog(logName): Promise<{ ok: boolean }>,
 *     onNativeEngineExit(handler): () => void,
 *     onStudioSync(handler): () => void,
 *   }
 *
 * The bootstrap uses `isDesktop` as its "am I packaged?" signal: when the bridge
 * is absent (plain browser / dev server) the app boots straight into the normal
 * web flow; when it is present the connect screen decides which server to use.
 */

const { contextBridge, ipcRenderer } = require("electron");

const gameLaunchListeners = new Set();
const pendingGameLaunchRequests = [];
ipcRenderer.on("gb:game-launch-request", (_event, request) => {
  if (gameLaunchListeners.size === 0) {
    pendingGameLaunchRequests.push(request);
    return;
  }
  for (const listener of gameLaunchListeners) listener(request);
});

contextBridge.exposeInMainWorld("greenbloxDesktop", {
  isDesktop: true,
  loadConfig: () => ipcRenderer.invoke("gb:load-config"),
  saveConfig: (config) => ipcRenderer.invoke("gb:save-config", config),
  getSavedAccount: () => ipcRenderer.invoke("gb:get-saved-account"),
  saveSavedAccount: (account) => ipcRenderer.invoke("gb:save-saved-account", account),
  clearSavedAccount: () => ipcRenderer.invoke("gb:clear-saved-account"),
  getAppVersion: () => ipcRenderer.invoke("gb:get-app-version"),
  getAppUpdateState: () => ipcRenderer.invoke("gb:get-app-update-state"),
  checkAppUpdate: () => ipcRenderer.invoke("gb:check-app-update"),
  installAppUpdate: () => ipcRenderer.invoke("gb:install-app-update"),
  onAppUpdate: (handler) => {
    const listener = (_event, state) => handler(state);
    ipcRenderer.on("gb:app-update", listener);
    return () => ipcRenderer.removeListener("gb:app-update", listener);
  },

  /**
   * Open the studio (host = the server chosen on the connect screen) in its own
   * application window. A plain `window.open` would be handed to the system
   * browser, so the desktop build routes it through the main process.
   */
  openStudio: (url, avatarColors) => ipcRenderer.invoke("gb:open-studio", url, avatarColors),
  launchNativeProject: (project, apiBase, options) =>
    ipcRenderer.invoke("gb:launch-native-project", project, apiBase, options),
  openNativeEngineLog: (logName) =>
    ipcRenderer.invoke("gb:open-native-engine-log", logName),

  /**
   * Account sync coming back from the studio window: the user logged in there
   * and the studio preload relayed the token. Returns an unsubscribe function.
   */
  onStudioSync: (handler) => {
    const listener = (_event, payload) => handler(payload);
    ipcRenderer.on("gb:studio-sync", listener);
    return () => ipcRenderer.removeListener("gb:studio-sync", listener);
  },
  onNativeEngineExit: (handler) => {
    const listener = (_event, payload) => handler(payload);
    ipcRenderer.on("gb:native-engine-exit", listener);
    return () => ipcRenderer.removeListener("gb:native-engine-exit", listener);
  },
  onNativeHudState: (handler) => {
    const listener = (_event, state) => handler(state);
    ipcRenderer.on("gb:native-hud-state", listener);
    return () => ipcRenderer.removeListener("gb:native-hud-state", listener);
  },
  onNativeHudKey: (handler) => {
    const listener = (_event, key) => handler(key);
    ipcRenderer.on("gb:native-hud-key", listener);
    return () => ipcRenderer.removeListener("gb:native-hud-key", listener);
  },
  reportNativeHudHitAreas: (areas, captureKeyboard) =>
    ipcRenderer.send("gb:native-hud-hit-areas", { areas, captureKeyboard }),
  nativeHudCommand: (command) => ipcRenderer.invoke("gb:native-hud-command", command),
  onGameLaunchRequest: (handler) => {
    gameLaunchListeners.add(handler);
    for (const request of pendingGameLaunchRequests.splice(0)) handler(request);
    return () => gameLaunchListeners.delete(handler);
  },
});
