import { useLanguage } from "../../i18n";
import type { GbPackage } from "../../social/api";
import { RUB_LABEL } from "./marketGb";

type Props = {
  pkg: GbPackage;
  /** Подсветить кнопку оплаты (самый выгодный / самый дешёвый пакет). */
  highlight: boolean;
  /** Идёт покупка — кнопки заблокированы. */
  busy: boolean;
  /** Показать метку «Для тебя» (бонусные наборы). */
  showForYou?: boolean;
  /** Процент надбавки Premium на этот пакет (0 — подписки нет / подписка). */
  bonusPercent?: number;
  onBuy: (pkg: GbPackage) => void;
};

/** Строка пакета GB: сколько GB, старая цена, бонус и кнопка оплаты. */
export default function MarketGbRow({
  pkg,
  highlight,
  busy,
  showForYou = false,
  bonusPercent = 0,
  onBuy,
}: Props) {
  const { t } = useLanguage();
  // Надбавка Premium рисуется только на покупаемых наборах GB (не на подписке).
  const showPremiumBonus = bonusPercent > 0 && pkg.group !== "premium";

  return (
    <div className="gbm-gb-row">
      <div className="gbm-gb-row-left">
        <span className="gbm-coin-g">G</span>
        <span className="gbm-gb-now">{pkg.gb.toLocaleString("ru-RU")}</span>
        {pkg.old > 0 && <span className="gbm-gb-old">{pkg.old.toLocaleString("ru-RU")}</span>}
        {pkg.more > 0 && (
          <span className="gbm-gb-more">
            {t("marketGbMore", { amount: pkg.more.toLocaleString("ru-RU") })}
          </span>
        )}
        {showForYou && <span className="gbm-gb-for">{t("marketGbForYou")}</span>}
        {showPremiumBonus && (
          <span className="gbm-gb-prem-bonus">
            {t("premiumBonusLabel", { percent: bonusPercent })}
          </span>
        )}
      </div>
      <button
        type="button"
        className={"gbm-gb-pay" + (highlight ? " gbm-hi" : "")}
        onClick={() => onBuy(pkg)}
        disabled={busy}
      >
        {RUB_LABEL} {pkg.rub}
      </button>
    </div>
  );
}
