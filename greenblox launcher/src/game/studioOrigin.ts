import { getApiBase } from "../config/server";

/** Where the GreenBlox Studio server lives.
 *
 *  Studio serves both the project list and the uploaded 3D models. The app
 *  shell and the world converter (which has to turn a project-relative
 *  "/api/models/12" into something the game can fetch) both need this base URL,
 *  so it lives in its own module instead of being private to App.tsx.
 *
 *  Resolution: a build-time VITE_STUDIO_API_BASE_URL wins when provided;
 *  otherwise the shared runtime resolver decides (browser host vs. a desktop
 *  server chosen in the connect screen). */
export function getStudioApiBaseUrl(): string {
  const configured = import.meta.env.VITE_STUDIO_API_BASE_URL;
  if (typeof configured === "string" && configured.trim()) {
    return configured.trim().replace(/\/+$/, "");
  }

  return getApiBase();
}

/** Turn a Studio-relative asset path ("/api/models/12") into an absolute URL.
 *  Already-absolute URLs (http, data:, blob:) are returned untouched. Without
 *  this, a model URL would be resolved against the *launcher* origin and every
 *  imported model would 404 in the game. */
export function studioAssetUrl(path: string): string {
  if (/^(https?:|data:|blob:)/i.test(path)) return path;
  return `${getStudioApiBaseUrl()}${path.startsWith("/") ? path : `/${path}`}`;
}
