/**
 * Шапка рабочей области настроек: поиск, счётчик изменений и сброс раздела.
 *
 * Поиск живёт здесь, а запрос уходит в панель раздела — панель решает, какие
 * свои секции показать (см. `SectionList`). Счётчик считает только те ключи,
 * что отличаются от значений по умолчанию, и только для текущего раздела,
 * поэтому он не «шумит» настройками других вкладок.
 */
import { IconSearch } from "../Icons";
import { useLanguage } from "../../i18n";
import { SettingsButton } from "./controls";

type SettingsToolbarProps = {
  /** Текущий поисковый запрос. */
  query: string;
  /** Изменение запроса. */
  onQueryChange: (query: string) => void;
  /** Сколько настроек раздела отличается от значений по умолчанию. */
  changedCount: number;
  /** Вернуть настройки раздела к значениям по умолчанию. */
  onReset: () => void;
  /** Короткое описание раздела — что в нём настраивается. */
  hint: string;
};

/** Поиск по настройкам раздела плюс действия над разделом. */
export function SettingsToolbar({
  query,
  onQueryChange,
  changedCount,
  onReset,
  hint,
}: SettingsToolbarProps) {
  const { t } = useLanguage();

  return (
    <>
      <div className="stg-toolbar">
        <label className="stg-search">
          <IconSearch className="h-4 w-4 shrink-0" style={{ color: "var(--gb-faint)" }} />
          <input
            value={query}
            onChange={(event) => onQueryChange(event.target.value)}
            placeholder={t("settingsSearchPlaceholder")}
            aria-label={t("settingsSearchPlaceholder")}
            type="search"
          />
          {query ? (
            <button
              type="button"
              onClick={() => onQueryChange("")}
              aria-label={t("clear")}
              title={t("clear")}
              className="langp-search-clear"
            >
              <span aria-hidden="true">×</span>
            </button>
          ) : null}
        </label>

        {changedCount > 0 ? (
          <>
            <span className="stg-counter">
              {t("settingsChangedCount", { count: changedCount })}
            </span>
            <SettingsButton onClick={onReset}>{t("settingsResetSection")}</SettingsButton>
          </>
        ) : null}
      </div>

      <p className="text-[12.5px] leading-[18px] font-medium" style={{ color: "var(--gb-faint)" }}>
        {hint}
      </p>
    </>
  );
}
