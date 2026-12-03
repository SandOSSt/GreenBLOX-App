/**
 * Реестр панелей настроек и их общий контракт.
 *
 * Все вкладки получают один и тот же набор пропсов: поисковый запрос из шапки
 * и колбэки, которые приходят из `Launcher` (профиль сессии, очистка данных,
 * выход). Панель берёт только то, что ей нужно, — так реестр вкладок остаётся
 * однородным и не требует отдельных типов на каждый раздел.
 */
import type { ComponentType } from "react";
import type { ProfileData } from "../types";
import { AdvancedPanel } from "./AdvancedPanel";
import { AppearancePanel } from "./AppearancePanel";
import { AudioPanel } from "./AudioPanel";
import { ChatPanel } from "./ChatPanel";
import { GraphicsPanel } from "./GraphicsPanel";
import { LanguagePanel } from "./LanguagePanel";
import { NotificationsPanel } from "./NotificationsPanel";
import { PrivacyPanel } from "./PrivacyPanel";
import { ProfilePanel } from "./ProfilePanel";
import type { SettingsTab } from "./tabs";

export type SettingsPanelProps = {
  /** Поисковый запрос из шапки настроек (пустая строка — показать всё). */
  query: string;
  /** Профиль текущей сессии — правится во вкладке «Профиль». */
  profile: ProfileData;
  /** Почта аккаунта, показывается только для чтения. */
  userEmail: string;
  /** Активна ли подписка GreenBlox Premium — значок в разделе «Профиль». */
  premium?: boolean;
  /** Сохранить изменения профиля (уходит на сервер из `Launcher`). */
  onSaveProfile: (updated: ProfileData) => void;
  /** Очистить локальные данные клиента. */
  onClearData: () => void;
  /** Выйти из аккаунта. */
  onLogout: () => void;
};

/**
 * Вкладка → компонент панели.
 *
 * Тип `Record` обязывает покрыть все значения `SettingsTab`: добавили раздел
 * в `tabs.ts` и забыли панель — сборка падает, а не пустой экран в рантайме.
 */
export const SETTINGS_PANELS: Record<SettingsTab, ComponentType<SettingsPanelProps>> = {
  profile: ProfilePanel,
  appearance: AppearancePanel,
  language: LanguagePanel,
  audio: AudioPanel,
  graphics: GraphicsPanel,
  chat: ChatPanel,
  notifications: NotificationsPanel,
  privacy: PrivacyPanel,
  advanced: AdvancedPanel,
};

/** Панель для раздела (реестр покрывает все вкладки, fallback не нужен). */
export function panelForTab(tab: SettingsTab): ComponentType<SettingsPanelProps> {
  return SETTINGS_PANELS[tab];
}
