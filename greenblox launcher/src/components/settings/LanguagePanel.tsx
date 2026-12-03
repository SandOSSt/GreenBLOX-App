/**
 * Панель выбора языка интерфейса — в стиле списка языков Discord.
 *
 * Сверху карточка текущего языка, ниже поиск и список: флаг, название на самом
 * языке и английское название столбцом. Выбор применяется мгновенно — тексты
 * интерфейса пересобираются без перезапуска (подписка `useLanguage`).
 */
import { useMemo, useState } from "react";
import { IconSearch } from "../Icons";
import { availableLanguages, useLanguage, type LanguageCode } from "../../i18n";
import { LanguageFlagLarge } from "../../i18n/flags";
import { languageCoverage } from "../../i18n/coverage";
import { useSettings } from "../../settings";
import { LanguageRow } from "./LanguageRow";

/** Приводим строку к виду, удобному для поиска: нижний регистр, без пробелов. */
function searchKey(value: string): string {
  return value.toLowerCase().replace(/[\s_-]+/g, "");
}

/** Панель целиком: текущий язык, поиск, список и автоопределение. */
export function LanguagePanel() {
  const { language, languageMeta, setLanguage, t } = useLanguage();
  const { settings, set } = useSettings();
  const [query, setQuery] = useState("");

  const languages = availableLanguages();

  const visible = useMemo(() => {
    const needle = searchKey(query.trim());
    if (!needle) return languages;
    return languages.filter((meta) => {
      const haystack = [
        searchKey(meta.nativeName),
        searchKey(meta.englishName),
        searchKey(meta.badge),
        searchKey(meta.region),
      ];
      return haystack.some((value) => value.includes(needle));
    });
  }, [languages, query]);

  return (
    <div className="langp">
      <div className="langp-current">
        <LanguageFlagLarge code={language} className="h-[30px] w-[44px] shrink-0" title={languageMeta.region} />
        <div className="min-w-0">
          <div className="langp-current-native">{languageMeta.nativeName}</div>
          <div className="langp-current-english">{languageMeta.englishName}</div>
        </div>
      </div>

      <div className="langp-search">
        <IconSearch className="h-4 w-4 shrink-0 text-white/35" />
        <input
          value={query}
          onChange={(event) => setQuery(event.target.value)}
          placeholder={t("languageSearch")}
          aria-label={t("languageSearch")}
          className="langp-search-input"
        />
        {query ? (
          <button
            type="button"
            onClick={() => setQuery("")}
            className="langp-search-clear"
            aria-label={t("clear")}
            title={t("clear")}
          >
            <span aria-hidden="true">×</span>
          </button>
        ) : null}
      </div>

      <div className="langp-list" role="listbox" aria-label={t("language")}>
        {visible.length === 0 ? (
          <div className="langp-empty">{t("languageNoResults")}</div>
        ) : (
          visible.map((meta) => (
            <LanguageRow
              key={meta.code}
              meta={meta}
              active={meta.code === language}
              coverage={languageCoverage(meta.code)}
              activeLabel={t("languageActive")}
              coverageLabel={t("languageCommunity")}
              onSelect={(code: LanguageCode) => setLanguage(code)}
            />
          ))
        )}
      </div>

      <p className="langp-foot">{t("languageFooterHint")}</p>

      <label className="langp-toggle">
        <span className="langp-toggle-text">
          <span className="langp-toggle-title">{t("autoDetectLanguage")}</span>
          <span className="langp-toggle-desc">{t("autoDetectLanguageDesc")}</span>
        </span>
        <button
          type="button"
          role="switch"
          aria-checked={settings.autoDetectLanguage}
          aria-label={t("autoDetectLanguage")}
          onClick={() => set("autoDetectLanguage", !settings.autoDetectLanguage)}
          className={`settings-switch relative inline-flex h-6 w-11 shrink-0 items-center rounded-full transition-colors ${
            settings.autoDetectLanguage ? "is-on" : ""
          }`}
        >
          <span
            className={`inline-block h-5 w-5 transform rounded-full bg-white transition-transform ${
              settings.autoDetectLanguage ? "translate-x-6" : "translate-x-0.5"
            }`}
          />
        </button>
      </label>
    </div>
  );
}
