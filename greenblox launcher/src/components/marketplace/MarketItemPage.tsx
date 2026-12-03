import { useState } from "react";
import { useLanguage } from "../../i18n";
import type { CatalogItem } from "../../social/api";
import type { AvatarColors } from "../../game/Avatar";
import { AvatarPreview3D } from "../AvatarPreview3D";
import { colorOf, createdLabel, thumbOf, TYPE_LABEL_KEY } from "./marketItems";
import MarketGrid from "./MarketGrid";
import { IconCart } from "./MarketIcons";

type Props = {
  item: CatalogItem;
  /** Все предметы витрины — источник блока «Рекомендации». */
  allItems: CatalogItem[];
  /** Сколько предметов сейчас в корзине (бейдж на плавающей кнопке). */
  cartCount: number;
  /** Базовые цвета аватара для 3D-предпросмотра. */
  avatarColors?: AvatarColors;
  /** Id текущего пользователя — чтобы отличить свой предмет от чужого. */
  myUserId?: number | null;
  loggedIn: boolean;
  /** Идёт запрос к серверу (покупка/экипировка). */
  processing: boolean;
  onBack: () => void;
  onOpenCart: () => void;
  /** Открыть другой предмет (карточки рекомендаций). */
  onOpen: (item: CatalogItem) => void;
  /** Открывает модалку подтверждения покупки (саму покупку делает контейнер). */
  onBuy: () => void;
  onAddToCart: () => void;
  /** Надеть / снять предмет. */
  onToggleEquip: () => void;
};

/** Число рекомендаций под карточкой предмета. */
const RECOMMENDATIONS_LIMIT = 7;

/** Страница предмета: превью (2D/3D), характеристики, покупка и рекомендации. */
export default function MarketItemPage({
  item,
  allItems,
  cartCount,
  avatarColors,
  myUserId,
  loggedIn,
  processing,
  onBack,
  onOpenCart,
  onOpen,
  onBuy,
  onAddToCart,
  onToggleEquip,
}: Props) {
  const { t } = useLanguage();
  const [show3d, setShow3d] = useState(false);

  const thumb = thumbOf(item);
  const isMine = myUserId != null && item.ownerId === myUserId;
  const purchasable = !item.owned && !isMine;
  const canAct = loggedIn && !processing;
  const recommendations = allItems.filter((other) => other.id !== item.id).slice(0, RECOMMENDATIONS_LIMIT);

  const primaryLabel = purchasable ? t("marketBuyNow") : item.equipped ? t("unequip") : t("equip");

  return (
    <div className="gbm-item-page gbm-open">
      <button type="button" className="gbm-back" onClick={onBack}>
        ← {t("marketplace")}
      </button>

      <div className="gbm-item-top">
        <div className="gbm-preview-box">
          <div style={{ position: "absolute", inset: 0 }}>
            {show3d ? (
              <AvatarPreview3D colors={avatarColors} items={[item]} />
            ) : thumb ? (
              <img src={thumb} alt={item.name} />
            ) : (
              <div style={{ width: "100%", height: "100%", display: "grid", placeItems: "center" }}>
                <span
                  style={{
                    width: "42%",
                    height: "42%",
                    borderRadius: 18,
                    background: colorOf(item),
                  }}
                />
              </div>
            )}
          </div>
          <div className="gbm-preview-btns">
            <button
              type="button"
              className={show3d ? "gbm-on" : undefined}
              onClick={() => setShow3d((v) => !v)}
            >
              {t("market3d")}
            </button>
          </div>
        </div>

        <div className="gbm-item-info">
          <button type="button" className="gbm-cart-float" onClick={onOpenCart} aria-label={t("cart")}>
            <IconCart />
            {cartCount > 0 && <span className="gbm-cart-dot">{cartCount}</span>}
          </button>

          <h1>{item.name}</h1>
          <div className="gbm-byline">
            {t("by")} {item.ownerName?.trim() || t("greenbloxCreator")}
          </div>
          <hr />

          <div className="gbm-spec">
            <span className="gbm-k">{t("price")}</span>
            <span className="gbm-price-row">
              <span className="gbm-coin">G</span>
              {item.price.toLocaleString("ru-RU")}
            </span>
          </div>

          <div className="gbm-actions">
            <button
              type="button"
              className="gbm-btn-buy"
              onClick={purchasable ? onBuy : onToggleEquip}
              disabled={!canAct}
            >
              {processing ? t("loading") : primaryLabel}
            </button>

            {purchasable && (
              <button type="button" className="gbm-btn-cart" onClick={onAddToCart} disabled={!canAct}>
                {t("marketAddToCart")}
              </button>
            )}
          </div>

          {!loggedIn && <p className="gbm-fav-row">{t("marketSignInToBuy")}</p>}

          <div className="gbm-spec">
            <span className="gbm-k">{t("marketType")}</span>
            <span>{t(TYPE_LABEL_KEY[item.type])}</span>
            <span className="gbm-k">{t("marketCreated")}</span>
            <span>{createdLabel(item)}</span>
            <span className="gbm-k">{t("marketDescription")}</span>
            <span>{item.description || "—"}</span>
          </div>
        </div>
      </div>

      {recommendations.length > 0 && (
        <div className="gbm-block">
          <h2>{t("marketRecommendations")}</h2>
          <div className="gbm-recs">
            <MarketGrid items={recommendations} onOpen={onOpen} emptyText={t("marketNoItems")} />
          </div>
        </div>
      )}
    </div>
  );
}
