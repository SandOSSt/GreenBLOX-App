import type { CatalogItem } from "../../social/api";
import MarketCard from "./MarketCard";

type Props = {
  items: CatalogItem[];
  onOpen: (item: CatalogItem) => void;
  /** Текст пустого состояния (передаётся родителем — t("marketNoItems")). */
  emptyText: string;
};

/** Сетка карточек витрины с пустым состоянием. */
export default function MarketGrid({ items, onOpen, emptyText }: Props) {
  return (
    <div className="gbm-grid">
      {items.length === 0 ? (
        <p className="gbm-empty">{emptyText}</p>
      ) : (
        items.map((item) => <MarketCard key={item.id} item={item} onOpen={onOpen} />)
      )}
    </div>
  );
}
