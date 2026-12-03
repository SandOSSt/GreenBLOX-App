/**
 * Сравнение текущих настроек со значениями по умолчанию.
 *
 * Нужно интерфейсу: бейдж «N изменено» в шапке настроек и подсветка строки,
 * которую пользователь поменял. Хранилище менять не требуется — функции
 * чистые и работают с любым снимком настроек.
 */
import { DEFAULT_SETTINGS } from "./defaults";
import type { SettingKey, SettingsState } from "./types";

/** Все ключи настроек в порядке объявления. */
export const SETTING_KEYS = Object.keys(DEFAULT_SETTINGS) as SettingKey[];

/** Изменилась ли конкретная настройка относительно значения по умолчанию. */
export function isChanged(settings: SettingsState, key: SettingKey): boolean {
  return settings[key] !== DEFAULT_SETTINGS[key];
}

/** Ключи, отличающиеся от значений по умолчанию. */
export function changedKeys(settings: SettingsState): SettingKey[] {
  return SETTING_KEYS.filter((key) => isChanged(settings, key));
}

/** Сколько настроек отличается от значений по умолчанию. */
export function countChanged(settings: SettingsState): number {
  return changedKeys(settings).length;
}
