import { useLanguage } from "../../i18n";
import type { CatalogItem } from "../../social/api";
import type { FeaturedShelf } from "./featuredItems";
import MarketCard from "./MarketCard";

type Props = {
  /** Полки рекомендаций в порядке администратора (может быть пусто). */
  shelves: FeaturedShelf[];
  onOpen: (item: CatalogItem) => void;
};

/**
 * Полки рекомендаций над сеткой витрины. Подборки собирает админ в панели
 * управления: там же задаются название подборки и порядок предметов.
 */
export default function MarketFeaturedShelves({ shelves, onOpen }: Props) {
  const { t } = useLanguage();
  if (shelves.length === 0) return null;

  return (
    <div className="gbm-shelves">
      {shelves.map((shelf, index) => (
        <section className="gbm-recs gbm-shelf" key={shelf.label || `shelf-${index}`}>
          <h2 className="gbm-shelf-title">{shelf.label || t("marketRecommendations")}</h2>
          <div className="gbm-shelf-row">
            {shelf.items.map((item) => (
              <MarketCard key={item.id} item={item} onOpen={onOpen} />
            ))}
          </div>
        </section>
      ))}
    </div>
  );
}
