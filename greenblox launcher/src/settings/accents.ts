/**
 * Быстрые пресеты акцентного цвета для вкладки «Внешний вид».
 *
 * В настройках хранится только hex-строка (`accent`), а не идентификатор:
 * так пользователь может выбрать «свой» цвет пипеткой, и хранилище не знает
 * разницы между пресетом и произвольным значением. Здесь — подборка готовых
 * цветов для строки быстрого выбора.
 */
import type { AccentPresetId } from "./types";

export type AccentPreset = {
  id: AccentPresetId;
  /** Hex-цвет, который попадёт в настройку `accent`. */
  color: string;
};

export const ACCENT_PRESETS: AccentPreset[] = [
  { id: "emerald", color: "#23d97f" },
  { id: "mint", color: "#2dd4bf" },
  { id: "sky", color: "#38bdf8" },
  { id: "violet", color: "#8b5cf6" },
  { id: "sunset", color: "#fb7185" },
  { id: "rose", color: "#f472b6" },
  { id: "amber", color: "#f59e0b" },
];

/** Пресет по цвету — чтобы подсветить активный кружок. */
export function isAccentPreset(color: string): boolean {
  return ACCENT_PRESETS.some(
    (preset) => preset.color.toLowerCase() === color.toLowerCase()
  );
}

/** Проверка, что строка — валидный hex-цвет вида `#rrggbb`. */
export function isHexColor(value: string): boolean {
  return /^#[0-9a-fA-F]{6}$/.test(value);
}
