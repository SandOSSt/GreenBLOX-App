/**
 * Публичный вход в систему переводов.
 *
 * Компоненты импортируют `useLanguage()` отсюда (`../i18n`), а не-React код —
 * `t()` и `setLanguage()`. Внутри папки живут реестр языков и сами словари.
 */
export {
  useLanguage,
  t,
  getLanguage,
  setLanguage,
  initLanguageFromSystem,
  detectSystemLanguage,
  translate,
  interpolate,
  availableLanguages,
} from "./store";

export type { TranslateFn, TranslateVars } from "./store";

export {
  LANGUAGES,
  DEFAULT_LANGUAGE,
  getLanguageMeta,
  isLanguageCode,
} from "./languages";

export type { LanguageCode, LanguageMeta } from "./languages";

export { en } from "./en";
export type { TranslationKey } from "./en";

export { DICTIONARIES, dictionaryFor, FALLBACK_DICTIONARY } from "./dictionaries";
export type { LocaleDictionary } from "./dictionaries";
