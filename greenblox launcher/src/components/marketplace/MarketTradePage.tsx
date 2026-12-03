import { useLanguage } from "../../i18n";
import type { TradeItem, TradeOffer } from "../../social/api";
import PremiumBadge from "../premium/PremiumBadge";
import TradeComposer, { type TradePartner } from "../premium/TradeComposer";
import TradeOfferCard from "../premium/TradeOfferCard";

type Props = {
  /** Есть ли у игрока активная подписка (иначе раздел под замком). */
  canTrade: boolean;
  /** Все мои предложения обмена (входящие + исходящие + история). */
  offers: TradeOffer[];
  /** Мои Limited-предметы, доступные для обмена. */
  myItems: TradeItem[];
  /** Друзья с активной подпиской Premium — потенциальные партнёры. */
  partners: TradePartner[];
  /** Limited-предметы выбранного партнёра (что запрашиваю). */
  partnerItems: TradeItem[];
  /** Идёт запрос — кнопки заблокированы. */
  busy: boolean;
  onBack: () => void;
  /** Перейти на страницу Premium (для замка у не-подписчиков). */
  onOpenPremium: () => void;
  /** Сменить выбранного партнёра (подгружает его предметы). */
  onSelectPartner: (userId: number | null) => void;
  /** Отправить предложение обмена. */
  onCreate: (toId: number, offerItemId: number, requestItemId: number | null) => void;
  onAccept: (offer: TradeOffer) => void;
  onDecline: (offer: TradeOffer) => void;
  onCancel: (offer: TradeOffer) => void;
};

/** Замок для игроков без Premium: объясняет, что Trade — часть подписки. */
function TradeLock({ onOpenPremium }: { onOpenPremium: () => void }) {
  const { t } = useLanguage();
  return (
    <div className="gbm-trade-lock">
      <span className="gbm-trade-lock-badge">
        <PremiumBadge gold size={48} title={t("premiumTitle")} />
      </span>
      <h2>{t("tradeLocked")}</h2>
      <p>{t("tradeLockedDesc")}</p>
      <button type="button" className="gbm-prem-cta" onClick={onOpenPremium}>
        {t("premiumGet")}
      </button>
    </div>
  );
}

/** Одна колонка предложений (входящие / исходящие) c пустым состоянием. */
function OfferColumn({
  title,
  offers,
  busy,
  onAccept,
  onDecline,
  onCancel,
}: {
  title: string;
  offers: TradeOffer[];
  busy: boolean;
  onAccept: (offer: TradeOffer) => void;
  onDecline: (offer: TradeOffer) => void;
  onCancel: (offer: TradeOffer) => void;
}) {
  const { t } = useLanguage();
  return (
    <section className="gbm-trade-col">
      <h3 className="gbm-trade-col-title">
        {title}
        {offers.length > 0 && <span className="gbm-trade-count">{offers.length}</span>}
      </h3>
      {offers.length === 0 ? (
        <p className="gbm-trade-empty">{t("tradeEmpty")}</p>
      ) : (
        <div className="gbm-trade-list">
          {offers.map((offer) => (
            <TradeOfferCard
              key={offer.id}
              offer={offer}
              busy={busy}
              onAccept={onAccept}
              onDecline={onDecline}
              onCancel={onCancel}
            />
          ))}
        </div>
      )}
    </section>
  );
}

/**
 * Раздел «Trade» — обмен коллекционными (Limited) предметами между Premium-
 * игроками. Входящие и исходящие предложения, форма нового обмена и замок для
 * тех, у кого подписки нет. Живёт внутри витрины, рядом со страницей Premium.
 */
export default function MarketTradePage({
  canTrade,
  offers,
  myItems,
  partners,
  partnerItems,
  busy,
  onBack,
  onOpenPremium,
  onSelectPartner,
  onCreate,
  onAccept,
  onDecline,
  onCancel,
}: Props) {
  const { t } = useLanguage();

  const pending = offers.filter((offer) => offer.status === "pending");
  const incoming = pending.filter((offer) => !offer.outgoing);
  const outgoing = pending.filter((offer) => offer.outgoing);
  const history = offers.filter((offer) => offer.status !== "pending");

  return (
    <div className="gbm-trade-page gbm-open">
      <div className="gbm-trade-inner">
        <button type="button" className="gbm-back" onClick={onBack}>
          ← {t("marketplace")}
        </button>

        <header className="gbm-trade-hero">
          <span className="gbm-trade-hero-badge">
            <PremiumBadge gold size={40} title={t("premiumTitle")} />
          </span>
          <div>
            <h1 className="gbm-trade-hero-title">{t("tradeTitle")}</h1>
            <p className="gbm-trade-hero-sub">{t("tradeSubtitle")}</p>
          </div>
        </header>

        {canTrade ? (
          <>
            <TradeComposer
              myItems={myItems}
              partners={partners}
              busy={busy}
              onSelectPartner={onSelectPartner}
              partnerItems={partnerItems}
              onCreate={onCreate}
            />

            <div className="gbm-trade-cols">
              <OfferColumn
                title={t("tradeIncoming")}
                offers={incoming}
                busy={busy}
                onAccept={onAccept}
                onDecline={onDecline}
                onCancel={onCancel}
              />
              <OfferColumn
                title={t("tradeOutgoing")}
                offers={outgoing}
                busy={busy}
                onAccept={onAccept}
                onDecline={onDecline}
                onCancel={onCancel}
              />
            </div>

            {history.length > 0 && (
              <section className="gbm-trade-col gbm-trade-history">
                <h3 className="gbm-trade-col-title">{t("trade")}</h3>
                <div className="gbm-trade-list">
                  {history.map((offer) => (
                    <TradeOfferCard
                      key={offer.id}
                      offer={offer}
                      busy={busy}
                      onAccept={onAccept}
                      onDecline={onDecline}
                      onCancel={onCancel}
                    />
                  ))}
                </div>
              </section>
            )}
          </>
        ) : (
          <TradeLock onOpenPremium={onOpenPremium} />
        )}
      </div>
    </div>
  );
}
