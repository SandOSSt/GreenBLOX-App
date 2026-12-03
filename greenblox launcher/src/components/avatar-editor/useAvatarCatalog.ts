import { useCallback, useEffect, useMemo, useState } from "react";
import type { CatalogItem, CatalogItemType, ItemTransform } from "../../social/api";
import { socialApi } from "../../social/api";

type Options = {
  /** Id текущего игрока (null/0 = гость). */
  myUserId: number | null;
  /** Показ тоста в лаунчере. */
  onToast: (message: string) => void;
  /** Новый баланс GBX после покупки. */
  onBalanceChange: (balance: number) => void;
};

export type AvatarCatalog = {
  /** Все предметы: витрина + инвентарь, смёрженные по id. */
  items: CatalogItem[];
  /** Надетые сейчас предметы (по одному на слот). */
  equipped: CatalogItem[];
  /** Идёт первичная загрузка каталога. */
  loading: boolean;
  /** Id предмета, с которым сейчас идёт запрос на сервер. */
  busyId: number | null;
  /** Авторизован ли игрок (гостю доступен только просмотр витрины). */
  loggedIn: boolean;
  reload: () => Promise<void>;
  /** Надеть/снять предмет (переключатель по клику на ячейку). */
  toggleEquip: (item: CatalogItem) => Promise<void>;
  /** Купить предмет (и сразу надеть). */
  buy: (item: CatalogItem) => Promise<void>;
  /** Сохранить положение подвижного предмета на аватаре. */
  saveTransform: (type: CatalogItemType, transform: ItemTransform) => Promise<void>;
};

/**
 * Загрузка и изменение каталога аватара. Инвентарь и витрина грузятся
 * НЕЗАВИСИМО (`Promise.allSettled`): падение одного запроса не должно оставлять
 * пустым второй список. Гостю инвентарь недоступен — `scope:"inventory"` без
 * токена вернёт 401 и разлогинит игрока.
 */
export function useAvatarCatalog({ myUserId, onToast, onBalanceChange }: Options): AvatarCatalog {
  const loggedIn = Boolean(myUserId && myUserId > 0);
  const [items, setItems] = useState<CatalogItem[]>([]);
  const [loading, setLoading] = useState(true);
  const [busyId, setBusyId] = useState<number | null>(null);

  const reload = useCallback(async () => {
    setLoading(true);
    try {
      const [shop, inventory] = await Promise.allSettled([
        socialApi.getCatalog({ scope: "shop", me: loggedIn }),
        loggedIn ? socialApi.getCatalog({ scope: "inventory", me: true }) : Promise.resolve([]),
      ]);
      const shopItems = shop.status === "fulfilled" ? shop.value : [];
      const inventoryItems = inventory.status === "fulfilled" ? inventory.value : [];
      // Инвентарь перекрывает витрину: у него точные owned/equipped.
      const merged = new Map<number, CatalogItem>();
      for (const item of shopItems) merged.set(item.id, item);
      for (const item of inventoryItems) merged.set(item.id, item);
      setItems([...merged.values()]);
    } finally {
      setLoading(false);
    }
  }, [loggedIn]);

  useEffect(() => {
    void reload();
  }, [reload]);

  const equipped = useMemo(() => items.filter((item) => item.equipped), [items]);

  const toggleEquip = useCallback(
    async (item: CatalogItem) => {
      // Гость: сообщение «войди в аккаунт» показывает вызывающий экран —
      // у хука нет доступа к словарю переводов.
      if (!loggedIn) return;
      setBusyId(item.id);
      try {
        const res = item.equipped
          ? await socialApi.unequipCatalogItem(item.type)
          : await socialApi.equipCatalogItem(item.id);
        if (res.message) onToast(res.message);
        await reload();
      } catch (err) {
        onToast(err instanceof Error ? err.message : "");
      } finally {
        setBusyId(null);
      }
    },
    [loggedIn, onToast, reload]
  );

  const buy = useCallback(
    async (item: CatalogItem) => {
      setBusyId(item.id);
      try {
        const res = await socialApi.buyCatalogItem(item.id);
        onBalanceChange(res.balance);
        if (res.message) onToast(res.message);
        await reload();
        await socialApi.equipCatalogItem(item.id);
        await reload();
      } catch (err) {
        onToast(err instanceof Error ? err.message : "");
      } finally {
        setBusyId(null);
      }
    },
    [onToast, onBalanceChange, reload]
  );

  const saveTransform = useCallback(
    async (type: CatalogItemType, transform: ItemTransform) => {
      setBusyId(-1);
      try {
        const res = await socialApi.saveItemTransform(type, transform);
        if (res.message) onToast(res.message);
        await reload();
      } catch (err) {
        onToast(err instanceof Error ? err.message : "");
      } finally {
        setBusyId(null);
      }
    },
    [onToast, reload]
  );

  return { items, equipped, loading, busyId, loggedIn, reload, toggleEquip, buy, saveTransform };
}
