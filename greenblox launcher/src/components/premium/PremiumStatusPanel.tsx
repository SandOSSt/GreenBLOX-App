import { useLanguage } from "../../i18n";
import type { PremiumStatus } from "../../social/api";
import PremiumBadge from "./PremiumBadge";

type Props = {
  /** Статус действующей подписки (панель показывается только для активной). */
  status: PremiumStatus;
  /** Идёт запрос (claim / переключение автопродления) — кнопки блокируются. */
  busy: boolean;
  /** Забрать ежемесячное начисление GB. */
  onClaim: () => void;
  /** Включить/выключить автопродление. */
  onToggleRenew: (renew: boolean) => void;
};

/** Форматирование даты окончания/начисления подписки. */
function formatDate(ms: number): string {
  if (!ms) return "—";
  return new Date(ms).toLocaleDateString("ru-RU", {
    day: "numeric",
    month: "long",
    year: "numeric",
  });
}

/**
 * Панель подписчика: текущая ступень, срок, автопродление и кнопка получения
 * ежемесячного начисления. Показывается на странице Premium только тем, у кого
 * подписка активна — остальным виден лишь выбор тарифа.
 */
export default function PremiumStatusPanel({ status, busy, onClaim, onToggleRenew }: Props) {
  const { t } = useLanguage();

  return (
    <section className="gbm-prem-status">
      <div className="gbm-prem-status-head">
        <span className="gbm-prem-status-badge">
          <PremiumBadge gold size={26} title={t("premiumTitle")} />
        </span>
        <div className="gbm-prem-status-headtext">
          <span className="gbm-prem-status-kicker">{t("premiumTierLabel")}</span>
          <span className="gbm-prem-status-tier">
            {status.gbPerMonth.toLocaleString("ru-RU")} GB · {t("premiumMonthlyGb")}
          </span>
        </div>
        <span className="gbm-prem-status-live">{t("premiumActive")}</span>
      </div>

      <div className="gbm-prem-status-grid">
        <div className="gbm-prem-status-cell">
          <span className="gbm-prem-status-key">{t("premiumUntil", { date: formatDate(status.until) })}</span>
          <span className="gbm-prem-status-sub">{t("premiumDaysLeft", { days: status.daysLeft })}</span>
        </div>
        <div className="gbm-prem-status-cell">
          <span className="gbm-prem-status-key">{t("premiumAutoRenew")}</span>
          <button
            type="button"
            className={"gbm-prem-switch" + (status.autoRenew ? " is-on" : "")}
            disabled={busy}
            onClick={() => onToggleRenew(!status.autoRenew)}
            aria-pressed={status.autoRenew}
          >
            <span className="gbm-prem-switch-knob" />
            <span className="gbm-prem-switch-label">
              {status.autoRenew ? t("premiumCancelRenew") : t("premiumResumeRenew")}
            </span>
          </button>
        </div>
      </div>

      <div className="gbm-prem-claim">
        {status.canClaim ? (
          <>
            <div className="gbm-prem-claim-info">
              <span className="gbm-prem-claim-title">{t("premiumClaimReady")}</span>
              <span className="gbm-prem-claim-sub">
                {t("premiumNextGrant", { date: formatDate(status.nextGrantAt) })}
              </span>
            </div>
            <button type="button" className="gbm-prem-claim-btn" disabled={busy} onClick={onClaim}>
              {t("premiumClaim", { amount: status.gbPerMonth.toLocaleString("ru-RU") })}
            </button>
          </>
        ) : (
          <div className="gbm-prem-claim-info">
            <span className="gbm-prem-claim-title">{t("premiumNextGrant", { date: formatDate(status.nextGrantAt) })}</span>
            <span className="gbm-prem-claim-sub">{t("premiumDaysLeft", { days: status.daysLeft })}</span>
          </div>
        )}
      </div>
    </section>
  );
}
