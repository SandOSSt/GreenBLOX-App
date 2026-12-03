/**
 * Полнота перевода конкретного языка.
 *
 * Словари намеренно частичные (см. `types.ts`): недостающие ключи в рантайме
 * подставляет английский. Поэтому интерфейсу нужно уметь показать честную
 * пометку «часть текстов может остаться на английском» — иначе пользователь
 * считает перевод сломанным, а не незавершённым.
 */
import { FALLBACK_DICTIONARY, dictionaryFor } from "./dictionaries";
import type { LanguageCode } from "./languages";

/** Сколько ключей объявлено в эталонном (английском) словаре. */
export const REFERENCE_KEY_COUNT = Object.keys(FALLBACK_DICTIONARY).length;

/** Сколько ключей реально переведено для языка. */
export function translatedKeyCount(code: LanguageCode): number {
  return Object.keys(dictionaryFor(code)).length;
}

/** Доля переведённых ключей, 0…1. */
export function languageCoverage(code: LanguageCode): number {
  if (REFERENCE_KEY_COUNT === 0) return 1;
  return Math.min(1, translatedKeyCount(code) / REFERENCE_KEY_COUNT);
}

/** Перевод языка полный (все ключи эталона присутствуют). */
export function isLanguageComplete(code: LanguageCode): boolean {
  return translatedKeyCount(code) >= REFERENCE_KEY_COUNT;
}
