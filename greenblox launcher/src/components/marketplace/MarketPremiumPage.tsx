import { useLanguage } from "../../i18n";
import type { PremiumStatus, PremiumTier } from "../../social/api";
import PremiumBadge from "../premium/PremiumBadge";
import PremiumPlanCard from "../premium/PremiumPlanCard";
import PremiumStatusPanel from "../premium/PremiumStatusPanel";
import { PREMIUM_BENEFIT_KEYS } from "./marketGb";

type Props = {
  /** Каталог ступеней подписки с сервера. */
  tiers: PremiumTier[];
  /** Статус подписки игрока (null — не авторизован или ещё грузится). */
  status: PremiumStatus | null;
  /** Идёт запрос — кнопки заблокированы. */
  busy: boolean;
  onBack: () => void;
  /** Оформить/продлить подписку на ступень. */
  onSubscribe: (tier: PremiumTier) => void;
  /** Забрать ежемесячное начисление. */
  onClaim: () => void;
  /** Включить/выключить автопродление. */
  onToggleRenew: (renew: boolean) => void;
  /** Перейти к обмену редкими предметами. */
  onOpenTrade: () => void;
};

/** Ступень с максимальным ежемесячным начислением — её выделяем золотом. */
function featuredTierId(tiers: PremiumTier[]): string | null {
  if (tiers.length === 0) return null;
  return tiers.reduce((best, tier) => (tier.gbPerMonth > best.gbPerMonth ? tier : best)).id;
}

/**
 * Страница GreenBlox Premium: герой со значком, полный список преимуществ из ТЗ,
 * три ступени (450 / 1000 / 2200 GB в месяц) и панель действующего подписчика.
 * Живёт внутри витрины — открывается из промо-полосы страницы GB.
 */
export default function MarketPremiumPage({
  tiers,
  status,
  busy,
  onBack,
  onSubscribe,
  onClaim,
  onToggleRenew,
  onOpenTrade,
}: Props) {
  const { t } = useLanguage();
  const active = Boolean(status?.active);
  const featuredId = featuredTierId(tiers);
  const fromPrice = tiers.length > 0 ? tiers[0].rub : "";

  return (
    <div className="gbm-prem-page gbm-open">
      <div className="gbm-prem-inner">
        <button type="button" className="gbm-back" onClick={onBack}>
          ← {t("marketplace")}
        </button>

        <header className="gbm-prem-hero">
          <div className="gbm-prem-hero-glow" aria-hidden />
          <div className="gbm-prem-hero-sheen" aria-hidden />
          <span className="gbm-prem-hero-badge">
            <PremiumBadge gold size={64} title={t("premiumTitle")} />
          </span>
          <div className="gbm-prem-hero-text">
            <span className="gbm-prem-hero-kicker">{t("premiumPerMonth", { amount: "450–2200" })}</span>
            <h1 className="gbm-prem-hero-title">{t("premiumTitle")}</h1>
            <p className="gbm-prem-hero-tagline">{t("premiumTagline")}</p>
            <div className="gbm-prem-hero-actions">
              <a className="gbm-prem-hero-cta" href="#plans">
                {t("premiumGet")}
              </a>
              <button type="button" className="gbm-prem-hero-trade" onClick={onOpenTrade}>
                {t("trade")}
              </button>
            </div>
          </div>
        </header>

        {active && status && (
          <PremiumStatusPanel
            status={status}
            busy={busy}
            onClaim={onClaim}
            onToggleRenew={onToggleRenew}
          />
        )}

        <section className="gbm-prem-benefits">
          <h2 className="gbm-prem-sec-title">{t("premiumBenefitsTitle")}</h2>
          <div className="gbm-prem-benefit-grid">
            {PREMIUM_BENEFIT_KEYS.map((key) => (
              <div className="gbm-prem-benefit" key={key}>
                <span className="gbm-prem-benefit-ico">
                  <PremiumBadge gold size={18} title="" />
                </span>
                <span className="gbm-prem-benefit-text">{t(key)}</span>
              </div>
            ))}
          </div>
        </section>

        <section id="plans" className="gbm-prem-plans">
          <div className="gbm-prem-plans-head">
            <h2 className="gbm-prem-sec-title">{t("premiumChoosePlan")}</h2>
            <span className="gbm-prem-bonus-pill">
              {t("premiumBonusLabel", { percent: status?.bonusPercent ?? 10 })}
            </span>
          </div>
          <div className="gbm-prem-card-grid">
            {tiers.map((tier) => (
              <PremiumPlanCard
                key={tier.id}
                tier={tier}
                current={active && status?.tier === tier.id}
                featured={tier.id === featuredId}
                busy={busy}
                onSubscribe={onSubscribe}
              />
            ))}
            {tiers.length === 0 && <p className="gbm-empty">{t("loading")}</p>}
          </div>
          {fromPrice && (
            <p className="gbm-prem-plans-foot">{t("premiumPerMonth", { amount: "450–2200" })}</p>
          )}
        </section>
      </div>
    </div>
  );
}
