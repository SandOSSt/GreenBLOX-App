import type { CatalogItem, CatalogItemType } from "../../social/api";
import type { TranslationKey } from "../../i18n";
import type { MarketCategory, MarketFilters, PriceFilter, SortFilter } from "./types";

/** Категории витрины в порядке отображения. */
export const CATEGORY_OPTIONS: { id: MarketCategory; labelKey: TranslationKey }[] = [
  { id: "all", labelKey: "marketCategoryAll" },
  { id: "accessories", labelKey: "marketCategoryAccessories" },
  { id: "clothing", labelKey: "marketCategoryClothing" },
  { id: "heads", labelKey: "marketCategoryHeads" },
  { id: "gear", labelKey: "marketCategoryGear" },
];

export const PRICE_OPTIONS: { id: PriceFilter; labelKey: TranslationKey }[] = [
  { id: "any", labelKey: "marketPriceAny" },
  { id: "0-75", labelKey: "marketPriceUnder" },
  { id: "75-100", labelKey: "marketPriceRange" },
  { id: "100-9999", labelKey: "marketPriceAbove" },
];

export const SORT_OPTIONS: { id: SortFilter; labelKey: TranslationKey }[] = [
  { id: "rel", labelKey: "marketSortRelevance" },
  { id: "plh", labelKey: "marketSortPriceLow" },
  { id: "phl", labelKey: "marketSortPriceHigh" },
  { id: "new", labelKey: "marketSortNewest" },
];

/** Подпись типа предмета (используется в карточке и на странице предмета). */
export const TYPE_LABEL_KEY: Record<CatalogItemType, TranslationKey> = {
  hat: "shopCategoryHats",
  face: "shopCategoryFaces",
  shirt: "shopCategoryShirts",
  pants: "shopCategoryPants",
  accessory: "shopCategoryAccessories",
  gear: "marketTypeGear",
};

/** Имя создателя предмета — с фолбэком, если бэкенд не отдал ownerName. */
export function creatorOf(item: CatalogItem): string {
  return item.ownerName?.trim() || "GreenBlox";
}

/** Категория витрины по реальному типу предмета каталога. */
export function categoryOf(type: CatalogItemType): MarketCategory {
  switch (type) {
    case "hat":
    case "accessory":
      return "accessories";
    case "shirt":
    case "pants":
      return "clothing";
    case "face":
      return "heads";
    default:
      return "gear";
  }
}

/**
 * Категория витрины для предмета: сначала явный выбор создателя
 * (`data.category`, который тот задал в студии), иначе — по типу предмета.
 */
export function categoryOfItem(item: CatalogItem): MarketCategory {
  const raw = item.data?.category;
  if (raw === "accessories" || raw === "clothing" || raw === "heads" || raw === "gear") {
    return raw;
  }
  return categoryOf(item.type);
}

/** Уникальные создатели в текущем наборе — для чипов-фильтров. */
export function creatorsOf(items: CatalogItem[]): string[] {
  const names = new Set<string>();
  for (const item of items) names.add(creatorOf(item));
  return [...names].sort((a, b) => a.localeCompare(b));
}

export function defaultFilters(): MarketFilters {
  return { category: "all", creator: "all", price: "any", min: null, max: null, sort: "rel" };
}

/**
 * Полный ли это список магазина: пользователь не искал и не суживал выдачу
 * фильтрами. Полки рекомендаций показываем только в этом состоянии — иначе
 * они спорят с результатом фильтра.
 */
export function isDefaultBrowsing(filters: MarketFilters, query: string): boolean {
  return (
    query.trim() === "" &&
    filters.category === "all" &&
    filters.creator === "all" &&
    filters.price === "any"
  );
}

/** Диапазон цены, который реально применяется к предмету. */
function priceRange(filters: MarketFilters): { min: number | null; max: number | null } {
  switch (filters.price) {
    case "0-75":
      return { min: 0, max: 75 };
    case "75-100":
      return { min: 75, max: 100 };
    case "100-9999":
      return { min: 100, max: null };
    case "custom":
      return { min: filters.min, max: filters.max };
    default:
      return { min: null, max: null };
  }
}

/** Отфильтровать и отсортировать витрину по текущим фильтрам и поиску. */
export function applyFilters(
  items: CatalogItem[],
  filters: MarketFilters,
  query: string
): CatalogItem[] {
  const q = query.trim().toLowerCase();
  const { min, max } = priceRange(filters);

  const filtered = items.filter((item) => {
    if (filters.category !== "all" && categoryOfItem(item) !== filters.category) return false;
    if (filters.creator !== "all" && creatorOf(item) !== filters.creator) return false;
    if (q) {
      const hay = `${item.name} ${item.description} ${creatorOf(item)}`.toLowerCase();
      if (!hay.includes(q)) return false;
    }
    if (min != null && item.price < min) return false;
    if (max != null && item.price > max) return false;
    return true;
  });

  switch (filters.sort) {
    case "plh":
      return filtered.sort((a, b) => a.price - b.price);
    case "phl":
      return filtered.sort((a, b) => b.price - a.price);
    case "new":
      return filtered.sort((a, b) => Date.parse(b.createdAt) - Date.parse(a.createdAt));
    default:
      return filtered;
  }
}
