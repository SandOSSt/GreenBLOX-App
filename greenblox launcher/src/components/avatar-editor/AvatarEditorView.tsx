import { useCallback, useEffect, useMemo, useState } from "react";
import type { AvatarColors } from "../../game/Avatar";
import { type CatalogItem, type CatalogItemType, type ItemTransform } from "../../social/api";
import { useLanguage } from "../../i18n";
import { AvatarPreview3D } from "../AvatarPreview3D";
import { IconChevronLeft, IconLock, IconSettings } from "../Icons";
import { AVATAR_EDITOR_TABS, itemsForTab, tabById } from "./avatarEditorTabs";
import type { AvatarEditorTabId } from "./types";
import { AvatarEditorGrid } from "./AvatarEditorGrid";
import { AvatarEditorTabStrip } from "./AvatarEditorTabStrip";
import { AvatarSettingsPanel, type AvatarSettingsTab } from "./AvatarSettingsPanel";
import { BodyColorsPanel } from "./BodyColorsPanel";
import { ItemPositionPanel } from "./ItemPositionPanel";
import { isPositionable } from "./positionableTypes";
import { baseTransformOf, itemTransformOf } from "./transformUtils";
import { useAvatarCatalog } from "./useAvatarCatalog";
import "./avatar-editor.css";

/** Сколько ячеек-заглушек рисуем во время первичной загрузки каталога. */
const SKELETON_CELLS = 14;

/** Как долго держится лёгкое затухание 3D-превью при пересборке. */
const REDRAW_FADE_MS = 200;

/**
 * Приближение камеры 3D-превью. Окно превью в редакторе маленькое (220×276),
 * поэтому стандартная рамка `AvatarPreview3D` выглядит слишком далёкой и аватар
 * кажется мелким. Здесь камера подъезжает ближе, сохраняя направление взгляда.
 */
const PREVIEW_ZOOM = 1.5;

type Props = {
  /** Id текущего игрока (null/0 = гость). */
  myUserId: number | null;
  /** Баланс GBX — показывается в шапке и проверяется при покупке. */
  balance: number;
  /** Базовые цвета аватара из сессии. */
  avatarColors: AvatarColors;
  /** Новые цвета тела (сохраняются в сессию → видны в игре). */
  onColorsChange: (colors: AvatarColors) => void;
  /** Новый баланс GBX после покупки. */
  onBalanceChange: (balance: number) => void;
  /** Показ тоста в лаунчере. */
  onToast: (message: string) => void;
  /** Кнопка «В магазин». */
  onOpenMarketplace: () => void;
  /** Необязательный возврат (круглая кнопка «назад» в шапке). */
  onBack?: () => void;
};

/**
 * Экран «Аватар редактор» — порт Roblox-редактора
 * (`greenblocks-avatar (1).html`): слева 3D-превью с прозрачной кнопкой-
 * шестерёнкой, справа вкладки и сетка предметов.
 *
 * Все настройки (цвета тела и положение подвижного предмета) вынесены в
 * отдельную выезжающую панель `AvatarSettingsPanel`, которую открывает
 * шестерёнка — так же, как в редакторе Roblox, где в левой колонке остаётся
 * только сам аватар.
 *
 * Витрина и инвентарь смёржены в один список (`useAvatarCatalog`). Клик по
 * ячейке сам решает, что делать: надет → снять, куплен/свой → надеть, иначе →
 * купить (с подтверждением). Покупка и надевание живут в хуке.
 */
export function AvatarEditorView({
  myUserId,
  balance,
  avatarColors,
  onColorsChange,
  onBalanceChange,
  onToast,
  onOpenMarketplace,
  onBack,
}: Props) {
  const { t } = useLanguage();
  const [tab, setTab] = useState<AvatarEditorTabId>("recent");
  const [colors, setColors] = useState<AvatarColors>(avatarColors);
  // Ремоунт `AvatarPreview3D` по key — так работает кнопка «Обновить».
  const [previewKey, setPreviewKey] = useState(0);
  /** Тип надетого предмета, положение которого сейчас редактируем. */
  const [editingType, setEditingType] = useState<CatalogItemType | null>(null);
  /** Черновик transform: общий для перетаскивания в 3D и ползунков. */
  const [draft, setDraft] = useState<ItemTransform | null>(null);
  /** Короткая анимация затухания превью при пересборке. */
  const [redrawing, setRedrawing] = useState(false);
  /** Открыта ли выезжающая панель настроек (кнопка-шестерёнка на превью). */
  const [settingsOpen, setSettingsOpen] = useState(false);
  /** Активная вкладка панели настроек: «Цвета тела» или «Положение». */
  const [settingsTab, setSettingsTab] = useState<AvatarSettingsTab>("colors");

  const catalog = useAvatarCatalog({ myUserId, onToast, onBalanceChange });
  const activeTab = tabById(tab);

  const tabItems = useMemo(
    () => itemsForTab(catalog.items, activeTab),
    [catalog.items, activeTab]
  );

  const selectedIds = useMemo(
    () => catalog.equipped.map((item) => item.id),
    [catalog.equipped]
  );

  // Счётчики предметов для вкладок (без «Recent» — там дублируется всё подряд).
  const counts = useMemo(() => {
    const result: Partial<Record<AvatarEditorTabId, number>> = {};
    for (const editorTab of AVATAR_EDITOR_TABS) {
      if (editorTab.id === "recent") continue;
      result[editorTab.id] = itemsForTab(catalog.items, editorTab).length;
    }
    return result;
  }, [catalog.items]);

  // Предмет, положение которого редактируем сейчас (для панели «Положение»).
  const editingItem = useMemo(
    () => (editingType ? catalog.equipped.find((item) => item.type === editingType) ?? null : null),
    [catalog.equipped, editingType]
  );

  // Предметы для 3D-превью: у редактируемого подменяем `data` на черновик,
  // чтобы перетаскивание и ползунки отражались мгновенно.
  const previewItems = useMemo(() => {
    if (!draft || !editingItem) return catalog.equipped;
    return catalog.equipped.map((item) =>
      item.id === editingItem.id
        ? {
            ...item,
            data: {
              ...(item.data ?? {}),
              offset: draft.offset,
              rotation: draft.rotation,
              scale: draft.scale,
            },
          }
        : item
    );
  }, [catalog.equipped, draft, editingItem]);

  /** Открыть панель «Положение» для подвижного предмета. */
  const selectForEditing = useCallback((item: CatalogItem) => {
    setEditingType(item.type);
    setDraft(itemTransformOf(item));
    setSettingsTab("position");
    setSettingsOpen(true);
  }, []);

  /** Прозрачная шестерёнка на превью: показать/скрыть панель настроек. */
  const toggleSettings = useCallback(() => {
    setSettingsOpen((open) => !open);
  }, []);

  // Если редактируемый предмет сняли, а открыта вкладка «Положение» — вернуть
  // панель на «Цвета тела», иначе вкладка осталась бы пустой.
  useEffect(() => {
    if (!editingItem && settingsTab === "position") setSettingsTab("colors");
  }, [editingItem, settingsTab]);

  // Клик по ячейке: надет → снять; куплен/свой → надеть; иначе → купить.
  const handlePick = useCallback(
    async (item: CatalogItem) => {
      if (!catalog.loggedIn) {
        onToast(t("avatarEditorNotLoggedIn"));
        return;
      }
      if (item.equipped) {
        await catalog.toggleEquip(item);
        return;
      }
      const mine = item.owned || item.ownerId === myUserId;
      if (mine) {
        await catalog.toggleEquip(item);
        // Надели подвижный предмет — сразу открываем панель «Положение».
        if (isPositionable(item.type)) selectForEditing(item);
        return;
      }
      if (item.price > balance) {
        onToast(t("notEnoughFunds"));
        return;
      }
      if (!window.confirm(`${item.name}\n${t("marketBuyItemText")}`)) return;
      await catalog.buy(item);
    },
    [catalog, myUserId, balance, onToast, t, selectForEditing]
  );

  // Клик по подвижному предмету прямо в 3D-превью.
  const handleItemSelect = useCallback(
    (type: CatalogItemType) => {
      const item = catalog.equipped.find((equipped) => equipped.type === type);
      if (item) selectForEditing(item);
    },
    [catalog.equipped, selectForEditing]
  );

  // Перетаскивание в 3D → обновляем черновик (ползунки читают то же значение).
  const handleTransformChange = useCallback((type: CatalogItemType, next: ItemTransform) => {
    setEditingType(type);
    setDraft(next);
  }, []);

  // Сброс к положению, заданному создателем предмета.
  const handleReset = useCallback(() => {
    if (editingItem) setDraft(baseTransformOf(editingItem));
  }, [editingItem]);

  const handleSaveTransform = useCallback(
    async (next: ItemTransform) => {
      if (!editingType) return;
      await catalog.saveTransform(editingType, next);
    },
    [catalog, editingType]
  );

  // «Обновить» / кнопка «3D» — пересборка превью (ремоунт по key).
  const handleRedraw = useCallback(() => {
    setPreviewKey((key) => key + 1);
    setRedrawing(true);
    window.setTimeout(() => setRedrawing(false), REDRAW_FADE_MS);
  }, []);

  // Смена цветов тела: локально + в сессию (видно в игре).
  const handleColorsChange = useCallback(
    (next: AvatarColors) => {
      setColors(next);
      onColorsChange(next);
    },
    [onColorsChange]
  );

  return (
    <div className="gbae-root anim-fade-up">
      <div className="gbae-wrap">
        <header className="gbae-bar">
          <div className="gbae-bar-left">
            {onBack && (
              <button
                type="button"
                className="gbae-back"
                onClick={onBack}
                aria-label={t("back")}
                title={t("back")}
              >
                <IconChevronLeft className="h-4 w-4" />
              </button>
            )}
            <h1 className="gbae-title">{t("avatarEditor")}</h1>
          </div>

          <div className="gbae-explore">
            <span className="gbae-explore-text">{t("avatarEditorExplore")}</span>
            <span className="gbae-balance" title={t("gbxBalance")}>
              <img src="/GBX.svg" alt="" className="h-4 w-4" />
              <span className="gbae-balance-value">{balance.toLocaleString("ru-RU")}</span>
              <span className="gbae-balance-unit">GBX</span>
            </span>
            <button type="button" className="gbae-getmore" onClick={onOpenMarketplace}>
              {t("avatarEditorGetMore")}
            </button>
          </div>
        </header>

        <div className="gbae-layout">
          {/* ── Левая колонка: только 3D-превью и кнопка-шестерёнка ── */}
          <aside className="gbae-side">
            <div className={`gbae-preview${redrawing ? " is-dim" : ""}`}>
              <AvatarPreview3D
                key={previewKey}
                className="gbae-preview-canvas"
                colors={colors}
                items={previewItems}
                editMode={Boolean(draft)}
                selectedType={editingType}
                onItemSelect={handleItemSelect}
                onItemTransformChange={handleTransformChange}
                zoom={PREVIEW_ZOOM}
              />
              <button
                type="button"
                className={`gbae-gear${settingsOpen ? " is-on" : ""}`}
                onClick={toggleSettings}
                aria-label={t("settings")}
                title={t("settings")}
              >
                <IconSettings className="h-4 w-4" />
              </button>
              <button type="button" className="gbae-btn3d" onClick={handleRedraw}>
                3D
              </button>
            </div>
          </aside>

          {/* ── Правая колонка: вкладки, крошка, сетка ── */}
          <section className="gbae-main">
            <AvatarEditorTabStrip active={tab} onChange={setTab} counts={counts} />

            <div className="gbae-crumb">
              <span className="gbae-crumb-main">{t(activeTab.labelKey)}</span>
              <span className="gbae-crumb-sep">{">"}</span>
              <span>{t(activeTab.subKey)}</span>
            </div>

            {!catalog.loggedIn && tab === "recent" ? (
              <div className="gbae-locked">
                <IconLock className="gbae-locked-ico" />
                {t("avatarEditorNotLoggedIn")}
              </div>
            ) : catalog.loading ? (
              <div className="gbae-skeleton-grid">
                {Array.from({ length: SKELETON_CELLS }).map((_, index) => (
                  <div key={index} className="gbae-skeleton" />
                ))}
              </div>
            ) : (
              <AvatarEditorGrid
                items={tabItems}
                selectedIds={selectedIds}
                myUserId={myUserId}
                busyId={catalog.busyId}
                onPick={handlePick}
              />
            )}
          </section>
        </div>
      </div>

      {settingsOpen && (
        <AvatarSettingsPanel
          tab={settingsTab}
          onTabChange={setSettingsTab}
          onClose={() => setSettingsOpen(false)}
          showPosition={Boolean(editingItem)}
        >
          {settingsTab === "position" && editingItem && draft ? (
            <ItemPositionPanel
              itemName={editingItem.name}
              value={draft}
              onChange={setDraft}
              onReset={handleReset}
              onSave={handleSaveTransform}
              disabled={!catalog.loggedIn}
            />
          ) : (
            <BodyColorsPanel colors={colors} onChange={handleColorsChange} onRedraw={handleRedraw} />
          )}
        </AvatarSettingsPanel>
      )}
    </div>
  );
}
