import type { TranslationKey } from "../../i18n";
import type { CatalogItem, CatalogItemType } from "../../social/api";

/** Тип предмета → ключ перевода (переиспользует существующий словарь магазина). */
export const TYPE_LABEL_KEY: Record<CatalogItemType, TranslationKey> = {
  hat: "shopCategoryHats",
  face: "shopCategoryFaces",
  shirt: "shopCategoryShirts",
  pants: "shopCategoryPants",
  accessory: "shopCategoryAccessories",
  gear: "marketTypeGear",
};

const HEX_COLOR = /^#[0-9a-fA-F]{6}$/;

/** Цвет-плашка предмета из его `data.color` (фолбэк — фирменный зелёный). */
export function colorOf(item: CatalogItem): string {
  const value = item.data?.color;
  return typeof value === "string" && HEX_COLOR.test(value) ? value : "#1ed760";
}

/** Реальная миниатюра предмета (data-URL PNG) или "" — тогда рисуем цвет-плашку. */
export function thumbOf(item: CatalogItem): string {
  return item.thumbnail && item.thumbnail.startsWith("data:image/") ? item.thumbnail : "";
}

/** Дата создания предмета в коротком локализованном формате. */
export function createdLabel(item: CatalogItem): string {
  const ts = Date.parse(item.createdAt);
  if (Number.isNaN(ts)) return "—";
  return new Date(ts).toLocaleDateString(undefined, {
    year: "numeric",
    month: "short",
    day: "2-digit",
  });
}
