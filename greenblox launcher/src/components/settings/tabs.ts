/**
 * Описание разделов страницы настроек.
 *
 * Порядок массива — порядок вкладок в левой колонке. Подписи и описания
 * берутся из i18n по ключам, поэтому здесь нет ни одной готовой строки.
 */
import type { ComponentType, SVGProps } from "react";
import type { TranslationKey } from "../../i18n";
import {
  IconBell,
  IconChat,
  IconGlobe,
  IconMonitor,
  IconPalette,
  IconShield,
  IconTerminal,
  IconUser,
  IconVolume,
} from "../Icons";

export type SettingsTab =
  | "profile"
  | "appearance"
  | "language"
  | "audio"
  | "graphics"
  | "chat"
  | "notifications"
  | "privacy"
  | "advanced";

export type SettingsTabMeta = {
  id: SettingsTab;
  labelKey: TranslationKey;
  descKey: TranslationKey;
  Icon: ComponentType<SVGProps<SVGSVGElement>>;
};

export const SETTINGS_TABS: SettingsTabMeta[] = [
  { id: "profile", labelKey: "tabProfile", descKey: "sectionProfileDesc", Icon: IconUser },
  {
    id: "appearance",
    labelKey: "tabAppearance",
    descKey: "sectionAppearanceDesc",
    Icon: IconPalette,
  },
  { id: "language", labelKey: "tabLanguage", descKey: "sectionLanguageDesc", Icon: IconGlobe },
  { id: "audio", labelKey: "tabAudio", descKey: "sectionAudioDesc", Icon: IconVolume },
  { id: "graphics", labelKey: "tabGraphics", descKey: "sectionGraphicsDesc", Icon: IconMonitor },
  { id: "chat", labelKey: "tabChat", descKey: "sectionChatDesc", Icon: IconChat },
  {
    id: "notifications",
    labelKey: "tabNotifications",
    descKey: "sectionNotificationsDesc",
    Icon: IconBell,
  },
  { id: "privacy", labelKey: "tabPrivacy", descKey: "sectionPrivacyDesc", Icon: IconShield },
  {
    id: "advanced",
    labelKey: "tabAdvanced",
    descKey: "sectionAdvancedDesc",
    Icon: IconTerminal,
  },
];

/** Раздел по умолчанию, если пришёл неизвестный идентификатор. */
export const DEFAULT_SETTINGS_TAB: SettingsTab = "profile";

export function getTabMeta(id: SettingsTab): SettingsTabMeta {
  return SETTINGS_TABS.find((tab) => tab.id === id) ?? SETTINGS_TABS[0];
}

/** Проверка, что строка — известный раздел (для значения из URL/состояния). */
export function isSettingsTab(value: unknown): value is SettingsTab {
  return typeof value === "string" && SETTINGS_TABS.some((tab) => tab.id === value);
}
