import { useLanguage } from "../../i18n";
import type { MarketFilters, PriceFilter, SortFilter } from "./types";
import { PRICE_OPTIONS, SORT_OPTIONS } from "./marketFilters";
import MarketDropdown from "./MarketDropdown";

type Props = {
  filters: MarketFilters;
  onChange: (next: MarketFilters) => void;
};

/** Разобрать то, что ввёл пользователь в поле цены (пусто → null). */
function toAmount(raw: string): number | null {
  if (raw.trim() === "") return null;
  const value = Number(raw);
  return Number.isFinite(value) && value >= 0 ? value : null;
}

/**
 * Панель фильтров витрины: диапазон цены (с полями min/max) и сортировка.
 * Категория живёт в шапке (`<select>`), поэтому здесь её нет — иначе фильтр
 * дублировался бы в двух местах.
 */
export default function MarketFilterBar({ filters, onChange }: Props) {
  const { t } = useLanguage();

  const priceOptions = PRICE_OPTIONS.map((option) => ({
    id: option.id,
    label: t(option.labelKey),
  }));
  const priceValue: PriceFilter = filters.price;
  const priceLabel =
    filters.price === "custom"
      ? t("marketCustomPrice")
      : t(PRICE_OPTIONS.find((o) => o.id === filters.price)?.labelKey ?? "marketPriceAny");

  const sortOptions = SORT_OPTIONS.map((option) => ({
    id: option.id,
    label: t(option.labelKey),
  }));
  const sortLabel = `${t("sortBy")} ${
    t(SORT_OPTIONS.find((o) => o.id === filters.sort)?.labelKey ?? "marketSortRelevance")
  }`;

  const applyPrice = (id: string) => {
    if (id === "custom") {
      onChange({ ...filters, price: "custom" });
      return;
    }
    onChange({ ...filters, price: id as PriceFilter, min: null, max: null });
  };

  return (
    <div className="gbm-dd-row">
      <MarketDropdown
        label={priceLabel}
        options={priceOptions}
        value={priceValue}
        onSelect={applyPrice}
      >
        <div className="gbm-price-inputs">
          <input
            type="number"
            min={0}
            inputMode="numeric"
            placeholder="0"
            value={filters.min ?? ""}
            onChange={(e) => onChange({ ...filters, price: "custom", min: toAmount(e.target.value) })}
          />
          <span>–</span>
          <input
            type="number"
            min={0}
            inputMode="numeric"
            placeholder="∞"
            value={filters.max ?? ""}
            onChange={(e) => onChange({ ...filters, price: "custom", max: toAmount(e.target.value) })}
          />
        </div>
      </MarketDropdown>

      <MarketDropdown
        label={sortLabel}
        options={sortOptions}
        value={filters.sort}
        onSelect={(id) => onChange({ ...filters, sort: id as SortFilter })}
      />
    </div>
  );
}
