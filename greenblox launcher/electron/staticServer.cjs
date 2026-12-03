"use strict";

/**
 * Tiny static file server for the packaged launcher.
 *
 * Why not load the built page over `file://`? A page with a `file://` origin
 * sends `Origin: null` on every fetch, which the Studio backend (wildcard CORS,
 * but with credentials/token headers) can reject, and relative URLs behave
 * differently. Serving the bundle over loopback HTTP gives the renderer a normal
 * `http://127.0.0.1:<port>` origin — the same shape as the dev server — so the
 * social API and the multiplayer sync work exactly as they do in a browser.
 *
 * The server binds to 127.0.0.1 on an OS-assigned free port (0), so two
 * instances never collide and nothing is exposed to the LAN.
 */

const http = require("http");
const fs = require("fs");
const path = require("path");

const MIME_TYPES = {
  ".html": "text/html; charset=utf-8",
  ".js": "text/javascript; charset=utf-8",
  ".mjs": "text/javascript; charset=utf-8",
  ".cjs": "text/javascript; charset=utf-8",
  ".css": "text/css; charset=utf-8",
  ".json": "application/json; charset=utf-8",
  ".map": "application/json; charset=utf-8",
  ".txt": "text/plain; charset=utf-8",
  ".svg": "image/svg+xml",
  ".png": "image/png",
  ".jpg": "image/jpeg",
  ".jpeg": "image/jpeg",
  ".gif": "image/gif",
  ".webp": "image/webp",
  ".avif": "image/avif",
  ".ico": "image/x-icon",
  ".bmp": "image/bmp",
  ".woff": "font/woff",
  ".woff2": "font/woff2",
  ".ttf": "font/ttf",
  ".otf": "font/otf",
  ".eot": "application/vnd.ms-fontobject",
  ".mp3": "audio/mpeg",
  ".ogg": "audio/ogg",
  ".oga": "audio/ogg",
  ".wav": "audio/wav",
  ".mp4": "video/mp4",
  ".webm": "video/webm",
  ".wasm": "application/wasm",
  ".glb": "model/gltf-binary",
  ".gltf": "model/gltf+json",
  ".fbx": "application/octet-stream",
  ".obj": "text/plain; charset=utf-8",
};

/**
 * Resolve a request path against the bundle root, refusing anything that tries
 * to escape it (`../` traversal). Returns an absolute path, or null if unsafe.
 */
function resolveWithinRoot(rootDir, requestPath) {
  let decoded;
  try {
    decoded = decodeURIComponent((requestPath || "/").split("?")[0].split("#")[0]);
  } catch {
    return null;
  }
  const relative = decoded.replace(/^[/\\]+/, "");
  const resolved = path.resolve(rootDir, relative);
  const rootWithSep = path.resolve(rootDir) + path.sep;
  if (resolved !== path.resolve(rootDir) && !resolved.startsWith(rootWithSep)) {
    return null;
  }
  return resolved;
}

function statSafe(target) {
  try {
    return fs.statSync(target);
  } catch {
    return null;
  }
}

function sendFile(res, filePath) {
  fs.readFile(filePath, (err, data) => {
    if (err) {
      res.writeHead(404, { "Content-Type": "text/plain; charset=utf-8" });
      res.end("Not found");
      return;
    }
    const ext = path.extname(filePath).toLowerCase();
    res.writeHead(200, {
      "Content-Type": MIME_TYPES[ext] || "application/octet-stream",
      "Cache-Control": "no-store",
      "Access-Control-Allow-Origin": "*",
    });
    res.end(data);
  });
}

/**
 * Start the static server. Resolves with `{ server, port, origin }` once it is
 * listening, so the caller can load `origin` into the BrowserWindow.
 */
function startStaticServer(rootDir) {
  return new Promise((resolve, reject) => {
    const indexPath = path.join(rootDir, "index.html");

    const server = http.createServer((req, res) => {
      if (req.method !== "GET" && req.method !== "HEAD") {
        res.writeHead(405, { "Content-Type": "text/plain; charset=utf-8" });
        res.end("Method not allowed");
        return;
      }

      let target = resolveWithinRoot(rootDir, req.url || "/");
      if (!target) {
        res.writeHead(403, { "Content-Type": "text/plain; charset=utf-8" });
        res.end("Forbidden");
        return;
      }

      const stats = statSafe(target);
      if (stats && stats.isDirectory()) {
        const indexInDir = path.join(target, "index.html");
        target = statSafe(indexInDir) ? indexInDir : indexPath;
      } else if (!stats) {
        // Unknown route: fall back to the single-page shell so client-side
        // navigation never shows a hard 404.
        target = indexPath;
      }

      sendFile(res, target);
    });

    server.on("error", reject);
    server.listen(0, "127.0.0.1", () => {
      const address = server.address();
      const port = address && typeof address === "object" ? address.port : 0;
      resolve({ server, port, origin: `http://127.0.0.1:${port}` });
    });
  });
}

module.exports = { startStaticServer };
