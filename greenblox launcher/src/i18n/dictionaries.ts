/**
 * Реестр словарей: код языка → словарь переводов.
 *
 * Английский — эталон: любой пропущенный ключ в другом языке берётся из `en`,
 * поэтому пользователь никогда не увидит сырой ключ вроде `settings.audio`.
 */
import type { LanguageCode } from "./languages";
import { en, type TranslationKey } from "./en";
import { ru } from "./ru";
import { uk } from "./uk";
import { de } from "./de";
import { es } from "./es";

/** Перевод может быть неполным — недостающие ключи подставит английский. */
export type LocaleDictionary = Partial<Record<TranslationKey, string>>;

export const DICTIONARIES: Record<LanguageCode, LocaleDictionary> = {
  en,
  ru,
  uk,
  de,
  es,
} as Record<LanguageCode, LocaleDictionary>;

/** Эталонный словарь — используется как fallback. */
export const FALLBACK_DICTIONARY = en;

/** Словарь конкретного языка (без подстановки fallback). */
export function dictionaryFor(code: LanguageCode): LocaleDictionary {
  return DICTIONARIES[code] ?? FALLBACK_DICTIONARY;
}
