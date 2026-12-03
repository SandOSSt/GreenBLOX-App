import type { TranslationKey } from "../../i18n";
import type { GbPackage } from "../../social/api";

/** Код валюты витрины GB. Цены приходят с сервера в виде строки. */
export const RUB_LABEL = "RUB";

/** Числовое значение цены пакета ("199" / "199 ₽" → 199). 0 — если разобрать нельзя. */
export function rubValue(pkg: GbPackage): number {
  const parsed = Number(String(pkg.rub).replace(/[^0-9.]/g, ""));
  return Number.isFinite(parsed) ? parsed : 0;
}

/** Максимальная выгода бонусных наборов в процентах — для заголовка страницы GB. */
export function maxBonusPercent(bonus: GbPackage[]): number {
  const percents = bonus
    .filter((pkg) => pkg.old > 0 && pkg.more > 0)
    .map((pkg) => Math.round((pkg.more / pkg.old) * 100));
  return percents.length > 0 ? Math.max(...percents) : 0;
}

/** Id самого дешёвого платного пакета — на нём подсвечивается кнопка оплаты. */
export function cheapestPackageId(packs: GbPackage[]): string | null {
  if (packs.length === 0) return null;
  return packs.reduce((cheapest, pkg) =>
    rubValue(pkg) < rubValue(cheapest) ? pkg : cheapest
  ).id;
}

/**
 * Преимущества GreenBlox Premium — ровно те, что заявлены в ТЗ. Порядок
 * задаёт витрина: месячные GB, бонус к покупкам, торговля, значок, бонусы
 * в режимах, сниженная комиссия при продаже.
 */
export const PREMIUM_BENEFIT_KEYS: TranslationKey[] = [
  "premiumPerkMonthly",
  "premiumPerkBonus",
  "premiumPerkTrade",
  "premiumPerkBadge",
  "premiumPerkModes",
  "premiumPerkSell",
];

/** Название подписки Premium по её ступени. */
export function premiumPlanNameKey(): TranslationKey {
  return "premiumTitle";
}

/** Короткие преимущества для промо-полосы на странице GB (первые три). */
export function premiumHighlightKeys(): TranslationKey[] {
  return PREMIUM_BENEFIT_KEYS.slice(0, 3);
}

/** Месячное начисление ступени подписки (0 — если у пакета его нет). */
export function premiumMonthlyGb(pkg: GbPackage): number {
  return pkg.gbPerMonth ?? 0;
}
