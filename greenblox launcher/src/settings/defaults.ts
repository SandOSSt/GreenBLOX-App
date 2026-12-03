/**
 * Значения настроек по умолчанию и миграция со старых ключей.
 *
 * Раньше каждая настройка лежала в localStorage отдельным ключом
 * (`gb-theme`, `gb-volume`, `gb-quality`…) и часть значений хранилась
 * по-русски («Высокое», «В окне»). Теперь всё лежит одним объектом
 * `gb-settings`, а старые ключи читаются один раз при первом запуске.
 */
import { DEFAULT_THEME, isThemeId } from "./themes";
import type {
  Audience,
  BackgroundPattern,
  ChatFontSize,
  ColorBlindMode,
  Density,
  DisplayMode,
  FpsLimit,
  FontScale,
  Quality,
  RenderDistance,
  SettingsState,
  TextureQuality,
} from "./types";

export const DEFAULT_SETTINGS: SettingsState = {
  // Внешний вид
  theme: DEFAULT_THEME,
  accent: "",
  density: "normal",
  fontScale: "normal",
  cornerRadius: "soft",
  animations: true,
  reducedMotion: false,
  glassEffects: true,
  grainOverlay: false,
  compactRail: false,
  showTilesGlow: true,
  background: "none",
  panelOpacity: 100,
  highContrast: false,
  colorBlind: "none",
  sidebarLabels: true,
  sidebarPosition: "left",
  blurStrength: 22,
  accentGradient: false,
  avatarShape: "circle",
  compactCards: false,
  cardShadow: true,
  animatedBackground: false,

  // Звук
  masterVolume: 80,
  musicVolume: 60,
  voiceVolume: 90,
  micVolume: 100,
  voiceChatEnabled: true,
  microphoneEnabled: true,
  launchSounds: true,
  chatSounds: true,
  notifySounds: true,
  muteOnFocusLoss: false,
  spatialAudio: true,
  uiSounds: true,
  menuMusic: false,
  voiceActivation: false,
  noiseSuppression: true,
  echoCancellation: true,
  audioOutput: "stereo",

  // Графика
  quality: "high",
  fpsLimit: "60",
  displayMode: "windowed",
  hardwareAccel: true,
  vsync: true,
  shadows: true,
  antiAliasing: true,
  textureQuality: "high",
  renderDistance: "normal",
  particleEffects: true,
  fpsCounter: false,
  resolutionScale: 100,
  motionBlur: false,
  bloom: true,
  cameraShake: true,
  fieldOfView: 70,
  backgroundFpsLimit: true,
  brightness: 100,
  shadowQuality: "medium",
  ambientOcclusion: true,
  waterReflections: false,
  characterQuality: "high",

  // Чат
  enterToSend: true,
  chatTimestamps: false,
  profanityFilter: false,
  chatFontSize: "normal",
  chatAvatars: true,
  linkPreviews: true,
  saveChatHistory: true,
  typingIndicator: true,
  autoLoadImages: true,
  messageGrouping: true,
  chatBubbles: false,
  chatOpacity: 80,
  chatWidth: "normal",
  autoTranslateChat: false,
  blockStrangerChat: true,

  // Уведомления
  notifFriends: true,
  notifGames: true,
  desktopNotifications: false,
  notifyGifts: true,
  notifyRoles: true,
  inAppToasts: true,
  doNotDisturb: false,
  notifyFriendOnline: true,
  notifyEvents: true,
  toastDuration: 5,
  notificationSound: "chime",
  toastPosition: "bottom-right",
  notifyOnMention: true,
  quietHours: false,
  badgeOnTaskbar: true,

  // Приватность
  whoCanMessage: "everyone",
  whoCanJoin: "friends",
  whoCanFriend: "everyone",
  whoCanSeeInventory: "friends",
  whoCanSeeFavorites: "friends",
  showActivity: true,
  showOnlineStatus: true,
  saveSearchHistory: true,
  personalizeRecommendations: true,
  twoFactor: false,
  hideFromSearch: false,
  invisibleMode: false,
  clearHistoryOnExit: false,
  sessionTimeout: "never",
  loginAlerts: true,

  // Дополнительно
  developerMode: false,
  experimentalFeatures: false,
  consoleLogging: false,
  telemetry: true,
  autoUpdate: true,
  launchOnStartup: false,
  minimizeToTray: false,
  buildChannel: "stable",
  debugOverlay: false,
  saveWindowLayout: true,
  logLevel: "warn",
  rendererBackend: "auto",
  cacheLimit: 2048,
  preloadAssets: true,
  networkDiagnostics: false,

  // Язык и регион
  autoDetectLanguage: true,

  // Профиль
  profileVisibility: "public",
  profileAccent: "",
};

/* ── Ограничения значений ────────────────────────────────────────────────── */

const BACKGROUNDS: BackgroundPattern[] = ["none", "grid", "dots", "aurora"];
const COLOR_BLIND_MODES: ColorBlindMode[] = [
  "none",
  "protanopia",
  "deuteranopia",
  "tritanopia",
];
const DENSITIES: Density[] = ["compact", "normal", "spacious"];
const FONT_SCALES: FontScale[] = ["small", "normal", "large", "huge"];
const RADII: SettingsState["cornerRadius"][] = ["sharp", "soft", "round"];
const QUALITIES: Quality[] = ["low", "medium", "high", "ultra"];
const TEXTURE_QUALITIES: TextureQuality[] = ["low", "medium", "high"];
const RENDER_DISTANCES: RenderDistance[] = ["near", "normal", "far", "extreme"];
const DISPLAY_MODES: DisplayMode[] = ["windowed", "borderless", "fullscreen"];
const FPS_LIMITS: FpsLimit[] = ["30", "60", "120", "unlimited"];
const CHAT_FONT_SIZES: ChatFontSize[] = ["small", "normal", "large"];
const AUDIENCES: Audience[] = ["everyone", "friends", "nobody"];
const BUILD_CHANNELS: SettingsState["buildChannel"][] = ["stable", "beta", "nightly"];
const QUALITY_TIERS: SettingsState["shadowQuality"][] = ["low", "medium", "high"];
const SIDEBAR_POSITIONS: SettingsState["sidebarPosition"][] = ["left", "right"];
const AVATAR_SHAPES: SettingsState["avatarShape"][] = ["circle", "squircle"];
const PROFILE_VISIBILITIES: SettingsState["profileVisibility"][] = [
  "public",
  "friends",
  "private",
];
const AUDIO_OUTPUTS: SettingsState["audioOutput"][] = ["stereo", "mono"];
const NOTIFICATION_SOUNDS: SettingsState["notificationSound"][] = [
  "chime",
  "pop",
  "silent",
];
const TOAST_POSITIONS: SettingsState["toastPosition"][] = [
  "top-right",
  "bottom-right",
  "bottom-left",
];
const SESSION_TIMEOUTS: SettingsState["sessionTimeout"][] = ["15", "30", "60", "never"];
const LOG_LEVELS: SettingsState["logLevel"][] = ["error", "warn", "info", "debug"];
const RENDERER_BACKENDS: SettingsState["rendererBackend"][] = ["auto", "webgl", "webgpu"];
const CHAT_WIDTHS: SettingsState["chatWidth"][] = ["narrow", "normal", "wide"];

/** Допустимые значения для каждого строкового перечисления. */
const ENUM_ALLOWED: Partial<Record<keyof SettingsState, readonly string[]>> = {
  background: BACKGROUNDS,
  colorBlind: COLOR_BLIND_MODES,
  density: DENSITIES,
  fontScale: FONT_SCALES,
  cornerRadius: RADII,
  quality: QUALITIES,
  textureQuality: TEXTURE_QUALITIES,
  shadowQuality: QUALITY_TIERS,
  characterQuality: QUALITY_TIERS,
  renderDistance: RENDER_DISTANCES,
  displayMode: DISPLAY_MODES,
  fpsLimit: FPS_LIMITS,
  chatFontSize: CHAT_FONT_SIZES,
  whoCanMessage: AUDIENCES,
  whoCanJoin: AUDIENCES,
  whoCanFriend: AUDIENCES,
  whoCanSeeInventory: AUDIENCES,
  whoCanSeeFavorites: AUDIENCES,
  buildChannel: BUILD_CHANNELS,
  sidebarPosition: SIDEBAR_POSITIONS,
  avatarShape: AVATAR_SHAPES,
  profileVisibility: PROFILE_VISIBILITIES,
  audioOutput: AUDIO_OUTPUTS,
  notificationSound: NOTIFICATION_SOUNDS,
  toastPosition: TOAST_POSITIONS,
  sessionTimeout: SESSION_TIMEOUTS,
  logLevel: LOG_LEVELS,
  rendererBackend: RENDERER_BACKENDS,
  chatWidth: CHAT_WIDTHS,
};

/** Границы числовых настроек: значения вне диапазона подрезаются. */
const NUMBER_RANGE: Partial<Record<keyof SettingsState, [number, number]>> = {
  masterVolume: [0, 100],
  musicVolume: [0, 100],
  voiceVolume: [0, 100],
  micVolume: [0, 100],
  resolutionScale: [50, 100],
  fieldOfView: [55, 120],
  panelOpacity: [40, 100],
  toastDuration: [2, 15],
  blurStrength: [0, 40],
  brightness: [60, 140],
  chatOpacity: [20, 100],
  cacheLimit: [256, 16384],
};

/* ── Миграция со старых ключей ───────────────────────────────────────────── */

/** Прочитать старый ключ: значения писались через JSON.stringify. */
function legacyRaw(key: string): unknown {
  try {
    const value = localStorage.getItem(key);
    if (value === null) return undefined;
    try {
      return JSON.parse(value);
    } catch {
      return value;
    }
  } catch {
    return undefined;
  }
}

const QUALITY_MAP: Record<string, Quality> = {
  "Низкое": "low",
  "Среднее": "medium",
  "Высокое": "high",
  "Ультра": "ultra",
  Low: "low",
  Medium: "medium",
  High: "high",
  Ultra: "ultra",
};

const DISPLAY_MAP: Record<string, DisplayMode> = {
  "В окне": "windowed",
  "Без рамок": "borderless",
  "Полноэкранный": "fullscreen",
  Windowed: "windowed",
  Borderless: "borderless",
  Fullscreen: "fullscreen",
};

const AUDIENCE_MAP: Record<string, Audience> = {
  "Все": "everyone",
  "Только друзья": "friends",
  "Никто": "nobody",
  Everyone: "everyone",
  "Friends only": "friends",
  Nobody: "nobody",
};

const DENSITY_MAP: Record<string, Density> = {
  compact: "compact",
  normal: "normal",
  standard: "normal",
  spacious: "spacious",
};

const FPS_MAP: Record<string, FpsLimit> = {
  "30 FPS": "30",
  "60 FPS": "60",
  "120 FPS": "120",
  "Без ограничений": "unlimited",
  Unlimited: "unlimited",
};

function pick<T extends string>(
  raw: unknown,
  map: Record<string, T>,
  fallback: T
): T {
  return typeof raw === "string" && map[raw] ? map[raw] : fallback;
}

function pickBool(raw: unknown, fallback: boolean): boolean {
  return typeof raw === "boolean" ? raw : fallback;
}

/** Собрать настройки из старых ключей localStorage (если они есть). */
export function migrateLegacySettings(): Partial<SettingsState> {
  const patch: Partial<SettingsState> = {};

  const theme = legacyRaw("gb-theme");
  if (isThemeId(theme)) patch.theme = theme;

  const quality = legacyRaw("gb-quality");
  if (quality !== undefined) {
    patch.quality = pick(quality, QUALITY_MAP, DEFAULT_SETTINGS.quality);
  }

  const display = legacyRaw("gb-display");
  if (display !== undefined) {
    patch.displayMode = pick(display, DISPLAY_MAP, DEFAULT_SETTINGS.displayMode);
  }

  const audience = legacyRaw("gb-privacy-msg");
  if (audience !== undefined) {
    patch.whoCanMessage = pick(audience, AUDIENCE_MAP, DEFAULT_SETTINGS.whoCanMessage);
  }

  const density = legacyRaw("gb-density");
  if (density !== undefined) {
    patch.density = pick(density, DENSITY_MAP, DEFAULT_SETTINGS.density);
  }

  const fps = legacyRaw("gb-fps");
  if (fps !== undefined) {
    patch.fpsLimit = pick(fps, FPS_MAP, DEFAULT_SETTINGS.fpsLimit);
  }

  const volume = legacyRaw("gb-volume");
  if (typeof volume === "number") patch.masterVolume = volume;

  const soundFx = legacyRaw("gb-soundfx");
  if (soundFx !== undefined) {
    patch.launchSounds = pickBool(soundFx, DEFAULT_SETTINGS.launchSounds);
  }

  const notifFriends = legacyRaw("gb-n-friends");
  if (notifFriends !== undefined) {
    patch.notifFriends = pickBool(notifFriends, DEFAULT_SETTINGS.notifFriends);
  }

  const notifGames = legacyRaw("gb-n-games");
  if (notifGames !== undefined) {
    patch.notifGames = pickBool(notifGames, DEFAULT_SETTINGS.notifGames);
  }

  const hardware = legacyRaw("gb-hwaccel");
  if (hardware !== undefined) {
    patch.hardwareAccel = pickBool(hardware, DEFAULT_SETTINGS.hardwareAccel);
  }

  const activity = legacyRaw("gb-activity");
  if (activity !== undefined) {
    patch.showActivity = pickBool(activity, DEFAULT_SETTINGS.showActivity);
  }

  return patch;
}

/** Привести произвольный объект к валидному набору настроек. */
export function normaliseSettings(input: unknown): SettingsState {
  if (!input || typeof input !== "object") return { ...DEFAULT_SETTINGS };
  const raw = input as Record<string, unknown>;
  const result: SettingsState = { ...DEFAULT_SETTINGS };

  (Object.keys(DEFAULT_SETTINGS) as (keyof SettingsState)[]).forEach((key) => {
    const value = raw[key];
    const fallback = DEFAULT_SETTINGS[key];
    if (value === undefined || value === null) return;

    if (typeof fallback === "boolean") {
      if (typeof value === "boolean") {
        (result[key] as boolean) = value;
      }
      return;
    }

    if (typeof fallback === "number") {
      if (typeof value !== "number" || !Number.isFinite(value)) return;
      const range = NUMBER_RANGE[key];
      (result[key] as number) = range
        ? Math.min(range[1], Math.max(range[0], value))
        : value;
      return;
    }

    if (typeof value !== "string") return;
    const allowed = ENUM_ALLOWED[key];
    if (allowed && !allowed.includes(value)) return;
    (result[key] as string) = value;
  });

  if (!isThemeId(result.theme)) result.theme = DEFAULT_THEME;
  return result;
}

/** Все ключи, которые миграция умеет переносить (для очистки). */
export const LEGACY_SETTING_KEYS = [
  "gb-theme",
  "gb-density",
  "gb-volume",
  "gb-soundfx",
  "gb-n-friends",
  "gb-n-games",
  "gb-quality",
  "gb-fps",
  "gb-display",
  "gb-hwaccel",
  "gb-privacy-msg",
  "gb-activity",
] as const;

/** Явно перечислим строковые union'ы, чтобы типы были видны линтеру. */
export type SettingsStringUnions =
  | Density
  | FontScale
  | Quality
  | TextureQuality
  | RenderDistance
  | DisplayMode
  | FpsLimit
  | ChatFontSize
  | Audience
  | BackgroundPattern
  | ColorBlindMode;
