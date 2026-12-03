"use strict";

/**
 * The studio window for the desktop launcher.
 *
 * The studio itself is a web app served by the GreenBlox backend (`:3001`),
 * which may live on this machine or on a friend's host reached over Radmin VPN.
 * In the packaged exe a plain `window.open` would be handed to the system
 * browser — the main process denies in-app popups — so the studio is opened in
 * a real BrowserWindow instead.
 *
 * Two channels carry the launcher→studio handshake:
 *   1. `?token=…` in the URL — the studio consumes it on boot;
 *   2. a `postMessage` of `{ source: "greenblox-launcher", type: "gb-token" }`
 *      dispatched into the page after load, which also carries the avatar
 *      colours and covers a window that was already open.
 *
 * The reverse channel (the user logging in *inside* the studio) arrives as a
 * DOM `message` event; studioPreload.cjs forwards it to the main process, which
 * relays it to the launcher window.
 */

const { BrowserWindow, shell } = require("electron");
const path = require("path");

const WINDOW_BACKGROUND = "#1b1d1f";
const STUDIO_PRELOAD = path.join(__dirname, "studioPreload.cjs");
/** Studio pages are served by the owner's backend; anything else is refused. */
const ALLOWED_PROTOCOLS = new Set(["http:", "https:"]);

let studioWindow = null;

/** Accept only real http(s) studio URLs; returns null for anything else. */
function sanitizeStudioUrl(raw) {
  if (typeof raw !== "string") return null;
  let parsed;
  try {
    parsed = new URL(raw);
  } catch {
    return null;
  }
  if (!ALLOWED_PROTOCOLS.has(parsed.protocol)) return null;
  return parsed;
}

/** The launcher builds `…?token=…`; read it back so we can re-post it. */
function tokenFromUrl(parsed) {
  const token = parsed.searchParams.get("token");
  return token && token.trim() ? token.trim() : null;
}

/**
 * Dispatch the handshake into the studio page. The studio validates the
 * message origin, so the script posts to the page's own origin — a self-post
 * that only page code (including this injected script) can produce.
 */
async function dispatchHandshake(target, token, avatarColors) {
  const payload = JSON.stringify({
    source: "greenblox-launcher",
    type: "gb-token",
    token,
    avatarColors: avatarColors ?? null,
  });
  const script =
    "window.postMessage(" + payload + ", window.location.origin);";
  try {
    await target.webContents.executeJavaScript(script, true);
  } catch {
    /* the page may still be navigating — the ?token= URL already covers it */
  }
}

/**
 * Open (or focus and reload) the studio window.
 *
 * @param {object} options
 * @param {string} options.url          studio URL, may carry `?token=`
 * @param {object} [options.avatarColors] part → hex map for the Play avatar
 * @param {BrowserWindow} [options.parent] launcher window to stay above
 */
function openStudioWindow({ url, avatarColors, parent }) {
  const parsed = sanitizeStudioUrl(url);
  if (!parsed) return null;

  const token = tokenFromUrl(parsed);
  const href = parsed.toString();

  if (studioWindow && !studioWindow.isDestroyed()) {
    void studioWindow
      .loadURL(href)
      .then(() => dispatchHandshake(studioWindow, token, avatarColors));
    studioWindow.focus();
    return studioWindow;
  }

  studioWindow = new BrowserWindow({
    width: 1600,
    height: 960,
    minWidth: 1100,
    minHeight: 700,
    backgroundColor: WINDOW_BACKGROUND,
    title: "GreenBlox Studio",
    autoHideMenuBar: true,
    show: false,
    ...(parent ? { parent } : {}),
    webPreferences: {
      preload: STUDIO_PRELOAD,
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: false,
      backgroundThrottling: false,
    },
  });

  studioWindow.once("ready-to-show", () => studioWindow.show());
  studioWindow.on("closed", () => {
    studioWindow = null;
  });

  // External links (docs, Discord…) leave the app, never open inside it.
  studioWindow.webContents.setWindowOpenHandler(({ url: target }) => {
    if (/^https?:/i.test(target)) void shell.openExternal(target);
    return { action: "deny" };
  });

  studioWindow.webContents.on("did-finish-load", () => {
    if (!studioWindow || studioWindow.isDestroyed()) return;
    void dispatchHandshake(studioWindow, token, avatarColors);
  });

  void studioWindow.loadURL(href);
  return studioWindow;
}

function closeStudioWindow() {
  if (studioWindow && !studioWindow.isDestroyed()) studioWindow.close();
  studioWindow = null;
}

function getStudioWindow() {
  return studioWindow && !studioWindow.isDestroyed() ? studioWindow : null;
}

function isStudioWebContents(webContents) {
  return Boolean(getStudioWindow() && getStudioWindow().webContents === webContents);
}

module.exports = {
  openStudioWindow,
  closeStudioWindow,
  getStudioWindow,
  isStudioWebContents,
  sanitizeStudioUrl,
};
