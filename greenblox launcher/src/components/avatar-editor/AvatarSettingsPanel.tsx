import { useEffect, type ReactNode } from "react";
import { useLanguage } from "../../i18n";
import { IconX } from "../Icons";

/** Вкладки панели настроек аватара. */
export type AvatarSettingsTab = "colors" | "position";

type Props = {
  /** Активная вкладка. */
  tab: AvatarSettingsTab;
  /** Переключение вкладки (кнопки-сегменты в шапке панели). */
  onTabChange: (tab: AvatarSettingsTab) => void;
  /** Закрыть панель: крестик, клик по затемнению или Escape. */
  onClose: () => void;
  /** Есть ли что настраивать во вкладке «Положение» (надет подвижный предмет). */
  showPosition: boolean;
  /** Содержимое активной вкладки. */
  children: ReactNode;
};

/**
 * Выезжающая справа панель настроек аватара: вкладки «Цвета тела» и
 * «Положение предмета». Открывается прозрачной кнопкой-шестерёнкой на
 * 3D-превью, поэтому в левой колонке остаётся только сам аватар — как в
 * Roblox-редакторе, где все настройки живут в отдельной панели.
 */
export function AvatarSettingsPanel({ tab, onTabChange, onClose, showPosition, children }: Props) {
  const { t } = useLanguage();

  // Escape закрывает панель — привычное поведение для выезжающих панелей.
  useEffect(() => {
    const onKeyDown = (event: KeyboardEvent) => {
      if (event.key === "Escape") onClose();
    };
    window.addEventListener("keydown", onKeyDown);
    return () => window.removeEventListener("keydown", onKeyDown);
  }, [onClose]);

  return (
    <>
      <div className="gbae-settings-scrim" onClick={onClose} />
      <aside className="gbae-settings" role="dialog" aria-label={t("settings")}>
        <div className="gbae-settings-head">
          <span className="gbae-settings-title">{t("settings")}</span>
          <button
            type="button"
            className="gbae-settings-close"
            onClick={onClose}
            aria-label={t("close")}
            title={t("close")}
          >
            <IconX className="h-4 w-4" />
          </button>
        </div>

        <div className="gbae-seg" role="tablist">
          <button
            type="button"
            role="tab"
            aria-selected={tab === "colors"}
            className={`gbae-seg-btn${tab === "colors" ? " is-active" : ""}`}
            onClick={() => onTabChange("colors")}
          >
            {t("avatarEditorBodyColors")}
          </button>
          {showPosition && (
            <button
              type="button"
              role="tab"
              aria-selected={tab === "position"}
              className={`gbae-seg-btn${tab === "position" ? " is-active" : ""}`}
              onClick={() => onTabChange("position")}
            >
              {t("avatarEditorPosition")}
            </button>
          )}
        </div>

        <div className="gbae-settings-body">{children}</div>
      </aside>
    </>
  );
}
