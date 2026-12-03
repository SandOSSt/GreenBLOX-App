/**
 * Общие типы системы переводов.
 *
 * Живут отдельно от `dictionaries.ts`, чтобы словари могли импортировать тип,
 * не создавая циклическую зависимость с реестром словарей.
 */
import type { TranslationKey } from "./en";
import type { LanguageCode } from "./languages";

/**
 * Словарь одного языка.
 *
 * Намеренно частичный: полноту гарантирует не компилятор, а `npm run i18n:check`
 * и рантайм-фолбэк на английский. Так перевод можно добавлять по частям, не
 * ломая сборку, и ни один ключ никогда не показывается пользователем сырым.
 */
export type LocaleDictionary = Partial<Record<TranslationKey, string>>;

/** Все словари: код языка → словарь. */
export type DictionaryMap = Record<LanguageCode, LocaleDictionary>;
