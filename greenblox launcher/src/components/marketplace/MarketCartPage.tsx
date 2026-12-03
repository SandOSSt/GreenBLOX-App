import { useLanguage } from "../../i18n";
import type { CatalogItem } from "../../social/api";
import { colorOf, thumbOf } from "./marketItems";

type Props = {
  /** Разрешённые строки корзины (id → предмет делает контейнер). */
  lines: { item: CatalogItem }[];
  /** Суммарная цена в GBX. */
  total: number;
  /** Идёт оформление заказа. */
  busy: boolean;
  onBack: () => void;
  onRemove: (itemId: number) => void;
  /** Открывает модалку подтверждения (закупку делает контейнер). */
  onCheckout: () => void;
};

/** Миниатюра предмета в строке корзины: data-URL картинка или цвет-плашка. */
function CartThumb({ item }: { item: CatalogItem }) {
  const thumb = thumbOf(item);
  return (
    <div className="gbm-mini">
      {thumb ? (
        <img src={thumb} alt={item.name} />
      ) : (
        <span style={{ width: "58%", height: "58%", borderRadius: 8, background: colorOf(item) }} />
      )}
    </div>
  );
}

/**
 * Корзина. Предметы каталога одноразовые (повторная покупка уже купленного
 * падает на сервере), поэтому количество не показываем — в корзине лежит
 * набор РАЗНЫХ предметов, каждый по одной штуке.
 */
export default function MarketCartPage({ lines, total, busy, onBack, onRemove, onCheckout }: Props) {
  const { t } = useLanguage();

  return (
    <div className="gbm-cart-page gbm-open">
      <button type="button" className="gbm-back" onClick={onBack}>
        ← {t("marketplace")}
      </button>
      <h1 className="gbm-cart-heading">{t("cart")}</h1>

      {lines.length === 0 ? (
        <div className="gbm-empty">{t("marketCartEmpty")}</div>
      ) : (
        <>
          <div className="gbm-cart-list">
            {lines.map(({ item }) => (
              <div className="gbm-cart-row" key={item.id}>
                <CartThumb item={item} />
                <div>
                  <h3>{item.name}</h3>
                  <div className="gbm-by">
                    {t("by")} {item.ownerName?.trim() || t("greenbloxCreator")}
                  </div>
                </div>
                <div className="gbm-price">
                  <span className="gbm-coin">G</span>
                  {item.price.toLocaleString("ru-RU")}
                </div>
                <button type="button" className="gbm-remove" onClick={() => onRemove(item.id)}>
                  {t("marketRemove")}
                </button>
              </div>
            ))}
          </div>

          <div className="gbm-cart-summary">
            <div className="gbm-summary-box">
              <div className="gbm-line">
                <span>{t("marketItems")}</span>
                <span>{lines.length}</span>
              </div>
              <div className="gbm-line gbm-total">
                <span>{t("marketTotal")}</span>
                <span className="gbm-price">
                  <span className="gbm-coin">G</span>
                  {total.toLocaleString("ru-RU")}
                </span>
              </div>
              <button type="button" className="gbm-btn-buy" onClick={onCheckout} disabled={busy}>
                {t("marketBuyAll")}
              </button>
            </div>
          </div>
        </>
      )}
    </div>
  );
}
