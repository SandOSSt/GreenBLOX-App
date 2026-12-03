// Прозрачность + затемнение аватара при приближении камеры — как в Roblox.
//
// В РБ, когда камера подъезжает к персонажу, тело плавно гаснет: сначала
// становится полупрозрачным, а у самого лица исчезает совсем, чтобы не
// закрывать игроку обзор. Здесь это делается материалами: у каждой части
// аватара свой материал, поэтому фейд — просто opacity + масштаб цвета.
//
// ГЛАВНОЕ про дистанции: гашение начинается ТОЛЬКО когда камера уже вплотную
// к персонажу (~3 юнита — это меньше двух его ростов), а не «сразу как только
// тронул колесо». Прошлое окно 6.5…0.6 заставляло тело мутнеть, стоило чуть
// приблизить камеру, хотя до головы оставалось ещё полкарты.

import * as THREE from "three";

/** Дистанция, с которой аватар начинает гаснуть. Дальше — полностью плотный. */
export const AVATAR_FADE_START_DIST = 2.8;
/** Дистанция, на которой аватар пропадает совсем. Ближе — невидим.
 *
 *  Стоит ровно на пороге первого лица: тело исчезает ровно там, где камера
 *  приезжает в глаз, поэтому «пропажа» персонажа не читается как рывок. */
export const AVATAR_FADE_END_DIST = 0.45;
/** Насколько тёмным становится цвет у самого лица (1 = не темнить). */
const FADE_DARKNESS = 0.35;

/**
 * Кривая гашения: 1 — аватар плотный, 0 — полностью невидим.
 *
 * Одна функция и на движок, и на тесты: «где начинается гашение» не может
 * разойтись в двух местах. Края сглажены (smoothstep) — и начало, и полное
 * исчезновение читаются мягко, без щелчка на границах.
 */
export function avatarFadeAlpha(distance: number): number {
  const t =
    (distance - AVATAR_FADE_END_DIST) / (AVATAR_FADE_START_DIST - AVATAR_FADE_END_DIST);
  const clamped = t < 0 ? 0 : t > 1 ? 1 : t;
  return clamped * clamped * (3 - 2 * clamped);
}

/** Базовое (непрозрачное) состояние материала — чтобы фейд можно было снять. */
interface MaterialBase {
  transparent: boolean;
  opacity: number;
  depthWrite: boolean;
  color: THREE.Color;
}

/**
 * Фейд локального аватара. Один экземпляр на движок.
 *
 * Материалы запоминаются при первом касании, поэтому повторные кадры всего
 * лишь переписывают униформы (opacity/color) — это бесплатно. Перекомпиляция
 * шейдера (`needsUpdate`) зажигается ТОЛЬКО на границе «плотный ↔ прозрачный»,
 * иначе каждый кадр зума стоил бы полной пересборки программы.
 */
export class AvatarFade {
  private base = new Map<THREE.Material, MaterialBase>();
  private applied = 1;

  /** Текущая применённая прозрачность (1 = аватар полностью плотный). */
  get alpha(): number {
    return this.applied;
  }

  /**
   * Применить прозрачность ко всем мешам внутри `root`.
   * alpha = 1 — как было, alpha = 0 — аватар полностью невидим.
   */
  apply(root: THREE.Object3D, alpha: number): void {
    const clamped = alpha < 0 ? 0 : alpha > 1 ? 1 : alpha;
    if (clamped === this.applied) return;
    this.applied = clamped;
    this.write(root, clamped);
  }

  /**
   * Перезаписать материалы текущей альфой, даже если она не менялась.
   *
   * Нужен, пока аватар полупрозрачный: предметы каталога приезжают
   * асинхронно (импортированные модели — отдельным запросом), и их меши
   * появляются уже после фейда. Новый материал запоминается в базе в тот
   * момент, когда он ещё не тронут, поэтому повторная запись просто доводит
   * его до текущей прозрачности. Вызывается только при alpha < 1, так что на
   * обычной игре не стоит ничего.
   */
  refresh(root: THREE.Object3D): void {
    this.write(root, this.applied);
  }

  /**
   * Снять фейд, забыть базовые значения и наложить его заново.
   *
   * Нужен после перекраски аватара (инвентарь/примерочная) и после надевания
   * предметов: их материалы создаются заново, и «нормой» для них становится то,
   * что в них лежит СЕЙЧАС. Порядок обязателен — сначала возвращаем старые
   * материалы к базе, иначе новые цвета были бы затёрты старым снимком.
   */
  reset(root: THREE.Object3D): void {
    this.write(root, 1);
    this.base.clear();
    this.write(root, this.applied);
  }

  private write(root: THREE.Object3D, alpha: number): void {
    const faded = alpha < 0.999;
    // Затемнение идёт по КВАДРАТУ альфы: пока тело просто полупрозрачное, оно
    // почти не темнеет, а у самого лица гаснет заметно сильнее. Линейная кривая
    // начинала темнить одновременно с прозрачностью, из-за чего персонаж
    // «грязнел» задолго до того, как камера подъезжала к нему.
    const colorScale = FADE_DARKNESS + (1 - FADE_DARKNESS) * alpha * alpha;

    root.traverse((child) => {
      const mesh = child as THREE.Mesh;
      if (!(mesh as { isMesh?: boolean }).isMesh) return;
      const list = Array.isArray(mesh.material) ? mesh.material : [mesh.material];
      for (const entry of list) {
        if (!entry) continue;
        // Аватар носит Standard/Lambert-материалы, у которых есть color; сам
        // THREE.Material цвета не объявляет, отсюда пересечение типов.
        const material = entry as THREE.Material & { color?: THREE.Color };

        let base = this.base.get(material);
        if (!base) {
          base = {
            transparent: material.transparent,
            opacity: material.opacity,
            depthWrite: material.depthWrite,
            color: material.color ? material.color.clone() : new THREE.Color(1, 1, 1),
          };
          this.base.set(material, base);
        }

        // Плотность и затемнение — обычные униформы, перекомпиляции не требуют.
        material.opacity = base.opacity * alpha;
        if (material.color) {
          material.color.setRGB(
            base.color.r * colorScale,
            base.color.g * colorScale,
            base.color.b * colorScale,
          );
        }

        // А вот флаги меняют саму программу — их трогаем только на границе
        // «плотный ↔ прозрачный» и только тогда просим пересборку.
        const nextTransparent = faded || base.transparent;
        const nextDepthWrite = faded ? false : base.depthWrite;
        let flagsChanged = false;
        if (material.transparent !== nextTransparent) {
          material.transparent = nextTransparent;
          flagsChanged = true;
        }
        if (material.depthWrite !== nextDepthWrite) {
          material.depthWrite = nextDepthWrite;
          flagsChanged = true;
        }
        // Полупрозрачный аватар не пишет глубину: иначе его части взаимно
        // перекрываются и «просвечивают» пятнами вместо ровного гашения.
        if (flagsChanged) material.needsUpdate = true;
      }
    });
  }
}
