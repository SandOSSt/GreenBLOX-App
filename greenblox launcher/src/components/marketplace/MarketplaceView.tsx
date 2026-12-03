import { useCallback, useEffect, useMemo, useRef, useState } from "react";
import { useLanguage } from "../../i18n";
import {
  socialApi,
  type CatalogItem,
  type GbPackage,
  type PremiumInfo,
  type PremiumStatus,
  type PremiumTier,
  type TradeItem,
  type TradeListResponse,
  type TradeOffer,
  type WalletCatalog,
} from "../../social/api";
import type { AvatarColors } from "../../game/Avatar";
import MarketChips from "./MarketChips";
import MarketFeaturedShelves from "./MarketFeaturedShelves";
import MarketFilterBar from "./MarketFilterBar";
import MarketGrid from "./MarketGrid";
import MarketHeader from "./MarketHeader";
import MarketItemPage from "./MarketItemPage";
import MarketModal from "./MarketModal";
import MarketCartPage from "./MarketCartPage";
import MarketGbPage from "./MarketGbPage";
import MarketPremiumPage from "./MarketPremiumPage";
import MarketTradePage from "./MarketTradePage";
import { featuredShelves } from "./featuredItems";
import { RUB_LABEL } from "./marketGb";
import { applyFilters, creatorsOf, defaultFilters, isDefaultBrowsing } from "./marketFilters";
import type { TradePartner } from "../premium/TradeComposer";
import type { CartLine, MarketView, ModalState } from "./types";
import "./marketplace.css";
import "./premium.css";

/** Сколько держится тост, мс. */
const TOAST_MS = 2000;

type Props = {
  myUserId: number | null;
  balance?: number;
  avatarColors?: AvatarColors;
  /** Обновление баланса в хедере лаунчера после покупки. */
  onBalanceChange?: (balance: number) => void;
  /** Переход к «Мои предметы» (инвентарь + редактор персонажа). */
  onOpenInventory?: () => void;
  /** Смена статуса подписки (покупка/claim/продление) — обновляет значок в хедере. */
  onPremiumChange?: (status: PremiumStatus | null) => void;
};

/** Текст ошибки для тоста: сообщение сервера, иначе строковое представление. */
function errorText(err: unknown): string {
  if (err && typeof err === "object" && "message" in err) {
    const message = (err as { message?: unknown }).message;
    if (typeof message === "string" && message.length > 0) return message;
  }
  return String(err);
}

/** Предмет каталога → лёгкая карточка обмена (id/имя/тип/превью). */
function toTradeItem(item: CatalogItem): TradeItem {
  return { id: item.id, name: item.name, type: item.type, thumbnail: item.thumbnail };
}

/**
 * Витрина GreenBlox: сетка предметов, фильтры, страница предмета, корзина,
 * магазин GB и разделы подписки Premium (страница Premium + обмен предметами).
 * Светлая тема внутри тёмного лаунчера; все данные — с бэкенда.
 */
export default function MarketplaceView({
  myUserId,
  balance,
  avatarColors,
  onBalanceChange,
  onOpenInventory,
  onPremiumChange,
}: Props) {
  const { t } = useLanguage();
  const loggedIn = Boolean(myUserId && myUserId > 0);
  // Колбэк наверх держим в ref: иначе новая функция родителя на каждый рендер
  // пересоздавала бы load() и запускала бесконечную перезагрузку.
  const premiumChangeRef = useRef(onPremiumChange);
  premiumChangeRef.current = onPremiumChange;

  const [view, setView] = useState<MarketView>("market");
  const [filters, setFilters] = useState(defaultFilters);
  const [query, setQuery] = useState("");
  const [cart, setCart] = useState<CartLine[]>([]);
  const [items, setItems] = useState<CatalogItem[]>([]);
  const [wallet, setWallet] = useState<WalletCatalog | null>(null);
  const [premium, setPremium] = useState<PremiumInfo | null>(null);
  const [trades, setTrades] = useState<TradeListResponse | null>(null);
  const [myTradeItems, setMyTradeItems] = useState<TradeItem[]>([]);
  const [tradePartners, setTradePartners] = useState<TradePartner[]>([]);
  const [partnerItems, setPartnerItems] = useState<TradeItem[]>([]);
  const [loading, setLoading] = useState(true);
  const [busy, setBusy] = useState(false);
  const [openId, setOpenId] = useState<number | null>(null);
  const [modal, setModal] = useState<ModalState | null>(null);
  const [toast, setToast] = useState("");

  // Каталог, витрина GB, подписка, обмен, инвентарь и друзья грузятся
  // НЕЗАВИСИМО: падение одного запроса не должно оставлять остальное пустым.
  const load = useCallback(async () => {
    const emptyTrades: TradeListResponse = { canTrade: false, offers: [] };
    const [catalog, walletResult, premiumResult, tradesResult, inventory, friends] =
      await Promise.allSettled([
        socialApi.getCatalog({ scope: "shop", me: loggedIn }),
        socialApi.getWalletCatalog(),
        socialApi.getPremium(),
        loggedIn ? socialApi.getTrades() : Promise.resolve(emptyTrades),
        loggedIn ? socialApi.getCatalog({ scope: "inventory", me: true }) : Promise.resolve([]),
        loggedIn ? socialApi.getFriends() : Promise.resolve(null),
      ]);
    if (catalog.status === "fulfilled") setItems(catalog.value);
    if (walletResult.status === "fulfilled") setWallet(walletResult.value);
    if (premiumResult.status === "fulfilled") {
      setPremium(premiumResult.value);
      premiumChangeRef.current?.(premiumResult.value.status);
    }
    if (tradesResult.status === "fulfilled") setTrades(tradesResult.value);
    if (inventory.status === "fulfilled") {
      setMyTradeItems(inventory.value.filter((item) => item.limited).map(toTradeItem));
    }
    if (friends.status === "fulfilled" && friends.value) {
      setTradePartners(
        friends.value.friends
          .filter((friend) => friend.premium)
          .map((friend) => ({ id: friend.id, name: friend.name }))
      );
    }
    setLoading(false);
  }, [loggedIn]);

  useEffect(() => {
    void load();
  }, [load]);

  useEffect(() => {
    if (!toast) return;
    const timer = window.setTimeout(() => setToast(""), TOAST_MS);
    return () => window.clearTimeout(timer);
  }, [toast]);

  // Витрина показывает только то, что ещё можно купить: уже купленные предметы
  // (owned) уходят в инвентарь «Мои предметы» и больше не мешают в магазине.
  // Собственные создания продавца оставляем видимыми (как в концепте) — их
  // страница открывается с кнопкой экипировки, а не покупки.
  const shopItems = useMemo(() => items.filter((item) => !item.owned), [items]);
  const visible = useMemo(() => applyFilters(shopItems, filters, query), [shopItems, filters, query]);
  const creators = useMemo(() => creatorsOf(shopItems), [shopItems]);
  // Полки рекомендаций админ собирает в панели управления. Показываем их только
  // в полном списке — иначе они спорят с результатами поиска и фильтров.
  const shelves = useMemo(() => featuredShelves(shopItems), [shopItems]);
  const showShelves = isDefaultBrowsing(filters, query) && shelves.length > 0;
  const openItem = useMemo(() => items.find((item) => item.id === openId) ?? null, [items, openId]);
  const cartLines = useMemo(
    () =>
      cart
        .map((line) => items.find((item) => item.id === line.itemId))
        .filter((item): item is CatalogItem => Boolean(item)),
    [cart, items]
  );
  const cartTotal = cartLines.reduce((sum, item) => sum + item.price, 0);
  const premiumActive = Boolean(premium?.status?.active);

  function addToCart(item: CatalogItem) {
    setCart((lines) =>
      lines.some((line) => line.itemId === item.id) ? lines : [...lines, { itemId: item.id, qty: 1 }]
    );
    setToast(t("marketAddedToCart"));
  }

  function removeFromCart(itemId: number) {
    setCart((lines) => lines.filter((line) => line.itemId !== itemId));
  }

  function openItemById(item: CatalogItem) {
    setOpenId(item.id);
    setView("item");
  }

  function askBuyItem(item: CatalogItem) {
    setModal({
      kind: "item",
      title: t("marketBuyItemTitle"),
      text: t("marketBuyItemText"),
      label1: t("marketItems"),
      value1: item.name,
      label2: t("price"),
      value2: `${item.price.toLocaleString("ru-RU")} GB`,
      okText: t("marketBuyNow"),
      green: false,
      itemId: item.id,
    });
  }

  function askCheckout() {
    setModal({
      kind: "cart",
      title: t("marketCheckoutTitle"),
      text: t("marketCheckoutText"),
      label1: t("marketItems"),
      value1: String(cartLines.length),
      label2: t("marketTotal"),
      value2: `${cartTotal.toLocaleString("ru-RU")} GB`,
      okText: t("marketBuyAll"),
      green: false,
    });
  }

  function askBuyGb(pkg: GbPackage) {
    setModal({
      kind: "gb",
      title: t("marketGbConfirmTitle"),
      text: t("marketGbConfirmText"),
      label1: t("marketGbAmount"),
      value1: `${pkg.gb.toLocaleString("ru-RU")} GB`,
      label2: t("marketGbPay"),
      value2: `${RUB_LABEL} ${pkg.rub}`,
      okText: t("marketGbPay"),
      green: true,
      packageId: pkg.id,
    });
  }

  function askSubscribe(tier: PremiumTier) {
    setModal({
      kind: "premium",
      title: t("premiumPurchaseTitle"),
      text: t("premiumPurchaseText"),
      label1: t("premiumMonthlyGb"),
      value1: `${tier.gbPerMonth.toLocaleString("ru-RU")} GB`,
      label2: t("marketGbPay"),
      value2: `${RUB_LABEL} ${tier.rub}`,
      okText: t("premiumSubscribe"),
      green: true,
      premiumTierId: tier.id,
    });
  }

  async function buyItem(itemId: number) {
    const item = items.find((entry) => entry.id === itemId);
    setBusy(true);
    try {
      const result = await socialApi.buyCatalogItem(itemId);
      onBalanceChange?.(result.balance);
      setToast(item ? t("marketPurchased", { name: item.name }) : result.message);
      await load();
    } catch (err) {
      setToast(errorText(err));
    } finally {
      setBusy(false);
      setModal(null);
    }
  }

  async function checkout() {
    setBusy(true);
    const failed: CartLine[] = [];
    let lastError = "";
    for (const line of cart) {
      try {
        const result = await socialApi.buyCatalogItem(line.itemId);
        onBalanceChange?.(result.balance);
      } catch (err) {
        failed.push(line);
        lastError = errorText(err);
      }
    }
    setCart(failed);
    await load();
    setBusy(false);
    setModal(null);
    setToast(failed.length === 0 ? t("marketPurchaseComplete") : lastError);
  }

  async function buyGb(packageId: string) {
    setBusy(true);
    try {
      const result = await socialApi.purchaseGb(packageId);
      onBalanceChange?.(result.balance);
      setToast(result.message);
    } catch (err) {
      setToast(errorText(err));
    } finally {
      setBusy(false);
      setModal(null);
    }
  }

  /** Оформить/продлить подписку Premium на выбранной ступени. */
  async function subscribePremium(tierId: string) {
    setBusy(true);
    try {
      const result = await socialApi.purchasePremium(tierId);
      onBalanceChange?.(result.balance);
      setToast(result.message);
      await load();
    } catch (err) {
      setToast(errorText(err));
    } finally {
      setBusy(false);
      setModal(null);
    }
  }

  /** Забрать ежемесячное начисление GB подписчика. */
  async function claimPremium() {
    setBusy(true);
    try {
      const result = await socialApi.claimPremium();
      if (result.balance != null) onBalanceChange?.(result.balance);
      setToast(result.message);
      await load();
    } catch (err) {
      setToast(errorText(err));
    } finally {
      setBusy(false);
    }
  }

  /** Включить/выключить автопродление подписки. */
  async function togglePremiumRenew(renew: boolean) {
    setBusy(true);
    try {
      const result = await socialApi.setPremiumRenew(renew);
      setToast(result.message);
      await load();
    } catch (err) {
      setToast(errorText(err));
    } finally {
      setBusy(false);
    }
  }

  /** Подгрузить Limited-предметы выбранного партнёра (что можно запросить). */
  async function selectTradePartner(userId: number | null) {
    setPartnerItems([]);
    if (userId == null) return;
    try {
      const result = await socialApi.getTradesWithPartner(userId);
      setPartnerItems(result.partnerItems ?? []);
    } catch (err) {
      setToast(errorText(err));
    }
  }

  async function createTrade(toId: number, offerItemId: number, requestItemId: number | null) {
    setBusy(true);
    try {
      await socialApi.createTrade({ toId, offerItemId, requestItemId });
      setToast(t("tradeCreated"));
      await load();
    } catch (err) {
      setToast(errorText(err));
    } finally {
      setBusy(false);
    }
  }

  async function runTradeAction(action: "accept" | "decline" | "cancel", offer: TradeOffer) {
    setBusy(true);
    try {
      await socialApi.tradeAction(action, offer.id);
      setToast(
        action === "accept"
          ? t("tradeAccepted")
          : action === "decline"
            ? t("tradeDeclined")
            : t("tradeCancelled")
      );
      await load();
    } catch (err) {
      setToast(errorText(err));
    } finally {
      setBusy(false);
    }
  }

  async function toggleEquip(item: CatalogItem) {
    setBusy(true);
    try {
      const result = item.equipped
        ? await socialApi.unequipCatalogItem(item.type)
        : await socialApi.equipCatalogItem(item.id);
      setToast(result.message);
      await load();
    } catch (err) {
      setToast(errorText(err));
    } finally {
      setBusy(false);
    }
  }

  async function confirmModal() {
    if (!modal || busy) return;
    if (modal.kind === "item" && modal.itemId != null) await buyItem(modal.itemId);
    else if (modal.kind === "cart") await checkout();
    else if (modal.kind === "gb" && modal.packageId) await buyGb(modal.packageId);
    else if (modal.kind === "premium" && modal.premiumTierId) await subscribePremium(modal.premiumTierId);
  }

  return (
    <div className="gbm-root">
      <div className={"gbm-page" + (view === "market" ? "" : " gbm-hide")}>
        <MarketHeader
          query={query}
          onQuery={setQuery}
          category={filters.category}
          onCategory={(category) => setFilters((current) => ({ ...current, category }))}
          cartCount={cart.length}
          onOpenCart={() => setView("cart")}
          onBuyGb={() => setView("gb")}
          onOpenInventory={() => onOpenInventory?.()}
          onOpenPremium={() => setView("premium")}
          onOpenTrade={() => setView("trade")}
          premiumActive={premiumActive}
        />

        <MarketFilterBar filters={filters} onChange={setFilters} />

        <MarketChips
          creators={creators}
          value={filters.creator}
          onChange={(creator) => setFilters((current) => ({ ...current, creator }))}
        />

        {loading ? (
          <p className="gbm-empty">{t("loading")}</p>
        ) : (
          <>
            {showShelves && <MarketFeaturedShelves shelves={shelves} onOpen={openItemById} />}
            <MarketGrid items={visible} onOpen={openItemById} emptyText={t("marketNoItems")} />
          </>
        )}
      </div>

      {view === "item" && openItem && (
        <MarketItemPage
          item={openItem}
          allItems={shopItems}
          cartCount={cart.length}
          avatarColors={avatarColors}
          myUserId={myUserId}
          loggedIn={loggedIn}
          processing={busy}
          onBack={() => setView("market")}
          onOpenCart={() => setView("cart")}
          onOpen={openItemById}
          onBuy={() => askBuyItem(openItem)}
          onAddToCart={() => addToCart(openItem)}
          onToggleEquip={() => void toggleEquip(openItem)}
        />
      )}

      {view === "cart" && (
        <MarketCartPage
          lines={cartLines.map((item) => ({ item }))}
          total={cartTotal}
          busy={busy}
          onBack={() => setView("market")}
          onRemove={removeFromCart}
          onCheckout={askCheckout}
        />
      )}

      {view === "gb" && (
        <MarketGbPage
          wallet={wallet}
          balance={balance}
          busy={busy}
          premiumStatus={premium?.status ?? null}
          onBack={() => setView("market")}
          onBuy={askBuyGb}
          onOpenPremium={() => setView("premium")}
        />
      )}

      {view === "premium" && (
        <MarketPremiumPage
          tiers={premium?.tiers ?? []}
          status={premium?.status ?? null}
          busy={busy}
          onBack={() => setView("market")}
          onSubscribe={askSubscribe}
          onClaim={() => void claimPremium()}
          onToggleRenew={(renew) => void togglePremiumRenew(renew)}
          onOpenTrade={() => setView("trade")}
        />
      )}

      {view === "trade" && (
        <MarketTradePage
          canTrade={Boolean(trades?.canTrade)}
          offers={trades?.offers ?? []}
          myItems={myTradeItems}
          partners={tradePartners}
          partnerItems={partnerItems}
          busy={busy}
          onBack={() => setView("market")}
          onOpenPremium={() => setView("premium")}
          onSelectPartner={(userId) => void selectTradePartner(userId)}
          onCreate={(toId, offerItemId, requestItemId) => void createTrade(toId, offerItemId, requestItemId)}
          onAccept={(offer) => void runTradeAction("accept", offer)}
          onDecline={(offer) => void runTradeAction("decline", offer)}
          onCancel={(offer) => void runTradeAction("cancel", offer)}
        />
      )}

      <MarketModal
        state={modal}
        busy={busy}
        onCancel={() => {
          if (!busy) setModal(null);
        }}
        onConfirm={() => void confirmModal()}
      />

      <div className={"gbm-toast" + (toast ? " gbm-show" : "")}>{toast}</div>
    </div>
  );
}
