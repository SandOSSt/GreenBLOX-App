/**
 * Where the GreenBlox backend (Studio API) lives.
 *
 * Historically the launcher was opened in a browser and derived the API host
 * from `window.location.hostname` — that worked only because the page itself
 * was served from the machine running the API. In the packaged desktop build
 * the page is served from a loopback origin, so that trick would point every
 * client at its own machine. This module centralises resolution:
 *
 *   1. a runtime override set by the desktop shell / connect screen;
 *   2. `window.__GB_API_BASE__` (injected by the bootstrap before first render);
 *   3. `localStorage` (a server the user chose earlier);
 *   4. web behaviour: `http://<current-hostname>:3001`.
 */

export const DEFAULT_API_PORT = 3001;

/** Bridge injected by the Electron preload (absent in the plain web build). */
export type NativeHudPlayer = {
  userId: number;
  name: string;
  avatarColor: string;
  x: number;
  y: number;
  z: number;
  coins: number;
  deaths: number;
  stage: number;
  won: boolean;
};

export type NativeHudMessage = {
  id: string;
  userId: number;
  name: string;
  avatarColor: string;
  text: string;
  createdAt: number;
};

export type NativeHudSettings = {
  quality: number;
  clouds: boolean;
  shadows: boolean;
  showFps: boolean;
  sensitivity: number;
  cameraMode: "classic" | "free" | "first";
  controlScheme: "keyboard" | "arrows" | "mouse";
  fullscreen: boolean;
};

export type NativeHudState = {
  title: string;
  voiceEnabled: boolean;
  connecting: boolean;
  connected: boolean;
  userId: number;
  sessionId: string;
  code: string;
  error: string;
  settings?: NativeHudSettings;
  players: NativeHudPlayer[];
  messages: NativeHudMessage[];
};

export type NativeHudCommand =
  | { type: "close" }
  | { type: "respawn" }
  | { type: "menu"; open: boolean }
  | {
      type: "settings";
      shadows: boolean;
      showFps: boolean;
      sensitivity: number;
      cameraMode: "classic" | "free" | "first";
      controlScheme: "keyboard" | "arrows" | "mouse";
      fullscreen: boolean;
      quality: number;
      clouds: boolean;
    }
  | { type: "teleport"; x: number; y: number; z: number }
  | { type: "avatar"; colors: Record<string, string> };

export type DesktopBridge = {
  isDesktop: true;
  loadConfig: () => Promise<{ apiBase?: string } | null>;
  saveConfig: (config: { apiBase: string }) => Promise<void>;
  getSavedAccount?: () => Promise<{
    ok: boolean;
    account: { token: string; session: unknown } | null;
    error?: string;
  }>;
  saveSavedAccount?: (account: { token: string; session: object }) =>
    Promise<{ ok: boolean; error?: string }>;
  clearSavedAccount?: () => Promise<{ ok: boolean; error?: string }>;
  getAppVersion?: () => Promise<{
    ok: boolean;
    version?: string;
    error?: string;
  }>;
  getAppUpdateState?: () => Promise<AppUpdateState>;
  checkAppUpdate?: () => Promise<{ ok: boolean; error?: string }>;
  installAppUpdate?: () => Promise<{ ok: boolean; error?: string }>;
  onAppUpdate?: (handler: (state: AppUpdateState) => void) => () => void;
  /**
   * Open the studio in a dedicated application window. In the packaged exe a
   * plain `window.open` would be handed to the system browser (the main process
   * denies in-app popups), so the desktop build routes it through a real
   * BrowserWindow that also receives the launcher→studio token message.
   */
  openStudio?: (
    url: string,
    /** Avatar part → hex colour map, forwarded to the studio window so its
     *  Play preview matches the launcher character. */
    avatarColors?: Record<string, string>
  ) => Promise<boolean>;
  /** Launch a Studio scene in the separately packaged native game engine. */
  launchNativeProject?: (
    project: NativeEngineProject,
    apiBase: string,
    options?: NativeLaunchOptions,
  ) => Promise<{ ok: boolean; error?: string }>;
  /** Reveal a validated Native Engine diagnostic log in the file manager. */
  openNativeEngineLog?: (logName: string) => Promise<{ ok: boolean; error?: string }>;
  /** Receives the native engine exit after it was successfully spawned. */
  onNativeEngineExit?: (handler: (payload: {
    exitCode: number | null;
    signal: string | null;
    logPath?: string;
  }) => void) => () => void;
  onNativeHudState?: (handler: (state: NativeHudState) => void) => () => void;
  onNativeHudKey?: (handler: (key: "Escape" | "Slash") => void) => () => void;
  reportNativeHudHitAreas?: (
    areas: Array<{ x: number; y: number; width: number; height: number }>,
    captureKeyboard: boolean,
  ) => void;
  nativeHudCommand?: (command: NativeHudCommand) => Promise<{ ok: boolean; error?: string }>;
  onGameLaunchRequest?: (handler: (request: GameLaunchRequest) => void) => () => void;
  /**
   * Account sync arriving from the studio window (the user logged in *there*).
   * The studio has no `window.opener` under Electron, so the desktop shell
   * relays the message over IPC. Returns an unsubscribe function.
   */
  onStudioSync?: (handler: (payload: StudioSyncPayload) => void) => () => void;
};

export type AppUpdateState = {
  status:
    | "idle"
    | "checking"
    | "available"
    | "downloading"
    | "downloaded"
    | "installing"
    | "not-available"
    | "error";
  version?: string;
  percent?: number;
  message?: string;
  updatedAt?: number;
};

export type GameLaunchRequest = {
  requestId: string;
  kind: "play";
  placeId: string;
  apiBase?: string;
};

export type NativeEngineProject = {
  id?: number;
  title: string;
  thumbnail?: string;
  updatedAt?: string;
  placeRevision?: string;
  sceneData: object;
};

export type NativeLaunchOptions = {
  authToken?: string;
  placeId?: string;
  placeRevision?: string;
  joinCode?: string;
  multiplayer?: boolean;
  voiceEnabled?: boolean;
  quality?: "low" | "medium" | "high" | "ultra";
  shadows?: boolean;
  nativeSettings?: Partial<NativeGameSettings>;
};

export type NativeGameSettings = {
  fpsLimit: "30" | "60" | "120" | "unlimited";
  vsync: boolean;
  antiAliasing: boolean;
  fpsCounter: boolean;
  displayMode: "windowed" | "borderless" | "fullscreen";
  fieldOfView: number;
  bloom: boolean;
  ambientOcclusion: boolean;
  brightness: number;
  particleEffects: boolean;
};

/** Token + account fields the studio sends back after an in-studio login. */
export type StudioSyncPayload = {
  token: string;
  name?: string;
  email?: string;
  avatarColor?: string;
};

declare global {
  interface Window {
    __GB_API_BASE__?: string;
    greenbloxDesktop?: DesktopBridge;
    /** Set by the bootstrap so any screen can re-open the connect dialog. */
    __gbReconnect?: () => void;
  }
}

const STORAGE_KEY = "greenblox-server-base";

/**
 * Normalise user input ("26.0.0.1", "26.0.0.1:3001", "http://host/path/") into
 * a bare origin ("http://26.0.0.1:3001"). Returns null when nothing usable is
 * supplied, so callers can fall back to the next source.
 */
export function normalizeServerBase(raw: string | null | undefined): string | null {
  if (typeof raw !== "string") return null;
  let value = raw.trim();
  if (!value) return null;
  if (!/^[a-z][a-z0-9+.-]*:\/\//i.test(value)) value = `http://${value}`;

  let url: URL;
  try {
    url = new URL(value);
  } catch {
    return null;
  }
  if (!url.hostname) return null;
  if (url.hostname.toLowerCase() === "localhost") {
    url.hostname = "127.0.0.1";
  }
  if (!url.port) url.port = String(DEFAULT_API_PORT);
  return `${url.protocol}//${url.hostname}:${url.port}`;
}

function readStorage(): string | null {
  try {
    return normalizeServerBase(localStorage.getItem(STORAGE_KEY));
  } catch {
    return null;
  }
}

function deriveFromLocation(): string {
  if (typeof window === "undefined") return `http://localhost:${DEFAULT_API_PORT}`;
  const host = window.location.hostname || "localhost";
  return `http://${host}:${DEFAULT_API_PORT}`;
}

let runtimeOverride: string | null = null;

/** Persist the chosen server (in-memory override + localStorage). Returns the
 *  normalised base, or null when the input was unusable. */
export function setApiBase(raw: string): string | null {
  const normalized = normalizeServerBase(raw);
  runtimeOverride = normalized;
  try {
    if (normalized) localStorage.setItem(STORAGE_KEY, normalized);
    else localStorage.removeItem(STORAGE_KEY);
  } catch {
    /* storage can be blocked (private mode) — in-memory override still works */
  }
  return normalized;
}

/** Current backend origin, resolved in priority order. */
export function getApiBase(): string {
  if (runtimeOverride) return runtimeOverride;
  const injected = normalizeServerBase(typeof window !== "undefined" ? window.__GB_API_BASE__ : null);
  if (injected) return injected;
  const stored = readStorage();
  if (stored) return stored;
  return deriveFromLocation();
}

/** Human-friendly label for the current server, e.g. "26.1.2.3:3001". */
export function apiBaseLabel(): string {
  try {
    return new URL(getApiBase()).host;
  } catch {
    return getApiBase();
  }
}

function isPrivateOrLoopback(host: string): boolean {
  if (host === "localhost" || host === "127.0.0.1" || host === "::1") return true;
  if (/^10\./.test(host)) return true;
  if (/^192\.168\./.test(host)) return true;
  if (/^172\.(1[6-9]|2\d|3[01])\./.test(host)) return true;
  return false;
}

/**
 * Quick reachability probe used by the connect screen and the startup gate.
 * Any HTTP answer (even 401) means the server is up; a network/CORS failure or
 * timeout means it is not. Loopback probes are generous, remote ones shorter so
 * a wrong Radmin IP fails fast instead of hanging the splash.
 */
export async function pingServer(base: string, timeoutMs?: number): Promise<boolean> {
  const normalised = normalizeServerBase(base);
  if (!normalised) return false;
  let host = "";
  try {
    host = new URL(normalised).hostname;
  } catch {
    host = "";
  }
  const budget = timeoutMs ?? (isPrivateOrLoopback(host) ? 6000 : 4000);

  for (let attempt = 0; attempt < 2; attempt += 1) {
    const controller = new AbortController();
    const timer = setTimeout(() => controller.abort(), budget);
    try {
      const res = await fetch(`${normalised}/api/health`, {
        method: "GET",
        signal: controller.signal,
        cache: "no-store",
      });
      if (!res.ok) return false;
      const data = await res.json().catch(() => null);
      if (data && data.ok === true) return true;
    } catch {
      // Try once more for a transient Electron startup or network delay.
    } finally {
      clearTimeout(timer);
    }
    if (attempt === 0) await new Promise((resolve) => setTimeout(resolve, 700));
  }
  return false;
}
