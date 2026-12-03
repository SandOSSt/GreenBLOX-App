/**
 * Публичный вход в систему настроек.
 *
 * Компоненты импортируют `useSettings()` отсюда (`../settings`), а обычный
 * (не-React) код — `getSettings()` / `getSetting()`.
 */
export {
  useSettings,
  useSetting,
  getSettings,
  getSetting,
  setSetting,
  updateSettings,
  replaceSettings,
  resetSetting,
  resetAllSettings,
  hasCustomSettings,
  countCustomSettings,
  exportSettings,
  importSettings,
} from "./store";

export { applyAppearance } from "./applyAppearance";

export {
  DEFAULT_SETTINGS,
  LEGACY_SETTING_KEYS,
  migrateLegacySettings,
  normaliseSettings,
} from "./defaults";

export {
  THEMES,
  DEFAULT_THEME,
  getThemeMeta,
  isThemeId,
} from "./themes";

export type { ThemeMeta } from "./themes";

export { ACCENT_PRESETS, isAccentPreset, isHexColor } from "./accents";
export type { AccentPreset } from "./accents";

export { SETTING_KEYS, isChanged, changedKeys, countChanged } from "./diff";

export type {
  AccentPresetId,
  Audience,
  BackgroundPattern,
  BuildChannel,
  ChatFontSize,
  ColorBlindMode,
  CornerRadius,
  Density,
  DisplayMode,
  FontScale,
  FpsLimit,
  Quality,
  RenderDistance,
  SettingKey,
  SettingValue,
  SettingsState,
  TextureQuality,
  ThemeId,
} from "./types";
