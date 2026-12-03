import type { CatalogItemType } from "../../social/api";
import type { AvatarColors } from "../../game/Avatar";
import type { TranslationKey } from "../../i18n";

/** Вкладки редактора аватара. Порядок массива = порядок кнопок в полосе. */
export type AvatarEditorTabId = "recent" | "body" | "clothing" | "accessories" | "gear";

export type AvatarEditorTab = {
  id: AvatarEditorTabId;
  /** Название вкладки в полосе. */
  labelKey: TranslationKey;
  /** Вторая часть хлебных крошек («Recent > Последние»). */
  subKey: TranslationKey;
  /** Типы предметов каталога, попадающие во вкладку. Пустой список — все. */
  types: CatalogItemType[];
};

/** Части тела, цвет которых игрок настраивает в левой колонке. */
export type AvatarBodyPart = keyof AvatarColors;

export type AvatarBodyPartRow = {
  part: AvatarBodyPart;
  labelKey: TranslationKey;
};
