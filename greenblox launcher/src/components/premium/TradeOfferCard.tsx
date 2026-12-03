import { useLanguage } from "../../i18n";
import type { TradeItem, TradeOffer } from "../../social/api";
import PremiumBadge from "./PremiumBadge";

type Props = {
  /** Предложение обмена (входящее или исходящее). */
  offer: TradeOffer;
  /** Идёт запрос — кнопки заблокированы. */
  busy: boolean;
  /** Принять входящее предложение. */
  onAccept: (offer: TradeOffer) => void;
  /** Отклонить входящее предложение. */
  onDecline: (offer: TradeOffer) => void;
  /** Отменить своё исходящее предложение. */
  onCancel: (offer: TradeOffer) => void;
};

/** Мини-превью предмета в карточке обмена (прочерк, если предмета нет). */
function ItemChip({ item }: { item: TradeItem | null }) {
  if (!item) return <span className="gbm-trade-none">—</span>;
  return (
    <span className="gbm-trade-item">
      <span className="gbm-trade-thumb">
        {item.thumbnail ? (
          <img src={item.thumbnail} alt="" />
        ) : (
          <span className="gbm-trade-thumb-ph">?</span>
        )}
      </span>
      <span className="gbm-trade-item-name">{item.name}</span>
    </span>
  );
}

/**
 * Карточка одного предложения обмена редкими предметами: кто с кем меняется,
 * что отдаётся и что запрашивается. У входящего — принять/отклонить, у
 * исходящего — отменить. Обработанные офферы рисуются без кнопок.
 */
export default function TradeOfferCard({ offer, busy, onAccept, onDecline, onCancel }: Props) {
  const { t } = useLanguage();
  const pending = offer.status === "pending";
  const partnerName = offer.outgoing ? offer.toName : offer.fromName;

  return (
    <article className={"gbm-trade-offer" + (pending ? "" : " is-done")}>
      <header className="gbm-trade-offer-head">
        <span className="gbm-trade-who">
          <PremiumBadge gold size={14} title="" />
          <span>{partnerName}</span>
        </span>
        <span className={"gbm-trade-status is-" + offer.status}>{offer.status}</span>
      </header>

      <div className="gbm-trade-swap">
        <div className="gbm-trade-side">
          <span className="gbm-trade-side-label">{t("tradeYouGive")}</span>
          <ItemChip item={offer.offerItem} />
        </div>
        <span className="gbm-trade-arrow" aria-hidden>
          ⇄
        </span>
        <div className="gbm-trade-side">
          <span className="gbm-trade-side-label">{t("tradeYouGet")}</span>
          <ItemChip item={offer.requestItem} />
        </div>
      </div>

      {pending && (
        <div className="gbm-trade-offer-actions">
          {offer.outgoing ? (
            <button
              type="button"
              className="gbm-trade-btn is-ghost"
              disabled={busy}
              onClick={() => onCancel(offer)}
            >
              {t("tradeCancelOffer")}
            </button>
          ) : (
            <>
              <button
                type="button"
                className="gbm-trade-btn is-ghost"
                disabled={busy}
                onClick={() => onDecline(offer)}
              >
                {t("tradeDecline")}
              </button>
              <button
                type="button"
                className="gbm-trade-btn is-primary"
                disabled={busy}
                onClick={() => onAccept(offer)}
              >
                {t("tradeAccept")}
              </button>
            </>
          )}
        </div>
      )}
    </article>
  );
}
