import type { CatalogItem, CatalogItemType } from "../../social/api";
import type { AvatarEditorTab, AvatarEditorTabId } from "./types";

/**
 * Вкладки редактора аватара. Порядок как в Roblox-редакторе: сначала «Recent»
 * (всё, что у игрока есть), затем категории по типу предмета. Тип `face`
 * называется «Body», потому что лицо + цвета тела — это внешность персонажа.
 */
export const AVATAR_EDITOR_TABS: AvatarEditorTab[] = [
  { id: "recent", labelKey: "avatarEditorTabRecent", subKey: "avatarEditorSubRecent", types: [] },
  { id: "body", labelKey: "avatarEditorTabBody", subKey: "avatarEditorSubBody", types: ["face"] },
  {
    id: "clothing",
    labelKey: "avatarEditorTabClothing",
    subKey: "avatarEditorSubClothing",
    types: ["shirt", "pants"],
  },
  {
    id: "accessories",
    labelKey: "avatarEditorTabAccessories",
    subKey: "avatarEditorSubAccessories",
    types: ["hat", "accessory"],
  },
  { id: "gear", labelKey: "avatarEditorTabGear", subKey: "avatarEditorSubGear", types: ["gear"] },
];

/** Вкладка по id (с фолбэком на первую — id приходит из локального состояния). */
export function tabById(id: AvatarEditorTabId): AvatarEditorTab {
  return AVATAR_EDITOR_TABS.find((tab) => tab.id === id) ?? AVATAR_EDITOR_TABS[0];
}

/** Попадает ли предмет в вкладку (пустой список типов = вкладка «все»). */
export function tabMatches(tab: AvatarEditorTab, type: CatalogItemType): boolean {
  return tab.types.length === 0 || tab.types.includes(type);
}

/**
 * Предметы вкладки. Во вкладке «Recent» порядок — от новых к старым, в
 * остальных сохраняем серверный порядок (он тоже отсортирован по дате).
 */
export function itemsForTab(items: CatalogItem[], tab: AvatarEditorTab): CatalogItem[] {
  const filtered = items.filter((item) => tabMatches(tab, item.type));
  if (tab.id !== "recent") return filtered;
  return [...filtered].sort((a, b) => Date.parse(b.createdAt) - Date.parse(a.createdAt));
}
