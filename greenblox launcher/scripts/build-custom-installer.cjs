"use strict";

const fs = require("fs");
const crypto = require("crypto");
const os = require("os");
const path = require("path");
const { spawnSync } = require("child_process");

const projectDir = path.resolve(__dirname, "..");
const packageJson = require(path.join(projectDir, "package.json"));
const releaseDir = path.join(projectDir, "release-overlay");
const setupName = `GreenBlox-Setup-${packageJson.version}.exe`;
const setupPath = path.join(releaseDir, setupName);
const sourcePath = path.join(projectDir, "installer-bootstrapper", "Program.cs");
const logoPath = path.join(projectDir, "build", "installerLogo.png");
const magic = Buffer.from("GBXSET01", "ascii");
const footerSize = 16;

function findCompiler() {
  const windows = process.env.WINDIR || "C:\\Windows";
  const candidates = [
    path.join(windows, "Microsoft.NET", "Framework64", "v4.0.30319", "csc.exe"),
    path.join(windows, "Microsoft.NET", "Framework", "v4.0.30319", "csc.exe"),
  ];
  const compiler = candidates.find((candidate) => fs.existsSync(candidate));
  if (!compiler) throw new Error("The .NET Framework C# compiler (csc.exe) is required to build the custom installer.");
  return compiler;
}

function compileBootstrapper(outputPath) {
  if (!fs.existsSync(sourcePath)) throw new Error(`Installer source is missing: ${sourcePath}`);
  if (!fs.existsSync(logoPath)) throw new Error(`Installer logo is missing: ${logoPath}. Run npm run installer:assets first.`);

  const compiler = findCompiler();
  const result = spawnSync(compiler, [
    "/nologo",
    "/target:winexe",
    "/platform:anycpu",
    `/out:${outputPath}`,
    `/resource:${logoPath},GreenBloxSetup.Logo.png`,
    "/reference:System.dll",
    "/reference:System.Drawing.dll",
    "/reference:System.Windows.Forms.dll",
    sourcePath,
  ], { encoding: "utf8", windowsHide: true });

  if (result.error) throw result.error;
  if (result.status !== 0) {
    throw new Error(`Could not compile the custom installer:\n${result.stdout || ""}${result.stderr || ""}`);
  }
  if (!fs.existsSync(outputPath)) throw new Error("The compiler succeeded but did not create the installer executable.");
}

function appendPayload(stubPath, payloadPath, outputPath) {
  const payloadSize = fs.statSync(payloadPath).size;
  if (payloadSize <= 0) throw new Error("The NSIS installer payload is empty.");
  const payloadHeader = Buffer.alloc(2);
  const payloadFd = fs.openSync(payloadPath, "r");
  try {
    if (fs.readSync(payloadFd, payloadHeader, 0, payloadHeader.length, 0) !== 2 ||
        payloadHeader[0] !== 0x4d || payloadHeader[1] !== 0x5a) {
      throw new Error("The NSIS installer payload is not a valid Windows executable.");
    }
  } finally {
    fs.closeSync(payloadFd);
  }

  const inputFd = fs.openSync(payloadPath, "r");
  fs.copyFileSync(stubPath, outputPath, fs.constants.COPYFILE_EXCL);
  const outputFd = fs.openSync(outputPath, "a");
  try {
    let position = 0;
    const buffer = Buffer.alloc(1024 * 1024);
    while (position < payloadSize) {
      const count = fs.readSync(inputFd, buffer, 0, Math.min(buffer.length, payloadSize - position), position);
      if (count === 0) throw new Error("The installer payload ended unexpectedly.");
      let written = 0;
      while (written < count) {
        written += fs.writeSync(outputFd, buffer, written, count - written, null);
      }
      position += count;
    }

    const footer = Buffer.alloc(footerSize);
    magic.copy(footer, 0);
    footer.writeBigInt64LE(BigInt(payloadSize), 8);
    fs.writeSync(outputFd, footer, 0, footer.length, null);
    fs.fsyncSync(outputFd);
  } finally {
    fs.closeSync(inputFd);
    fs.closeSync(outputFd);
  }
}

function replaceSetupAtomically(wrappedPath, finalPath, tempDir) {
  const previousPath = path.join(tempDir, "previous-setup.exe");
  fs.renameSync(finalPath, previousPath);
  try {
    fs.renameSync(wrappedPath, finalPath);
  } catch (error) {
    fs.renameSync(previousPath, finalPath);
    throw error;
  }
  fs.unlinkSync(previousPath);
}

function writeUpdateMetadata() {
  const setup = fs.readFileSync(setupPath);
  const sha512 = crypto.createHash("sha512").update(setup).digest("base64");
  const metadata = [
    `version: "${packageJson.version}"`,
    "files:",
    `  - url: "${setupName}"`,
    `    sha512: "${sha512}"`,
    `    size: ${setup.length}`,
    `path: "${setupName}"`,
    `sha512: "${sha512}"`,
    `releaseDate: '${new Date().toISOString()}'`,
    "",
  ].join("\n");
  fs.writeFileSync(path.join(releaseDir, "latest.yml"), metadata, "utf8");
}

function selfTest() {
  const tempDir = fs.mkdtempSync(path.join(os.tmpdir(), "greenblox-setup-test-"));
  const payloadPath = path.join(tempDir, "test-payload.exe");
  const stubPath = path.join(tempDir, "bootstrapper.exe");
  const wrappedPath = path.join(tempDir, "wrapped-setup.exe");
  const payload = Buffer.from([0x4d, 0x5a, 0x47, 0x42, 0x58, 0x00, 0xff, 0x10]);

  try {
    fs.writeFileSync(payloadPath, payload);
    compileBootstrapper(stubPath);
    appendPayload(stubPath, payloadPath, wrappedPath);

    const fd = fs.openSync(wrappedPath, "r");
    try {
      const size = fs.fstatSync(fd).size;
      const footer = Buffer.alloc(footerSize);
      fs.readSync(fd, footer, 0, footer.length, size - footerSize);
      if (!footer.subarray(0, 8).equals(magic) || footer.readBigInt64LE(8) !== BigInt(payload.length)) {
        throw new Error("Custom installer footer validation failed.");
      }

      const extracted = Buffer.alloc(payload.length);
      const payloadOffset = size - footerSize - payload.length;
      fs.readSync(fd, extracted, 0, extracted.length, payloadOffset);
      if (!extracted.equals(payload)) throw new Error("Custom installer payload round-trip validation failed.");
    } finally {
      fs.closeSync(fd);
    }

    process.stdout.write("Custom installer compile and payload round-trip checks passed.\n");
  } finally {
    for (const file of [payloadPath, stubPath, wrappedPath]) {
      if (fs.existsSync(file)) fs.unlinkSync(file);
    }
    fs.rmdirSync(tempDir);
  }
}

function main() {
  if (process.argv.includes("--self-test")) {
    selfTest();
    return;
  }
  if (!fs.existsSync(setupPath)) throw new Error(`NSIS setup was not produced: ${setupPath}`);

  const tempDir = fs.mkdtempSync(path.join(os.tmpdir(), "greenblox-setup-"));
  const payloadPath = path.join(tempDir, "nsis-payload.exe");
  const stubPath = path.join(tempDir, "bootstrapper.exe");
  const wrappedPath = path.join(tempDir, "wrapped-setup.exe");

  try {
    fs.copyFileSync(setupPath, payloadPath);
    compileBootstrapper(stubPath);
    appendPayload(stubPath, payloadPath, wrappedPath);
    replaceSetupAtomically(wrappedPath, setupPath, tempDir);
    const blockmapPath = `${setupPath}.blockmap`;
    if (fs.existsSync(blockmapPath)) {
      fs.unlinkSync(blockmapPath);
      process.stdout.write(`Removed stale blockmap: ${blockmapPath}\n`);
    }
    writeUpdateMetadata();
    const sizeMb = (fs.statSync(setupPath).size / (1024 * 1024)).toFixed(1);
    process.stdout.write(`Built custom rounded installer: ${setupPath} (${sizeMb} MB)\n`);
    process.stdout.write(`Wrote update metadata: ${path.join(releaseDir, "latest.yml")}\n`);
  } finally {
    for (const file of [payloadPath, stubPath, wrappedPath, path.join(tempDir, "previous-setup.exe")]) {
      if (fs.existsSync(file)) fs.unlinkSync(file);
    }
    fs.rmdirSync(tempDir);
  }
}

try {
  main();
} catch (error) {
  process.stderr.write(`Custom installer build failed: ${error && error.stack ? error.stack : error}\n`);
  process.exitCode = 1;
}
