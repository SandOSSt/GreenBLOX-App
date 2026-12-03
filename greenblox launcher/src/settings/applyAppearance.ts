/**
 * Перенос настроек внешнего вида в CSS.
 *
 * Все визуальные переключатели работают через атрибуты `data-*` на `<html>`
 * плюс несколько CSS-переменных — так тему можно менять без перерисовки React.
 * index.css читает эти атрибуты и подменяет значения `--gb-*`.
 */
import type { SettingsState } from "./types";

/** CSS-переменные, которые переопределяются выбором акцента. */
const ACCENT_VARS = [
  "--gb-accent",
  "--gb-accent-2",
  "--gb-accent-soft",
  "--gb-accent-line",
  "--gb-glow",
] as const;

/** Размытие «стекла» по умолчанию, когда пользователь не задал своё. */
const DEFAULT_BLUR = 22;

/** Масштаб шрифта интерфейса, % от базового размера. */
const FONT_SCALE: Record<SettingsState["fontScale"], string> = {
  small: "93.75%",
  normal: "100%",
  large: "106.25%",
  huge: "112.5%",
};

/** Множитель плотности интерфейса. */
const DENSITY_SCALE: Record<SettingsState["density"], string> = {
  compact: "0.88",
  normal: "1",
  spacious: "1.12",
};

/** Радиус скругления, который подставляется в --gb-radius. */
const RADIUS: Record<SettingsState["cornerRadius"], string> = {
  sharp: "6px",
  soft: "14px",
  round: "22px",
};

/** Собрать rgba-цвет из hex и прозрачности. */
function withAlpha(hex: string, alpha: number): string {
  const normalised = hex.replace("#", "");
  if (normalised.length !== 6) return hex;
  const value = Number.parseInt(normalised, 16);
  if (Number.isNaN(value)) return hex;
  const r = (value >> 16) & 255;
  const g = (value >> 8) & 255;
  const b = value & 255;
  return `rgba(${r}, ${g}, ${b}, ${alpha})`;
}

/** Убрать переопределение акцента — вернуть цвет текущей темы. */
function clearAccent(root: HTMLElement): void {
  ACCENT_VARS.forEach((name) => root.style.removeProperty(name));
}

/** Подставить акцент пользователя во все производные переменные. */
function applyAccent(root: HTMLElement, accent: string): void {
  if (!accent) {
    clearAccent(root);
    return;
  }
  root.style.setProperty("--gb-accent", accent);
  root.style.setProperty("--gb-accent-2", accent);
  root.style.setProperty("--gb-accent-soft", withAlpha(accent, 0.14));
  root.style.setProperty("--gb-accent-line", withAlpha(accent, 0.36));
  root.style.setProperty("--gb-glow", withAlpha(accent, 0.34));
}

/**
 * Применить внешний вид к документу.
 *
 * Вызывается при каждом изменении настроек; в не-браузерной среде (SSR, тесты)
 * молча ничего не делает.
 */
export function applyAppearance(settings: SettingsState): void {
  if (typeof document === "undefined") return;
  const root = document.documentElement;

  root.dataset.theme = settings.theme;
  root.dataset.density = settings.density;
  root.dataset.radius = settings.cornerRadius;
  root.dataset.motion = settings.reducedMotion || !settings.animations ? "reduced" : "full";
  root.dataset.glass = settings.glassEffects ? "on" : "off";
  root.dataset.grain = settings.grainOverlay ? "on" : "off";
  root.dataset.rail = settings.compactRail ? "compact" : "normal";
  root.dataset.glow = settings.showTilesGlow ? "on" : "off";

  // Новые переключатели внешнего вида.
  root.dataset.background = settings.background;
  root.dataset.contrast = settings.highContrast ? "high" : "normal";
  root.dataset.colorblind = settings.colorBlind;
  root.dataset.sidebar = settings.sidebarLabels ? "labeled" : "icons";
  root.dataset.sidebarPosition = settings.sidebarPosition;
  root.dataset.avatar = settings.avatarShape;
  root.dataset.compactCards = settings.compactCards ? "on" : "off";
  root.dataset.cardShadow = settings.cardShadow ? "on" : "off";
  root.dataset.accentGradient = settings.accentGradient ? "on" : "off";
  root.dataset.animatedBg = settings.animatedBackground ? "on" : "off";

  root.style.fontSize = FONT_SCALE[settings.fontScale] ?? FONT_SCALE.normal;
  root.style.setProperty("--gb-radius", RADIUS[settings.cornerRadius] ?? RADIUS.soft);
  root.style.setProperty(
    "--gb-density",
    DENSITY_SCALE[settings.density] ?? DENSITY_SCALE.normal
  );

  // Сила размытия: выключенное «стекло» делает панели плотными.
  const blur = settings.glassEffects
    ? settings.blurStrength > 0
      ? settings.blurStrength
      : DEFAULT_BLUR
    : 0;
  root.style.setProperty("--gb-blur", `${blur}px`);

  // Прозрачность панелей и яркость картинки — долями, а не процентами.
  root.style.setProperty(
    "--gb-panel-alpha",
    String(Math.min(1, Math.max(0.35, settings.panelOpacity / 100)))
  );
  root.style.setProperty("--gb-brightness", String(settings.brightness / 100));

  applyAccent(root, settings.accent);
}
