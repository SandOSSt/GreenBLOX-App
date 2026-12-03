import { useEffect, useState } from "react";
import { Download, RefreshCw, X } from "lucide-react";
import { useLanguage } from "../i18n";
import type { AppUpdateState } from "../config/server";

const EMPTY_STATE: AppUpdateState = { status: "idle" };

export default function AppUpdateBanner() {
  const { t } = useLanguage();
  const bridge = window.greenbloxDesktop;
  const [update, setUpdate] = useState<AppUpdateState>(EMPTY_STATE);
  const [dismissed, setDismissed] = useState(false);
  const [installing, setInstalling] = useState(false);

  useEffect(() => {
    if (!bridge?.getAppUpdateState || !bridge.onAppUpdate) return;
    let active = true;
    let newestTimestamp = 0;
    const applyState = (next: AppUpdateState) => {
      if (!active || (next.updatedAt && next.updatedAt < newestTimestamp)) return;
      newestTimestamp = next.updatedAt ?? newestTimestamp;
      setUpdate(next);
      setInstalling(next.status === "installing");
    };
    const unsubscribe = bridge.onAppUpdate(applyState);
    void bridge.getAppUpdateState().then(applyState).catch((error: unknown) => {
      console.error("[GreenBlox] could not read app update state:", error);
    });
    return () => {
      active = false;
      unsubscribe();
    };
  }, [bridge]);

  useEffect(() => {
    setDismissed(false);
  }, [update.status, update.version]);

  if (
    !bridge ||
    dismissed ||
    !["available", "downloading", "downloaded", "installing", "error"].includes(update.status)
  ) {
    return null;
  }

  const install = async () => {
    if (!bridge.installAppUpdate) return;
    setInstalling(true);
    try {
      const result = await bridge.installAppUpdate();
      if (!result.ok) {
        setInstalling(false);
        setUpdate({ status: "error", message: result.error });
      }
    } catch (error) {
      console.error("[GreenBlox] could not install app update:", error);
      setInstalling(false);
      setUpdate({
        status: "error",
        message: error instanceof Error ? error.message : String(error),
      });
    }
  };

  const retry = async () => {
    if (!bridge.checkAppUpdate) return;
    setUpdate({ status: "checking" });
    try {
      const result = await bridge.checkAppUpdate();
      if (!result.ok) setUpdate({ status: "error", message: result.error });
    } catch (error) {
      console.error("[GreenBlox] could not retry app update:", error);
      setUpdate({
        status: "error",
        message: error instanceof Error ? error.message : String(error),
      });
    }
  };

  const title = update.status === "error"
    ? t("updateCheckFailed")
    : update.status === "installing" || installing
      ? t("updateInstalling")
      : update.status === "downloaded"
        ? t("updateReady", { version: update.version || "" })
        : update.status === "downloading"
          ? t("updateDownloading", { percent: Math.round(update.percent || 0) })
          : t("updateAvailable", { version: update.version || "" });

  return (
    <aside
      role="status"
      className="fixed right-4 top-4 z-[200] w-[min(460px,calc(100vw-2rem))] rounded-2xl border border-white/10 bg-[#151817]/95 p-4 text-white shadow-2xl backdrop-blur-xl"
    >
      <div className="flex items-start gap-3">
        <div className="mt-0.5 flex h-9 w-9 shrink-0 items-center justify-center rounded-xl bg-emerald-400/10 text-emerald-300">
          {update.status === "downloading" ? (
            <Download className="h-4 w-4 animate-bounce" />
          ) : (
            <RefreshCw className={`h-4 w-4 ${installing ? "animate-spin" : ""}`} />
          )}
        </div>
        <div className="min-w-0 flex-1">
          <p className="text-sm font-semibold">{title}</p>
          {update.status === "downloading" && (
            <div className="mt-2 h-1.5 overflow-hidden rounded-full bg-white/10">
              <div
                className="h-full rounded-full bg-emerald-400 transition-[width]"
                style={{ width: `${Math.max(0, Math.min(100, update.percent || 0))}%` }}
              />
            </div>
          )}
          {update.status === "error" && update.message && (
            <p className="mt-1 break-words text-xs text-white/50">{update.message}</p>
          )}
          {update.status === "downloaded" && !installing && (
            <button
              type="button"
              onClick={() => void install()}
              className="mt-3 rounded-lg bg-white px-3 py-1.5 text-xs font-semibold text-black transition hover:bg-white/85"
            >
              {t("updateInstall")}
            </button>
          )}
          {update.status === "error" && (
            <button
              type="button"
              onClick={() => void retry()}
              className="mt-3 rounded-lg bg-white/10 px-3 py-1.5 text-xs font-semibold text-white transition hover:bg-white/15"
            >
              {t("retry")}
            </button>
          )}
        </div>
        <button
          type="button"
          onClick={() => setDismissed(true)}
          aria-label={t("close")}
          className="rounded-lg p-1 text-white/45 transition hover:bg-white/10 hover:text-white"
        >
          <X className="h-4 w-4" />
        </button>
      </div>
    </aside>
  );
}
