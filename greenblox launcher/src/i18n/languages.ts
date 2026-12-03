/**
 * Реестр языков интерфейса.
 *
 * Список устроен как в Discord: у каждого языка есть название на самом языке
 * (nativeName) и английское название (englishName) — обе строки показываются
 * в колонке выбора языка. Флаг рисуется компонентом `LanguageFlag` по коду
 * языка (см. `flags.tsx`), поэтому здесь хранится только короткий код бейджа
 * для случаев, когда флаг недоступен.
 */

export type LanguageCode = "ru" | "en" | "uk" | "de" | "es";

export type LanguageMeta = {
  code: LanguageCode;
  /** Название языка на самом языке — основная строка в списке. */
  nativeName: string;
  /** Английское название — вторая строка в списке. */
  englishName: string;
  /** Как называется страна/регион флага, для подписи и доступности. */
  region: string;
  /** Короткий код для бейджа (RU, EN, DE…), когда флаг не нужен. */
  badge: string;
  /** Языки с письмом справа налево. */
  rtl?: boolean;
  /** Порядок в списке: меньше — выше (как в Discord: основные языки сверху). */
  order: number;
};

export const LANGUAGES: LanguageMeta[] = [
  {
    code: "ru",
    nativeName: "Русский",
    englishName: "Russian",
    region: "Россия",
    badge: "RU",
    order: 0,
  },
  {
    code: "en",
    nativeName: "English",
    englishName: "English",
    region: "United States",
    badge: "EN",
    order: 1,
  },
  {
    code: "uk",
    nativeName: "Українська",
    englishName: "Ukrainian",
    region: "Україна",
    badge: "UK",
    order: 2,
  },
  {
    code: "de",
    nativeName: "Deutsch",
    englishName: "German",
    region: "Deutschland",
    badge: "DE",
    order: 3,
  },
  {
    code: "es",
    nativeName: "Español",
    englishName: "Spanish",
    region: "España",
    badge: "ES",
    order: 4,
  },
];

/** Язык по умолчанию, если пользователь ещё ничего не выбрал. */
export const DEFAULT_LANGUAGE: LanguageCode = "ru";

/** Проверка, что строка из localStorage — известный код языка. */
export function isLanguageCode(value: string | null): value is LanguageCode {
  if (!value) return false;
  return LANGUAGES.some((language) => language.code === value);
}

/** Метаданные языка (никогда не возвращает undefined — падает на fallback). */
export function getLanguageMeta(code: LanguageCode): LanguageMeta {
  return (
    LANGUAGES.find((language) => language.code === code) ??
    LANGUAGES.find((language) => language.code === DEFAULT_LANGUAGE)!
  );
}

/** Список языков в порядке отображения. */
export function sortedLanguages(): LanguageMeta[] {
  return [...LANGUAGES].sort((a, b) => a.order - b.order);
}
