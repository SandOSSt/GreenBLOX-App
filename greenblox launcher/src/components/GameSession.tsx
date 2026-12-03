import { useCallback, useEffect, useMemo, useRef, useState, type PointerEvent as ReactPointerEvent } from "react";
import { AvatarColors, avatarColorsToHex, DEFAULT_AVATAR } from "../game/Avatar";
import { RobloxEngine, SceneSettings } from "../game/RobloxEngine";
import { BuiltWorld } from "../game/WorldBuilder";
import { GameStats } from "../game/types";
import "../game/imports";
import { socialApi, type RemotePlayer, type SessionInfo, type SessionChatMessage, type CatalogItem, type RemoteEquippedItem } from "../social/api";
import { GameMenu, type GameMenuSettings, type MenuPlayer, type MenuTabId } from "./GameMenu";
import { useGameText } from "../i18n/game";
import { DEFAULT_MENU_SETTINGS, menuSettingsFromLauncher, type GraphicsMode } from "./game-menu/types";
import { buildExplorer, type ExplorerNode } from "./ExplorerPanel";
import { ChatIcon, GreenBloxLogoIcon } from "./InGameChrome";
import { InGameChat } from "./InGameChat";
import { Leaderboard } from "./hud/Leaderboard";
import {
  getLoaded,
  ImportInstance,
  ImportLanguage,
  loadImport,
  subscribe as subscribeImports,
  unloadImport,
} from "../game/imports";
import { useSettings } from "../settings";
import { useVoiceChat } from "../social/useVoiceChat";
import type { StudioProject } from "../game/studioConverter";
import { games } from "../data";

export type GameSessionPayload = {
  coins: number;
  deaths: number;
  time: number;
  stage: number;
  won: boolean;
};

type GameSessionProps = {
  title: string;
  subtitle?: string;
  world?: BuiltWorld;
  nativeProject?: StudioProject;
  onLaunchNative?: (
    project: StudioProject,
    colors?: AvatarColors,
    equippedItems?: CatalogItem[],
  ) => Promise<{ ok: boolean; error?: string }>;
  settings?: SceneSettings;
  colors?: AvatarColors;
  /** Stable place identifier: numeric studio project id or "catalog:<slug>". */
  placeId?: string;
  placeRevision?: string;
  /** Join an existing live session by 6-char code. */
  joinCode?: string;
  /** When true, create/join a multiplayer session for this place (host). */
  multiplayer?: boolean;
  /** Creator setting for this place: false hides and disables voice chat. */
  voiceEnabled?: boolean;
  /** Current user id — used to avoid rendering our own avatar as a remote player. */
  myUserId?: number | null;
  /** Called when the player changes their avatar inside the session. */
  onAvatarChange?: (colors: AvatarColors) => void;
  /** Master volume (0..100) from launcher settings; applied to in-game SFX. */
  soundVolume?: number;
  /** Whether launcher sound effects are enabled; gates in-game SFX. */
  soundFxEnabled?: boolean;
  /** Стартовый пресет графики из настроек лаунчера (вкладка «Графика»).
   *  Пустое значение = дефолт Esc-меню. */
  graphicsPreset?: { mode: GraphicsMode; shadows: boolean };
  onExit: () => void;
  onSessionEnd?: (outcome: GameSessionPayload) => void;
};

function WinScreen({ stats, onRestart, onExit }: { stats: GameStats; onRestart: () => void; onExit: () => void }) {
  const m = Math.floor(stats.time / 60);
  const s = Math.floor(stats.time % 60);
  return (
    <div className="absolute inset-0 z-50 flex items-center justify-center bg-black/60 backdrop-blur-lg">
      <div className="w-[400px] max-w-[92vw] rounded-[28px] bg-[#121212]/95 p-7 text-center shadow-2xl border border-[#2a2a2a]">
        <div className="mb-3 text-5xl">🏆</div>
        <div className="text-[30px] font-black text-yellow-300">Победа!</div>
        <div className="mt-1 text-[13px] text-[#999]">Ты прошёл {stats.totalStages} этапов</div>
        <div className="mt-5 grid grid-cols-3 gap-2">
          <div className="rounded-2xl bg-white/5 p-3 border border-white/8">
            <div className="text-[20px] font-black text-yellow-300">{stats.coins}</div>
            <div className="mt-0.5 text-[10px] uppercase tracking-wide text-white/40 font-bold">Монет</div>
          </div>
          <div className="rounded-2xl bg-white/5 p-3 border border-white/8">
            <div className="text-[20px] font-black text-white">{m}:{s.toString().padStart(2, "0")}</div>
            <div className="mt-0.5 text-[10px] uppercase tracking-wide text-white/40 font-bold">Время</div>
          </div>
          <div className="rounded-2xl bg-white/5 p-3 border border-white/8">
            <div className="text-[20px] font-black text-rose-300">{stats.deaths}</div>
            <div className="mt-0.5 text-[10px] uppercase tracking-wide text-white/40 font-bold">Смертей</div>
          </div>
        </div>
        <div className="mt-5 flex gap-2">
          <button
            type="button"
            onClick={onRestart}
            className="flex-1 rounded-full bg-[#1ed760] py-3 text-[14px] font-extrabold text-[#05210e] hover:bg-[#2ae06c]"
          >
            Играть снова
          </button>
          <button
            type="button"
            onClick={onExit}
            className="flex-1 rounded-full bg-white/8 py-3 text-[14px] font-extrabold text-white hover:bg-white/15"
          >
            В лаунчер
          </button>
        </div>
      </div>
    </div>
  );
}

function Toast({ msg, tone, onOpenLog }: {
  msg: string | null;
  tone: "success" | "error";
  onOpenLog?: () => void;
}) {
  if (!msg) return null;
  const isError = tone === "error";
  return (
    <div className="pointer-events-none absolute left-1/2 top-[86px] z-30 -translate-x-1/2">
      <div className={`pointer-events-auto flex max-w-[90vw] items-center gap-3 rounded-2xl border px-5 py-2 text-[13px] font-bold shadow-xl ${isError ? "bg-rose-500/95 text-white border-rose-300/50" : "bg-[#1ed760]/95 text-[#05210e] border-[#2ae06c]/40"}`}>
        <span className="min-w-0 break-words">{msg}</span>
        {onOpenLog && (
          <button
            type="button"
            className="shrink-0 rounded-full bg-black/10 px-3 py-1 text-[12px] font-extrabold hover:bg-black/20"
            onClick={onOpenLog}
          >
            Открыть журнал
          </button>
        )}
      </div>
    </div>
  );
}

export default function GameSession({ title, subtitle, world, nativeProject, onLaunchNative, settings, colors, placeId, placeRevision, joinCode, multiplayer, voiceEnabled = true, myUserId, onAvatarChange, soundVolume, soundFxEnabled, graphicsPreset, onExit, onSessionEnd }: GameSessionProps) {
  const gameText = useGameText();
  const gameImage = nativeProject?.thumbnail ?? games.find((game) => game.title === title)?.image;
  const containerRef = useRef<HTMLDivElement>(null);
  const engineRef = useRef<RobloxEngine | null>(null);
  const [stats, setStats] = useState<GameStats | null>(null);
  const [won, setWon] = useState(false);
  const [toast, setToast] = useState<string | null>(null);
  const [toastTone, setToastTone] = useState<"success" | "error">("success");
  const [toastLogName, setToastLogName] = useState<string | null>(null);
  const [showMenu, setShowMenu] = useState(false);
  const [showChat, setShowChat] = useState(false);
  const [launchingNative, setLaunchingNative] = useState(false);
  const [menuTab, setMenuTab] = useState<MenuTabId>("people");
  const [muted, setMuted] = useState(false);
  // Проп читается ТОЛЬКО на первом рендере (ленивый инициализатор): смена
  // настроек лаунчера не должна перезаписывать то, что игрок уже настроил в игре.
  const [menuSettings, setMenuSettings] = useState<GameMenuSettings>(() =>
    graphicsPreset
      ? menuSettingsFromLauncher(graphicsPreset.mode, graphicsPreset.shadows)
      : DEFAULT_MENU_SETTINGS
  );
  const [explorerRoot, setExplorerRoot] = useState<ExplorerNode | null>(null);
  /** Latest roster from sync — applied to React state at most every 500ms so
   *  the 20 Hz sync loop doesn't re-render the whole component 20×/sec. */
  const playersRef = useRef<RemotePlayer[]>([]);
  const lastSessionInfoAtRef = useRef(0);
  /** Last serialized avatar colors actually sent to the server — sync sends
   *  colors only when they change (server preserves the last sent look). */
  const lastSentColorsRef = useRef("");
  const [avatarColors, setAvatarColors] = useState<AvatarColors>(colors ?? DEFAULT_AVATAR);
  /** Надетые предметы каталога (шапка/лицо/рубашка/... ) — загружаются один раз
   *  и применяются к аватару в игре, чтобы внешний вид сохранялся между сессиями. */
  const [equippedItems, setEquippedItems] = useState<CatalogItem[]>([]);
  const [equippedItemsLoaded, setEquippedItemsLoaded] = useState(false);
  const [loadedImports, setLoadedImports] = useState<ImportInstance[]>([]);
  const [sessionInfo, setSessionInfo] = useState<SessionInfo | null>(null);
  const [sessionChat, setSessionChat] = useState<SessionChatMessage[]>([]);
  const { settings: launcherSettings, set: launcherSettingsSet } = useSettings();
  const voiceChat = useVoiceChat({
    enabled:
      Boolean(voiceEnabled) &&
      Boolean(sessionInfo) &&
      launcherSettings.voiceChatEnabled &&
      launcherSettings.microphoneEnabled &&
      launcherSettings.micVolume > 0,
    sessionId: sessionInfo?.id ?? null,
    myUserId: myUserId ?? null,
    peerIds: sessionInfo?.players.map((player) => player.userId) ?? [],
    micEnabled: launcherSettings.microphoneEnabled,
    micVolume: launcherSettings.micVolume,
    voiceVolume: launcherSettings.voiceVolume,
    voiceActivation: launcherSettings.voiceActivation,
    noiseSuppression: launcherSettings.noiseSuppression,
    echoCancellation: launcherSettings.echoCancellation,
  });
  useEffect(() => {
    if (voiceChat.error) setToast(voiceChat.error);
  }, [voiceChat.error]);
  const [chatDraft, setChatDraft] = useState("");
  const [touchControlsEnabled, setTouchControlsEnabled] = useState(false);
  const [touchStickOffset, setTouchStickOffset] = useState({ x: 0, y: 0 });
  const [touchStickOrigin, setTouchStickOrigin] = useState<{ x: number; y: number } | null>(null);
  const touchStickPointerRef = useRef<number | null>(null);
  const touchStickOriginRef = useRef({ x: 0, y: 0 });
  const cameraPointerRef = useRef<number | null>(null);
  const cameraPointerPositionRef = useRef({ x: 0, y: 0 });
  const toastTimerRef = useRef(0);
  const sessionRef = useRef<SessionInfo | null>(null);
  const joinCodeRef = useRef(joinCode ?? null);
  joinCodeRef.current = joinCode ?? null;
  const myUserIdRef = useRef(myUserId);
  myUserIdRef.current = myUserId;
  /** True while the multiplayer effect is mounted. React 19 StrictMode double-
   *  mounts effects in dev (mount → unmount → mount): the dead first run must
   *  NEVER tear the session down, because the second run reuses the SAME
   *  session (createSession is idempotent, joinSession re-adds us). Leaving
   *  from the dead run would delete the host's session / drop the guest from
   *  the roster → syncFull returns [] → "сессия закрыта" bounce, and friends
   *  see "online" instead of "in_game". */
  const multiplayerMountedRef = useRef(false);
  const onSessionEndRef = useRef(onSessionEnd);
  onSessionEndRef.current = onSessionEnd;
  /** Latest handleExit — the window keydown effect mounts once (empty deps), so
   *  it must not close over a stale handleExit declared further down. */
  const handleExitRef = useRef<() => void>(() => {});
  /** Защита от двойного вызова onSessionEnd (победа → exit/WinScreen). */
  const sessionEndedRef = useRef(false);
  /** Детект «мёртвой сессии» срабатывает на каждом sync-тике (20 Гц). Без
   *  гарда тост «Хост покинул игру» мигал бы ~32 раза за 1.6 с до возврата. */
  const deathDetectedRef = useRef(false);
  const reportEnd = useCallback((e: RobloxEngine, wonFlag: boolean) => {
    if (sessionEndedRef.current) return;
    sessionEndedRef.current = true;
    onSessionEndRef.current?.({
      coins: e.coins,
      deaths: e.deaths,
      time: e.elapsed,
      stage: e.stage,
      won: wonFlag,
    });
  }, []);

  const onAvatarChangeRef = useRef(onAvatarChange);
  onAvatarChangeRef.current = onAvatarChange;
  /** Latest custom avatar colors, read by the sync loop without restarting it. */
  const avatarColorsRef = useRef<AvatarColors>(colors ?? DEFAULT_AVATAR);
  avatarColorsRef.current = avatarColors;
  /** Latest worn catalog items, read by the sync loop without restarting it. */
  const equippedItemsRef = useRef<CatalogItem[]>([]);
  equippedItemsRef.current = equippedItems;
  /** Serialized equipped-items change-signature actually sent to the server —
   *  the 20 Hz sync loop sends the worn items ONLY when they change (like
   *  colors), so the roster doesn't carry the item set on every 50 ms tick. */
  const lastSentEquippedRef = useRef("");

  const flash = useCallback((
    msg: string,
    duration = 1800,
    tone: "success" | "error" = "success",
    logName: string | null = null,
  ) => {
    setToast(msg);
    setToastTone(tone);
    setToastLogName(logName);
    clearTimeout(toastTimerRef.current);
    toastTimerRef.current = window.setTimeout(() => {
      setToast(null);
      setToastLogName(null);
    }, duration);
  }, []);

  useEffect(() => window.greenbloxDesktop?.onNativeEngineExit?.((notice) => {
    if (notice.exitCode === 0 && !notice.signal) return;
    const reason = notice.signal
      ? `сигнал ${notice.signal}`
      : `код ${notice.exitCode ?? "неизвестен"}`;
    const logName = notice.logPath?.split(/[\\/]/).pop() ?? null;
    const diagnostic = logName ? " Открой журнал, чтобы увидеть детали." : " Журнал не сохранён.";
    flash(`Нативный движок завершился с ошибкой (${reason}).${diagnostic}`, 10000, "error", logName);
  }), [flash]);

  const openNativeLog = useCallback(async () => {
    if (!toastLogName) return;
    const openLog = window.greenbloxDesktop?.openNativeEngineLog;
    if (!openLog) {
      flash("Открытие журнала доступно только в приложении GreenBlox.", 2500, "error");
      return;
    }
    try {
      const result = await openLog(toastLogName);
      if (!result.ok) flash(result.error || "Не удалось открыть журнал диагностики.", 2500, "error");
    } catch (error) {
      flash(error instanceof Error ? error.message : "Не удалось открыть журнал диагностики.", 2500, "error");
    }
  }, [flash, toastLogName]);

  // Загружаем надетые предметы каталога один раз при входе в игру (когда есть
  // реальный аккаунт). Применяются к аватару движка отдельным эффектом ниже.
  useEffect(() => {
    let cancelled = false;
    setEquippedItemsLoaded(false);
    if (!myUserId) {
      setEquippedItems([]);
      setEquippedItemsLoaded(true);
      return () => {
        cancelled = true;
      };
    }
    socialApi
      .getCatalog({ scope: "inventory", me: true })
      .then((items) => {
        if (cancelled) return;
        setEquippedItems(items.filter((i) => i.equipped));
      })
      .catch((error: unknown) => {
        if (cancelled) return;
        setEquippedItems([]);
        flash(error instanceof Error
          ? `Не удалось загрузить экипировку: ${error.message}`
          : "Не удалось загрузить экипировку; будет использован базовый аватар.");
      })
      .finally(() => {
        if (!cancelled) setEquippedItemsLoaded(true);
      });
    return () => {
      cancelled = true;
    };
  }, [flash, myUserId]);

  const launchNative = useCallback(async () => {
    if (!nativeProject || !onLaunchNative || launchingNative || !equippedItemsLoaded) return;
    setLaunchingNative(true);
    try {
      const result = await onLaunchNative(nativeProject, avatarColors, equippedItems);
      flash(result.ok ? "Нативный движок запущен в отдельном окне" : result.error || "Не удалось запустить нативный движок");
    } catch (error) {
      flash(error instanceof Error ? error.message : "Не удалось запустить нативный движок");
    } finally {
      setLaunchingNative(false);
    }
  }, [avatarColors, equippedItems, equippedItemsLoaded, flash, launchingNative, nativeProject, onLaunchNative]);

  // Создаём движок ОДИН раз на сессию. Смена цвета аватара (avatarColors)
  // НЕ должна пересоздавать движок — иначе сбросятся позиция, стадия, монеты
  // и оборвётся мультиплеерный sync. Цвета применяются отдельным эффектом ниже.
  const engineDepsKey = useMemo(
    () => (world ? `world:${world.parts.length}:${world.spawnPos.toArray().join(",")}` : "obby") +
      (settings ? `:${settings.skyColor ?? ""}:${settings.voidLevel ?? ""}:${settings.waterLevel ?? ""}:${settings.waterColor ?? ""}` : ""),
    [world, settings]
  );
  useEffect(() => {
    if (!containerRef.current) return;
    const engine = new RobloxEngine(
      containerRef.current,
      {
        onStats: setStats,
        onCheckpoint: (stage) => flash(`✓ Этап ${stage} пройден`),
        onCoin: (coins) => flash(`Монет: ${coins}`),
        onDeath: () => flash("Персонаж возродится на контрольной точке"),
        onWin: () => {
          setWon(true);
          if (engineRef.current) reportEnd(engineRef.current, true);
        },
        onLocked: () => {},
        /** Колесо докрутили до упора → первое лицо (и обратно). Меню
         *  подхватывает режим, чтобы выпадающий список «Режим камеры» не
         *  расходился с тем, что игрок видит на экране. Функциональный
         *  setState гасит лишние рендеры и не даёт возникнуть петле
         *  «движок → стейт → эффект → движок». */
        onCameraModeChange: (cameraMode) =>
          setMenuSettings((prev) =>
            prev.cameraMode === cameraMode ? prev : { ...prev, cameraMode }
          ),
        /** «Авто» сам выбрал уровень — показываем его в слайдере «Качество
         *  графики». Обновление через функциональный setState и проверку
         *  равенства гасит лишние рендеры и, главное, не даёт возникнуть
         *  петле «движок → стейт → эффект → движок». */
        onAutoQuality: (level) =>
          setMenuSettings((prev) => (prev.quality === level ? prev : { ...prev, quality: level })),
      },
      colors ?? DEFAULT_AVATAR,
      world,
      settings
    );
    engineRef.current = engine;

    try {
      loadImport("Lua", engine);
    } catch {
      /* optional module */
    }
    setLoadedImports(getLoaded());
    setAvatarColors(colors ?? DEFAULT_AVATAR);
    return () => {
      clearTimeout(toastTimerRef.current);
      engine.dispose();
      engineRef.current = null;
    };
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [engineDepsKey]);

  useEffect(() => {
    const sync = () => setLoadedImports(getLoaded());
    sync();
    const unsubscribe = subscribeImports(sync);
    const timer = window.setInterval(sync, 400);
    return () => {
      unsubscribe();
      clearInterval(timer);
    };
  }, []);

  useEffect(() => {
    engineRef.current?.setAvatarColors(avatarColors);
    // Persist custom look so it survives leaving and re-entering a game.
    onAvatarChangeRef.current?.(avatarColors);
  }, [avatarColors]);

  // Применяем надетые предметы к аватару движка (сразу после загрузки и при
  // пересоздании движка при смене мира — engineDepsKey). setAvatarColors выше уже
  // пере-применяет currentAvatarItems, поэтому вызов здесь идемпотентен.
  useEffect(() => {
    engineRef.current?.setAvatarItems(equippedItems);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [equippedItems, engineDepsKey]);

  // Keep the engine in sync with every render lever the menu exposes.
  useEffect(() => {
    const engine = engineRef.current;
    if (!engine) return;
    engine.cameraSensitivity = menuSettings.sensitivity;
    engine.setGraphicsQuality(menuSettings.quality);
    engine.setShadowsEnabled(menuSettings.shadows);
    engine.setCloudsVisible(menuSettings.clouds);
    engine.setCameraMode(menuSettings.cameraMode);
    engine.setControlScheme(menuSettings.controlScheme);
    // Menu volume is 0..10; scale it by the launcher master volume (0..100) so
    // in-game SFX can never play louder than the launcher allows.
    engine.setSoundVolume(
      muted ? 0 : (menuSettings.volume / 10) * ((soundVolume ?? 80) / 100),
    );
  }, [menuSettings, muted, soundVolume]);

  // «Авто» включается/выключается ОТДЕЛЬНО от конкретного уровня: в авто
  // уровнем владеет движок, а значение из слайдера лишь запоминается
  // (pendingQuality). Эффект идёт после синка настроек выше — сначала
  // применяется запомненный уровень, затем включается/выключается авто-режим.
  useEffect(() => {
    engineRef.current?.setAutoQualityEnabled(menuSettings.graphicsMode === "auto");
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [menuSettings.graphicsMode, engineDepsKey]);

  // Fullscreen is a document concern, not an engine one: apply the toggle, then
  // keep the switch honest when the player uses F11 / the browser's own Esc.
  useEffect(() => {
    const wantFullscreen = menuSettings.fullscreen;
    const isFullscreen = Boolean(document.fullscreenElement);
    if (wantFullscreen && !isFullscreen) {
      void document.documentElement.requestFullscreen().catch(() => {});
    } else if (!wantFullscreen && isFullscreen) {
      void document.exitFullscreen().catch(() => {});
    }
  }, [menuSettings.fullscreen]);

  useEffect(() => {
    const onFullscreenChange = () => {
      const isFullscreen = Boolean(document.fullscreenElement);
      setMenuSettings((prev) =>
        prev.fullscreen === isFullscreen ? prev : { ...prev, fullscreen: isFullscreen }
      );
    };
    document.addEventListener("fullscreenchange", onFullscreenChange);
    return () => document.removeEventListener("fullscreenchange", onFullscreenChange);
  }, []);

  // Launcher SFX on/off. Volume is owned by the menu effect above, so these two
  // must not both write `sfx.volume` (the later one would win and ignore the
  // in-game slider).
  useEffect(() => {
    const engine = engineRef.current;
    if (!engine) return;
    engine.sfx.enabled = soundFxEnabled !== false;
  }, [soundFxEnabled]);

  // In-game menu mute toggle also gates sound, and vice versa.
  useEffect(() => {
    const engine = engineRef.current;
    if (!engine) return;
    engine.sfx.enabled = !muted && soundFxEnabled !== false;
  }, [muted, soundFxEnabled]);

  // Menu hotkeys: Esc toggles the menu, "/" opens the session chat, "L" leaves
  // the game. "R" (respawn) is deliberately NOT handled here — the engine owns
  // KeyR globally and a second handler would double-count deaths.
  useEffect(() => {
    const onKey = (e: KeyboardEvent) => {
      // Never hijack keys while the player is typing in chat or any input.
      if (e.target instanceof HTMLInputElement || e.target instanceof HTMLTextAreaElement) return;

      if (e.code === "Escape") {
        setShowChat(false);
        setMenuTab("people");
        setShowMenu((v) => !v);
        return;
      }
      // "/" opens the session chat overlay — the hotkey advertised in Справка.
      if (e.key === "/" && sessionRef.current && menuSettings.showChat) {
        e.preventDefault();
        setShowMenu(false);
        setShowChat(true);
        return;
      }
      // "L" leaves the game; the engine does not handle it, so this is the only
      // owner of the shortcut (no double fire).
      if (e.code === "KeyL") {
        handleExitRef.current();
      }
    };
    window.addEventListener("keydown", onKey);
    return () => window.removeEventListener("keydown", onKey);
  }, [menuSettings.showChat]);

  // Pause the world while the menu is open.
  useEffect(() => {
    const engine = engineRef.current;
    if (engine) {
      engine.paused = showMenu;
      if (showMenu || showChat || won) {
        engine.releasePointerLock();
        engine.setTouchMovement(0, 0);
      }
    }
    if (showMenu || showChat || won) {
      touchStickPointerRef.current = null;
      setTouchStickOrigin(null);
      setTouchStickOffset({ x: 0, y: 0 });
    }
  }, [showMenu, showChat, won]);

  // Rebuild the Explorer tree only while the menu (with the Explorer tab) is
  // open. Before, a 500ms timer rebuilt and setState'd the whole tree even
  // while playing — a steady re-render cost on big Studio worlds.
  useEffect(() => {
    if (!showMenu) return;
    const e = engineRef.current;
    if (e) setExplorerRoot(buildExplorer(e.parts));
    const timer = window.setInterval(() => {
      const ee = engineRef.current;
      if (ee) setExplorerRoot(buildExplorer(ee.parts));
    }, 500);
    return () => clearInterval(timer);
  }, [showMenu]);

  // --- Multiplayer: create/join session + position sync loop ---
  const multiplayerEnabled = Boolean(joinCode) || Boolean(multiplayer);
  useEffect(() => {
    if (!multiplayerEnabled) return;
    let cancelled = false;
    let syncTimer = 0;
    let chatTimer = 0;
    // Prevents overlapping sync requests: on a slow network the 100ms tick can
    // fire while a previous POST is still in flight, stacking a fan of parallel
    // requests and hammering the backend. Only one request may be in flight.
    let syncInFlight = false;

    // StrictMode remount guard (React 19 dev): effects are mounted twice in
    // development (mount → unmount → mount). The first run's cleanup and any
    // in-flight create/join promise must NOT tear the session down — the second
    // run reuses the SAME idempotent server-side session (createSession reuses
    // by host+placeId, joinSession re-adds us). Closing it from the dead run
    // would:
    //   - delete the host's session → syncFull returns [] → "сессия закрыта";
    //   - drop the guest from the roster → same bounce;
    //   - flip our presence to "online" → friends see "в сети" not "в игре".
    // We defer the leave by one macrotask: if by then the effect was remounted,
    // the new run has taken over the session and we must NOT leave it. A real
    // unmount (player exited the game) still leaves the session as before.
    const leaveIfStillDead = (sessionId: string) => {
      window.setTimeout(() => {
        if (!multiplayerMountedRef.current) {
          socialApi.leaveSession(sessionId).catch(() => {});
        }
      }, 0);
    };
    multiplayerMountedRef.current = true;

    const startSync = (session: SessionInfo) => {
      sessionRef.current = session;
      setSessionInfo(session);

      const tick = async () => {
        const engine = engineRef.current;
        if (!engine || !sessionRef.current) return;
        // Skip this tick if the previous request hasn't finished yet — the
        // interval keeps firing every 100ms regardless of network latency.
        if (syncInFlight) return;
        syncInFlight = true;
        try {
          // Avatar colors are part of the look, not of the position: send them
          // ONLY when they change (the server keeps the last sent colors for the
          // other players). Previously every 50ms sync carried 7 hex strings.
          const colorsHex = avatarColorsToHex(avatarColorsRef.current);
          const colorsKey = colorsHex
            ? `${colorsHex.head}:${colorsHex.torso}:${colorsHex.leftArm}:${colorsHex.rightArm}:${colorsHex.leftLeg}:${colorsHex.rightLeg}:${colorsHex.shirt}`
            : "";
          const colorsChanged = colorsKey !== lastSentColorsRef.current;
          if (colorsChanged) lastSentColorsRef.current = colorsKey;
          // Worn catalog items: build the lightweight sync payload (type + visual
          // data only, heavy imported-model base64 stripped) and send it ONLY when
          // the worn set changes — the 20 Hz position ticks otherwise carry no item
          // payload, and the server preserves the last-sent look. `equippedKey` is
          // the change signature remote clients use to re-apply item meshes only
          // on an actual change, not 20×/sec.
          const equippedPayload: RemoteEquippedItem[] = equippedItemsRef.current.map((i) => {
            const data = { ...(i.data ?? {}) };
            delete data.modelData;
            delete data.modelFormat;
            delete data.modelName;
            // `itemId` lets the remote client re-fetch the FULL item (including
            // the heavy FBX/GLB model payload) from /api/catalog?id=N, so the
            // imported model renders on friends' avatars instead of the
            // procedural fallback. Without it the model never loads remotely.
            return { type: i.type, itemId: i.id, data };
          });
          const equippedKey = JSON.stringify(equippedPayload);
          const equippedChanged = equippedKey !== lastSentEquippedRef.current;
          if (equippedChanged) lastSentEquippedRef.current = equippedKey;
          const players = await socialApi.syncSession(
            sessionRef.current.id,
            {
              x: engine.pos.x,
              y: engine.pos.y,
              z: engine.pos.z,
            },
            {
              face: engine.facing,
              grounded: engine.grounded,
              coins: engine.coins,
              deaths: engine.deaths,
              stage: engine.stage,
              won: engine.won,
              ...(colorsChanged ? { avatarColors: colorsHex } : {}),
              ...(equippedChanged ? { equippedItems: equippedPayload, equippedKey } : {}),
            }
          );
          if (!cancelled) {
            // The server returns the full roster (including ourselves); only
            // render other users as remote avatars, but keep the full list
            // in sessionInfo so the "N игроков" badge shows the real count.
            const selfId = myUserIdRef.current;
            const remote = selfId != null ? players.filter((p) => p.userId !== selfId) : players;
            engine.remotePlayers.update(remote);
            // Throttle the React state update: keep the latest roster in a ref
            // and flush it to state at most every 500ms. The 20 Hz sync loop
            // keeps the remote avatars (three.js) moving; only the badge/list
            // re-renders at ~2 Hz.
            playersRef.current = players;
            if (Date.now() - lastSessionInfoAtRef.current >= 500) {
              lastSessionInfoAtRef.current = Date.now();
              setSessionInfo((prev) => (prev ? { ...prev, players } : prev));
            }

            // Session-death detection: syncFull silently returns [] when the
            // underlying session no longer exists (host left, server restarted,
            // TTL-pruned). If our own user is missing from the roster, we are
            // inside a dead session — leaving the player stuck in an empty game
            // with a stale join code that nobody else can use. Report and exit.
            // NOTE: this branch re-fires on EVERY sync tick (20 Hz). The toast
            // and exit timeout must be one-shot — otherwise the toast blinks
            // ~32 times during the 1.6s wait and the exit runs repeatedly.
            if (selfId != null && !players.some((p) => p.userId === selfId)) {
              if (deathDetectedRef.current) return;
              deathDetectedRef.current = true;
              const wasGuest = Boolean(joinCodeRef.current);
              flash(wasGuest ? "Хост покинул игру — сессия закрыта" : "Сессия закрыта — возврат в лаунчер");
              window.setTimeout(() => {
                if (!cancelled && engineRef.current && !sessionEndedRef.current) {
                  reportEnd(engineRef.current, false);
                  onExit();
                }
              }, 1600);
              return;
            }
          }
        } catch {
          /* transient sync error — retry next tick */
        } finally {
          syncInFlight = false;
        }
      };

      const refreshChat = async () => {
        if (!sessionRef.current) return;
        try {
          const messages = await socialApi.getSessionChat(sessionRef.current.id);
          if (!cancelled) setSessionChat(messages);
        } catch {
          /* transient — retry later */
        }
      };

      // NOTE: there is deliberately NO separate getSessionInfo poll here.
      // The 20 Hz sync tick already returns the full roster every 50 ms
      // (players + our own death detection), so a second GET /api/sessions?code=
      // every 2 s would only duplicate the same data — and could even overwrite
      // a fresher roster from sync with a stale one from the GET.
      tick();
      refreshChat();
      // 20 Hz position sync (50 ms) — matched by RemotePlayers constant-speed
      // arrival, so remote movement is uniform instead of rubber-banding.
      syncTimer = window.setInterval(tick, 1000 / 20);
      chatTimer = window.setInterval(refreshChat, 2500);
      flash(multiplayer ? `Сессия создана · код ${session.code}` : `Подключено · ${session.hostName}`);
    };

    const boot = async () => {
      try {
        if (joinCode) {
          const session = await socialApi.joinSession(joinCode);
          // Player left while the join request was in flight — the session we
          // just joined must not linger with us as a ghost player. Deferred so
          // a StrictMode remount (same idempotent server session) doesn't
          // destroy the session the remounted run is now using.
          if (cancelled) {
            if (session) leaveIfStillDead(session.id);
            return;
          }
          if (!session) {
            flash("Сессия не найдена по коду");
            onExit();
            return;
          }
          startSync(session);
        } else if (multiplayer) {
          const session = await socialApi.createSession(
            placeId || `catalog:${title.toLowerCase().replace(/[^a-z0-9]+/g, "-")}`,
            title,
            placeRevision,
          );
          // Same guard: unmount during createSession must close the session
          // instead of leaving it hanging until the server's TTL prune.
          // Deferred so a StrictMode remount (same idempotent server session)
          // doesn't destroy the session the remounted run is now using.
          if (cancelled) {
            if (session) leaveIfStillDead(session.id);
            return;
          }
          startSync(session);
        }
      } catch (err: any) {
        flash(err?.message ?? "Не удалось подключиться к мультиплееру");
      }
    };
    boot();

    return () => {
      cancelled = true;
      multiplayerMountedRef.current = false;
      clearInterval(syncTimer);
      clearInterval(chatTimer);
      const session = sessionRef.current;
      sessionRef.current = null;
      // Deferred leave: StrictMode remounts the effect immediately after
      // cleanup — by the time this timeout fires, the remount will have set
      // multiplayerMountedRef back to true and we must NOT tear the session
      // down. A real unmount leaves multiplayerMountedRef false, so the
      // session is closed exactly as before.
      if (session) leaveIfStillDead(session.id);
      engineRef.current?.remotePlayers.clear();
    };
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [multiplayerEnabled, joinCode, multiplayer, placeRevision, title]);

  const handleLoad = useCallback(
    (lang: ImportLanguage) => {
      const engine = engineRef.current;
      if (!engine) return;
      loadImport(lang, engine);
      setLoadedImports(getLoaded());
      flash(`${lang} · загружен`);
    },
    [flash]
  );

  const handleUnload = useCallback(
    (lang: ImportLanguage) => {
      unloadImport(lang);
      setLoadedImports(getLoaded());
      flash(`${lang} · выгружен`);
    },
    [flash]
  );

  /** Send a friend request from the in-game players panel. */
  const handleAddFriend = useCallback(
    async (userId: number) => {
      try {
        await socialApi.sendFriendRequest(userId);
        flash("✓ Заявка в друзья отправлена");
      } catch (err: any) {
        flash(err?.message ?? "Не удалось отправить заявку");
      }
    },
    [flash]
  );

  /** Report a player to the moderators from the in-game players panel. */
  const handleReport = useCallback(
    async (userId: number, report: { reason: string; details: string }) => {
      const target = playersRef.current.find((p) => p.userId === userId);
      try {
        await socialApi.report(userId, {
          reason: report.reason,
          details: [
            `Контекст: игра «${title}»`,
            `Цель: ${target?.name ?? userId}`,
            report.details.trim(),
          ].filter(Boolean).join("\n"),
          severity: "medium",
        });
        flash(gameText("reportSent", { name: target?.name ?? String(userId) }));
        return true;
      } catch (err: unknown) {
        flash(err instanceof Error ? err.message : gameText("reportFailed"));
        return false;
      }
    },
    [flash, gameText, title]
  );

  const handleBuy = useCallback(
    (itemId: string) => {
      const instance = getLoaded().find((l) => l.language === "1C") as (ImportInstance & { buy?: (id: string) => boolean }) | undefined;
      if (!instance?.buy) return;
      if (instance.buy(itemId)) {
        flash("✓ Покупка совершена");
        setLoadedImports(getLoaded());
      }
    },
    [flash]
  );

  const restart = useCallback(() => {
    engineRef.current?.fullReset();
    setWon(false);
    flash("Новый забег");
  }, [flash]);

  const handleExit = useCallback(() => {
    // Если игрок уже победил, onSessionEnd уже был вызван с won=true.
    if (engineRef.current && !won) reportEnd(engineRef.current, false);
    onExit();
  }, [onExit, reportEnd, won]);
  handleExitRef.current = handleExit;

  // Players list rendered inside the GameMenu (Roblox-style "Люди" tab).
  const menuPlayers: MenuPlayer[] = useMemo(() => {
    if (!sessionInfo) return [];
    return [...sessionInfo.players]
      .sort((a, b) => {
        if (a.userId === myUserId) return -1;
        if (b.userId === myUserId) return 1;
        return a.name.localeCompare(b.name);
      })
      .map((p) => ({
        userId: p.userId,
        name: p.name,
        avatarColor: p.avatarColor,
        coins: p.coins,
        deaths: p.deaths,
        stage: p.stage,
        won: p.won,
        isMe: p.userId === myUserId,
        isHost: sessionInfo.hostUserId === p.userId,
        premium: p.premium,
      }));
  }, [sessionInfo, myUserId]);

  useEffect(() => {
    const query = window.matchMedia("(pointer: coarse)");
    const updateTouchSupport = () => setTouchControlsEnabled(query.matches || navigator.maxTouchPoints > 0);
    updateTouchSupport();
    query.addEventListener("change", updateTouchSupport);
    return () => query.removeEventListener("change", updateTouchSupport);
  }, []);

  const updateTouchStick = (event: ReactPointerEvent<HTMLDivElement>) => {
    const radius = 46;
    const dx = event.clientX - touchStickOriginRef.current.x;
    const dy = event.clientY - touchStickOriginRef.current.y;
    const distance = Math.hypot(dx, dy);
    const scale = distance > radius ? radius / distance : 1;
    const x = dx * scale;
    const y = dy * scale;
    setTouchStickOffset({ x, y });
    engineRef.current?.setTouchMovement(x / radius, y / radius);
  };

  const releaseTouchStick = (event: ReactPointerEvent<HTMLDivElement>) => {
    if (touchStickPointerRef.current !== event.pointerId) return;
    touchStickPointerRef.current = null;
    setTouchStickOrigin(null);
    setTouchStickOffset({ x: 0, y: 0 });
    engineRef.current?.setTouchMovement(0, 0);
  };

  return (
    <div className="relative h-screen w-full select-none overflow-hidden bg-[#0b0d10] text-white" style={{ fontFamily: "-apple-system, BlinkMacSystemFont, 'Segoe UI', sans-serif" }}>
      <div ref={containerRef} className="absolute inset-0" />

      {touchControlsEnabled && !showMenu && !showChat && !won && (
        <>
          <div
            className="absolute bottom-0 left-0 top-[22%] z-10 w-[48%] touch-none"
            aria-label="Джойстик движения"
            onPointerDown={(event) => {
              event.preventDefault();
              touchStickPointerRef.current = event.pointerId;
              touchStickOriginRef.current = { x: event.clientX, y: event.clientY };
              setTouchStickOrigin(touchStickOriginRef.current);
              setTouchStickOffset({ x: 0, y: 0 });
              event.currentTarget.setPointerCapture(event.pointerId);
            }}
            onPointerMove={(event) => {
              if (touchStickPointerRef.current === event.pointerId) updateTouchStick(event);
            }}
            onPointerUp={releaseTouchStick}
            onPointerCancel={releaseTouchStick}
          />
          {touchStickOrigin && (
            <div
              className="pointer-events-none absolute z-20 flex h-[112px] w-[112px] -translate-x-1/2 -translate-y-1/2 items-center justify-center rounded-full border border-white/20 bg-black/35 shadow-[0_4px_18px_rgba(0,0,0,0.28)] backdrop-blur-sm"
              style={{ left: touchStickOrigin.x, top: touchStickOrigin.y }}
            >
              <div
                className="absolute h-[54px] w-[54px] rounded-full border border-white/20 bg-[#30343a]/90 shadow-[0_2px_8px_rgba(0,0,0,0.35)]"
                style={{ transform: `translate(${touchStickOffset.x}px, ${touchStickOffset.y}px)` }}
              />
            </div>
          )}
          <div
            className="absolute right-0 top-[76px] z-10 h-[calc(100%-190px)] w-[46%] touch-none"
            aria-label="Проведите пальцем для обзора камеры"
            onPointerDown={(event) => {
              event.preventDefault();
              cameraPointerRef.current = event.pointerId;
              cameraPointerPositionRef.current = { x: event.clientX, y: event.clientY };
              event.currentTarget.setPointerCapture(event.pointerId);
            }}
            onPointerMove={(event) => {
              if (cameraPointerRef.current !== event.pointerId) return;
              const previous = cameraPointerPositionRef.current;
              engineRef.current?.rotateFromTouch(event.clientX - previous.x, event.clientY - previous.y);
              cameraPointerPositionRef.current = { x: event.clientX, y: event.clientY };
            }}
            onPointerUp={(event) => {
              if (cameraPointerRef.current === event.pointerId) cameraPointerRef.current = null;
            }}
            onPointerCancel={(event) => {
              if (cameraPointerRef.current === event.pointerId) cameraPointerRef.current = null;
            }}
          />
          <button
            type="button"
            className="absolute bottom-8 right-7 z-20 flex h-[68px] w-[68px] touch-none items-center justify-center rounded-full border border-white/20 bg-black/55 text-white/90 shadow-[0_4px_16px_rgba(0,0,0,0.35)] backdrop-blur-sm transition-transform active:scale-95"
            onPointerDown={(event) => {
              event.preventDefault();
              engineRef.current?.jumpFromTouch();
            }}
            aria-label="Прыжок"
          >
            <svg viewBox="0 0 24 24" className="h-7 w-7" fill="none" stroke="currentColor" strokeWidth="2.5" strokeLinecap="round" strokeLinejoin="round" aria-hidden="true">
              <path d="M12 19V5M6 11l6-6 6 6" />
            </svg>
          </button>
        </>
      )}

      {/* Top-left: Menu + Chat — dark rounded capsule (photo style) */}
      <div className="absolute left-3 top-3 z-30">
        <div className="flex items-center gap-1 rounded-full bg-[#243038]/95 px-2.5 py-1 shadow-[0_4px_16px_rgba(0,0,0,0.2)] backdrop-blur-md">
          <button
            type="button"
            onClick={() => {
              setShowChat(false);
              setMenuTab("people");
              setShowMenu(true);
            }}
            title="Меню (Esc)"
            className="flex h-11 w-11 items-center justify-center rounded-full text-white/95 transition-colors hover:bg-white/10 hover:text-white"
          >
            <GreenBloxLogoIcon />
          </button>
          {sessionInfo && menuSettings.showChat && (
            <button
              type="button"
              onClick={() => {
                setShowMenu(false);
                setShowChat((v) => !v);
              }}
              title="Чат"
              className="flex h-11 w-11 items-center justify-center rounded-full text-white/95 transition-colors hover:bg-white/10 hover:text-white"
            >
              <ChatIcon className="h-5 w-5" />
            </button>
          )}
          {nativeProject && onLaunchNative && (
            <button
              type="button"
              onClick={() => void launchNative()}
              disabled={launchingNative || !equippedItemsLoaded}
              title="Открыть этот мир в нативном GreenBlox Engine (локальная игра)"
              aria-label="Открыть в нативном движке"
              className="flex h-11 items-center gap-2 rounded-full px-3 text-[11px] font-bold text-emerald-200 transition-colors hover:bg-white/10 hover:text-white disabled:opacity-50"
            >
              <span className="flex h-6 w-6 items-center justify-center rounded-full bg-emerald-400/15 font-mono text-[11px]">N</span>
              <span className="hidden sm:inline">
                {launchingNative ? "Запуск…" : !equippedItemsLoaded ? "Загрузка…" : "Native Engine"}
              </span>
            </button>
          )}
          {Boolean(
            sessionInfo &&
            voiceEnabled &&
            launcherSettings.voiceChatEnabled &&
            launcherSettings.microphoneEnabled &&
            launcherSettings.micVolume > 0
          ) && (
            <button
              type="button"
              onClick={() => void voiceChat.toggleMic()}
              title={voiceChat.micOn ? "Выключить микрофон" : "Включить микрофон"}
              aria-pressed={voiceChat.micOn}
              className={`flex h-11 w-11 items-center justify-center rounded-full transition-colors ${
                voiceChat.micOn
                  ? "bg-[#00B06F] text-white shadow-[0_0_18px_rgba(0,176,111,0.35)]"
                  : "text-white/95 hover:bg-white/10 hover:text-white"
              }`}
            >
              {voiceChat.micOn ? (
                <svg viewBox="0 0 24 24" className="h-5 w-5" fill="none" stroke="currentColor" strokeWidth="1.9" strokeLinecap="round" strokeLinejoin="round">
                  <rect x="9" y="3" width="6" height="11" rx="3" />
                  <path d="M5.5 11.5a6.5 6.5 0 0 0 13 0M12 18v3M8.5 21h7" />
                </svg>
              ) : (
                <svg viewBox="0 0 24 24" className="h-5 w-5" fill="none" stroke="currentColor" strokeWidth="1.9" strokeLinecap="round" strokeLinejoin="round">
                  <rect x="9" y="3" width="6" height="11" rx="3" />
                  <path d="M5.5 11.5a6.5 6.5 0 0 0 13 0M12 18v3M8.5 21h7M4 4l16 16" />
                </svg>
              )}
            </button>
          )}
        </div>
      </div>

      {/* Right-side leaderboard — self-contained card in ./hud/Leaderboard.
          Visibility is controlled from Настройки → Показывать таблицу лидеров. */}
      <Leaderboard
        players={menuPlayers}
        sessionCode={sessionInfo?.code}
        collapsed={!menuSettings.showLeaderboard}
        onToggleCollapsed={() =>
          setMenuSettings((current) => ({
            ...current,
            showLeaderboard: !current.showLeaderboard,
          }))
        }
      />

      {/* Roblox-style in-game chat overlay (opened by the chat button, not the menu) */}
      {showChat && menuSettings.showChat && sessionInfo && (
        <InGameChat
          myUserId={myUserId ?? null}
          messages={sessionChat}
          onSend={(text) => {
            socialApi
              .sendSessionChat(sessionInfo.id, text)
              .then(() => {
                setChatDraft("");
                return socialApi.getSessionChat(sessionInfo.id);
              })
              .then((messages) => setSessionChat(messages))
              .catch((err: any) => flash(err?.message ?? "Не удалось отправить"));
          }}
          draft={chatDraft}
          setDraft={setChatDraft}
          onClose={() => setShowChat(false)}
        />
      )}

      {subtitle && !won && (
        <div
          className="pointer-events-none absolute bottom-4 right-4 z-20 max-w-[260px] rounded-[10px] bg-black/50 px-3.5 py-2.5 text-right backdrop-blur-md border border-white/8"
          style={{ fontFamily: "'Roboto', sans-serif" }}
        >
          <div className="text-[10px] font-bold uppercase tracking-wider text-white/35">{subtitle}</div>
        </div>
      )}

      {/* Roblox-style in-game menu */}
      {showMenu && (
        <GameMenu
          stats={stats}
          title={title}
          gameImage={gameImage}
          players={menuPlayers}
          maxPlayers={sessionInfo?.maxPlayers}
          joinCode={sessionInfo?.code}
          initialTab={menuTab}
          avatarColors={avatarColors}
          settings={menuSettings}
          explorerRoot={explorerRoot}
          loadedImports={loadedImports}
          chatMessages={sessionChat}
          chatDraft={chatDraft}
          onChatDraftChange={setChatDraft}
          onSendChat={(text) => {
            if (!sessionInfo) return;
            socialApi
              .sendSessionChat(sessionInfo.id, text)
              .then(() => {
                setChatDraft("");
                return socialApi.getSessionChat(sessionInfo.id);
              })
              .then((messages) => setSessionChat(messages))
              .catch((err: any) => flash(err?.message ?? "Не удалось отправить"));
          }}
          onAvatarChange={setAvatarColors}
          onSettingsChange={(next) => {
            if (!next.showChat) setShowChat(false);
            setMenuSettings(next);
          }}
          voiceEnabled={Boolean(voiceEnabled)}
          voiceChatEnabled={launcherSettings.voiceChatEnabled}
          microphoneEnabled={launcherSettings.microphoneEnabled}
          micVolume={launcherSettings.micVolume}
          voiceVolume={launcherSettings.voiceVolume}
          voiceActivation={launcherSettings.voiceActivation}
          noiseSuppression={launcherSettings.noiseSuppression}
          echoCancellation={launcherSettings.echoCancellation}
          micOn={voiceChat.micOn}
          connectedPeers={voiceChat.connectedPeers}
          onToggleMic={() => void voiceChat.toggleMic()}
          onVoiceSettingsChange={(patch) => {
            for (const [key, value] of Object.entries(patch)) {
              if (typeof value === "boolean" || typeof value === "number") {
                launcherSettingsSet(key as never, value as never);
              }
            }
          }}
          onLoadImport={handleLoad}
          onUnloadImport={handleUnload}
          on1CBuy={handleBuy}
          onTeleport={(x, y, z) => {
            const e = engineRef.current;
            if (!e) return;
            e.pos.set(x, y, z);
            e.vel.set(0, 0, 0);
            flash(`Телепорт (${x.toFixed(0)}, ${y.toFixed(0)}, ${z.toFixed(0)})`);
          }}
          onRespawn={() => {
            engineRef.current?.respawn(false);
            flash("Возрождение");
          }}
          onRestart={() => {
            restart();
            setShowMenu(false);
          }}
          onLeave={handleExit}
          onClose={() => setShowMenu(false)}
          muted={muted}
          onToggleMute={() => setMuted((v) => !v)}
          myUserId={myUserId ?? null}
          onAddFriend={handleAddFriend}
          onReport={handleReport}
        />
      )}

      {/* FPS badge — hidden while the menu is open, exactly like the mockup's
          "Показывать FPS" toggle promises. */}
      {menuSettings.showFps && stats && !showMenu && (
        <div className="pointer-events-none absolute bottom-4 left-4 z-20 rounded-[10px] bg-black/55 px-3 py-1.5 font-mono text-[12px] font-bold text-[#00d97e] backdrop-blur-md">
          {stats.fps} FPS
        </div>
      )}

      <Toast
        msg={toast}
        tone={toastTone}
        onOpenLog={toastLogName ? () => { void openNativeLog(); } : undefined}
      />
      {won && stats && <WinScreen stats={stats} onRestart={restart} onExit={handleExit} />}
    </div>
  );
}
