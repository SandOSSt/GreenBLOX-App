// Shared types + constants for the GreenBlox in-game (Esc) menu.
// Split out of GameMenu.tsx so every tab module and GameSession can import the
// contract without pulling in the whole menu component tree.

import type { CameraMode, ControlScheme } from "../../game/RobloxEngine";
import type { Quality } from "../../settings/types";

/** Graphics preset selectable from Настройки → Режим графики. */
export type GraphicsMode = "auto" | "low" | "medium" | "high" | "ultra";

/** Full settings payload exchanged between GameSession and the menu. */
export type GameMenuSettings = {
  /** Mouse look sensitivity (radians per pixel), 0.0006 .. 0.0042. */
  sensitivity: number;
  /** Graphics quality slider, 1..10 (see RobloxEngine.MAX_QUALITY). */
  quality: number;
  /** Volumetric clouds toggle (independent render lever). */
  clouds: boolean;
  /** Preset that writes quality + shadows + clouds at once. */
  graphicsMode: GraphicsMode;
  /** Camera behaviour: classic third-person, free orbit, first-person. */
  cameraMode: CameraMode;
  /** Movement scheme: WASD, arrow keys, or click-to-move. */
  controlScheme: ControlScheme;
  /** Sound volume slider, 0..10 (scaled to 0..1 before hitting the engine). */
  volume: number;
  /** Fullscreen toggle — applied to the document, not the engine. */
  fullscreen: boolean;
  /** Sun shadow pass toggle (independent of the quality level). */
  shadows: boolean;
  /** Show the small FPS badge while playing. */
  showFps: boolean;
  /** Show the in-game chat control and allow opening the chat panel. */
  showChat: boolean;
  /** Show the in-game leaderboard. */
  showLeaderboard: boolean;
};

/** Player row rendered by the Игроки tab (also used by the HUD leaderboard). */
export type MenuPlayer = {
  userId: number;
  name: string;
  avatarColor: string;
  coins?: number;
  deaths?: number;
  stage?: number;
  won?: boolean;
  isMe?: boolean;
  isHost?: boolean;
  /** Активна ли у игрока подписка Premium — золотой значок у ника. */
  premium?: boolean;
};

/** The five top-level tabs in the in-game UI Pack menu. */
export type MenuTabId =
  | "people"
  | "report"
  | "recording"
  | "settings"
  | "help";

/** Upper bound of the quality slider — mirrors RobloxEngine.MAX_QUALITY. */
export const MAX_QUALITY = 10;

/** Upper bound of the volume slider (display value, not 0..1). */
export const MAX_VOLUME = 10;

/** Default sensitivity and quality — the "Отсутствие настроек" baseline. */
export const DEFAULT_MENU_SETTINGS: GameMenuSettings = {
  sensitivity: 0.0018,
  quality: 6,
  clouds: true,
  graphicsMode: "auto",
  cameraMode: "classic",
  controlScheme: "keyboard",
  volume: 7,
  fullscreen: false,
  shadows: true,
  showFps: false,
  showChat: true,
  showLeaderboard: true,
};

/** What each graphics preset writes into the individual render levers.
 *
 *  Поля ниже — только СТАРТОВАЯ подстановка в слайдеры. В режиме «Авто» движок
 *  перезаписывает уровень сам (см. RobloxEngine.setAutoQualityEnabled), а сам
 *  теневой проход дополнительно гейтится уровнем: ниже SHADOW_MIN_QUALITY (3)
 *  тени выключены ЦЕЛИКОМ, а на 1–2 нет облаков. Поэтому пресет `low`
 *  гарантирует отсутствие теней даже при включённом тумблере «Тени». */
export const GRAPHICS_PRESETS: Record<
  GraphicsMode,
  { quality: number; shadows: boolean; clouds: boolean }
> = {
  auto: { quality: 6, shadows: true, clouds: true },
  low: { quality: 2, shadows: false, clouds: false },
  medium: { quality: 4, shadows: true, clouds: true },
  high: { quality: 7, shadows: true, clouds: true },
  ultra: { quality: 10, shadows: true, clouds: true },
};

/** Настройка графики лаунчера → пресет внутриигрового меню. */
export const LAUNCHER_QUALITY_TO_MODE: Record<Quality, GraphicsMode> = {
  low: "low",
  medium: "medium",
  high: "high",
  ultra: "ultra",
};

/**
 * Стартовые настройки Esc-меню из настроек лаунчера (вкладка «Графика»).
 *
 * Тумблер теней лаунчера уважается, но движок всё равно выключит теневой
 * проход, если уровень ниже SHADOW_MIN_QUALITY — так «низкое» качество в
 * лаунчере действительно убирает тени.
 */
export function menuSettingsFromLauncher(
  mode: GraphicsMode,
  shadows: boolean,
): GameMenuSettings {
  const preset = GRAPHICS_PRESETS[mode];
  return {
    ...DEFAULT_MENU_SETTINGS,
    graphicsMode: mode,
    quality: preset.quality,
    clouds: preset.clouds,
    shadows: preset.shadows && shadows,
  };
}

export const GRAPHICS_MODE_LABELS: Record<GraphicsMode, string> = {
  auto: "Авто",
  low: "Низкий",
  medium: "Средний",
  high: "Высокий",
  ultra: "Ультра",
};

export const CAMERA_MODE_LABELS: Record<CameraMode, string> = {
  classic: "Классическая",
  free: "Свободная",
  first: "От первого лица",
};

export const CONTROL_SCHEME_LABELS: Record<ControlScheme, string> = {
  keyboard: "Клавиатура",
  arrows: "Стрелки",
  mouse: "Мышь",
};

export const GRAPHICS_MODES: GraphicsMode[] = ["auto", "low", "medium", "high", "ultra"];
export const CAMERA_MODES: CameraMode[] = ["classic", "free", "first"];
export const CONTROL_SCHEMES: ControlScheme[] = ["keyboard", "arrows", "mouse"];
