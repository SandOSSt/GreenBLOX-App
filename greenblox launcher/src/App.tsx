import { useCallback, useEffect, useMemo, useRef, useState } from "react";
import { Download, Gamepad2, MonitorPlay, X } from "lucide-react";
import Launcher from "./components/Launcher";
import LoginScreen from "./components/LoginScreen";
import { studioProjectToWorld, type StudioProject } from "./game/studioConverter";
import { getStudioApiBaseUrl } from "./game/studioOrigin";
import { buildObby, type BuiltWorld } from "./game/WorldBuilder";
import type { SceneSettings } from "./game/RobloxEngine";
import { nativeProjectFromWorld } from "./game/nativeProject";
import type { AvatarColors } from "./game/Avatar";
import { avatarColorsToHex } from "./game/Avatar";
import { games, type Game } from "./data";
import {
  socialApi,
  clearToken,
  getToken,
  setToken,
  AUTH_FAIL_EVENT,
  type CatalogItem,
  type PremiumStatus,
} from "./social/api";
import { setApiBase, type NativeEngineProject, type NativeLaunchOptions } from "./config/server";
import { getSettings } from "./settings";
import { useSocial } from "./social/useSocial";
import { useChat } from "./social/useChat";
import { useNotifications } from "./social/useNotifications";
import { GAME_INVITE_IMAGE_STORAGE_KEY } from "./social/gameInvite";

export type Session = {
  name: string;
  email: string;
  userId?: number;
  avatarColor?: string;
  handle?: string;
  bio?: string;
  coverStyle?: string;
  statusQuote?: string;
  /** Custom in-game avatar colors, persisted between game sessions. */
  colors?: AvatarColors;
  /** Админ-поля со студии: роль (admin/super_admin/moderator) и баланс GBX. */
  role?: string;
  status?: string;
  balance?: number;
  /** Подписка GreenBlox Premium: флаг для значка у ника и полный статус. */
  premium?: boolean;
  premiumStatus?: PremiumStatus | null;
};

function persistDesktopAccount(session: Session, token: string | null): void {
  const save = window.greenbloxDesktop?.saveSavedAccount;
  if (!token || !save) return;
  void save({ token, session }).then((result) => {
    if (!result.ok) {
      console.error("[GreenBlox] could not save account:", result.error);
    }
  }).catch((error: unknown) => {
    console.error("[GreenBlox] could not save account:", error);
  });
}

function clearDesktopAccount(): void {
  const clear = window.greenbloxDesktop?.clearSavedAccount;
  if (!clear) return;
  void clear().then((result) => {
    if (!result.ok) {
      console.error("[GreenBlox] could not clear saved account:", result.error);
    }
  }).catch((error: unknown) => {
    console.error("[GreenBlox] could not clear saved account:", error);
  });
}

const LOCAL_INSTALLER_URL = "/downloads/GreenBlox-Setup-0.1.0.exe";

type ClientInstallPrompt = {
  title: string;
  placeId?: string;
  apiBase: string;
};

function gameClientUrl(placeId: string | undefined, apiBase: string): string {
  if (!placeId) return "greenblox://open";
  const query = new URLSearchParams({ place: placeId, apiBase });
  return `greenblox://play?${query.toString()}`;
}

function InstallClientDialog({
  prompt,
  onClose,
}: {
  prompt: ClientInstallPrompt;
  onClose: () => void;
}) {
  const [downloading, setDownloading] = useState(false);
  const [downloadError, setDownloadError] = useState<string | null>(null);

  const downloadInstaller = async () => {
    setDownloading(true);
    setDownloadError(null);
    try {
      const response = await fetch(LOCAL_INSTALLER_URL, { method: "HEAD", cache: "no-store" });
      if (!response.ok) {
        throw new Error("Локальный установщик не найден. Сначала соберите GreenBlox-Setup.");
      }
      const link = document.createElement("a");
      link.href = LOCAL_INSTALLER_URL;
      link.download = "GreenBlox-Setup-0.1.0.exe";
      link.rel = "noopener noreferrer";
      document.body.appendChild(link);
      link.click();
      link.remove();
    } catch (error) {
      setDownloadError(
        error instanceof Error ? error.message : "Не удалось начать загрузку установщика."
      );
    } finally {
      setDownloading(false);
    }
  };

  return (
    <div className="fixed inset-0 z-[300] flex items-center justify-center bg-black/75 p-4 backdrop-blur-md">
      <section
        role="dialog"
        aria-modal="true"
        aria-labelledby="install-client-title"
        className="relative w-full max-w-lg rounded-3xl border border-white/10 bg-[#111713] p-7 text-white shadow-2xl"
      >
        <button
          type="button"
          onClick={onClose}
          aria-label="Закрыть"
          className="absolute right-4 top-4 rounded-full p-2 text-white/55 hover:bg-white/10 hover:text-white"
        >
          <X className="h-4 w-4" />
        </button>
        <div className="flex h-14 w-14 items-center justify-center rounded-2xl border border-emerald-300/20 bg-emerald-400/10 text-emerald-200">
          <Gamepad2 className="h-7 w-7" />
        </div>
        <p className="mt-5 text-xs font-bold uppercase tracking-[0.18em] text-emerald-200/75">
          GreenBlox Desktop
        </p>
        <h2 id="install-client-title" className="mt-2 text-2xl font-black">
          Чтобы играть, установите клиент
        </h2>
        <p className="mt-3 text-sm leading-6 text-white/65">
          «{prompt.title}» запускается в нативном движке GreenBlox для Windows.
          Игры нельзя запускать в браузере.
        </p>
        <div className="mt-6 grid gap-3 sm:grid-cols-2">
          <a
            href={gameClientUrl(prompt.placeId, prompt.apiBase)}
            className="flex min-h-11 items-center justify-center gap-2 rounded-xl bg-emerald-300 px-4 py-3 text-sm font-extrabold text-[#07120a] transition hover:bg-emerald-200"
          >
            <MonitorPlay className="h-4 w-4" />
            Открыть GreenBlox
          </a>
          <button
            type="button"
            onClick={() => void downloadInstaller()}
            disabled={downloading}
            className="flex min-h-11 items-center justify-center gap-2 rounded-xl border border-white/15 bg-white/[0.04] px-4 py-3 text-sm font-bold text-white/85 transition hover:bg-white/[0.09] disabled:cursor-wait disabled:opacity-60"
          >
            <Download className="h-4 w-4" />
            {downloading ? "Подготовка загрузки…" : "Скачать установщик"}
          </button>
        </div>
        {downloadError && (
          <p role="alert" className="mt-3 text-center text-xs font-semibold text-rose-300">
            {downloadError}
          </p>
        )}
        <p className="mt-4 text-center text-[11px] leading-5 text-white/40">
          После установки нажмите «Открыть GreenBlox» ещё раз, если клиент не запустился автоматически.
        </p>
      </section>
    </div>
  );
}

function NativeGameLaunchScreen({
  title,
  project,
  colors,
  placeId,
  placeRevision,
  joinCode,
  multiplayer,
  voiceEnabled = true,
  onLaunch,
  onExit,
  unavailableMessage,
}: {
  title: string;
  project: NativeEngineProject | null;
  colors?: AvatarColors;
  placeId?: string;
  placeRevision?: string;
  joinCode?: string;
  multiplayer: boolean;
  voiceEnabled?: boolean;
  onLaunch: (
    project: NativeEngineProject,
    colors?: AvatarColors,
    options?: NativeLaunchOptions,
  ) => Promise<{ ok: boolean; error?: string; warning?: string }>;
  onExit: () => void;
  unavailableMessage?: string;
}) {
  const started = useRef(false);
  const [status, setStatus] = useState<"starting" | "running" | "error">("starting");
  const [error, setError] = useState("");
  const [warning, setWarning] = useState("");
  const onExitRef = useRef(onExit);
  const onLaunchRef = useRef(onLaunch);
  const engineExitedRef = useRef(false);
  onExitRef.current = onExit;
  onLaunchRef.current = onLaunch;
  const launchOptions = useMemo<NativeLaunchOptions>(() => ({
    placeId,
    placeRevision,
    joinCode,
    multiplayer,
    voiceEnabled,
  }), [joinCode, multiplayer, placeId, placeRevision, voiceEnabled]);

  useEffect(() => {
    const unsubscribe = window.greenbloxDesktop?.onNativeEngineExit?.((notice) => {
      engineExitedRef.current = true;
      if (notice.exitCode === 0 && !notice.signal) {
        onExitRef.current();
        return;
      }
      const reason = notice.signal
        ? `сигнал ${notice.signal}`
        : `код ${notice.exitCode ?? "неизвестен"}`;
      setError(`Нативный движок завершился с ошибкой (${reason}).`);
      setStatus("error");
    });
    return unsubscribe;
  }, []);

  useEffect(() => {
    if (started.current) return;
    started.current = true;

    const rootEntities = project
      ? (project.sceneData as { rootEntities?: unknown[] }).rootEntities
      : undefined;
    if (unavailableMessage || !project || !Array.isArray(rootEntities)) {
      setError(unavailableMessage || "Сцена недоступна для нативного запуска.");
      setStatus("error");
      return;
    }

    void onLaunchRef.current(project, colors, launchOptions)
      .then((result) => {
        if (engineExitedRef.current) return;
        if (result.ok) {
          setWarning(result.warning || "");
          setStatus("running");
        } else {
          setError(result.error || "Не удалось запустить нативную игру.");
          setStatus("error");
        }
      })
      .catch((launchError: unknown) => {
        if (engineExitedRef.current) return;
        setError(launchError instanceof Error ? launchError.message : "Не удалось запустить нативную игру.");
        setStatus("error");
      });
  }, [colors, launchOptions, project, unavailableMessage]);

  if (status === "starting") {
    return (
      <GreenBloxLoadingScreen
        title={title}
        image={project?.thumbnail}
        status={joinCode || multiplayer ? "Подключение к серверу..." : "Загрузка мира..."}
      />
    );
  }

  return (
    <main className="flex min-h-screen items-center justify-center bg-[#2d2d2d] px-5 text-white">
      <section className="w-full max-w-lg text-center">
        <h1 className="text-xl font-semibold">{title}</h1>
        <p role={status === "error" ? "alert" : "status"} className="mt-3 text-sm leading-6 text-white/75">
          {status === "running" && "Игра запущена в GreenBlox. Нажмите Esc, чтобы открыть меню."}
          {status === "error" && error}
        </p>
        {status === "running" && warning && (
          <p role="status" className="mt-2 text-xs leading-5 text-white/60">{warning}</p>
        )}
        {status === "error" && (
          <button
            type="button"
            onClick={onExit}
            className="mt-6 rounded-xl border border-white/25 px-5 py-3 text-sm font-bold text-white transition hover:bg-white/10"
          >
            Вернуться в лаунчер
          </button>
        )}
      </section>
    </main>
  );
}

type ActiveGame = {
  game: Game;
  world?: BuiltWorld;
  settings?: SceneSettings;
  subtitle?: string;
  /** Custom avatar colors persisted on the user session. */
  colors?: AvatarColors;
  /** Stable place identifier: numeric studio project id or "catalog:<slug>". */
  placeId?: string;
  placeRevision?: string;
  /** Host a multiplayer session for this game (creates join code). Every launch is online. */
  multiplayer: boolean;
  /** Join a live session by its 6-char code. */
  joinCode?: string;
  /** Creator-enabled voice chat for this place. */
  voiceEnabled?: boolean;
  /** Source Studio scene for an optional local native-engine launch. */
  nativeProject?: StudioProject;
  unavailableMessage?: string;
};

type StudioProjectSummary = Omit<
  StudioProject,
  "sceneData" | "luaScripts" | "uiCanvases" | "animationsData" | "multiplayerConfig"
> & {
  id: number;
};

type MapLoadingState = {
  title: string;
  image?: string;
  status: string;
};

async function fetchStudioApi(url: string, signal?: AbortSignal): Promise<Response> {
  const controller = new AbortController();
  const timeout = window.setTimeout(() => controller.abort(), 15_000);
  const abortFromCaller = () => controller.abort();
  signal?.addEventListener("abort", abortFromCaller, { once: true });
  try {
    return await fetch(url, { cache: "no-store", signal: controller.signal });
  } catch (error) {
    if (controller.signal.aborted && !signal?.aborted) {
      throw new Error("Время ожидания ответа Studio истекло.");
    }
    throw error;
  } finally {
    window.clearTimeout(timeout);
    signal?.removeEventListener("abort", abortFromCaller);
  }
}

function projectRevision(project: StudioProject): string | undefined {
  if (project.placeRevision) return project.placeRevision;
  if (!project.updatedAt) return undefined;
  const updatedAt = new Date(project.updatedAt);
  return Number.isFinite(updatedAt.getTime()) ? updatedAt.toISOString() : undefined;
}

async function fetchStudioProjects(
  signal: AbortSignal,
  onPage: (projects: StudioProjectSummary[], isFirstPage: boolean) => void,
): Promise<void> {
  let offset = 0;
  while (true) {
    const url = new URL("/api/projects", getStudioApiBaseUrl());
    url.searchParams.set("view", "launcher");
    url.searchParams.set("limit", "100");
    url.searchParams.set("offset", String(offset));
    const res = await fetchStudioApi(url.toString(), signal);
    if (!res.ok) throw new Error(`Не удалось загрузить карты из Studio (${res.status}).`);
    const data = await res.json() as { items?: unknown; nextOffset?: unknown };
    if (!Array.isArray(data.items)) {
      throw new Error("Сервер Studio вернул некорректный список карт.");
    }
    onPage(data.items as StudioProjectSummary[], offset === 0);
    if (data.nextOffset == null) break;
    if (typeof data.nextOffset !== "number" || data.nextOffset <= offset) {
      throw new Error("Сервер Studio вернул некорректную страницу списка карт.");
    }
    offset = data.nextOffset;
  }
}

async function fetchDiscoveryIds(signal?: AbortSignal): Promise<string[]> {
  const res = await fetchStudioApi(`${getStudioApiBaseUrl()}/api/discover`, signal);
  if (!res.ok) throw new Error(`Не удалось загрузить рекомендации Studio (${res.status}).`);
  const data = await res.json();
  const ranked = [...(Array.isArray(data.recommended) ? data.recommended : []),
    ...(Array.isArray(data.trending) ? data.trending : [])];
  return ranked
    .map((project: { id?: number }) => project.id != null ? `studio-${project.id}` : "")
    .filter((id): id is string => id.length > 0);
}

/** Fetch a single studio project by numeric id (cross-origin). Used when a
 *  guest joins a session whose placeId is a project created after the launcher
 *  loaded its list — the guest must load the exact world the host is playing. */
async function fetchStudioProject(
  id: string,
  revision?: string,
  signal?: AbortSignal,
): Promise<StudioProject | null> {
  const url = new URL(`/api/projects/${encodeURIComponent(id)}`, getStudioApiBaseUrl());
  if (revision) url.searchParams.set("revision", revision);
  const res = await fetchStudioApi(url.toString(), signal);
  if (res.status === 404) return null;
  const data = await res.json().catch(() => ({}));
  if (!res.ok) {
    const message = typeof data.error === "string"
      ? data.error
      : `Сервер сцены ответил с ошибкой (${res.status}).`;
    throw new Error(message);
  }
  if (!data.sceneData || typeof data.sceneData !== "object") {
    throw new Error("Сцена проекта повреждена или отсутствует.");
  }
  return data as StudioProject;
}

function studioProjectToGame(project: StudioProject | StudioProjectSummary): Game {
  return {
    id: `studio-${project.id ?? project.title}`,
    title: project.title,
    creator: project.author ?? "GreenBlox Studio",
    image:
      project.thumbnail ??
      "https://images.unsplash.com/photo-1618005182384-a83a8bd57fbe?w=800&auto=format&fit=crop",
    category: project.genre ?? "Студия",
    description: project.description ?? "Эксперимент, созданный в GreenBlox Studio.",
    tags: ["Студия", "Кастом"],
    updated: project.version ?? "1.0.0",
  };
}

function GreenBloxLoadingScreen({ title, image, status }: MapLoadingState) {
  const [imageFailed, setImageFailed] = useState(false);

  useEffect(() => {
    setImageFailed(false);
  }, [image]);

  return (
    <main
      className="relative flex min-h-screen items-center justify-center overflow-hidden bg-[#0f1417] text-white"
      aria-busy="true"
    >
      <style>{`
        @keyframes greenblox-loading-spin {
          to { transform: rotate(360deg); }
        }
        @media (prefers-reduced-motion: reduce) {
          .greenblox-loading-spinner { animation: none !important; }
        }
      `}</style>
      <div
        aria-hidden="true"
        className="pointer-events-none absolute -inset-[60px] overflow-hidden bg-[linear-gradient(#7cc0f5_0%,#b4dcf8_52%,#51a22c_52%,#397b1f_100%)] blur-[18px] saturate-90"
      >
        <i className="absolute left-[14%] top-[46%] h-[150px] w-[150px] rotate-[12deg] rounded-md bg-[#3ab31c]" />
        <i className="absolute left-[62%] top-[40%] h-[210px] w-[210px] -rotate-[8deg] rounded-md bg-[#4c9aff]" />
        <i className="absolute left-[44%] top-[62%] h-[120px] w-[120px] rotate-[20deg] rounded-md bg-[#f5a623]" />
      </div>
      <div
        aria-hidden="true"
        className="pointer-events-none absolute inset-0 bg-[linear-gradient(rgba(12,17,20,0.72),rgba(12,17,20,0.8)_60%,rgba(12,17,20,0.92))]"
      />
      <section className="relative z-10 flex w-full max-w-[648px] items-center justify-center px-6 pb-28 pt-6">
        {image && !imageFailed ? (
          <img
            src={image}
            alt={`Мир ${title}`}
            onError={() => setImageFailed(true)}
            className="block aspect-video w-full max-h-[min(68vh,360px)] rounded-[18px] border border-white/[0.14] object-cover shadow-[0_14px_44px_rgba(0,0,0,0.5)]"
          />
        ) : (
          <div className="flex aspect-video w-full max-h-[min(68vh,360px)] items-center justify-center overflow-hidden rounded-[18px] border border-white/[0.14] bg-[#242424] shadow-[0_14px_44px_rgba(0,0,0,0.5)]">
            <svg aria-hidden="true" viewBox="0 0 120 80" className="h-20 w-28 text-white/55" fill="none">
              <path d="M8 68 39 28l18 22 13-16 42 34H8Z" fill="currentColor" />
              <circle cx="89" cy="21" r="8" fill="currentColor" />
            </svg>
          </div>
        )}
      </section>
      <div
        className="absolute bottom-[calc(16px+env(safe-area-inset-bottom))] left-4 z-10 flex items-center gap-4 sm:bottom-[calc(36px+env(safe-area-inset-bottom))] sm:left-10"
        role="status"
        aria-live="polite"
      >
        <div className="grid h-[56px] w-[56px] shrink-0 place-items-center rounded-[14px] bg-[linear-gradient(145deg,#324552,#1d2a33)] shadow-[0_4px_16px_rgba(0,0,0,0.35)] sm:h-[72px] sm:w-[72px]">
          <svg viewBox="87.559 73 280 280" className="h-9 w-9 sm:h-[42px] sm:w-[42px]" aria-hidden="true">
            <path
              fill="#fff"
              stroke="#fff"
              strokeWidth="14"
              strokeLinejoin="round"
              fillRule="evenodd"
              d="M227.559 100.552 357.462 325.552H97.6548L227.559 100.552ZM227.559 202.5 269.159 274.5H185.959L227.559 202.5Z"
            />
          </svg>
        </div>
        <div className="min-w-0">
          <div className="text-[22px] font-bold leading-[1.1] tracking-[0.01em] sm:text-[32px]">Greenblox</div>
          <p className="mt-1 max-w-[min(68vw,420px)] truncate text-[12px] text-[#b4bec5] sm:text-[13px]">
            {status} · {title}
          </p>
        </div>
      </div>
      <div
        className="absolute bottom-[calc(16px+env(safe-area-inset-bottom))] right-4 z-10 h-11 w-11 sm:bottom-[calc(36px+env(safe-area-inset-bottom))] sm:right-10 sm:h-11 sm:w-11"
        role="img"
        aria-label="GreenBlox загружает мир"
      >
        <svg
          viewBox="87.559 73 280 280"
          style={{ animation: "greenblox-loading-spin 1.8s cubic-bezier(.65,0,.35,1) infinite" }}
          className="greenblox-loading-spinner h-full w-full"
        >
          <path
            fill="#fff"
            stroke="#fff"
            strokeWidth="14"
            strokeLinejoin="round"
            fillRule="evenodd"
            d="M227.559 100.552 357.462 325.552H97.6548L227.559 100.552ZM227.559 202.5 269.159 274.5H185.959L227.559 202.5Z"
          />
        </svg>
      </div>
    </main>
  );
}

function sessionPlaceholderGame(code: string, title = "GreenBlox Place", creator = "GreenBlox"): Game {
  return {
    id: `join-${code}`,
    title,
    creator,
    image:
      "https://images.unsplash.com/photo-1618005182384-a83a8bd57fbe?w=800&auto=format&fit=crop",
    category: "Мультиплеер",
    description: `Игровая сессия ${code}`,
    tags: ["Мультиплеер"],
    updated: "Сейчас",
  };
}

export default function App() {
  const [session, setSession] = useState<Session | null>(null);
  const [ready, setReady] = useState(false);
  const [activeGame, setActiveGame] = useState<ActiveGame | null>(null);
  const [mapLoading, setMapLoading] = useState<MapLoadingState | null>(null);
  const [clientInstallPrompt, setClientInstallPrompt] = useState<ClientInstallPrompt | null>(null);
  const [gameLaunchRequest, setGameLaunchRequest] = useState<{
    requestId: string;
    kind: "play";
    placeId: string;
    apiBase?: string;
  } | null>(null);
  const [studioProjects, setStudioProjects] = useState<StudioProjectSummary[]>([]);
  const [discoveryIds, setDiscoveryIds] = useState<string[]>([]);
  const [studioCatalogLoading, setStudioCatalogLoading] = useState(false);
  const [studioCatalogError, setStudioCatalogError] = useState<string | null>(null);
  const [studioCatalogRetry, setStudioCatalogRetry] = useState(0);
  const studioGames = useMemo(() => {
    const rank = new Map(discoveryIds.map((id, index) => [id, index]));
    return [...studioProjects]
      .sort((a, b) => (rank.get(`studio-${a.id}`) ?? 1000) - (rank.get(`studio-${b.id}`) ?? 1000))
      .map(studioProjectToGame);
  }, [discoveryIds, studioProjects]);

  // Restore local session + validate against backend token.
  // A stored token that no longer exists on the server (e.g. DB was reset)
  // must NOT enable the social layer — otherwise every API call fails with 401
  // and friends/search/chat look completely broken.
  useEffect(() => {
    let cancelled = false;
    const boot = async () => {
      try {
        let raw = localStorage.getItem("greenblox-session");
        const getSavedAccount = window.greenbloxDesktop?.getSavedAccount;
        if (getSavedAccount) {
          try {
            const result = await getSavedAccount();
            if (!result.ok) {
              console.error(
                "[GreenBlox] could not restore saved account:",
                result.error
              );
            } else if (result.account) {
              setToken(result.account.token);
              const savedSession = JSON.stringify(result.account.session);
              if (savedSession) {
                raw = savedSession;
                localStorage.setItem("greenblox-session", savedSession);
              }
            }
          } catch (error) {
            console.error("[GreenBlox] could not restore saved account:", error);
          }
        }
        const token = getToken();
        if (token) {
          let meError: any = null;
          const me = await socialApi.me().catch((err) => {
            meError = err;
            return null;
          });
          if (!cancelled && me) {
            const saved = raw ? (JSON.parse(raw) as Session) : null;
            if (saved && saved.userId === me.id) {
              setSession({
                ...saved,
                name: me.name,
                email: me.email,
                userId: me.id,
                avatarColor: me.avatarColor,
                role: me.role ?? saved.role,
                status: me.status ?? saved.status,
                balance: me.balance ?? saved.balance,
                premium: me.premium ?? false,
                premiumStatus: me.premiumStatus ?? null,
              });
            } else {
              setSession({
                name: me.name,
                email: me.email,
                userId: me.id,
                avatarColor: me.avatarColor,
                role: me.role,
                status: me.status,
                balance: me.balance,
                premium: me.premium ?? false,
                premiumStatus: me.premiumStatus ?? null,
                handle: `@${me.name.toLowerCase().replace(/\s+/g, "_")}`,
                bio: "Геймер и исследователь миров GreenBlox 🚀",
                coverStyle: "emerald",
                statusQuote: "В сети и готов играть",
              });
            }
            setReady(true);
            return;
          }
          // Stale/invalid token: log out. Temporary network/server failure:
          // keep the account session so an offline desktop client can retry
          // without silently deleting the user's login.
          if (meError?.status === 401 || meError?.status === 403) {
            clearToken();
            clearDesktopAccount();
            if (raw) {
              try {
                const saved = JSON.parse(raw) as Session;
                if (saved.userId) localStorage.removeItem("greenblox-session");
              } catch {
                localStorage.removeItem("greenblox-session");
              }
            }
          } else if (!cancelled && raw) {
            try {
              const saved = JSON.parse(raw) as Session;
              if (saved.userId) {
                setSession(saved);
                setReady(true);
                return;
              }
            } catch {
              // Fall through to normal local/guest handling.
            }
          } else if (!cancelled) {
            setReady(true);
            return;
          }
        }
        // No valid backend session. A local-only session (guest profile) is
        // fine — but a saved session that CLAIMS a userId without a working
        // token must NOT become a "half-authenticated" launcher. That state
        // broke multiplayer (every launch posted 401) and looked logged-in
        // while every social API call failed. Clean it up: go to login.
        if (!cancelled && raw) {
          const saved = JSON.parse(raw) as Session;
          if (saved.userId) {
            localStorage.removeItem("greenblox-session");
            clearToken();
            clearDesktopAccount();
          } else {
            const localOnly: Session = { name: saved.name, email: saved.email };
            setSession(localOnly);
          }
        }
        if (!cancelled) setReady(true);
      } catch {
        if (!cancelled) setReady(true);
      }
    };
    boot();
    return () => {
      cancelled = true;
    };
  }, []);

  useEffect(() => {
    if (session) persistDesktopAccount(session, getToken());
  }, [session]);

  // Social + chat hooks — active only when logged in with a real backend account.
  const socialEnabled = Boolean(session?.userId);
  const social = useSocial(socialEnabled, Boolean(activeGame));
  const chat = useChat(socialEnabled);
  const notifications = useNotifications(socialEnabled);

  // Синхронизация баланса GBX с админ-панелью: периодически обновляем сессию
  // через /api/social, чтобы начисленный админом баланс появлялся в лаунчере
  // без повторного входа. Плюс обновление при возврате фокуса в окно — админ
  // меняет баланс в другой вкладке.
  useEffect(() => {
    if (!socialEnabled) return;
    let cancelled = false;
    const refreshBalance = async () => {
      try {
        const me = await socialApi.me();
        if (cancelled) return;
        setSession((current) => {
          if (!current) return current;
          const next: Session = {
            ...current,
            role: me.role ?? current.role,
            status: me.status ?? current.status,
            balance: me.balance ?? current.balance,
            premium: me.premium ?? false,
            premiumStatus: me.premiumStatus ?? current.premiumStatus ?? null,
          };
          localStorage.setItem("greenblox-session", JSON.stringify(next));
          return next;
        });
      } catch {
        // Токен мог протухнуть — request() сам диспатчит AUTH_FAIL_EVENT,
        // который сбросит сессию и покажет логин. Здесь просто игнорируем.
      }
    };
    refreshBalance();
    const timer = window.setInterval(refreshBalance, 30000);
    const onFocus = () => refreshBalance();
    window.addEventListener("focus", onFocus);
    return () => {
      cancelled = true;
      window.clearInterval(timer);
      window.removeEventListener("focus", onFocus);
    };
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [socialEnabled]);

  useEffect(() => {
    if (!session) return;
    let cancelled = false;
    const controller = new AbortController();
    const timeout = window.setTimeout(() => controller.abort(), 60_000);
    setStudioCatalogLoading(true);
    setStudioCatalogError(null);
    setDiscoveryIds([]);

    void fetchStudioProjects(controller.signal, (projects, isFirstPage) => {
      if (cancelled) return;
      setStudioProjects((current) => {
        const merged = new Map<number, StudioProjectSummary>();
        if (!isFirstPage) {
          for (const project of current) merged.set(project.id, project);
        }
        for (const project of projects) merged.set(project.id, project);
        return [...merged.values()];
      });
    })
      .catch((error: unknown) => {
        if (cancelled) return;
        const message = error instanceof Error ? error.message : "Не удалось загрузить карты из Studio.";
        console.error("[GreenBlox] Studio map catalog could not be loaded:", error);
        setStudioCatalogError(message);
      })
      .finally(() => {
        window.clearTimeout(timeout);
        if (!cancelled) setStudioCatalogLoading(false);
      });

    void fetchDiscoveryIds(controller.signal)
      .then((ids) => {
        if (!cancelled) setDiscoveryIds(ids);
      })
      .catch((error: unknown) => {
        if (!cancelled) console.warn("[GreenBlox] Studio discovery ranking unavailable:", error);
      });

    return () => {
      cancelled = true;
      window.clearTimeout(timeout);
      controller.abort();
    };
  }, [session?.userId, session?.email, studioCatalogRetry]);

  async function login(name: string, email: string, password: string, birthDate?: string, gender?: string): Promise<void> {
    const data = await socialApi.auth(email, password, name, birthDate, gender);
    const next: Session = {
      name: data.user.name,
      email: data.user.email,
      userId: data.user.id,
      avatarColor: data.user.avatarColor,
      role: data.user.role,
      status: data.user.status,
      balance: data.user.balance,
      premium: data.user.premium ?? false,
      premiumStatus: data.user.premiumStatus ?? null,
      handle: `@${data.user.name.toLowerCase().replace(/\s+/g, "_")}`,
      bio: "Геймер и исследователь миров GreenBlox 🚀",
      coverStyle: "emerald",
      statusQuote: "В сети и готов играть",
    };
    setSession(next);
    localStorage.setItem("greenblox-session", JSON.stringify(next));
  }

  function logout() {
    clearToken();
    clearDesktopAccount();
    setSession(null);
    localStorage.removeItem("greenblox-session");
  }

  function updateProfile(updated: Partial<Session>) {
    setSession((current) => {
      if (!current) return current;
      const next = { ...current, ...updated };
      localStorage.setItem("greenblox-session", JSON.stringify(next));
      // Публичные поля профиля (био, handle, статус-квота, цвет аватара)
      // синхронизируем на сервер — друзья видят их на странице профиля.
      if (
        socialEnabled &&
        (updated.bio !== undefined ||
          updated.handle !== undefined ||
          updated.statusQuote !== undefined ||
          updated.avatarColor !== undefined)
      ) {
        socialApi
          .updatePublicProfile({
            bio: updated.bio ?? current.bio,
            handle: updated.handle ?? current.handle,
            statusQuote: updated.statusQuote ?? current.statusQuote,
            avatarColor: updated.avatarColor ?? current.avatarColor,
          })
          .catch(() => {});
      }
      return next;
    });
  }

  // Every launch is online: creates a joinable session (Roblox-style place) —
  // but ONLY when the player has a real backend account. Multiplayer endpoints
  // (/api/sessions, sync) require an auth token; a local-only session (user
  // hasn't logged in yet) has no userId/token, so forcing multiplayer there
  // makes every game fail with 401 and the player can't play at all.
  const handlePlayGame = useCallback(
    (game: Game) => {
      const online = Boolean(session?.userId);
      const project = studioProjects.find((p) => `studio-${p.id}` === game.id);
      if (!window.greenbloxDesktop?.launchNativeProject) {
        setClientInstallPrompt({
          title: game.title,
          placeId: project?.id != null ? String(project.id) : `catalog:${game.id}`,
          apiBase: getStudioApiBaseUrl(),
        });
        return;
      }
      if (project) {
        setMapLoading({ title: game.title, image: project.thumbnail, status: "Загрузка мира..." });
        void fetchStudioProject(String(project.id), project.placeRevision)
          .then((fullProject) => {
            if (!fullProject) throw new Error("Карта больше не найдена на сервере.");
            const converted = studioProjectToWorld(fullProject);
            setActiveGame({
              game: studioProjectToGame(fullProject),
              world: converted.world,
              settings: converted.settings,
              nativeProject: fullProject,
              subtitle: fullProject.author ?? "GreenBlox Studio",
              colors: session?.colors,
              placeId: String(project.id),
              placeRevision: projectRevision(fullProject),
              multiplayer: online,
              voiceEnabled: fullProject.multiplayerConfig?.voiceEnabled !== false,
            });
          })
          .catch((error: unknown) => {
            const details = error instanceof Error ? error.message : "неизвестная ошибка";
            console.error("[GreenBlox] Studio map launch failed:", error);
            setActiveGame({
              game,
              placeId: String(project.id),
              multiplayer: online,
              unavailableMessage: `Не удалось загрузить карту: ${details}`,
            });
          })
          .finally(() => setMapLoading(null));
        return;
      }
      const world = buildObby();
      setActiveGame({
        game,
        world,
        nativeProject: nativeProjectFromWorld(game.title, world),
        colors: session?.colors,
        placeId: `catalog:${game.id}`,
        multiplayer: online,
      });
    },
    [studioProjects, session?.colors, session?.userId]
  );

  /** Запустить студийный проект по id (карта из профиля другого игрока).
   *  Проект может отсутствовать в локальном списке лаунчера (создан на
   *  другой машине/после загрузки списка) — догружаем его с сервера и
   *  конвертируем в мир движка. Так другие игроки могут играть в чужие
   *  карты прямо из профиля создателя. */
  const handlePlayStudioProject = useCallback(
    (projectId: number, title: string, subtitle?: string) => {
      if (!window.greenbloxDesktop?.launchNativeProject) {
        setClientInstallPrompt({
          title: title || "GreenBlox Studio Project",
          placeId: String(projectId),
          apiBase: getStudioApiBaseUrl(),
        });
        return;
      }
      const fallbackGame: Game = {
        id: `studio-${projectId}`,
        title: title || "GreenBlox Studio Project",
        creator: subtitle || "GreenBlox Studio",
        image: "https://images.unsplash.com/photo-1618005182384-a83a8bd57fbe?w=800&auto=format&fit=crop",
        category: "Студия",
        description: "Эксперимент, созданный в GreenBlox Studio.",
        tags: ["Студия", "Кастом"],
        updated: "1.0.0",
      };
      setMapLoading({ title: fallbackGame.title, status: "Загрузка мира..." });
      fetchStudioProject(String(projectId))
        .then((project) => {
          if (!project) throw new Error(`Карта проекта ${projectId} не найдена на сервере.`);
          const converted = studioProjectToWorld(project);
          setActiveGame({
            game: studioProjectToGame(project),
            world: converted.world,
            settings: converted.settings,
            nativeProject: project,
            subtitle: subtitle || project.author || "GreenBlox Studio",
            colors: session?.colors,
            placeId: String(projectId),
            placeRevision: projectRevision(project),
            multiplayer: Boolean(session?.userId),
            voiceEnabled: project.multiplayerConfig?.voiceEnabled !== false,
          });
        })
        .catch((error: unknown) => {
          const details = error instanceof Error ? error.message : "неизвестная ошибка";
          console.error("[GreenBlox] creator map launch failed:", error);
          setActiveGame({
            game: fallbackGame,
            placeId: String(projectId),
            multiplayer: Boolean(session?.userId),
            unavailableMessage: `Не удалось загрузить карту: ${details}`,
          });
        })
        .finally(() => setMapLoading(null));
    },
    [session?.colors, session?.userId]
  );

  /** Join a live session by 6-char code (from friend list / enter-code dialog). */
  const handleJoinByCode = useCallback((code: string) => {
    if (!window.greenbloxDesktop?.launchNativeProject) {
      setClientInstallPrompt({
        title: `Сессия ${code}`,
        apiBase: getStudioApiBaseUrl(),
      });
      return;
    }
    setMapLoading({ title: `Сессия ${code}`, status: "Подключение к серверу..." });
    const showUnavailable = (message: string, title?: string, creator?: string) => {
      setMapLoading(null);
      setActiveGame({
        game: sessionPlaceholderGame(code, title, creator),
        placeId: `catalog:join:${code}`,
        multiplayer: false,
        joinCode: code,
        unavailableMessage: message,
      });
    };

    void (async () => {
      try {
        const info = await socialApi.getSessionInfo(code);
        if (!info) {
          showUnavailable("Сессия не найдена. Попросите друга запустить игру и прислать новый код.");
          return;
        }

        setMapLoading({
          title: info.placeTitle || `Сессия ${code}`,
          status: "Загрузка мира...",
        });
        const placeId = info.placeId || "";
        if (placeId.startsWith("catalog:")) {
          const catalogId = placeId.slice("catalog:".length);
          const game = games.find((item) => item.id === catalogId) ??
            sessionPlaceholderGame(code, info.placeTitle, info.hostName);
          const world = buildObby();
          setActiveGame({
            game,
            world,
            nativeProject: nativeProjectFromWorld(game.title, world),
            subtitle: info.hostName,
            colors: session?.colors,
            placeId,
            multiplayer: false,
            joinCode: code,
          });
          setMapLoading(null);
          return;
        }

        if (!/^\d+$/.test(placeId)) {
          showUnavailable("Сервер не сообщил, какую сцену нужно открыть.", info.placeTitle, info.hostName);
          return;
        }

        const project = await fetchStudioProject(placeId, info.placeRevision);
        if (!project) {
          showUnavailable(`Сцена проекта ${placeId} не найдена на сервере.`, info.placeTitle, info.hostName);
          return;
        }

        const converted = studioProjectToWorld(project);
        setActiveGame({
          game: studioProjectToGame(project),
          world: converted.world,
          settings: converted.settings,
          nativeProject: project,
          subtitle: project.author ?? info.hostName,
          colors: session?.colors,
          placeId,
          placeRevision: info.placeRevision ?? projectRevision(project),
          multiplayer: false,
          joinCode: code,
          voiceEnabled: project.multiplayerConfig?.voiceEnabled !== false,
        });
        setMapLoading(null);
      } catch (error) {
        const details = error instanceof Error ? error.message : "неизвестная ошибка";
        showUnavailable(`Не удалось загрузить сцену: ${details}`);
      }
    })();
  }, [session?.colors]);

  useEffect(() => {
    const unsubscribe = window.greenbloxDesktop?.onGameLaunchRequest?.((request) => {
      setGameLaunchRequest(request);
    });
    return () => unsubscribe?.();
  }, []);

  useEffect(() => {
    if (!ready || !session || !gameLaunchRequest) return;
    const request = gameLaunchRequest;
    setGameLaunchRequest(null);
    if (request.apiBase) setApiBase(request.apiBase);
    if (/^\d{1,20}$/.test(request.placeId)) {
      handlePlayStudioProject(Number(request.placeId), "GreenBlox Studio Project");
      return;
    }
    if (request.placeId.startsWith("catalog:")) {
      const gameId = request.placeId.slice("catalog:".length);
      const game = [...games, ...studioGames].find((item) => item.id === gameId);
      if (game) {
        handlePlayGame(game);
      } else {
        setClientInstallPrompt({
          title: "GreenBlox",
          apiBase: getStudioApiBaseUrl(),
        });
      }
    }
  }, [gameLaunchRequest, handlePlayGame, handlePlayStudioProject, ready, session, studioGames]);

  const openStudio = useCallback(() => {
    // Pass the GreenBlox auth token to Studio so it can link the same account.
    // Studio and launcher are different origins (:3001 vs :5173), so we can't
    // share localStorage directly — the token travels via the URL AND via a
    // postMessage (the named window "greenblox-studio" is reused if already
    // open, so the URL ?token= effect with [] deps would never re-run).
    // Studio живёт на выбранном сервере (у друга — Radmin-адрес хоста, у
    // владельца — localhost). Берём адрес из общего резолвера, а НЕ из
    // window.location.hostname: в десктоп-сборке страница отдаётся локальным
    // static-сервером на 127.0.0.1, поэтому hostname указывал бы на ПК самого
    // игрока — студия открывалась бы «у себя», а не у хоста (и всё, что она
    // грузит с чужого origin, ломалось бы CORS-ом).
    const base = getStudioApiBaseUrl();
    const token = getToken();
    const studioUrl = token ? `${base}?token=${encodeURIComponent(token)}` : base;
    // Вместе с токеном передаём и кастомные цвета персонажа (R6, 7 частей):
    // Play-режим студии рисует аватара в тех же цветах, что и лаунчер.
    const avatarColors = session?.colors ? avatarColorsToHex(session.colors) : undefined;

    // Десктоп-клиент: открываем студию отдельным окном Electron. В собранном
    // exe `window.open` уходит во внешний браузер (setWindowOpenHandler), а
    // студии нужен свой BrowserWindow, который принимает postMessage-канал.
    const desktop = window.greenbloxDesktop;
    if (desktop?.openStudio) {
      void desktop.openStudio(studioUrl, avatarColors);
      return;
    }

    // Веб-сборка: прежний путь через window.open.
    // NOTE: без `noopener` — намеренно. Студия читает `window.opener` как
    // обратный канал (вход прямо в студии синхронизируется в лаунчер).
    // Именованное окно "greenblox-studio" переиспользует открытую вкладку,
    // поэтому postMessage-канал работает даже при повторном клике.
    const studio = window.open(studioUrl, "greenblox-studio");
    if (token && studio) {
      try {
        studio.postMessage(
          {
            source: "greenblox-launcher",
            type: "gb-token",
            token,
            avatarColors,
          },
          base
        );
      } catch {
        /* окно ещё грузится — URL-канал доставит токен */
      }
    }
  }, [session?.colors]);

  /** Переподключиться к другому серверу: Bootstrap показывает экран
   *  подключения заново (в вебе колбэка нет — просто ничего не делаем). */
  const changeServer = useCallback(() => {
    window.__gbReconnect?.();
  }, []);

  const launchNativeProject = useCallback(async (
    project: NativeEngineProject,
    playerColors?: AvatarColors,
    launchOptions: NativeLaunchOptions = {},
  ) => {
    const launch = window.greenbloxDesktop?.launchNativeProject;
    if (!launch) {
      return { ok: false, error: "Нативный движок доступен только в установленном приложении GreenBlox." };
    }
    if (activeGame?.game.image) {
      localStorage.setItem(GAME_INVITE_IMAGE_STORAGE_KEY, activeGame.game.image);
    } else {
      localStorage.removeItem(GAME_INVITE_IMAGE_STORAGE_KEY);
    }
    const sceneData = project.sceneData as Record<string, unknown>;
    const rawEnvironment = sceneData.environment;
    const environment = rawEnvironment && typeof rawEnvironment === "object" && !Array.isArray(rawEnvironment)
      ? rawEnvironment as Record<string, unknown>
      : {};
    let equippedItems: CatalogItem[] = [];
    let warning = "";
    const authToken = getToken();
    if (authToken) {
      try {
        equippedItems = (await socialApi.getCatalog({ scope: "inventory", me: true }))
          .filter((item) => item.equipped);
      } catch (error) {
        warning = error instanceof Error
          ? `Не удалось загрузить экипировку: ${error.message}. Запускаем базовый аватар.`
          : "Не удалось загрузить экипировку. Запускаем базовый аватар.";
      }
    }

    const settings = getSettings();
    const nativeProject: NativeEngineProject = {
      ...project,
      sceneData: {
        ...sceneData,
        environment: {
          ...environment,
          ...(playerColors ? { playerColors: avatarColorsToHex(playerColors) } : {}),
          playerEquipment: {
            version: 1,
            items: equippedItems.map(({ id, type, data }) => ({ id, type, data })),
          },
        },
      },
    };
    const result = await launch(nativeProject, getStudioApiBaseUrl(), {
      ...launchOptions,
      authToken: authToken ?? undefined,
      quality: settings.quality,
      shadows: settings.shadows,
      nativeSettings: {
        fpsLimit: settings.fpsLimit,
        vsync: settings.vsync,
        antiAliasing: settings.antiAliasing,
        fpsCounter: settings.fpsCounter,
        displayMode: settings.displayMode,
        fieldOfView: settings.fieldOfView,
        bloom: settings.bloom,
        ambientOcclusion: settings.ambientOcclusion,
        brightness: settings.brightness,
        particleEffects: settings.particleEffects,
      },
    });
    return result.ok && warning ? { ...result, warning } : result;
  }, [activeGame?.game.image]);

  // Глобальный сброс авторизации: любой API-вызов получил 401 (токен протух
  // на сервере, БД пересоздана и т.п.). request() уже стёр токен — здесь
  // чисто сбрасываем сессию, закрываем активную игру и показываем логин.
  useEffect(() => {
    const onAuthFail = () => {
      setActiveGame(null);
      setSession(null);
      localStorage.removeItem("greenblox-session");
      clearDesktopAccount();
    };
    window.addEventListener(AUTH_FAIL_EVENT, onAuthFail);
    return () => window.removeEventListener(AUTH_FAIL_EVENT, onAuthFail);
  }, []);

  // Приём обратного канала из студии: если пользователь вошёл прямо в студии
  // (без лаунчера), студия шлёт нам токен + аккаунт. Сохраняем единый вход
  // и сразу подхватываем тот же аккаунт в лаунчере (Roblox-подобная привязка
  // в обе стороны).
  useEffect(() => {
    const applyStudioAccount = (payload: { token: string; name?: string; email?: string }) => {
      setToken(payload.token);
      socialApi
        .me()
        .then((me) => {
          // Сохраняем поля текущей сессии (bio/handle/cover), если они уже
          // были, а имя/цвет/email обновляем из студии.
          setSession((current) => {
            const next: Session = {
              ...(current ?? {}),
              name: payload.name || me.name,
              email: payload.email || me.email,
              userId: me.id,
              avatarColor: me.avatarColor,
            };
            localStorage.setItem("greenblox-session", JSON.stringify(next));
            return next;
          });
          return null;
        })
        .catch(() => {
          // Токен из студии невалиден — игнорируем, остаёмся на текущей сессии.
        });
    };

    // Веб-сборка: студия — отдельная вкладка, шлёт сообщение напрямую.
    const studioOrigin = getStudioApiBaseUrl();
    const onStudioMessage = (e: MessageEvent) => {
      if (e.origin !== studioOrigin) return;
      const data = e.data;
      if (!data || data.source !== "greenblox-studio") return;
      if (data.type !== "gb-account-sync" || typeof data.token !== "string") return;
      applyStudioAccount(data);
    };
    window.addEventListener("message", onStudioMessage);

    // Десктоп-сборка: у окна студии нет window.opener, поэтому сообщение
    // приходит через мост (main релеит его из studioPreload.cjs).
    const unsubscribeDesktop = window.greenbloxDesktop?.onStudioSync?.((payload) =>
      applyStudioAccount(payload)
    );

    return () => {
      window.removeEventListener("message", onStudioMessage);
      unsubscribeDesktop?.();
    };
  }, []);

  if (!ready) {
    return <div className="min-h-screen bg-[#050805]" />;
  }

  if (!session) {
    return <LoginScreen onLogin={login} />;
  }

  if (mapLoading) {
    return <GreenBloxLoadingScreen {...mapLoading} />;
  }

  if (activeGame) {
    if (window.greenbloxDesktop?.launchNativeProject) {
      const nativeProject = activeGame.nativeProject ??
        (activeGame.world
          ? nativeProjectFromWorld(activeGame.game.title, activeGame.world, activeGame.settings)
          : null);
      return (
        <NativeGameLaunchScreen
          title={activeGame.game.title}
          project={nativeProject}
          colors={activeGame.colors}
          placeId={activeGame.placeId}
          placeRevision={activeGame.placeRevision}
          joinCode={activeGame.joinCode}
          multiplayer={activeGame.multiplayer}
          voiceEnabled={activeGame.voiceEnabled}
          onLaunch={launchNativeProject}
          onExit={() => setActiveGame(null)}
          unavailableMessage={activeGame.unavailableMessage}
        />
      );
    }
    return (
      <main className="min-h-screen bg-[#080b09]">
        <InstallClientDialog
          prompt={{
            title: activeGame.game.title,
            placeId: activeGame.placeId,
            apiBase: getStudioApiBaseUrl(),
          }}
          onClose={() => setActiveGame(null)}
        />
      </main>
    );
  }

  return (
    <>
    <Launcher
      userName={session.name}
      userEmail={session.email}
      userHandle={session.handle}
      userBio={session.bio}
      userAvatarColor={session.avatarColor}
      userCoverStyle={session.coverStyle}
      userStatusQuote={session.statusQuote}
      userRole={session.role}
      userBalance={session.balance}
      userPremium={session.premium}
      userPremiumStatus={session.premiumStatus}
      colors={session?.colors}
      studioGames={studioGames}
      studioCatalogLoading={studioCatalogLoading}
      studioCatalogError={studioCatalogError}
      onRetryStudioCatalog={() => setStudioCatalogRetry((attempt) => attempt + 1)}
      social={socialEnabled ? social : undefined}
      chat={chat}
      notifications={socialEnabled ? notifications : undefined}
      myUserId={session.userId ?? null}
      onJoinByCode={(code) => handleJoinByCode(code)}
      onUpdateProfile={updateProfile}
      onLogout={logout}
      onPlayGame={handlePlayGame}
      onPlayMultiplayer={handlePlayGame}
      onOpenStudio={openStudio}
      onChangeServer={changeServer}
      onPlayCreatorProject={(project) => handlePlayStudioProject(project.id, project.title)}
    />
    {clientInstallPrompt && (
      <InstallClientDialog
        prompt={clientInstallPrompt}
        onClose={() => setClientInstallPrompt(null)}
      />
    )}
    </>
  );
}
