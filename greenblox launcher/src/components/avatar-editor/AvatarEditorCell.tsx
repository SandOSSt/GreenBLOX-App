import type { CatalogItem } from "../../social/api";
import { IconCheck } from "../Icons";
import { formatPrice, itemColor, itemThumbnail } from "./avatarItemVisual";

type Props = {
  item: CatalogItem;
  /** Предмет надет сейчас — рисуем галочку. */
  selected: boolean;
  /** С предметом идёт запрос на сервер — блокируем ячейку. */
  busy: boolean;
  /** Предмет ещё не куплен: под именем показываем цену в GBX. */
  showPrice: boolean;
  onClick: (item: CatalogItem) => void;
};

/** Одна ячейка сетки редактора: миниатюра предмета, галочка «надет», имя. */
export function AvatarEditorCell({ item, selected, busy, showPrice, onClick }: Props) {
  const thumb = itemThumbnail(item);

  return (
    <button
      type="button"
      className="gbae-cell"
      onClick={() => onClick(item)}
      disabled={busy}
      title={item.name}
    >
      <div className={`gbae-thumb${selected ? " is-on" : ""}`}>
        {thumb ? (
          <img className="gbae-thumb-img" src={thumb} alt="" />
        ) : (
          <div className="gbae-thumb-swatch" style={{ background: itemColor(item.data) }} />
        )}
        {selected && (
          <span className="gbae-check">
            <IconCheck className="h-3 w-3" />
          </span>
        )}
        {busy && (
          <span className="gbae-busy">
            <span className="gbae-spinner" />
          </span>
        )}
      </div>
      <span className="gbae-name">{item.name}</span>
      {showPrice && (
        <span className="gbae-price">
          <img className="gbae-price-ico" src="/GBX.svg" alt="" />
          {formatPrice(item.price)}
        </span>
      )}
    </button>
  );
}
