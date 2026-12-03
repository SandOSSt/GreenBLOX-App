/**
 * Каркас страницы настроек.
 *
 * Раньше каждый раздел рисовался прямо в `SettingsView` вместе со своим
 * состоянием, поэтому новый раздел «Язык» было некуда подключить. Теперь
 * каркас берёт разделы из реестра (`tabs.ts`), панель — из реестра панелей
 * (`panels.ts`), а сами настройки живут в общем хранилище `settings/store`.
 * Компоненту остаётся разложить три части: заголовок, колонку разделов и
 * рабочую область выбранного раздела.
 */
import { useState } from "react";
import { useLanguage } from "../../i18n";
import { changedKeys, useSettings } from "../../settings";
import type { ProfileData } from "../types";
import { countChangedInTab, PANEL_SETTING_KEYS } from "./panelKeys";
import { panelForTab } from "./panels";
import { SettingsToolbar } from "./SettingsToolbar";
import { getTabMeta, SETTINGS_TABS, type SettingsTab } from "./tabs";

type SettingsShellProps = {
  /** Открытый раздел. */
  activeTab: SettingsTab;
  /** Переключение раздела (клик по колонке слева). */
  onTabChange: (tab: SettingsTab) => void;
  /** Профиль текущей сессии — правится в разделе «Профиль». */
  profile: ProfileData;
  /** Почта аккаунта, только для чтения. */
  userEmail: string;
  /** Сохранить изменения профиля. */
  onSaveProfile: (updated: ProfileData) => void;
  /** Очистить локальные данные клиента. */
  onClearData: () => void;
  /** Выйти из аккаунта. */
  onLogout: () => void;
};

/** Страница настроек целиком. */
export function SettingsShell({
  activeTab,
  onTabChange,
  profile,
  userEmail,
  onSaveProfile,
  onClearData,
  onLogout,
}: SettingsShellProps) {
  const { t } = useLanguage();
  const { settings, resetKey } = useSettings();
  const [query, setQuery] = useState("");

  const changed = changedKeys(settings);
  const changedHere = countChangedInTab(changed, activeTab);
  const meta = getTabMeta(activeTab);
  const Panel = panelForTab(activeTab);

  /** Вернуть к значениям по умолчанию только настройки открытого раздела. */
  function resetSection(): void {
    for (const key of PANEL_SETTING_KEYS[activeTab]) resetKey(key);
  }

  return (
    <div className="stg-page">
      <header className="mb-7">
        <h1
          className="text-[34px] leading-[40px] font-bold"
          style={{ color: "var(--gb-ink)" }}
        >
          {t("clientSettings")}
        </h1>
        <p
          className="mt-[10px] max-w-2xl text-[15px] leading-[22px] font-medium"
          style={{ color: "var(--gb-dim)" }}
        >
          {t("settingsDescription")}
        </p>
      </header>

      <div className="stg-layout">
        <nav className="stg-nav" aria-label={t("clientSettings")}>
          {SETTINGS_TABS.map((tab) => {
            const active = tab.id === activeTab;
            const badge = countChangedInTab(changed, tab.id);
            return (
              <button
                key={tab.id}
                type="button"
                onClick={() => onTabChange(tab.id)}
                aria-current={active ? "page" : undefined}
                className={`stg-nav-item${active ? " is-active" : ""}`}
              >
                <span className="stg-nav-icon">
                  <tab.Icon className="h-[17px] w-[17px]" />
                </span>
                <span className="stg-nav-label">{t(tab.labelKey)}</span>
                {badge > 0 ? <span className="stg-nav-count">{badge}</span> : null}
              </button>
            );
          })}
        </nav>

        <div className="stg-content">
          <SettingsToolbar
            query={query}
            onQueryChange={setQuery}
            changedCount={changedHere}
            onReset={resetSection}
            hint={t(meta.descKey)}
          />
          <Panel
            query={query}
            profile={profile}
            userEmail={userEmail}
            onSaveProfile={onSaveProfile}
            onClearData={onClearData}
            onLogout={onLogout}
          />
        </div>
      </div>
    </div>
  );
}
