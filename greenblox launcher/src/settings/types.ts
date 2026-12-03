/**
 * Типы и допустимые значения клиентских настроек.
 *
 * Значения — короткие английские идентификаторы (`"spacious"`, `"ultra"`),
 * потому что они попадают в `localStorage` и в `data-*` атрибуты `<html>`.
 * Подписи к ним берутся из i18n, а не хранятся рядом со значением.
 */

export type ThemeId =
  | "greenblox"
  | "roblox-light"
  | "pure-black"
  | "cyberpunk"
  | "onyx"
  | "emerald"
  | "sunset"
  | "midnight"
  | "rose"
  | "amoled";

export type Density = "compact" | "normal" | "spacious";
export type FontScale = "small" | "normal" | "large" | "huge";
export type CornerRadius = "sharp" | "soft" | "round";
export type BackgroundPattern = "none" | "grid" | "dots" | "aurora";
export type ColorBlindMode = "none" | "protanopia" | "deuteranopia" | "tritanopia";

export type Quality = "low" | "medium" | "high" | "ultra";
export type TextureQuality = "low" | "medium" | "high";
export type QualityTier = "low" | "medium" | "high";
export type RenderDistance = "near" | "normal" | "far" | "extreme";
export type DisplayMode = "windowed" | "borderless" | "fullscreen";
export type FpsLimit = "30" | "60" | "120" | "unlimited";
export type ChatFontSize = "small" | "normal" | "large";
export type Audience = "everyone" | "friends" | "nobody";
export type BuildChannel = "stable" | "beta" | "nightly";
export type AccentPresetId = "emerald" | "mint" | "sky" | "violet" | "sunset" | "rose" | "amber";

/** Прочие перечисления новых разделов настроек. */
export type SidebarPosition = "left" | "right";
export type AvatarShape = "circle" | "squircle";
export type ProfileVisibility = "public" | "friends" | "private";
export type AudioOutput = "stereo" | "mono";
export type NotificationSound = "chime" | "pop" | "silent";
export type ToastPosition = "top-right" | "bottom-right" | "bottom-left";
export type SessionTimeout = "15" | "30" | "60" | "never";
export type LogLevel = "error" | "warn" | "info" | "debug";
export type RendererBackend = "auto" | "webgl" | "webgpu";
export type ChatWidth = "narrow" | "normal" | "wide";

/** Все настройки клиента одним объектом. */
export type SettingsState = {
  // ── Внешний вид ───────────────────────────────────────────────────────────
  theme: ThemeId;
  /** Пустая строка — использовать акцент темы. Иначе hex-цвет. */
  accent: string;
  density: Density;
  fontScale: FontScale;
  cornerRadius: CornerRadius;
  animations: boolean;
  reducedMotion: boolean;
  glassEffects: boolean;
  grainOverlay: boolean;
  compactRail: boolean;
  showTilesGlow: boolean;
  /** Декоративная текстура под интерфейсом. */
  background: BackgroundPattern;
  /** Прозрачность панелей, %. 100 — полностью непрозрачные. */
  panelOpacity: number;
  highContrast: boolean;
  colorBlind: ColorBlindMode;
  /** Подписи рядом с иконками в боковой панели. */
  sidebarLabels: boolean;
  /** С какой стороны стоит навигация. */
  sidebarPosition: SidebarPosition;
  /** Сила размытия «стекла», px. */
  blurStrength: number;
  /** Подмешивать акцент в градиенты кнопок и заголовков. */
  accentGradient: boolean;
  avatarShape: AvatarShape;
  compactCards: boolean;
  cardShadow: boolean;
  animatedBackground: boolean;

  // ── Звук ──────────────────────────────────────────────────────────────────
  masterVolume: number;
  musicVolume: number;
  voiceVolume: number;
  micVolume: number;
  voiceChatEnabled: boolean;
  microphoneEnabled: boolean;
  launchSounds: boolean;
  chatSounds: boolean;
  notifySounds: boolean;
  muteOnFocusLoss: boolean;
  spatialAudio: boolean;
  /** Щелчки и переходы интерфейса. */
  uiSounds: boolean;
  /** Фоновая музыка в лаунчере. */
  menuMusic: boolean;
  /** Автоматически открывать микрофон при разговоре. */
  voiceActivation: boolean;
  noiseSuppression: boolean;
  echoCancellation: boolean;
  audioOutput: AudioOutput;

  // ── Графика ───────────────────────────────────────────────────────────────
  quality: Quality;
  fpsLimit: FpsLimit;
  displayMode: DisplayMode;
  hardwareAccel: boolean;
  vsync: boolean;
  shadows: boolean;
  antiAliasing: boolean;
  textureQuality: TextureQuality;
  renderDistance: RenderDistance;
  particleEffects: boolean;
  fpsCounter: boolean;
  resolutionScale: number;
  motionBlur: boolean;
  bloom: boolean;
  cameraShake: boolean;
  /** Угол обзора камеры в градусах. */
  fieldOfView: number;
  /** Ограничивать FPS, когда окно неактивно. */
  backgroundFpsLimit: boolean;
  /** Яркость картинки, %. */
  brightness: number;
  shadowQuality: QualityTier;
  ambientOcclusion: boolean;
  waterReflections: boolean;
  characterQuality: QualityTier;

  // ── Чат ───────────────────────────────────────────────────────────────────
  enterToSend: boolean;
  chatTimestamps: boolean;
  profanityFilter: boolean;
  chatFontSize: ChatFontSize;
  chatAvatars: boolean;
  linkPreviews: boolean;
  saveChatHistory: boolean;
  typingIndicator: boolean;
  autoLoadImages: boolean;
  messageGrouping: boolean;
  chatBubbles: boolean;
  /** Прозрачность фона чата, %. */
  chatOpacity: number;
  chatWidth: ChatWidth;
  autoTranslateChat: boolean;
  blockStrangerChat: boolean;

  // ── Уведомления ───────────────────────────────────────────────────────────
  notifFriends: boolean;
  notifGames: boolean;
  desktopNotifications: boolean;
  notifyGifts: boolean;
  notifyRoles: boolean;
  inAppToasts: boolean;
  doNotDisturb: boolean;
  notifyFriendOnline: boolean;
  notifyEvents: boolean;
  /** Сколько секунд висит всплывающая плашка. */
  toastDuration: number;
  notificationSound: NotificationSound;
  toastPosition: ToastPosition;
  notifyOnMention: boolean;
  quietHours: boolean;
  badgeOnTaskbar: boolean;

  // ── Приватность ───────────────────────────────────────────────────────────
  whoCanMessage: Audience;
  whoCanJoin: Audience;
  whoCanFriend: Audience;
  whoCanSeeInventory: Audience;
  whoCanSeeFavorites: Audience;
  showActivity: boolean;
  showOnlineStatus: boolean;
  saveSearchHistory: boolean;
  personalizeRecommendations: boolean;
  twoFactor: boolean;
  hideFromSearch: boolean;
  invisibleMode: boolean;
  clearHistoryOnExit: boolean;
  sessionTimeout: SessionTimeout;
  loginAlerts: boolean;

  // ── Дополнительно ─────────────────────────────────────────────────────────
  developerMode: boolean;
  experimentalFeatures: boolean;
  consoleLogging: boolean;
  telemetry: boolean;
  autoUpdate: boolean;
  launchOnStartup: boolean;
  minimizeToTray: boolean;
  buildChannel: BuildChannel;
  debugOverlay: boolean;
  saveWindowLayout: boolean;
  logLevel: LogLevel;
  rendererBackend: RendererBackend;
  /** Предел кэша, МБ. */
  cacheLimit: number;
  preloadAssets: boolean;
  networkDiagnostics: boolean;

  // ── Язык и регион ─────────────────────────────────────────────────────────
  /** При первом запуске подставлять язык системы вместо языка по умолчанию. */
  autoDetectLanguage: boolean;

  // ── Профиль ───────────────────────────────────────────────────────────────
  profileVisibility: ProfileVisibility;
  /** Пустая строка — цвет аватара. Иначе hex-цвет шапки профиля. */
  profileAccent: string;
};

/** Ключ настройки, значение которой можно выставить из UI. */
export type SettingKey = keyof SettingsState;

/** Тип значения конкретной настройки. */
export type SettingValue<K extends SettingKey> = SettingsState[K];
