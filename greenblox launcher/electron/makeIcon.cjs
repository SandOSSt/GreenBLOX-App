"use strict";

/**
 * Rasterises the GreenBlox logo (public/favicon.svg) into build/icon.png.
 *
 * electron-builder needs a bitmap icon for the Windows target; it converts a
 * >=256px PNG into the multi-size .ico itself. Rather than hand-maintaining a
 * binary .ico, we render the exact source SVG with a throwaway Chromium window
 * so the packaged icon always matches the in-app logo.
 *
 * Run with:  npm run icon        (from the launcher folder)
 */

const { app, BrowserWindow } = require("electron");
const fs = require("fs");
const path = require("path");

const SIZE = 512;
const LOGO_SVG = path.join(__dirname, "..", "public", "favicon.svg");
const OUT_DIR = path.join(__dirname, "..", "build");
const OUT_FILE = path.join(OUT_DIR, "icon.png");

// Offscreen rendering only needs the CPU rasteriser; the GPU can fail on
// headless/CI machines and would abort the capture.
app.disableHardwareAcceleration();

function buildDocument(svg) {
  return `<!doctype html>
<html>
  <head>
    <meta charset="utf-8" />
    <style>
      html, body {
        margin: 0;
        padding: 0;
        width: ${SIZE}px;
        height: ${SIZE}px;
        background: transparent;
        overflow: hidden;
      }
      svg { display: block; width: ${SIZE}px; height: ${SIZE}px; }
    </style>
  </head>
  <body>${svg}</body>
</html>`;
}

async function render() {
  const svg = fs.readFileSync(LOGO_SVG, "utf8");
  const html = buildDocument(svg);

  const win = new BrowserWindow({
    width: SIZE,
    height: SIZE,
    show: false,
    frame: false,
    transparent: true,
    backgroundColor: "#00000000",
    useContentSize: true,
    webPreferences: { offscreen: true },
  });

  await win.loadURL("data:text/html;charset=utf-8," + encodeURIComponent(html));
  // Give the compositor one frame to paint the SVG before capturing.
  await new Promise((resolve) => setTimeout(resolve, 400));

  const captured = await win.webContents.capturePage({
    x: 0,
    y: 0,
    width: SIZE,
    height: SIZE,
  });
  const square = captured.resize({ width: SIZE, height: SIZE, quality: "best" });
  const png = square.toPNG();

  fs.mkdirSync(OUT_DIR, { recursive: true });
  fs.writeFileSync(OUT_FILE, png);

  const stats = fs.statSync(OUT_FILE);
  process.stdout.write(`Wrote ${OUT_FILE} (${stats.size} bytes)\n`);

  win.destroy();
}

app
  .whenReady()
  .then(render)
  .then(() => app.exit(0))
  .catch((err) => {
    process.stderr.write(`makeIcon failed: ${err && err.stack ? err.stack : err}\n`);
    app.exit(1);
  });
