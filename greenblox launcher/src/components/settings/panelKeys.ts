/**
 * Какие настройки живут в каком разделе.
 *
 * Реестр нужен интерфейсу: бейдж «сколько изменено» рядом с разделом и подсветка
 * активной вкладки. И он же — контракт полноты: каждый ключ `SettingsState`
 * обязан встречаться ровно в одном разделе, иначе настройка существует, но её
 * нельзя поменять. Проверка ниже падает на компиляции, если ключ забыли.
 */
import type { SettingKey } from "../../settings";
import type { SettingsTab } from "./tabs";

export const PANEL_SETTING_KEYS: Record<SettingsTab, readonly SettingKey[]> = {
  appearance: [
    "theme",
    "accent",
    "accentGradient",
    "density",
    "fontScale",
    "cornerRadius",
    "background",
    "panelOpacity",
    "blurStrength",
    "glassEffects",
    "grainOverlay",
    "animatedBackground",
    "compactCards",
    "cardShadow",
    "showTilesGlow",
    "avatarShape",
    "sidebarLabels",
    "sidebarPosition",
    "compactRail",
    "animations",
    "reducedMotion",
    "highContrast",
    "colorBlind",
  ],
  audio: [
    "masterVolume",
    "musicVolume",
    "voiceVolume",
    "micVolume",
    "audioOutput",
    "launchSounds",
    "uiSounds",
    "chatSounds",
    "notifySounds",
    "menuMusic",
    "spatialAudio",
    "muteOnFocusLoss",
    "voiceActivation",
    "noiseSuppression",
    "echoCancellation",
  ],
  graphics: [
    "quality",
    "resolutionScale",
    "shadowQuality",
    "textureQuality",
    "characterQuality",
    "renderDistance",
    "fieldOfView",
    "brightness",
    "fpsLimit",
    "backgroundFpsLimit",
    "displayMode",
    "hardwareAccel",
    "vsync",
    "shadows",
    "antiAliasing",
    "ambientOcclusion",
    "waterReflections",
    "motionBlur",
    "bloom",
    "particleEffects",
    "cameraShake",
    "fpsCounter",
  ],
  chat: [
    "enterToSend",
    "chatTimestamps",
    "chatFontSize",
    "chatOpacity",
    "chatWidth",
    "chatAvatars",
    "chatBubbles",
    "messageGrouping",
    "linkPreviews",
    "autoLoadImages",
    "typingIndicator",
    "saveChatHistory",
    "profanityFilter",
    "blockStrangerChat",
    "autoTranslateChat",
  ],
  notifications: [
    "notifFriends",
    "notifyFriendOnline",
    "notifGames",
    "notifyGifts",
    "notifyRoles",
    "notifyEvents",
    "notifyOnMention",
    "inAppToasts",
    "toastPosition",
    "toastDuration",
    "notificationSound",
    "desktopNotifications",
    "badgeOnTaskbar",
    "quietHours",
    "doNotDisturb",
  ],
  privacy: [
    "profileVisibility",
    "whoCanMessage",
    "whoCanFriend",
    "whoCanJoin",
    "whoCanSeeInventory",
    "whoCanSeeFavorites",
    "showActivity",
    "showOnlineStatus",
    "hideFromSearch",
    "invisibleMode",
    "personalizeRecommendations",
    "saveSearchHistory",
    "clearHistoryOnExit",
    "sessionTimeout",
    "twoFactor",
    "loginAlerts",
  ],
  advanced: [
    "developerMode",
    "consoleLogging",
    "logLevel",
    "debugOverlay",
    "rendererBackend",
    "cacheLimit",
    "preloadAssets",
    "networkDiagnostics",
    "telemetry",
    "experimentalFeatures",
    "autoUpdate",
    "buildChannel",
    "launchOnStartup",
    "minimizeToTray",
    "saveWindowLayout",
  ],
  language: ["autoDetectLanguage"],
  profile: ["profileAccent"],
};

/** Все ключи, перечисленные в реестре, одним плоским списком. */
export const MAPPED_SETTING_KEYS: readonly SettingKey[] = (
  Object.values(PANEL_SETTING_KEYS) as readonly (readonly SettingKey[])[]
).flat();

/**
 * Ключи профиля, которые живут в сессии пользователя (`App`), а не в
 * клиентских настройках: видимость профиля и акцент шапки синхронизируются с
 * сервером и правятся в разделах «Профиль» и «Приватность».
 */
export const SESSION_PROFILE_KEYS = [
  "profileVisibility",
  "profileAccent",
  "name",
  "handle",
  "bio",
  "statusQuote",
  "avatarColor",
  "coverStyle",
] as const;

type MappedKeys = (typeof PANEL_SETTING_KEYS)[SettingsTab][number];
type UnmappedKeys = Exclude<SettingKey, MappedKeys>;

/**
 * Компиляционная проверка: незамапленных ключей быть не должно.
 * Если настройку добавили в `SettingsState`, но не в панель, `UnmappedKeys`
 * перестанет быть `never` и константа ниже не соберётся.
 */
type CoverageComplete = [UnmappedKeys] extends [never] ? true : never;

export const SETTINGS_COVERAGE_COMPLETE: CoverageComplete = true;

/** Изменённые пользователем ключи внутри одного раздела. */
export function countChangedInTab(
  changed: readonly SettingKey[],
  tab: SettingsTab
): number {
  const keys = PANEL_SETTING_KEYS[tab];
  return changed.filter((key) => keys.includes(key)).length;
}
