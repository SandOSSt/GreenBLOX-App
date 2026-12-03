import { useLanguage } from "../../i18n";
import type { MarketCategory } from "./types";
import { CATEGORY_OPTIONS } from "./marketFilters";
import { IconCart, IconSearch } from "./MarketIcons";
import PremiumBadge from "../premium/PremiumBadge";

type Props = {
  query: string;
  onQuery: (q: string) => void;
  category: MarketCategory;
  onCategory: (c: MarketCategory) => void;
  cartCount: number;
  onOpenCart: () => void;
  onBuyGb: () => void;
  /** Переход к «Мои предметы» (инвентарь + редактор персонажа). */
  onOpenInventory: () => void;
  /** Переход на страницу Premium (там же, где покупаются гринблоксы). */
  onOpenPremium: () => void;
  /** Переход в раздел обмена Limited-предметами. */
  onOpenTrade: () => void;
  /** У игрока активна подписка — кнопка подсвечивается золотым значком. */
  premiumActive?: boolean;
};

/** Шапка витрины: заголовок, поиск, категория, кнопки инвентаря / GB / Premium. */
export default function MarketHeader({
  query,
  onQuery,
  category,
  onCategory,
  cartCount,
  onOpenCart,
  onBuyGb,
  onOpenInventory,
  onOpenPremium,
  onOpenTrade,
  premiumActive = false,
}: Props) {
  const { t } = useLanguage();

  return (
    <div className="gbm-head">
      <h1 className="gbm-title">{t("marketplace")}</h1>

      <label className="gbm-search">
        <IconSearch />
        <input
          type="search"
          value={query}
          placeholder={t("marketSearchPlaceholder")}
          onChange={(e) => onQuery(e.target.value)}
        />
      </label>

      <select
        className="gbm-select"
        value={category}
        onChange={(e) => onCategory(e.target.value as MarketCategory)}
      >
        {CATEGORY_OPTIONS.map((option) => (
          <option key={option.id} value={option.id}>
            {t(option.labelKey)}
          </option>
        ))}
      </select>

      <button type="button" className="gbm-ghost-btn" onClick={onOpenTrade}>
        {t("trade")}
      </button>

      <button
        type="button"
        className={"gbm-prem-nav" + (premiumActive ? " is-active" : "")}
        onClick={onOpenPremium}
      >
        <PremiumBadge gold size={16} title={premiumActive ? t("premiumActive") : t("premiumTitle")} />
        <span>{premiumActive ? t("premiumActive") : t("premiumTitle")}</span>
      </button>

      <button type="button" className="gbm-ghost-btn" onClick={onOpenInventory}>
        {t("avatarEditor")}
      </button>

      <button type="button" className="gbm-buy-gb" onClick={onBuyGb}>
        {t("buyGb")}
      </button>

      <button
        type="button"
        className="gbm-cart-btn"
        onClick={onOpenCart}
        aria-label={t("cart")}
      >
        <IconCart />
        {cartCount > 0 && <span className="gbm-cart-dot">{cartCount}</span>}
      </button>
    </div>
  );
}
