/**
 * Каталог тем оформления.
 *
 * Названия тем — это имена собственные («Cyberpunk Neon»), они одинаковы во
 * всех языках, поэтому подпись описания берётся из i18n, а имя — литералом.
 * `accent` и `bg` нужны для кружка-превью, реальные цвета живут в index.css
 * и подключаются через `html[data-theme="…"]`.
 */
import type { TranslationKey } from "../i18n";
import type { ThemeId } from "./types";

export type ThemeMeta = {
  id: ThemeId;
  /** Имя темы для карточки выбора. */
  name: string;
  /** Ключ перевода короткого описания. */
  descKey: TranslationKey;
  /** Цвет акцента — точка-превью и подложка иконки. */
  accent: string;
  /** Фоновый цвет — второй кружок в превью. */
  bg: string;
  /** Светлая тема требует инвертированных текстов и иконок. */
  light?: boolean;
};

export const THEMES: ThemeMeta[] = [
  {
    id: "greenblox",
    name: "GreenBlox Classic",
    descKey: "themeClassicDesc",
    accent: "#23d97f",
    bg: "#0b0f0d",
  },
  {
    id: "emerald",
    name: "Emerald Mint",
    descKey: "themeEmeraldDesc",
    accent: "#10b981",
    bg: "#0b1a14",
  },
  {
    id: "midnight",
    name: "Midnight Blue",
    descKey: "themeMidnightDesc",
    accent: "#3b82f6",
    bg: "#070b18",
  },
  {
    id: "cyberpunk",
    name: "Cyberpunk Neon",
    descKey: "themeCyberpunkDesc",
    accent: "#00e5a3",
    bg: "#0a0914",
  },
  {
    id: "sunset",
    name: "Sunset Blaze",
    descKey: "themeSunsetDesc",
    accent: "#fb7185",
    bg: "#1a0f12",
  },
  {
    id: "rose",
    name: "Rose Quartz",
    descKey: "themeRoseDesc",
    accent: "#f472b6",
    bg: "#180d15",
  },
  {
    id: "onyx",
    name: "Onyx Pitch",
    descKey: "themeOnyxDesc",
    accent: "#38bdf8",
    bg: "#050505",
  },
  {
    id: "pure-black",
    name: "Pure Black",
    descKey: "themeBlackDesc",
    accent: "#23d97f",
    bg: "#000000",
  },
  {
    id: "amoled",
    name: "AMOLED True Black",
    descKey: "themeAmoledDesc",
    accent: "#4ade80",
    bg: "#000000",
  },
  {
    id: "roblox-light",
    name: "Roblox Light",
    descKey: "themeLightDesc",
    accent: "#0ea472",
    bg: "#f2f2f2",
    light: true,
  },
];

export const DEFAULT_THEME: ThemeId = "greenblox";

/** Метаданные темы по идентификатору (никогда не undefined). */
export function getThemeMeta(id: ThemeId): ThemeMeta {
  return THEMES.find((theme) => theme.id === id) ?? THEMES[0];
}

export function isThemeId(value: unknown): value is ThemeId {
  return typeof value === "string" && THEMES.some((theme) => theme.id === value);
}
