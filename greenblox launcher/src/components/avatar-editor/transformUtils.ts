import type { CatalogItem, ItemTransform } from "../../social/api";

const ZERO = { x: 0, y: 0, z: 0 };
const ONE = { x: 1, y: 1, z: 1 };

/** Прочитать 3D-вектор из `data` (offset/rotation/scale) с фолбэком по осям. */
function readVec(
  data: Record<string, unknown>,
  key: string,
  fallback: { x: number; y: number; z: number }
): { x: number; y: number; z: number } {
  const raw = data[key];
  if (raw && typeof raw === "object") {
    const v = raw as Record<string, unknown>;
    return {
      x: typeof v.x === "number" ? v.x : fallback.x,
      y: typeof v.y === "number" ? v.y : fallback.y,
      z: typeof v.z === "number" ? v.z : fallback.z,
    };
  }
  // Некоторые предметы хранят масштаб/смещение одним числом (равномерно по осям).
  if (typeof raw === "number") return { x: raw, y: raw, z: raw };
  return { ...fallback };
}

/** Текущее положение предмета на аватаре (per-wearer transform из `data`). */
export function itemTransformOf(item: CatalogItem): ItemTransform {
  const data = item.data ?? {};
  return {
    offset: readVec(data, "offset", ZERO),
    rotation: readVec(data, "rotation", ZERO),
    scale: readVec(data, "scale", ONE),
  };
}

/** Исходное положение от создателя предмета (`baseData` — кнопка «Сбросить»). */
export function baseTransformOf(item: CatalogItem): ItemTransform {
  const data = item.baseData ?? item.data ?? {};
  return {
    offset: readVec(data, "offset", ZERO),
    rotation: readVec(data, "rotation", ZERO),
    scale: readVec(data, "scale", ONE),
  };
}
