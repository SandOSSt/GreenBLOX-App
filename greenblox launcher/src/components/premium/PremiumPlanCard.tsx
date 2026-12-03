import { useLanguage } from "../../i18n";
import type { PremiumTier } from "../../social/api";
import PremiumBadge from "./PremiumBadge";
import { PREMIUM_BENEFIT_KEYS, RUB_LABEL } from "../marketplace/marketGb";

type Props = {
  tier: PremiumTier;
  /** Это текущая ступень подписчика — карточка помечается как активная. */
  current: boolean;
  /** Средняя ступень — самый популярный выбор, выделяется золотом. */
  featured?: boolean;
  /** Идёт оформление — кнопка заблокирована. */
  busy: boolean;
  onSubscribe: (tier: PremiumTier) => void;
};

/**
 * Карточка одной ступени Premium: сколько GB капает ежемесячно, цена и список
 * преимуществ подписки. Нажатие на кнопку уходит наверх — контейнер открывает
 * подтверждение и делает POST /api/wallet { action: "purchase_premium" }.
 */
export default function PremiumPlanCard({ tier, current, featured = false, busy, onSubscribe }: Props) {
  const { t } = useLanguage();

  return (
    <div className={"gbm-prem-card" + (featured ? " is-featured" : "") + (current ? " is-current" : "")}>
      {featured && (
        <span className="gbm-prem-card-flame" aria-hidden>
          <PremiumBadge gold size={20} title="" />
        </span>
      )}

      <div className="gbm-prem-card-head">
        <h3>{t("premiumTitle")}</h3>
        <span className="gbm-prem-card-gb">
          {tier.gbPerMonth.toLocaleString("ru-RU")}
          <em>GB</em>
        </span>
        <span className="gbm-prem-card-per">{t("premiumMonthlyGb")}</span>
      </div>

      <ul className="gbm-prem-card-perks">
        {PREMIUM_BENEFIT_KEYS.map((key) => (
          <li key={key}>
            <span className="gbm-prem-tick" aria-hidden>
              <svg viewBox="0 0 24 24" width="12" height="12" fill="none" stroke="currentColor" strokeWidth={3.2} strokeLinecap="round" strokeLinejoin="round">
                <path d="M4.5 12.5 10 18 19.5 6.5" />
              </svg>
            </span>
            <span>{t(key)}</span>
          </li>
        ))}
      </ul>

      <div className="gbm-prem-card-foot">
        <span className="gbm-prem-card-price">
          {RUB_LABEL} {tier.rub}
        </span>
        <button
          type="button"
          className="gbm-prem-card-btn"
          disabled={busy || current}
          onClick={() => onSubscribe(tier)}
        >
          {current ? t("premiumActive") : t("premiumSubscribe")}
        </button>
      </div>
    </div>
  );
}
