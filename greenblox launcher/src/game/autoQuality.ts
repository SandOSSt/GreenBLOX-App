// Авто-режим графики («Настройки → Режим графики → Авто»).
//
// Две ступени:
//   1. `probeDevice()` — мгновенный снимок железа (ядра, память, строка GPU,
//      лимиты контекста). Даёт СТАРТОВЫЙ уровень, с которого не стыдно начать
//      даже до первого кадра.
//   2. `AutoQualityController` — адаптивная подстройка по фактическому FPS:
//      поднимает качество, пока кадры держатся, и опускает, когда перестают.
//      Именно она делает настройки «идеальными для ПК, на котором играют» —
//      статичная эвристика не может знать, что на этой машине в этой карте
//      реально тянется.
//
// Модуль намеренно не знает про THREE-сцену и RobloxEngine: на вход только
// снимок железа и тайминги кадров, на выходе — число 1..MAX_QUALITY.

import type { WebGLRenderer } from "three";

/** Верхняя граница уровня качества — зеркало RobloxEngine.MAX_QUALITY. */
export const AUTO_MAX_QUALITY = 10;
/** Нижняя граница: 1 — самый дешёвый кадр (теней нет, 0.75× разрешение). */
export const AUTO_MIN_QUALITY = 1;

/** Снимок железа, снятый через WebGL-контекст и navigator. */
export interface DeviceProfile {
  /** Строка рендерера из WEBGL_debug_renderer_info (пустая, если браузер её прячет). */
  gpu: string;
  cores: number;
  memoryGb: number;
  /** Программный растеризатор (SwiftShader и т.п.) — играть в 3D на нём нельзя. */
  isSoftwareRenderer: boolean;
  maxTextureSize: number;
  maxAnisotropy: number;
}

/** Подстроки, по которым драйвер выдаёт себя за программный рендерер. */
const SOFTWARE_RENDERER_HINTS = [
  "swiftshader",
  "software rasterizer",
  "softwarerasterizer",
  "llvmpipe",
  "basic render",
  "microsoft basic",
];

/** Уровни GPU по строке рендерера: чем свежее/мощнее железо, тем больше очков. */
const GPU_TIERS: readonly { test: RegExp; score: number }[] = [
  { test: /rtx\s*(40|50)\d0|rx\s*(7|9)\d00|arc\s*[ab]\d{3}/i, score: 4 },
  { test: /rtx\s*(20|30)\d0|rx\s*6\d00|apple\s*m[2-9]|iris\s*xe\s*max/i, score: 3 },
  { test: /gtx\s*(16|10)\d0|rx\s*(4|5)\d0|vega|apple\s*m1|iris\s*xe/i, score: 2 },
  { test: /gtx|radeon|intel.*(uhd|iris|hd)\s*(6|7)\d0/i, score: 1 },
  { test: /intel|uhd|hd graphics|adreno|mali|powervr/i, score: 0 },
];

/** Разбор строки рендерера в очки 0..4. Неизвестная строка — середина. */
function gpuScore(gpu: string): number {
  if (!gpu) return 2;
  for (const tier of GPU_TIERS) {
    if (tier.test.test(gpu)) return tier.score;
  }
  return 2;
}

/** Снять профиль железа с живого WebGL-контекста. Никогда не бросает. */
export function probeDevice(renderer: WebGLRenderer): DeviceProfile {
  let gpu = "";
  try {
    const gl = renderer.getContext();
    const ext = gl.getExtension("WEBGL_debug_renderer_info");
    if (ext) {
      const value = gl.getParameter((ext as { UNMASKED_RENDERER_WEBGL: number }).UNMASKED_RENDERER_WEBGL);
      if (typeof value === "string") gpu = value;
    }
  } catch {
    // Браузер запретил читать строку GPU — работаем без неё.
  }

  const nav = typeof navigator !== "undefined" ? navigator : undefined;
  const memoryGb =
    (nav as unknown as { deviceMemory?: number } | undefined)?.deviceMemory ?? 8;
  const cores = nav?.hardwareConcurrency ?? 8;
  const lower = gpu.toLowerCase();

  let maxAnisotropy = 1;
  try {
    maxAnisotropy = renderer.capabilities.getMaxAnisotropy();
  } catch {
    // Контекст потерян — анизотропия не критична для стартового уровня.
  }

  return {
    gpu,
    cores,
    memoryGb,
    isSoftwareRenderer: SOFTWARE_RENDERER_HINTS.some((hint) => lower.includes(hint)),
    maxTextureSize: renderer.capabilities.maxTextureSize,
    maxAnisotropy,
  };
}

/**
 * Стартовый уровень качества из профиля железа. Диапазон намеренно обрезан
 * сверху: 9..10 не выдаём авансом, их доставит адаптивный контроллер — только
 * если кадры реально держатся.
 */
export function recommendedQuality(profile: DeviceProfile): number {
  if (profile.isSoftwareRenderer) return AUTO_MIN_QUALITY;

  let score = 0;
  score += profile.cores >= 8 ? 2 : profile.cores >= 4 ? 1 : 0;
  score += profile.memoryGb >= 8 ? 2 : profile.memoryGb >= 4 ? 1 : 0;
  score += profile.maxTextureSize >= 8192 ? 2 : profile.maxTextureSize >= 4096 ? 1 : 0;
  score += gpuScore(profile.gpu);

  // 0..10 очков → 1..8.
  const level = 1 + Math.round((score / 10) * 7);
  return Math.min(8, Math.max(AUTO_MIN_QUALITY, level));
}

/** Настройки адаптивного контроллера. */
export interface AutoQualityOptions {
  minLevel?: number;
  maxLevel?: number;
  /** Ниже этого среднего FPS качество опускается. */
  dropFps?: number;
  /** На этом среднем FPS (и выше) качество поднимается. */
  riseFps?: number;
  /** Сколько секунд не трогать качество после запуска (прогрев, компиляция шейдеров). */
  warmupSeconds?: number;
  /** Длина окна усреднения FPS. */
  windowSeconds?: number;
  /** Пауза между изменениями уровня — без неё контроллер «дёргался» бы. */
  cooldownSeconds?: number;
}

/**
 * Подбирает уровень качества под фактический FPS.
 *
 * Алгоритм — подъём с запоминанием «потолка»: качество растёт, пока окно
 * усреднения держится выше `riseFps`, и как только оно проваливается ниже
 * `dropFps`, уровень опускается, а новый уровень становится потолком. Так
 * контроллер сходится к максимуму, который ЭТА машина реально тянет, и не
 * начинает бесконечно колебаться между двумя соседними уровнями.
 */
export class AutoQualityController {
  level: number;

  private readonly minLevel: number;
  private readonly maxLevel: number;
  private readonly dropFps: number;
  private readonly riseFps: number;
  private readonly windowSeconds: number;
  private readonly cooldownSeconds: number;

  /** Потолок, найденный на практике: выше него подниматься нельзя. */
  private ceiling: number;
  private warmup: number;
  private cooldown = 0;
  private windowTime = 0;
  private windowFrames = 0;
  private stableWindows = 0;

  constructor(level: number, options: AutoQualityOptions = {}) {
    this.minLevel = options.minLevel ?? AUTO_MIN_QUALITY;
    this.maxLevel = options.maxLevel ?? AUTO_MAX_QUALITY;
    this.dropFps = options.dropFps ?? 50;
    this.riseFps = options.riseFps ?? 57;
    this.windowSeconds = options.windowSeconds ?? 1.5;
    this.cooldownSeconds = options.cooldownSeconds ?? 2;
    this.warmup = options.warmupSeconds ?? 3;

    this.level = this.clamp(level);
    this.ceiling = this.maxLevel;
  }

  private clamp(level: number): number {
    return Math.max(this.minLevel, Math.min(this.maxLevel, Math.round(level)));
  }

  /**
   * Скормить контроллеру один кадр. `dt` — РЕАЛЬНОЕ время кадра в секундах
   * (не обрезанное клампом движка: иначе на просевших кадрах окно считалось бы
   * короче, чем оно есть, и FPS выглядел бы выше реального).
   *
   * @returns новый уровень, если контроллер решил его сменить, иначе null.
   */
  update(dt: number): number | null {
    if (!(dt > 0) || !Number.isFinite(dt)) return null;

    if (this.warmup > 0) {
      this.warmup -= dt;
      return null;
    }

    if (this.cooldown > 0) this.cooldown = Math.max(0, this.cooldown - dt);

    this.windowTime += dt;
    this.windowFrames += 1;
    if (this.windowTime < this.windowSeconds) return null;

    const averageFps = this.windowFrames / this.windowTime;
    this.windowTime = 0;
    this.windowFrames = 0;

    if (this.cooldown > 0) return null;

    if (averageFps < this.dropFps) {
      // Очень плохо — шагаем сразу через уровень, иначе спуск займёт полминуты.
      const step = averageFps < this.dropFps * 0.6 ? 2 : 1;
      const next = this.clamp(this.level - step);
      if (next === this.level) return null;
      this.level = next;
      // Уровень, на котором стало плохо, — это и есть реальный потолок машины.
      this.ceiling = Math.min(this.ceiling, next);
      this.cooldown = this.cooldownSeconds;
      this.stableWindows = 0;
      return next;
    }

    if (averageFps >= this.riseFps) {
      this.stableWindows += 1;
      // Два стабильных окна подряд — апгрейд не «на удаче одного кадра».
      if (this.stableWindows >= 2 && this.level < this.ceiling) {
        this.level = this.clamp(this.level + 1);
        this.cooldown = this.cooldownSeconds;
        this.stableWindows = 0;
        return this.level;
      }
      return null;
    }

    // Между порогами — мёртвая зона, качество не трогаем.
    this.stableWindows = 0;
    return null;
  }
}
