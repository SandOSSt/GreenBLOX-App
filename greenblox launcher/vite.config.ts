import { createReadStream, promises as fs, readFileSync } from "node:fs";
import path from "path";
import { fileURLToPath } from "url";
import tailwindcss from "@tailwindcss/vite";
import react from "@vitejs/plugin-react";
import { defineConfig, type Connect, type Plugin } from "vite";
import { viteSingleFile } from "vite-plugin-singlefile";

const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);
const APP_VERSION = JSON.parse(
  readFileSync(path.join(__dirname, "package.json"), "utf8"),
).version as string;
const INSTALLER_NAME = `GreenBlox-Setup-${APP_VERSION}.exe`;
const LOCAL_INSTALLER_PATH = path.resolve(
  __dirname,
  "release-overlay",
  INSTALLER_NAME,
);
const LOCAL_INSTALLER_ROUTE = `/downloads/${INSTALLER_NAME}`;

const serveLocalInstaller: Connect.NextHandleFunction = (request, response, next) => {
  const pathname = new URL(request.url || "/", "http://localhost").pathname;
  if (pathname !== LOCAL_INSTALLER_ROUTE) {
    next();
    return;
  }
  if (request.method !== "GET" && request.method !== "HEAD") {
    response.statusCode = 405;
    response.setHeader("Allow", "GET, HEAD");
    response.end();
    return;
  }

  void fs.stat(LOCAL_INSTALLER_PATH).then((file) => {
    if (!file.isFile()) {
      response.statusCode = 404;
      response.end("Local installer not found.");
      return;
    }
    response.statusCode = 200;
    response.setHeader("Content-Type", "application/octet-stream");
    response.setHeader("Content-Length", file.size);
    response.setHeader(
      "Content-Disposition",
      `attachment; filename="${INSTALLER_NAME}"`,
    );
    response.setHeader("Cache-Control", "no-store");
    if (request.method === "HEAD") {
      response.end();
      return;
    }
    const stream = createReadStream(LOCAL_INSTALLER_PATH);
    stream.once("error", next);
    stream.pipe(response);
  }).catch((error: unknown) => {
    const code = typeof error === "object" && error !== null && "code" in error
      ? error.code
      : "";
    if (code === "ENOENT") {
      response.statusCode = 404;
      response.end("Local installer not found. Build it with npm run dist.");
      return;
    }
    next(error);
  });
};

function localInstallerPlugin(): Plugin {
  return {
    name: "greenblox-local-installer",
    configureServer(server) {
      server.middlewares.use(serveLocalInstaller);
    },
    configurePreviewServer(server) {
      server.middlewares.use(serveLocalInstaller);
    },
  };
}

// https://vite.dev/config/
export default defineConfig({
  plugins: [react(), tailwindcss(), viteSingleFile(), localInstallerPlugin()],
  resolve: {
    alias: {
      "@": path.resolve(__dirname, "src"),
    },
  },
});
