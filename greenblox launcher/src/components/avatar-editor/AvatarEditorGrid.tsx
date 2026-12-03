import { useMemo } from "react";
import { useLanguage } from "../../i18n";
import type { CatalogItem } from "../../social/api";
import { AvatarEditorCell } from "./AvatarEditorCell";

type Props = {
  items: CatalogItem[];
  /** Id надетых предметов — рисуют галочку. */
  selectedIds: number[];
  /** Id текущего игрока: свои предметы продавать нельзя. */
  myUserId: number | null;
  /** Id предмета, с которым идёт запрос. */
  busyId: number | null;
  onPick: (item: CatalogItem) => void;
};

/** Сетка предметов выбранной вкладки (7 колонок, как в Roblox-редакторе). */
export function AvatarEditorGrid({ items, selectedIds, myUserId, busyId, onPick }: Props) {
  const { t } = useLanguage();
  const selected = useMemo(() => new Set(selectedIds), [selectedIds]);

  if (items.length === 0) {
    return <div className="gbae-empty">{t("avatarEditorEmpty")}</div>;
  }

  return (
    <div className="gbae-grid">
      {items.map((item) => (
        <AvatarEditorCell
          key={item.id}
          item={item}
          selected={selected.has(item.id)}
          busy={busyId === item.id}
          showPrice={!item.owned && item.ownerId !== myUserId}
          onClick={onPick}
        />
      ))}
    </div>
  );
}
