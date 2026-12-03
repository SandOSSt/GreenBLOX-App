/**
 * Раздел «Приватность».
 *
 * Кто видит профиль и активность, как ведёт себя поиск, когда клиент сам
 * завершает сессию и где живут опасные действия. Последние приходят снаружи:
 * очистка данных и выход выполняются в `Launcher`.
 */
import { useLanguage } from "../../i18n";
import { useSettings } from "../../settings";
import { SegmentedRow, SettingsButton, ToggleRow } from "./controls";
import { SectionList, type SettingsSectionDef } from "./SectionList";
import type { SettingsPanelProps } from "./panels";

/** Разделы вкладки: доступ, видимость, данные и сессии. */
export function PrivacyPanel({ query, onClearData, onLogout }: SettingsPanelProps) {
  const { t } = useLanguage();
  const { settings, set } = useSettings();

  const audience: SettingsSectionDef = {
    key: "audience",
    title: t("sectionAudience"),
    terms: [
      t("profileVisibility"),
      t("visibilityPublic"),
      t("visibilityFriends"),
      t("visibilityPrivate"),
      t("whoCanMessage"),
      t("whoCanJoin"),
      t("whoCanFriend"),
      t("everyone"),
      t("onlyFriends"),
      t("nobody"),
    ],
    content: (
      <>
        <SegmentedRow
          title={t("profileVisibility")}
          desc={t("profileVisibilityDesc")}
          options={[
            { value: "public", label: t("visibilityPublic") },
            { value: "friends", label: t("visibilityFriends") },
            { value: "private", label: t("visibilityPrivate") },
          ]}
          value={settings.profileVisibility}
          onChange={(value) => set("profileVisibility", value)}
        />
        <SegmentedRow
          title={t("whoCanMessage")}
          options={[
            { value: "everyone", label: t("everyone") },
            { value: "friends", label: t("onlyFriends") },
            { value: "nobody", label: t("nobody") },
          ]}
          value={settings.whoCanMessage}
          onChange={(value) => set("whoCanMessage", value)}
        />
        <SegmentedRow
          title={t("whoCanFriend")}
          options={[
            { value: "everyone", label: t("everyone") },
            { value: "friends", label: t("onlyFriends") },
            { value: "nobody", label: t("nobody") },
          ]}
          value={settings.whoCanFriend}
          onChange={(value) => set("whoCanFriend", value)}
        />
        <SegmentedRow
          title={t("whoCanJoin")}
          options={[
            { value: "everyone", label: t("everyone") },
            { value: "friends", label: t("onlyFriends") },
            { value: "nobody", label: t("nobody") },
          ]}
          value={settings.whoCanJoin}
          onChange={(value) => set("whoCanJoin", value)}
        />
        <SegmentedRow
          title={t("whoCanSeeInventory")}
          options={[
            { value: "everyone", label: t("everyone") },
            { value: "friends", label: t("onlyFriends") },
            { value: "nobody", label: t("nobody") },
          ]}
          value={settings.whoCanSeeInventory}
          onChange={(value) => set("whoCanSeeInventory", value)}
        />
        <SegmentedRow
          title={t("whoCanSeeFavorites")}
          options={[
            { value: "everyone", label: t("everyone") },
            { value: "friends", label: t("onlyFriends") },
            { value: "nobody", label: t("nobody") },
          ]}
          value={settings.whoCanSeeFavorites}
          onChange={(value) => set("whoCanSeeFavorites", value)}
        />
      </>
    ),
  };

  const visibility: SettingsSectionDef = {
    key: "visibility",
    title: t("sectionVisibility"),
    terms: [
      t("showActivity"),
      t("showOnlineStatus"),
      t("hideFromSearch"),
      t("invisibleMode"),
    ],
    content: (
      <>
        <ToggleRow
          title={t("showOnlineStatus")}
          desc={t("showOnlineStatusDesc")}
          checked={settings.showOnlineStatus}
          onChange={(value) => set("showOnlineStatus", value)}
        />
        <ToggleRow
          title={t("showActivity")}
          desc={t("showActivityDesc")}
          checked={settings.showActivity}
          onChange={(value) => set("showActivity", value)}
        />
        <ToggleRow
          title={t("hideFromSearch")}
          desc={t("hideFromSearchDesc")}
          checked={settings.hideFromSearch}
          onChange={(value) => set("hideFromSearch", value)}
        />
        <ToggleRow
          title={t("invisibleMode")}
          desc={t("invisibleModeDesc")}
          checked={settings.invisibleMode}
          onChange={(value) => set("invisibleMode", value)}
        />
      </>
    ),
  };

  const data: SettingsSectionDef = {
    key: "data",
    title: t("sectionPrivacyData"),
    terms: [
      t("saveSearchHistory"),
      t("personalizeRecommendations"),
      t("clearHistoryOnExit"),
    ],
    content: (
      <>
        <ToggleRow
          title={t("saveSearchHistory")}
          desc={t("saveSearchHistoryDesc")}
          checked={settings.saveSearchHistory}
          onChange={(value) => set("saveSearchHistory", value)}
        />
        <ToggleRow
          title={t("personalizeRecommendations")}
          desc={t("personalizeRecommendationsDesc")}
          checked={settings.personalizeRecommendations}
          onChange={(value) => set("personalizeRecommendations", value)}
        />
        <ToggleRow
          title={t("clearHistoryOnExit")}
          desc={t("clearHistoryOnExitDesc")}
          checked={settings.clearHistoryOnExit}
          onChange={(value) => set("clearHistoryOnExit", value)}
        />
      </>
    ),
  };

  const security: SettingsSectionDef = {
    key: "security",
    title: t("securitySection"),
    terms: [
      t("twoFactor"),
      t("loginAlerts"),
      t("sessionTimeout"),
      t("timeout15"),
      t("timeout30"),
      t("timeout60"),
      t("timeoutNever"),
    ],
    content: (
      <>
        <ToggleRow
          title={t("twoFactor")}
          desc={t("twoFactorDesc")}
          checked={settings.twoFactor}
          onChange={(value) => set("twoFactor", value)}
        />
        <ToggleRow
          title={t("loginAlerts")}
          desc={t("loginAlertsDesc")}
          checked={settings.loginAlerts}
          onChange={(value) => set("loginAlerts", value)}
        />
        <SegmentedRow
          title={t("sessionTimeout")}
          desc={t("sessionTimeoutDesc")}
          options={[
            { value: "15", label: t("timeout15") },
            { value: "30", label: t("timeout30") },
            { value: "60", label: t("timeout60") },
            { value: "never", label: t("timeoutNever") },
          ]}
          value={settings.sessionTimeout}
          onChange={(value) => set("sessionTimeout", value)}
        />
      </>
    ),
  };

  const session: SettingsSectionDef = {
    key: "session",
    title: t("currentSession"),
    terms: [t("deviceThisPc"), t("deviceActiveNow"), t("ipAddressLabel"), t("logout"), t("clearData")],
    content: (
      <>
        <div className="stg-info">
          <div className="stg-info-grid">
            <span className="stg-info-label">{t("deviceThisPc")}</span>
            <span className="stg-info-value">Windows PC · GreenBlox App v2.4</span>
            <span className="stg-info-label">{t("ipAddressLabel")}</span>
            <span className="stg-info-value">127.0.0.1</span>
          </div>
          <span className="stg-counter">{t("deviceActiveNow")}</span>
        </div>

        <div className="stg-actions">
          <SettingsButton variant="danger" onClick={onLogout}>
            {t("logout")}
          </SettingsButton>
          <SettingsButton onClick={onClearData}>{t("clearData")}</SettingsButton>
        </div>

        <div className="stg-divider-danger">
          <h4 className="stg-danger-title">{t("dangerZone")}</h4>
          <p className="stg-row-desc">{t("clearDataConfirm")}</p>
        </div>
      </>
    ),
  };

  return (
    <SectionList query={query} sections={[audience, visibility, data, security, session]} />
  );
}
