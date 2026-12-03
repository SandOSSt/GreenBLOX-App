import type { CatalogItem } from "../../social/api";

/** Позиция по умолчанию, если администратор не задал порядок вручную. */
const DEFAULT_POSITION = 0;

/** Порядок по умолчанию для полки без названия подборки. */
const UNLABELLED_RANK = -1;

/** Флаги рекомендаций, которые админ-панель пишет в `data` предмета. */
type FeaturedFlag = {
  /** Порядок внутри подборки: меньше — раньше. */
  position: number;
  /** Название подборки («Новое», «Хэллоуин»); "" — общая полка рекомендаций. */
  label: string;
};

/** Полка витрины: название подборки и её предметы в порядке администратора. */
export type FeaturedShelf = {
  label: string;
  items: CatalogItem[];
};

type FeaturedEntry = {
  item: CatalogItem;
  position: number;
  label: string;
};

/** Прочитать флаги рекомендаций предмета; `null`, если он не рекомендован. */
function featuredFlagOf(item: CatalogItem): FeaturedFlag | null {
  const data = item.data;
  if (!data || typeof data !== "object") return null;
  if (data.featured !== true) return null;
  const rawPosition = data.featuredPosition;
  const position =
    typeof rawPosition === "number" && Number.isFinite(rawPosition)
      ? rawPosition
      : DEFAULT_POSITION;
  const rawLabel = data.featuredLabel;
  const label = typeof rawLabel === "string" ? rawLabel.trim() : "";
  return { position, label };
}

/** Рекомендуемые предметы списка, с прочитанными флагами администратора. */
function featuredEntries(items: CatalogItem[]): FeaturedEntry[] {
  const entries: FeaturedEntry[] = [];
  for (const item of items) {
    const flag = featuredFlagOf(item);
    if (flag) entries.push({ item, position: flag.position, label: flag.label });
  }
  return entries;
}

/** Порядок администратора: сначала позиция, затем id — сортировка стабильна. */
function byAdminOrder(a: FeaturedEntry, b: FeaturedEntry): number {
  if (a.position !== b.position) return a.position - b.position;
  return a.item.id - b.item.id;
}

/**
 * Рекомендуемые предметы, разложенные по подборкам администратора.
 *
 * Полка без названия (общие рекомендации) идёт первой, названные подборки —
 * после неё, в порядке их позиций. Пустой массив — рекомендаций нет.
 */
export function featuredShelves(items: CatalogItem[]): FeaturedShelf[] {
  const entries = featuredEntries(items);
  if (entries.length === 0) return [];

  const grouped = new Map<string, FeaturedEntry[]>();
  for (const entry of entries) {
    const bucket = grouped.get(entry.label);
    if (bucket) bucket.push(entry);
    else grouped.set(entry.label, [entry]);
  }

  return [...grouped.entries()]
    .sort(([labelA, entriesA], [labelB, entriesB]) => {
      const rankA = labelA === "" ? UNLABELLED_RANK : entriesA[0].position;
      const rankB = labelB === "" ? UNLABELLED_RANK : entriesB[0].position;
      if (rankA !== rankB) return rankA - rankB;
      return labelA.localeCompare(labelB);
    })
    .map(([label, group]) => ({
      label,
      items: [...group].sort(byAdminOrder).map((entry) => entry.item),
    }));
}
