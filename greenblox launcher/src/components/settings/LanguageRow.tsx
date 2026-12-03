/**
 * Строка списка языков — как в Discord.
 *
 * Слева флаг, в центре две строки: название языка на самом языке и его
 * английское название. Справа — галочка у выбранного языка и, если перевод
 * неполный, процент готовности. Компонент ничего не решает сам: он получает
 * метаданные, флаг активности и колбэк выбора.
 */
import { IconCheck } from "../Icons";
import { LanguageFlag } from "../../i18n/flags";
import type { LanguageMeta } from "../../i18n";

type LanguageRowProps = {
  /** Метаданные языка: код, названия, регион. */
  meta: LanguageMeta;
  /** Выбран ли этот язык сейчас. */
  active: boolean;
  /** Доля переведённых строк, 0…1. */
  coverage: number;
  /** Подпись «активен» для скринридеров. */
  activeLabel: string;
  /** Подпись «переведено на N %» для скринридеров. */
  coverageLabel: string;
  /** Выбор языка. */
  onSelect: (code: LanguageMeta["code"]) => void;
};

/** Процент готовности перевода, округлённый вниз. */
function coveragePercent(coverage: number): number {
  return Math.floor(coverage * 100);
}

export function LanguageRow({
  meta,
  active,
  coverage,
  activeLabel,
  coverageLabel,
  onSelect,
}: LanguageRowProps) {
  const percent = coveragePercent(coverage);
  const incomplete = percent < 100;

  return (
    <button
      type="button"
      onClick={() => onSelect(meta.code)}
      aria-pressed={active}
      aria-label={`${meta.nativeName} — ${meta.englishName}`}
      className={`langp-row${active ? " is-active" : ""}`}
    >
      <span className="langp-flag">
        <LanguageFlag code={meta.code} className="h-[22px] w-[32px]" title={meta.region} />
      </span>

      <span className="langp-names">
        <span className="langp-native">{meta.nativeName}</span>
        <span className="langp-english">{meta.englishName}</span>
      </span>

      <span className="langp-meta">
        {incomplete ? (
          <span className="langp-coverage" title={coverageLabel}>
            {percent}%
          </span>
        ) : null}
        {active ? (
          <span className="langp-check" title={activeLabel}>
            <IconCheck className="h-4 w-4" />
          </span>
        ) : null}
      </span>
    </button>
  );
}
