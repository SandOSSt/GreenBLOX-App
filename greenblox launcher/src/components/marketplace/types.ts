import type { CatalogItem, CatalogItemType, GbPackage } from "../../social/api";

/** Внутренняя страница магазина (все живут внутри одной вкладки «Магазин»). */
export type MarketView = "market" | "item" | "cart" | "gb" | "premium" | "trade";

/** Категория витрины — производная от реальных типов предметов каталога.
 *  Roblox-подобные группы: аксессуары (шляпы+аксессуары), одежда
 *  (рубашки+штаны), головы (лица), инструменты (gear). */
export type MarketCategory = "all" | "accessories" | "clothing" | "heads" | "gear";

/** Диапазон цены в фильтре. `custom` — значения из полей min/max. */
export type PriceFilter = "any" | "0-75" | "75-100" | "100-9999" | "custom";

/** Сортировка витрины. */
export type SortFilter = "rel" | "plh" | "phl" | "new";

export type MarketFilters = {
  category: MarketCategory;
  /** Имя создателя или "all". Значением служит ownerName предмета. */
  creator: string;
  price: PriceFilter;
  min: number | null;
  max: number | null;
  sort: SortFilter;
};

/** Строка корзины: id предмета + количество. */
export type CartLine = {
  itemId: number;
  qty: number;
};

/** Тип подтверждения в модальном окне. */
export type ModalKind = "item" | "cart" | "gb" | "premium";

/** Готовое содержимое модалки — заполняется перед показом. */
export type ModalState = {
  kind: ModalKind;
  title: string;
  text: string;
  label1: string;
  value1: string;
  label2: string;
  value2: string;
  okText: string;
  /** «Buy GB» рисуется зелёной, покупки предметов — синей. */
  green: boolean;
  itemId?: number;
  packageId?: string;
  /** Оформление подписки Premium — id ступени (premium450|1000|2200). */
  premiumTierId?: string;
};

export type { CatalogItem, CatalogItemType, GbPackage };
