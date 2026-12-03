import type { CatalogItemType } from "../../social/api";

/**
 * Типы предметов, положение которых игрок может подгонять на теле аватара
 * (сдвиг/поворот/масштаб через `saveItemTransform`). Одежда и лицо садятся по
 * фиксированным слотам и не двигаются.
 */
export const POSITIONABLE_TYPES: CatalogItemType[] = ["hat", "accessory", "gear"];

/** Можно ли двигать предмет этого типа. */
export function isPositionable(type: CatalogItemType): boolean {
  return POSITIONABLE_TYPES.includes(type);
}
