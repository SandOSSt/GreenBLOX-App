/**
 * Хранилище языка интерфейса.
 *
 * Один источник правды для выбранного языка: React-компоненты подписываются
 * через `useLanguage()`, а обычный (не-React) код читает `t()` / `getLanguage()`.
 * Выбор сохраняется в localStorage и дублируется в атрибуты `<html lang dir>`.
 */
import { useSyncExternalStore } from "react";
import type { TranslationKey } from "./en";
import { FALLBACK_DICTIONARY, dictionaryFor } from "./dictionaries";
import {
  DEFAULT_LANGUAGE,
  LANGUAGES,
  getLanguageMeta,
  isLanguageCode,
  type LanguageCode,
  type LanguageMeta,
} from "./languages";

const STORAGE_KEY = "gb-language";
const listeners = new Set<() => void>();

/** Переменные для подстановки в шаблон перевода: `{name}`, `{count}`. */
export type TranslateVars = Record<string, string | number>;

/** Функция перевода, привязанная к конкретному языку. */
export type TranslateFn = (key: TranslationKey, vars?: TranslateVars) => string;

/* ── Определение языка системы (первый запуск) ───────────────────────────── */

/** `pt-BR` → `pt`, `zh-Hans` → `zh`, `en-GB` → `en`. */
function normaliseTag(tag: string): string {
  const base = tag.toLowerCase().split(/[-_]/)[0];
  if (base === "nb" || base === "nn") return "no";
  return base;
}

/** Язык браузера/системы, приведённый к поддерживаемому коду. */
export function detectSystemLanguage(): LanguageCode | null {
  if (typeof navigator === "undefined") return null;
  const candidates = [
    ...(Array.isArray(navigator.languages) ? navigator.languages : []),
    navigator.language,
  ].filter(Boolean) as string[];

  for (const tag of candidates) {
    const base = normaliseTag(tag) as LanguageCode;
    if (isLanguageCode(base)) return base;
  }
  return null;
}

/* ── Состояние ───────────────────────────────────────────────────────────── */

function readStoredLanguage(): LanguageCode {
  try {
    const raw = localStorage.getItem(STORAGE_KEY);
    if (isLanguageCode(raw)) return raw;
  } catch {
    /* localStorage недоступен — работаем со значением по умолчанию */
  }
  return DEFAULT_LANGUAGE;
}

let currentLanguage: LanguageCode = readStoredLanguage();

/** Записать язык в `<html>`: атрибут lang и направление текста. */
function applyDocumentLanguage(code: LanguageCode): void {
  if (typeof document === "undefined") return;
  const meta = getLanguageMeta(code);
  document.documentElement.lang = code;
  document.documentElement.dir = meta.rtl ? "rtl" : "ltr";
  document.documentElement.dataset.language = code;
}

applyDocumentLanguage(currentLanguage);

function subscribe(listener: () => void): () => void {
  listeners.add(listener);
  return () => {
    listeners.delete(listener);
  };
}

function getSnapshot(): LanguageCode {
  return currentLanguage;
}

/** На первом рендере отдаём язык по умолчанию, затем — реальный. */
function getServerSnapshot(): LanguageCode {
  return DEFAULT_LANGUAGE;
}

/* ── Публичный API ───────────────────────────────────────────────────────── */

/** Текущий выбранный язык (без подписки — для не-React кода). */
export function getLanguage(): LanguageCode {
  return currentLanguage;
}

/** Сменить язык: сохранить, обновить `<html>` и разослать подписчикам. */
export function setLanguage(code: LanguageCode): void {
  if (!isLanguageCode(code) || code === currentLanguage) return;
  currentLanguage = code;
  try {
    localStorage.setItem(STORAGE_KEY, code);
  } catch {
    /* игнорируем — язык всё равно применится на время сессии */
  }
  applyDocumentLanguage(code);
  for (const listener of listeners) listener();
}

/** Первый запуск: если язык ещё не выбирали, берём системный. */
export function initLanguageFromSystem(): void {
  let stored: string | null = null;
  try {
    stored = localStorage.getItem(STORAGE_KEY);
  } catch {
    /* ignore */
  }
  if (isLanguageCode(stored)) return;
  const detected = detectSystemLanguage();
  if (detected) setLanguage(detected);
}

/** Подставить переменные в шаблон: `"Играет в {place}"`. */
export function interpolate(template: string, vars?: TranslateVars): string {
  if (!vars) return template;
  return template.replace(/\{(\w+)\}/g, (match, name: string) =>
    Object.prototype.hasOwnProperty.call(vars, name) ? String(vars[name]) : match
  );
}

/** Перевод строки для конкретного языка (с фолбэком на английский). */
export function translate(
  code: LanguageCode,
  key: TranslationKey,
  vars?: TranslateVars
): string {
  const template =
    dictionaryFor(code)[key] ?? FALLBACK_DICTIONARY[key] ?? String(key);
  return interpolate(template, vars);
}

/** Перевод строки на текущий язык — для кода вне React-дерева. */
export const t: TranslateFn = (key, vars) => translate(currentLanguage, key, vars);

/** Полный список поддерживаемых языков (для вкладки «Язык»). */
export function availableLanguages(): LanguageMeta[] {
  return LANGUAGES;
}

/**
 * Хук для компонентов: сам язык, его метаданные, сеттер и готовая `t`.
 */
export function useLanguage(): {
  language: LanguageCode;
  languageMeta: LanguageMeta;
  setLanguage: (code: LanguageCode) => void;
  t: TranslateFn;
} {
  const language = useSyncExternalStore(subscribe, getSnapshot, getServerSnapshot);
  return {
    language,
    languageMeta: getLanguageMeta(language),
    setLanguage,
    t: (key, vars) => translate(language, key, vars),
  };
}
