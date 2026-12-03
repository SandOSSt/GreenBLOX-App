import { useLanguage } from "../../i18n";
import type { TranslationKey } from "../../i18n";
import type { GbPackage, PremiumStatus, WalletCatalog } from "../../social/api";
import MarketGbRow from "./MarketGbRow";
import PremiumBadge from "../premium/PremiumBadge";
import { cheapestPackageId, maxBonusPercent, PREMIUM_BENEFIT_KEYS, RUB_LABEL } from "./marketGb";

type Props = {
  /** Витрина GB с сервера (`null` — ещё грузится). */
  wallet: WalletCatalog | null;
  /** Текущий баланс GBX (строка «Balance: N GB»). */
  balance?: number;
  /** Идёт покупка — кнопки оплаты заблокированы. */
  busy: boolean;
  /** Статус подписки — активным рисуем надбавку +10% на пакетах. */
  premiumStatus?: PremiumStatus | null;
  onBack: () => void;
  /** Открывает модалку подтверждения (покупку делает контейнер). */
  onBuy: (pkg: GbPackage) => void;
  /** Переход на страницу Premium (там же, где покупаются гринблоксы). */
  onOpenPremium: () => void;
};

/** Вопросы FAQ страницы GB (ключ вопроса + ключ ответа). */
const FAQ_KEYS: { q: TranslationKey; a: TranslationKey }[] = [
  { q: "marketGbFaqQ1", a: "marketGbFaqA1" },
  { q: "marketGbFaqQ2", a: "marketGbFaqA2" },
  { q: "marketGbFaqQ3", a: "marketGbFaqA3" },
  { q: "marketGbFaqQ4", a: "marketGbFaqA4" },
];

/** id самого выгодного бонусного набора (макс. процент бонуса) — его подсвечиваем. */
function bestBonusId(bonus: GbPackage[]): string | null {
  let best: GbPackage | null = null;
  let bestPercent = -1;
  for (const pkg of bonus) {
    if (pkg.old <= 0 || pkg.more <= 0) continue;
    const percent = pkg.more / pkg.old;
    if (percent > bestPercent) {
      bestPercent = percent;
      best = pkg;
    }
  }
  return best?.id ?? null;
}

/** Первые три преимущества — короткая выжимка для промо-полосы Premium. */
const PROMO_PERKS: TranslationKey[] = PREMIUM_BENEFIT_KEYS.slice(0, 3);

/**
 * Магазин GB (Roblox-подобная страница «Buy GB»): бонусные наборы, обычные
 * пакеты, промо-полоса GreenBlox Premium и FAQ. Цены приходят с сервера —
 * клиент их не хардкодит. Подписка оформляется на отдельной странице Premium
 * (кнопка ведёт туда), чтобы покупка GB и подписка не путались.
 */
export default function MarketGbPage({
  wallet,
  balance,
  busy,
  premiumStatus,
  onBack,
  onBuy,
  onOpenPremium,
}: Props) {
  const { t } = useLanguage();
  // Надбавка Premium к покупкам GB (0, если подписка неактивна).
  const bonusPercent = premiumStatus?.active ? premiumStatus.bonusPercent : 0;

  if (wallet === null) {
    return (
      <div className="gbm-gb-page gbm-open">
        <div className="gbm-gb-inner">
          <button type="button" className="gbm-back" onClick={onBack}>
            ← {t("marketplace")}
          </button>
          <p className="gbm-empty">{t("loading")}</p>
        </div>
      </div>
    );
  }

  const bonusId = bestBonusId(wallet.bonus);
  const cheapPackId = cheapestPackageId(wallet.packs);
  const premiumPackages = wallet.premium;
  const fromPrice = premiumPackages.length > 0 ? premiumPackages[0].rub : "";

  return (
    <div className="gbm-gb-page gbm-open">
      <div className="gbm-gb-inner">
        <button type="button" className="gbm-back" onClick={onBack}>
          ← {t("marketplace")}
        </button>

        <h1 className="gbm-gb-title">
          {t("marketGbTitle", { percent: maxBonusPercent(wallet.bonus) })}
        </h1>
        <p className="gbm-gb-bal-line">
          {t("marketGbBalance")}{" "}
          <strong>{(balance ?? 0).toLocaleString("ru-RU")}</strong> GB
        </p>

        {wallet.bonus.length > 0 && (
          <>
            <div className="gbm-gb-sec">{t("marketGbBonusPicked")}</div>
            <div className="gbm-gb-bonus-box">
              <div className="gbm-tag" style={{ whiteSpace: "pre-line" }}>
                {t("marketGbBonusTag")}
              </div>
              <div>
                <div className="gbm-t">{t("marketGbStarterPack")}</div>
                <div className="gbm-s">{t("marketGbGoldMultiplier")}</div>
              </div>
            </div>
            <div className="gbm-gb-list">
              {wallet.bonus.map((pkg) => (
                <MarketGbRow
                  key={pkg.id}
                  pkg={pkg}
                  highlight={pkg.id === bonusId}
                  busy={busy}
                  showForYou
                  bonusPercent={bonusPercent}
                  onBuy={onBuy}
                />
              ))}
            </div>
          </>
        )}

        {wallet.packs.length > 0 && (
          <>
            <div className="gbm-gb-sec">{t("marketGbPackages")}</div>
            <div className="gbm-gb-list gbm-plain">
              {wallet.packs.map((pkg) => (
                <MarketGbRow
                  key={pkg.id}
                  pkg={pkg}
                  highlight={pkg.id === cheapPackId}
                  busy={busy}
                  bonusPercent={bonusPercent}
                  onBuy={onBuy}
                />
              ))}
            </div>
          </>
        )}

        {/* Промо-полоса Premium: там же, где покупаются гринблоксы. */}
        <section className="gbm-prem-promo">
          <div className="gbm-prem-promo-glow" aria-hidden />
          <div className="gbm-prem-promo-body">
            <span className="gbm-prem-promo-badge">
              <PremiumBadge gold size={22} title={t("premiumTitle")} />
            </span>
            <div className="gbm-prem-promo-text">
              <h3>{t("premiumTitle")}</h3>
              <p>{t("premiumTagline")}</p>
              <ul>
                {PROMO_PERKS.map((key) => (
                  <li key={key}>
                    <PremiumBadge gold size={12} title="" />
                    <span>{t(key)}</span>
                  </li>
                ))}
              </ul>
            </div>
          </div>
          <div className="gbm-prem-promo-foot">
            <span className="gbm-prem-promo-price">
              {t("premiumPerMonth", { amount: `450–2200 GB` })}
              {fromPrice ? ` · ${RUB_LABEL} ${fromPrice}` : ""}
            </span>
            <button type="button" className="gbm-prem-cta" onClick={onOpenPremium}>
              {t("premiumGet")}
            </button>
          </div>
        </section>

        <div className="gbm-gb-sec">{t("marketGbFaq")}</div>
        <div className="gbm-faq">
          {FAQ_KEYS.map(({ q, a }) => (
            <details key={q}>
              <summary>{t(q)}</summary>
              <p>{t(a)}</p>
            </details>
          ))}
        </div>
      </div>
    </div>
  );
}
