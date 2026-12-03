import type { CatalogItem } from "../../social/api";

const HEX_RE = /^#[0-9a-fA-F]{6}$/;

/** Цвет-заглушка из визуальных данных предмета (как в карточке магазина). */
export function itemColor(data: Record<string, unknown> | undefined): string {
  const color = data?.color;
  return typeof color === "string" && HEX_RE.test(color) ? color : "#1ed760";
}

/**
 * Готовая картинка предмета (PNG в data URL), если создатель её загрузил.
 * Пустая строка — значит рисуем цветной квадрат-заглушку.
 */
export function itemThumbnail(item: CatalogItem): string {
  return item.thumbnail && item.thumbnail.startsWith("data:image/") ? item.thumbnail : "";
}

/** Цена с разделителями разрядов (2500 → 2 500). */
export function formatPrice(value: number): string {
  return value.toLocaleString("ru-RU");
}
