"use strict";

const { app, BrowserWindow, nativeImage } = require("electron");
const fs = require("fs");
const path = require("path");

const BUILD_DIR = path.join(__dirname, "..", "build");
const LOGO_PATH = path.join(__dirname, "..", "public", "favicon.svg");
const INSTALLER_LOGO_PATH = path.join(__dirname, "..", "public", "installer-logo.svg");

function documentFor(kind, logoData) {
  const header = kind === "header";
  const width = header ? 150 : 164;
  const height = header ? 57 : 314;
  const content = header
    ? `<div class="header">
        <img src="${logoData}" />
        <div><strong>GreenBlox</strong><span>НАСТОЛЬНЫЙ КЛИЕНТ</span></div>
      </div>`
    : `<div class="sidebar">
        <div class="skyline"><i></i><i></i><i></i><i></i><i></i></div>
        <div class="glow"></div>
        <div class="mark"><img src="${logoData}" /></div>
        <div class="brand">
          <strong>GreenBlox</strong>
          <span>ИГРАЙ · СОЗДАВАЙ · ИССЛЕДУЙ</span>
        </div>
        <i class="accent"></i>
      </div>`;
  return `<!doctype html>
    <html><head><meta charset="utf-8" /><style>
      * { box-sizing: border-box; }
      html, body { margin: 0; width: ${width}px; height: ${height}px; overflow: hidden; }
      body {
        color: #f2fff5;
        background: linear-gradient(145deg, #10271a 0%, #09150e 56%, #061009 100%);
        font-family: "Segoe UI", Arial, sans-serif;
      }
      .header { width: 150px; height: 57px; display:flex; align-items:center; gap:9px; padding:7px 10px;
        background: linear-gradient(105deg, #183d26, #0b1c12); border-bottom:1px solid #32663f; }
      .header img { width:34px; height:38px; object-fit:contain; }
      .header strong { display:block; font-size:14px; line-height:17px; font-weight:800; letter-spacing:.1px; }
      .header span { display:block; margin-top:2px; color:#8fc99a; font-size:7px; font-weight:700; letter-spacing:1px; }
      .sidebar { position:relative; width:164px; height:314px; overflow:hidden;
        background:radial-gradient(ellipse at 58% 34%,#153d26 0%,#0b1b11 48%,#07100b 100%); }
      .sidebar:before { content:""; position:absolute; inset:0;
        background:linear-gradient(135deg,transparent 0 46%,#ffffff08 46.3% 46.7%,transparent 47%),
          linear-gradient(45deg,transparent 0 73%,#53d77c12 73.3% 73.7%,transparent 74%); }
      .skyline { position:absolute; inset:0; opacity:.72; }
      .skyline i { position:absolute; bottom:61px; width:30px; border:1px solid #5ac77a1c;
        background:linear-gradient(180deg,#1b472d44,#0b1e1244); }
      .skyline i:nth-child(1) { left:-9px; height:88px; }
      .skyline i:nth-child(2) { left:24px; height:126px; width:35px; }
      .skyline i:nth-child(3) { right:30px; height:102px; width:34px; }
      .skyline i:nth-child(4) { right:-8px; height:145px; }
      .skyline i:nth-child(5) { left:67px; height:69px; width:29px; }
      .glow { position:absolute; width:150px; height:150px; top:31px; left:7px; border-radius:50%;
        background:radial-gradient(circle,#53d77c55 0%,#2f974822 43%,#2f974800 72%); }
      .mark { position:absolute; top:58px; left:29px; width:106px; height:106px;
        display:flex; align-items:center; justify-content:center; transform:rotate(-8deg);
        border:1px solid #b6ffcb35; background:#050b08; box-shadow:0 12px 35px #0009,0 0 24px #53d77c33; }
      .mark img { width:96px; height:96px; object-fit:contain; }
      .brand { position:absolute; left:13px; right:13px; bottom:18px; text-align:center; }
      .brand strong { display:block; color:#f2fff5; font-size:18px; line-height:23px;
        font-weight:850; letter-spacing:.2px; }
      .brand span { display:block; margin-top:3px; color:#8fc99a; font-size:6px;
        font-weight:800; letter-spacing:.85px; }
      .accent { position:absolute; bottom:0; left:0; width:100%; height:3px;
        background:linear-gradient(90deg,#27b461,#75f59a,#168344); box-shadow:0 0 12px #53d77c88; }
    </style></head><body>${content}</body></html>`;
}

function toBmp(png, width, height) {
  const pixels = nativeImage.createFromBuffer(png).toBitmap();
  const rowBytes = width * 3;
  const stride = (rowBytes + 3) & ~3;
  const pixelBytes = stride * height;
  const bmp = Buffer.alloc(54 + pixelBytes);
  bmp.write("BM", 0, "ascii");
  bmp.writeUInt32LE(bmp.length, 2);
  bmp.writeUInt32LE(54, 10);
  bmp.writeUInt32LE(40, 14);
  bmp.writeInt32LE(width, 18);
  bmp.writeInt32LE(height, 22);
  bmp.writeUInt16LE(1, 26);
  bmp.writeUInt16LE(24, 28);
  bmp.writeUInt32LE(pixelBytes, 34);
  bmp.writeInt32LE(2835, 38);
  bmp.writeInt32LE(2835, 42);

  for (let y = 0; y < height; y++) {
    const sourceY = height - 1 - y;
    for (let x = 0; x < width; x++) {
      const source = (sourceY * width + x) * 4;
      const target = 54 + y * stride + x * 3;
      bmp[target] = pixels[source];
      bmp[target + 1] = pixels[source + 1];
      bmp[target + 2] = pixels[source + 2];
    }
  }
  return bmp;
}

async function renderInstallerLogo(svg) {
  const size = 256;
  const window = new BrowserWindow({
    width: size,
    height: size,
    show: false,
    frame: false,
    transparent: true,
    backgroundColor: "#00000000",
    useContentSize: true,
    webPreferences: { offscreen: true, sandbox: true },
  });
  try {
    const html = `<!doctype html><html><head><meta charset="utf-8" /><style>
      html, body { margin: 0; width: ${size}px; height: ${size}px; overflow: hidden; background: transparent; }
      svg { display: block; width: ${size}px; height: ${size}px; }
    </style></head><body>${svg}</body></html>`;
    await window.loadURL(`data:text/html;charset=utf-8,${encodeURIComponent(html)}`);
    await new Promise((resolve) => setTimeout(resolve, 150));
    const image = await window.webContents.capturePage({ x: 0, y: 0, width: size, height: size });
    if (image.isEmpty() || image.getSize().width !== size || image.getSize().height !== size) {
      throw new Error("Installer logo render returned an invalid bitmap.");
    }
    const output = path.join(BUILD_DIR, "installerLogo.png");
    fs.writeFileSync(output, image.toPNG());
    process.stdout.write(`Wrote ${output}\n`);
  } finally {
    if (!window.isDestroyed()) window.destroy();
  }
}

function pngToIco(png) {
  const header = Buffer.alloc(22);
  header.writeUInt16LE(0, 0);
  header.writeUInt16LE(1, 2);
  header.writeUInt16LE(1, 4);
  header[6] = 0;
  header[7] = 0;
  header[8] = 0;
  header[9] = 0;
  header.writeUInt16LE(1, 10);
  header.writeUInt16LE(32, 12);
  header.writeUInt32LE(png.length, 14);
  header.writeUInt32LE(header.length, 18);
  return Buffer.concat([header, png]);
}

async function renderAsset(window, kind, logoData, width, height, outputName) {
  window.setContentSize(width, height);
  await window.loadURL(`data:text/html;charset=utf-8,${encodeURIComponent(documentFor(kind, logoData))}`);
  await new Promise((resolve) => setTimeout(resolve, 150));
  const image = await window.webContents.capturePage({ x: 0, y: 0, width, height });
  if (image.isEmpty() || image.getSize().width !== width || image.getSize().height !== height) {
    throw new Error(`Installer artwork render returned an invalid ${kind} bitmap.`);
  }
  const output = path.join(BUILD_DIR, outputName);
  const bitmap = toBmp(image.toPNG(), width, height);
  fs.writeFileSync(output, bitmap);
  process.stdout.write(`Wrote ${output}\n`);
}

app.disableHardwareAcceleration();
app.whenReady()
  .then(async () => {
    const logo = fs.readFileSync(LOGO_PATH).toString("base64");
    const logoData = `data:image/svg+xml;base64,${logo}`;
    const installerLogo = fs.readFileSync(INSTALLER_LOGO_PATH, "utf8");
    fs.mkdirSync(BUILD_DIR, { recursive: true });
    const window = new BrowserWindow({
      width: 164,
      height: 314,
      show: false,
      frame: false,
      useContentSize: true,
      webPreferences: { offscreen: true, sandbox: true },
    });
    try {
      await renderAsset(window, "header", logoData, 150, 57, "installerHeader.bmp");
      await renderAsset(window, "sidebar", logoData, 164, 314, "installerSidebar.bmp");
      await renderInstallerLogo(installerLogo);
      const iconPath = path.join(BUILD_DIR, "icon.png");
      const icon = fs.readFileSync(iconPath);
      if (icon.subarray(0, 8).toString("hex") !== "89504e470d0a1a0a") {
        throw new Error("Installer icon must be a PNG generated by npm run icon.");
      }
      const installerIconPath = path.join(BUILD_DIR, "installerHeaderIcon.ico");
      fs.writeFileSync(installerIconPath, pngToIco(icon));
      process.stdout.write(`Wrote ${installerIconPath}\n`);
    } finally {
      if (!window.isDestroyed()) window.destroy();
    }
  })
  .then(() => app.exit(0))
  .catch((error) => {
    process.stderr.write(`makeInstallerAssets failed: ${error && error.stack ? error.stack : error}\n`);
    app.exit(1);
  });
