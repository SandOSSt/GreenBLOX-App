/**
 * Раздел «Дополнительно».
 *
 * Инструменты разработчика, журналы, сеть, обновления и обслуживание клиента.
 * Помимо переключателей здесь есть действия: экспорт и импорт настроек файлом
 * JSON, сброс к значениям по умолчанию и очистка кэша клиента.
 */
import { useEffect, useState } from "react";
import { useLanguage } from "../../i18n";
import type { AppUpdateState } from "../../config/server";
import {
  exportSettings,
  importSettings,
  resetAllSettings,
  useSettings,
} from "../../settings";
import {
  SegmentedRow,
  SettingRow,
  SettingsButton,
  SliderRow,
  ToggleRow,
} from "./controls";
import { SectionList, type SettingsSectionDef } from "./SectionList";
import type { SettingsPanelProps } from "./panels";

/** Ключи localStorage, которые удаляются кнопкой «Очистить кэш». */
const CACHE_PREFIXES = ["gb-cache-", "gb-thumb-", "gb-preview-"] as const;

/** Удалить кэшированные данные клиента. Возвращает число удалённых записей. */
function clearClientCache(): number {
  let removed = 0;
  try {
    const doomed: string[] = [];
    for (let index = 0; index < localStorage.length; index += 1) {
      const key = localStorage.key(index);
      if (key && CACHE_PREFIXES.some((prefix) => key.startsWith(prefix))) {
        doomed.push(key);
      }
    }
    doomed.forEach((key) => {
      localStorage.removeItem(key);
      removed += 1;
    });
  } catch {
    /* localStorage недоступен — кэша всё равно нет */
  }
  return removed;
}

/** Раздел «Дополнительно»: запуск, диагностика и обслуживание. */
export function AdvancedPanel({ query }: SettingsPanelProps) {
  const { t } = useLanguage();
  const { settings, set } = useSettings();
  const bridge = window.greenbloxDesktop;
  const [status, setStatus] = useState("");
  const [update, setUpdate] = useState<AppUpdateState>({ status: "idle" });
  const [appVersion, setAppVersion] = useState("");

  useEffect(() => {
    if (!bridge?.getAppVersion) return;
    void bridge.getAppVersion().then((result) => {
      if (!result.ok || !result.version) {
        throw new Error(result.error || "The installed app version is unavailable.");
      }
      setAppVersion(result.version);
    }).catch((error: unknown) => {
      console.error("[GreenBlox] could not read app version:", error);
    });
  }, [bridge]);

  useEffect(() => {
    if (!bridge?.getAppUpdateState || !bridge.onAppUpdate) return;
    let active = true;
    let newestTimestamp = 0;
    const applyState = (next: AppUpdateState) => {
      if (!active || (next.updatedAt && next.updatedAt < newestTimestamp)) return;
      newestTimestamp = next.updatedAt ?? newestTimestamp;
      setUpdate(next);
    };
    const unsubscribe = bridge.onAppUpdate(applyState);
    void bridge.getAppUpdateState().then(applyState).catch((error: unknown) => {
      console.error("[GreenBlox] could not read app update state:", error);
      setUpdate({
        status: "error",
        message: error instanceof Error ? error.message : String(error),
      });
    });
    return () => {
      active = false;
      unsubscribe();
    };
  }, [bridge]);

  function notify(message: string): void {
    setStatus(message);
    window.setTimeout(() => setStatus(""), 2600);
  }

  function handleExport(): void {
    const json = exportSettings();
    navigator.clipboard
      ?.writeText(json)
      .then(() => notify(t("settingsExported")))
      .catch(() => notify(t("importFailed")));
  }

  function handleImport(): void {
    const raw = window.prompt(t("importSettings"));
    if (!raw) return;
    notify(importSettings(raw) ? t("settingsImported") : t("importFailed"));
  }

  function handleReset(): void {
    resetAllSettings();
    notify(t("settingsReset"));
  }

  function handleClearCache(): void {
    clearClientCache();
    notify(t("cacheCleared"));
  }

  async function checkForUpdates(): Promise<void> {
    if (!bridge?.checkAppUpdate) return;
    setUpdate({ status: "checking" });
    try {
      const result = await bridge.checkAppUpdate();
      if (!result.ok) setUpdate({ status: "error", message: result.error });
    } catch (error) {
      console.error("[GreenBlox] could not check for app updates:", error);
      setUpdate({
        status: "error",
        message: error instanceof Error ? error.message : String(error),
      });
    }
  }

  const updateStatus = (() => {
    switch (update.status) {
      case "checking":
        return t("updateChecking");
      case "available":
        return t("updateAvailable", { version: update.version || "" });
      case "downloading":
        return t("updateDownloading", { percent: Math.round(update.percent || 0) });
      case "downloaded":
        return t("updateReady", { version: update.version || "" });
      case "installing":
        return t("updateInstalling");
      case "not-available":
        return t("updateUpToDate");
      case "error":
        return update.message
          ? `${t("updateCheckFailed")}: ${update.message}`
          : t("updateCheckFailed");
      default:
        return t("updateIdle");
    }
  })();
  const updateCheckBusy = [
    "checking",
    "available",
    "downloading",
    "downloaded",
    "installing",
  ].includes(update.status);
  const updateDescription = [
    appVersion ? t("installedVersion", { version: appVersion }) : "",
    updateStatus,
  ].filter(Boolean).join(" · ");

  const startup: SettingsSectionDef = {
    key: "startup",
    title: t("sectionStartup"),
    terms: [
      t("autoUpdate"),
      t("updateStatusTitle"),
      t("checkForUpdates"),
      t("launchOnStartup"),
      t("minimizeToTray"),
      t("saveWindowLayout"),
      t("buildChannel"),
      t("buildStable"),
      t("buildBeta"),
      t("buildNightly"),
    ],
    content: (
      <>
        <ToggleRow
          title={t("autoUpdate")}
          desc={t("autoUpdateDesc")}
          checked={settings.autoUpdate}
          onChange={(value) => set("autoUpdate", value)}
        />
        {bridge ? (
          <SettingRow title={t("updateStatusTitle")} desc={updateDescription}>
            <SettingsButton
              variant="primary"
              onClick={() => void checkForUpdates()}
              disabled={!bridge.checkAppUpdate || updateCheckBusy}
            >
              {t("checkForUpdates")}
            </SettingsButton>
          </SettingRow>
        ) : null}
        <ToggleRow
          title={t("launchOnStartup")}
          desc={t("launchOnStartupDesc")}
          checked={settings.launchOnStartup}
          onChange={(value) => set("launchOnStartup", value)}
        />
        <ToggleRow
          title={t("minimizeToTray")}
          desc={t("minimizeToTrayDesc")}
          checked={settings.minimizeToTray}
          onChange={(value) => set("minimizeToTray", value)}
        />
        <ToggleRow
          title={t("saveWindowLayout")}
          desc={t("saveWindowLayoutDesc")}
          checked={settings.saveWindowLayout}
          onChange={(value) => set("saveWindowLayout", value)}
        />
        <SegmentedRow
          title={t("buildChannel")}
          options={[
            { value: "stable", label: t("buildStable") },
            { value: "beta", label: t("buildBeta") },
            { value: "nightly", label: t("buildNightly") },
          ]}
          value={settings.buildChannel}
          onChange={(value) => set("buildChannel", value)}
        />
      </>
    ),
  };

  const diagnostics: SettingsSectionDef = {
    key: "diagnostics",
    title: t("sectionLogs"),
    terms: [
      t("developerMode"),
      t("consoleLogging"),
      t("logLevel"),
      t("logError"),
      t("logWarn"),
      t("logInfo"),
      t("logDebug"),
      t("debugOverlay"),
      t("networkDiagnostics"),
      t("preloadAssets"),
      t("rendererBackend"),
      t("cacheLimit"),
      t("clearCache"),
    ],
    content: (
      <>
        <ToggleRow
          title={t("developerMode")}
          desc={t("developerModeDesc")}
          checked={settings.developerMode}
          onChange={(value) => set("developerMode", value)}
        />
        <ToggleRow
          title={t("consoleLogging")}
          desc={t("consoleLoggingDesc")}
          checked={settings.consoleLogging}
          onChange={(value) => set("consoleLogging", value)}
        />
        <SegmentedRow
          title={t("logLevel")}
          desc={t("logLevelDesc")}
          options={[
            { value: "error", label: t("logError") },
            { value: "warn", label: t("logWarn") },
            { value: "info", label: t("logInfo") },
            { value: "debug", label: t("logDebug") },
          ]}
          value={settings.logLevel}
          onChange={(value) => set("logLevel", value)}
        />
        <ToggleRow
          title={t("debugOverlay")}
          desc={t("debugOverlayDesc")}
          checked={settings.debugOverlay}
          onChange={(value) => set("debugOverlay", value)}
        />
        <ToggleRow
          title={t("networkDiagnostics")}
          desc={t("networkDiagnosticsDesc")}
          checked={settings.networkDiagnostics}
          onChange={(value) => set("networkDiagnostics", value)}
        />
        <ToggleRow
          title={t("preloadAssets")}
          desc={t("preloadAssetsDesc")}
          checked={settings.preloadAssets}
          onChange={(value) => set("preloadAssets", value)}
        />
        <SegmentedRow
          title={t("rendererBackend")}
          desc={t("rendererBackendDesc")}
          options={[
            { value: "auto", label: t("backendAuto") },
            { value: "webgl", label: t("backendWebgl") },
            { value: "webgpu", label: t("backendWebgpu") },
          ]}
          value={settings.rendererBackend}
          onChange={(value) => set("rendererBackend", value)}
        />
        <SliderRow
          title={t("cacheLimit")}
          desc={t("cacheLimitDesc")}
          min={256}
          max={16384}
          step={256}
          value={settings.cacheLimit}
          formatValue={(value) => `${value} MB`}
          onChange={(value) => set("cacheLimit", value)}
        />
        <SettingRow title={t("diagnostics")} desc={t("clearCacheDesc")}>
          <SettingsButton onClick={handleClearCache}>{t("clearCache")}</SettingsButton>
        </SettingRow>
      </>
    ),
  };

  const maintenance: SettingsSectionDef = {
    key: "maintenance",
    title: t("advancedSettings"),
    hint: t("advancedDescription"),
    terms: [
      t("experimentalFeatures"),
      t("telemetry"),
      t("exportSettings"),
      t("importSettings"),
      t("resetSettings"),
      t("clientVersion"),
    ],
    content: (
      <>
        <ToggleRow
          title={t("experimentalFeatures")}
          desc={t("experimentalFeaturesDesc")}
          checked={settings.experimentalFeatures}
          onChange={(value) => set("experimentalFeatures", value)}
        />
        <ToggleRow
          title={t("telemetry")}
          desc={t("telemetryDesc")}
          checked={settings.telemetry}
          onChange={(value) => set("telemetry", value)}
        />
        <SettingRow title={t("dataExport")} desc={t("exportSettings")}>
          <div className="stg-actions">
            <SettingsButton onClick={handleExport}>{t("exportSettings")}</SettingsButton>
            <SettingsButton onClick={handleImport}>{t("importSettings")}</SettingsButton>
          </div>
        </SettingRow>
        <SettingRow title={t("resetSettings")} desc={t("resetSettingsDesc")}>
          <SettingsButton variant="danger" onClick={handleReset}>
            {t("reset")}
          </SettingsButton>
        </SettingRow>
        <div className="stg-info">
          <div className="stg-info-grid">
            <span className="stg-info-label">{t("clientVersion")}</span>
            <span className="stg-info-value">GreenBlox App v2.4.0</span>
          </div>
          {status ? <span className="stg-counter">{status}</span> : null}
        </div>
      </>
    ),
  };

  return <SectionList query={query} sections={[startup, diagnostics, maintenance]} />;
}
