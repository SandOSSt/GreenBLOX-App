import { useLanguage } from "../../i18n";
import type { CatalogItem } from "../../social/api";
import { colorOf, thumbOf, TYPE_LABEL_KEY } from "./marketItems";

type Props = {
  item: CatalogItem;
  onOpen: (item: CatalogItem) => void;
};

/** Одна карточка витрины: миниатюра, название, автор и цена в GBX. */
export default function MarketCard({ item, onOpen }: Props) {
  const { t } = useLanguage();
  const thumb = thumbOf(item);

  return (
    <button type="button" className="gbm-card" onClick={() => onOpen(item)}>
      <div className="gbm-thumb">
        {thumb ? (
          <img src={thumb} alt={item.name} />
        ) : (
          <span
            style={{
              width: "58%",
              height: "58%",
              borderRadius: 14,
              background: colorOf(item),
            }}
          />
        )}
      </div>
      <h3 className="gbm-card-title" title={item.name}>
        {item.name}
      </h3>
      <div className="gbm-by">
        {t("by")} {item.ownerName?.trim() || t("greenbloxCreator")}
      </div>
      <div className="gbm-price">
        <span className="gbm-coin">G</span>
        {item.price.toLocaleString("ru-RU")}
      </div>
      <span className="gbm-hide">{t(TYPE_LABEL_KEY[item.type])}</span>
    </button>
  );
}
