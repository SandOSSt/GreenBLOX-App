import { useState } from "react";
import { useLanguage } from "../../i18n";
import type { TradeItem } from "../../social/api";

/** Кандидат в получатели обмена (друг с активной подпиской Premium). */
export type TradePartner = {
  id: number;
  name: string;
};

type Props = {
  /** Мои Limited-предметы (что я могу отдать). */
  myItems: TradeItem[];
  /** Друзья с Premium — с ними можно меняться. */
  partners: TradePartner[];
  /** Идёт отправка предложения — форма заблокирована. */
  busy: boolean;
  /** Выбранный получатель (подгружает его предметы наверх). */
  onSelectPartner: (userId: number | null) => void;
  /** Limited-предметы выбранного получателя (что я могу запросить). */
  partnerItems: TradeItem[];
  /** Отправить предложение: toId, мой предмет, запрашиваемый предмет (опц.). */
  onCreate: (toId: number, offerItemId: number, requestItemId: number | null) => void;
};

/** Одиночная плитка выбора предмета (радиокнопка, обёрнутая в лейбл). */
function ItemTile({
  item,
  selected,
  onSelect,
}: {
  item: TradeItem;
  selected: boolean;
  onSelect: () => void;
}) {
  return (
    <button
      type="button"
      className={"gbm-trade-tile" + (selected ? " is-selected" : "")}
      onClick={onSelect}
      aria-pressed={selected}
    >
      <span className="gbm-trade-tile-thumb">
        {item.thumbnail ? <img src={item.thumbnail} alt="" /> : <span>?</span>}
      </span>
      <span className="gbm-trade-tile-name">{item.name}</span>
    </button>
  );
}

/**
 * Форма нового предложения обмена: выбрать друга с Premium, свой Limited-предмет
 * и (необязательно) предмет, который хочется получить взамен. Пока предметы
 * получателя не выбраны, блок «Ты получишь» скрыт — обмен может быть и
 * односторонним (предложение без встречного предмета).
 */
export default function TradeComposer({
  myItems,
  partners,
  busy,
  onSelectPartner,
  partnerItems,
  onCreate,
}: Props) {
  const { t } = useLanguage();
  const [partnerId, setPartnerId] = useState<number | null>(null);
  const [offerItemId, setOfferItemId] = useState<number | null>(null);
  const [requestItemId, setRequestItemId] = useState<number | null>(null);

  function pickPartner(value: string) {
    const id = value ? Number(value) : null;
    setPartnerId(id);
    setRequestItemId(null);
    onSelectPartner(id);
  }

  function pickRequest(id: number) {
    setRequestItemId((current) => (current === id ? null : id));
  }

  const canSubmit = !busy && partnerId !== null && offerItemId !== null;
  const noPartners = partners.length === 0;
  const noItems = myItems.length === 0;

  return (
    <section className="gbm-trade-composer">
      <h2 className="gbm-trade-sec-title">{t("tradeNew")}</h2>

      {noItems ? (
        <p className="gbm-empty">{t("tradeNoLimitedItems")}</p>
      ) : (
        <>
          <label className="gbm-trade-field">
            <span>{t("tradeTitle")}</span>
            <select
              className="gbm-select"
              value={partnerId ?? ""}
              onChange={(e) => pickPartner(e.target.value)}
            >
              <option value="">—</option>
              {partners.map((partner) => (
                <option key={partner.id} value={partner.id}>
                  {partner.name}
                </option>
              ))}
            </select>
          </label>

          {noPartners && <p className="gbm-trade-hint">{t("tradeLockedDesc")}</p>}

          <div className="gbm-trade-field">
            <span>{t("tradeYouGive")}</span>
            <div className="gbm-trade-tiles">
              {myItems.map((item) => (
                <ItemTile
                  key={item.id}
                  item={item}
                  selected={offerItemId === item.id}
                  onSelect={() => setOfferItemId(item.id)}
                />
              ))}
            </div>
          </div>

          {partnerItems.length > 0 && (
            <div className="gbm-trade-field">
              <span>{t("tradeYouGet")}</span>
              <div className="gbm-trade-tiles">
                {partnerItems.map((item) => (
                  <ItemTile
                    key={item.id}
                    item={item}
                    selected={requestItemId === item.id}
                    onSelect={() => pickRequest(item.id)}
                  />
                ))}
              </div>
            </div>
          )}

          <p className="gbm-trade-hint">{t("tradeOnlyLimited")}</p>

          <button
            type="button"
            className="gbm-trade-btn is-primary gbm-trade-submit"
            disabled={!canSubmit}
            onClick={() => {
              if (partnerId === null || offerItemId === null) return;
              onCreate(partnerId, offerItemId, requestItemId);
            }}
          >
            {t("tradeNew")}
          </button>
        </>
      )}
    </section>
  );
}
