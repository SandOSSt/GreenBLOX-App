/**
 * Хранилище клиентских настроек.
 *
 * Единственный источник правды для всех опций: React-компоненты подписываются
 * через `useSettings()`, обычный код читает `getSettings()`. Значения лежат в
 * localStorage одним объектом `gb-settings`, а визуальные опции применяются к
 * документу сразу через `applyAppearance`.
 */
import { useSyncExternalStore } from "react";
import {
  DEFAULT_SETTINGS,
  LEGACY_SETTING_KEYS,
  migrateLegacySettings,
  normaliseSettings,
} from "./defaults";
import { applyAppearance } from "./applyAppearance";
import type { SettingKey, SettingsState, SettingValue } from "./types";

const STORAGE_KEY = "gb-settings";

const listeners = new Set<() => void>();

/* ── Чтение и запись localStorage ────────────────────────────────────────── */

/**
 * Первое чтение: если объекта `gb-settings` ещё нет, переносим значения из
 * старых разрозненных ключей (`gb-theme`, `gb-volume`, …) и удаляем их.
 */
function loadInitialSettings(): SettingsState {
  let stored: unknown;
  try {
    const raw = localStorage.getItem(STORAGE_KEY);
    if (raw !== null) stored = JSON.parse(raw);
  } catch {
    stored = undefined;
  }

  if (stored !== undefined) return normaliseSettings(stored);

  const migrated = normaliseSettings({
    ...DEFAULT_SETTINGS,
    ...migrateLegacySettings(),
  });
  try {
    localStorage.setItem(STORAGE_KEY, JSON.stringify(migrated));
    for (const key of LEGACY_SETTING_KEYS) localStorage.removeItem(key);
  } catch {
    /* localStorage недоступен — настройки проживут только эту сессию */
  }
  return migrated;
}

let currentSettings: SettingsState = loadInitialSettings();

applyAppearance(currentSettings);

function persist(settings: SettingsState): void {
  try {
    localStorage.setItem(STORAGE_KEY, JSON.stringify(settings));
  } catch {
    /* игнорируем: значения всё равно применятся на время сессии */
  }
}

function emit(): void {
  for (const listener of listeners) listener();
}

function subscribe(listener: () => void): () => void {
  listeners.add(listener);
  return () => {
    listeners.delete(listener);
  };
}

function getSnapshot(): SettingsState {
  return currentSettings;
}

function getServerSnapshot(): SettingsState {
  return DEFAULT_SETTINGS;
}

/* ── Публичный API ───────────────────────────────────────────────────────── */

/** Текущие настройки — для кода вне React-дерева. */
export function getSettings(): SettingsState {
  return currentSettings;
}

/** Значение одной настройки. */
export function getSetting<K extends SettingKey>(key: K): SettingValue<K> {
  return currentSettings[key];
}

/** Полностью заменить набор настроек (импорт, сброс). */
export function replaceSettings(next: unknown): void {
  currentSettings = normaliseSettings(next);
  persist(currentSettings);
  applyAppearance(currentSettings);
  emit();
}

/** Изменить одну настройку. */
export function setSetting<K extends SettingKey>(
  key: K,
  value: SettingValue<K>
): void {
  if (currentSettings[key] === value) return;
  currentSettings = { ...currentSettings, [key]: value };
  persist(currentSettings);
  applyAppearance(currentSettings);
  emit();
}

/** Изменить несколько настроек одним обновлением (один рендер, одно событие). */
export function updateSettings(patch: Partial<SettingsState>): void {
  const merged = normaliseSettings({ ...currentSettings, ...patch });
  currentSettings = merged;
  persist(currentSettings);
  applyAppearance(currentSettings);
  emit();
}

/** Вернуть одну настройку к значению по умолчанию. */
export function resetSetting(key: SettingKey): void {
  setSetting(key, DEFAULT_SETTINGS[key] as never);
}

/** Сбросить все настройки к значениям по умолчанию. */
export function resetAllSettings(): void {
  currentSettings = { ...DEFAULT_SETTINGS };
  persist(currentSettings);
  applyAppearance(currentSettings);
  emit();
}

/** Есть ли отличия от значений по умолчанию. */
export function hasCustomSettings(): boolean {
  return (Object.keys(DEFAULT_SETTINGS) as SettingKey[]).some(
    (key) => currentSettings[key] !== DEFAULT_SETTINGS[key]
  );
}

/** Сколько настроек отличается от значений по умолчанию. */
export function countCustomSettings(): number {
  return (Object.keys(DEFAULT_SETTINGS) as SettingKey[]).filter(
    (key) => currentSettings[key] !== DEFAULT_SETTINGS[key]
  ).length;
}

/** Сериализованный JSON настроек — для экспорта. */
export function exportSettings(): string {
  return JSON.stringify(currentSettings, null, 2);
}

/**
 * Разобрать и применить импортированный JSON.
 * Возвращает `true`, если данные оказались валидным объектом настроек.
 */
export function importSettings(json: string): boolean {
  let parsed: unknown;
  try {
    parsed = JSON.parse(json);
  } catch {
    return false;
  }
  if (!parsed || typeof parsed !== "object" || Array.isArray(parsed)) return false;
  replaceSettings(parsed);
  return true;
}

/** Подписка на настройки: набор, сеттер и точечные хелперы. */
export function useSettings(): {
  settings: SettingsState;
  set: typeof setSetting;
  update: typeof updateSettings;
  replace: typeof replaceSettings;
  reset: typeof resetAllSettings;
  resetKey: typeof resetSetting;
} {
  const settings = useSyncExternalStore(subscribe, getSnapshot, getServerSnapshot);
  return {
    settings,
    set: setSetting,
    update: updateSettings,
    replace: replaceSettings,
    reset: resetAllSettings,
    resetKey: resetSetting,
  };
}

/** Подписка на одну настройку — компонент перерисуется только при её смене. */
export function useSetting<K extends SettingKey>(key: K): SettingValue<K> {
  const settings = useSyncExternalStore(subscribe, getSnapshot, getServerSnapshot);
  return settings[key];
}
