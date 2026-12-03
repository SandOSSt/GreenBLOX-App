import { useMemo } from "react";
import { AvatarPreview3D } from "./AvatarPreview3D";
import { TransformSliders } from "./TransformSliders";
import type { AvatarColors } from "../game/Avatar";
import type { ItemTransform } from "../game/catalogRender";
import type { CatalogItem, CatalogItemType } from "../social/api";
import { IconCheck } from "./Icons";

const TYPE_LABELS: Record<CatalogItemType, string> = {
  hat: "Шляпа",
  face: "Лицо",
  shirt: "Рубашка",
  pants: "Штаны",
  accessory: "Аксессуар",
  gear: "Инструмент",
};

const SLOT_ORDER: CatalogItemType[] = ["hat", "face", "shirt", "pants", "accessory", "gear"];

const MOVABLE_TYPES: CatalogItemType[] = ["hat", "accessory", "gear"];

function colorOf(data: Record<string, unknown>): string {
  const c = data.color;
  return typeof c === "string" && /^#[0-9a-fA-F]{6}$/.test(c) ? c : "#1ed760";
}

type Props = {
  equippedItems: CatalogItem[];
  inventoryItems: CatalogItem[];
  previewItems: CatalogItem[];
  avatarColors?: AvatarColors;
  loggedIn: boolean;
  busyId: number | null;
  editingType: CatalogItemType;
  draftTransform: ItemTransform | null;
  onItemTransformChange: (type: CatalogItemType, transform: ItemTransform) => void;
  onItemSelect: (type: CatalogItemType) => void;
  onUnequip: (type: CatalogItemType) => void;
  onEquip: (item: CatalogItem) => void;
  onResetTransform: () => void;
  onSaveTransform: () => void;
  onDraftChange: (t: ItemTransform | null) => void;
};

/**
 * Редактор персонажа — вкладка «Эффекты» в магазине. Большое 3D-превью аватара
 * + правая панель: надетые слоты, предметы для надевания (из инвентаря и
 * созданные сообществом, одобренные админами) и редактор положения подвижных
 * предметов (hat/accessory/gear) с прямым перетаскиванием и ползунками.
 */
export function EffectsEditor({
  equippedItems,
  inventoryItems,
  previewItems,
  avatarColors,
  loggedIn,
  busyId,
  editingType,
  draftTransform,
  onItemTransformChange,
  onItemSelect,
  onUnequip,
  onEquip,
  onResetTransform,
  onSaveTransform,
  onDraftChange,
}: Props) {
  /** Предметы, которые можно надеть (не надетые сейчас). */
  const wearableItems = useMemo(
    () => inventoryItems.filter((i) => !i.equipped),
    [inventoryItems]
  );

  const movableSelected = Boolean(
    draftTransform && MOVABLE_TYPES.includes(editingType)
  );

  return (
    <div className="grid gap-5 lg:grid-cols-[1fr_380px]">
      {/* Левая колонка: большой 3D-превью */}
      <section className="overflow-hidden rounded-2xl bg-[#141414] ring-1 ring-white/8">
        <div className="flex items-center justify-between border-b border-white/6 px-4 py-3">
          <h2 className="text-[14px] font-bold">Твой персонаж</h2>
          {equippedItems.length > 0 && (
            <span className="rounded-full bg-[#1ed760]/15 px-2 py-0.5 text-[10px] font-bold text-[#2ae06c]">
              {equippedItems.length} предм.
            </span>
          )}
        </div>
        <div className="relative h-[520px]">
          <AvatarPreview3D
            colors={avatarColors}
            items={previewItems}
            editMode={movableSelected}
            onItemTransformChange={onItemTransformChange}
            onItemSelect={onItemSelect}
            selectedType={draftTransform ? editingType : null}
          />
        </div>
        <div className="border-t border-white/6 px-4 py-2.5 text-[11px] text-white/40">
          {movableSelected
            ? "ЛКМ — двигать предмет · ПКМ — вращение · колесо — зум"
            : "Надень предмет из правой панели · Кликни по шляпе/аксессуару/инструменту, чтобы двигать"}
        </div>
      </section>

      {/* Правая колонка: слоты, предметы, трансформации */}
      <div className="space-y-4">
        {/* Надетые слоты */}
        <section className="rounded-2xl bg-[#141414] p-4 ring-1 ring-white/8">
          <div className="mb-3 flex items-center justify-between">
            <h3 className="text-[13px] font-bold text-white">Надето</h3>
            <span className="text-[10px] text-white/35">слоты аватара</span>
          </div>
          <div className="grid grid-cols-2 gap-1.5">
            {SLOT_ORDER.map((type) => {
              const equipped = equippedItems.find((i) => i.type === type);
              return (
                <div
                  key={type}
                  className={`flex flex-col items-center gap-0.5 rounded-xl p-2 text-center ${
                    equipped ? "bg-[#1ed760]/10" : "bg-white/[0.03]"
                  }`}
                >
                  <span
                    className="h-5 w-5 rounded-md"
                    style={{ background: equipped ? colorOf(equipped.data) : "rgba(255,255,255,0.06)" }}
                  />
                  <span className="text-[9px] font-semibold uppercase tracking-wide text-white/50">
                    {TYPE_LABELS[type]}
                  </span>
                  {equipped && loggedIn && (
                    <div className="flex flex-col items-center gap-0.5">
                      {MOVABLE_TYPES.includes(type) && (
                        <button
                          type="button"
                          onClick={() => onItemSelect(type)}
                          className="text-[10px] font-bold text-sky-300 hover:text-sky-200"
                        >
                          Положение
                        </button>
                      )}
                      <button
                        type="button"
                        onClick={() => onUnequip(type)}
                        disabled={busyId !== null}
                        className="text-[10px] font-bold text-red-300 hover:text-red-200 disabled:opacity-40"
                      >
                        Снять
                      </button>
                    </div>
                  )}
                  {equipped && !loggedIn && (
                    <span className="text-[10px] font-bold text-[#2ae06c]">Надето</span>
                  )}
                </div>
              );
            })}
          </div>
        </section>

        {/* Предметы для надевания */}
        <section className="rounded-2xl bg-[#141414] p-4 ring-1 ring-white/8">
          <div className="mb-3 flex items-center justify-between">
            <h3 className="text-[13px] font-bold text-white">Надеть предмет</h3>
            <span className="text-[10px] text-white/35">
              {wearableItems.length > 0 ? `${wearableItems.length} доступно` : ""}
            </span>
          </div>
          {wearableItems.length === 0 ? (
            <p className="py-8 text-center text-[12px] text-zinc-500">
              {loggedIn
                ? "Нет предметов для надевания. Загляни в магазин или инвентарь!"
                : "Войди в аккаунт, чтобы надевать предметы"}
            </p>
          ) : (
            <div className="gb-scroll max-h-[380px] space-y-1.5 overflow-y-auto pr-1">
              {wearableItems.map((item) => (
                <button
                  key={item.id}
                  type="button"
                  onClick={() => onEquip(item)}
                  disabled={busyId === item.id || !loggedIn}
                  className="flex w-full items-center gap-2.5 rounded-xl bg-white/[0.03] p-2 text-left transition hover:bg-white/[0.07] disabled:cursor-not-allowed disabled:opacity-40"
                >
                  <span
                    className="h-9 w-9 shrink-0 rounded-lg"
                    style={{ background: colorOf(item.data) }}
                  />
                  <div className="min-w-0 flex-1">
                    <div className="truncate text-[12.5px] font-semibold text-white">{item.name}</div>
                    <div className="truncate text-[11px] text-white/40">
                      {TYPE_LABELS[item.type]} · {item.price.toLocaleString("ru-RU")} GBX
                    </div>
                  </div>
                  {busyId === item.id ? (
                    <span className="h-4 w-4 shrink-0 animate-spin rounded-full border-2 border-[#2ae06c] border-t-transparent" />
                  ) : (
                    <span className="flex shrink-0 items-center gap-1 rounded-full bg-[#1ed760]/15 px-2 py-0.5 text-[10px] font-bold text-[#2ae06c]">
                      <IconCheck className="h-3 w-3" />
                      Надеть
                    </span>
                  )}
                </button>
              ))}
            </div>
          )}
        </section>

        {/* Редактор положения подвижного предмета */}
        {draftTransform && movableSelected && (
          <section className="rounded-2xl bg-[#141414] p-4 ring-1 ring-white/8">
            <div className="mb-2 flex items-center justify-between">
              <div className="text-[12px] font-bold text-white">Редактор положения</div>
              <span className="rounded-full bg-sky-500/15 px-2 py-0.5 text-[10px] font-bold text-sky-300">
                {TYPE_LABELS[editingType]}
              </span>
            </div>
            <TransformSliders value={draftTransform} onChange={onDraftChange} />
            <div className="mt-3 flex gap-2">
              <button
                type="button"
                onClick={onResetTransform}
                className="flex-1 rounded-xl bg-white/8 px-3 py-2 text-[12px] font-bold text-white/70 transition hover:bg-white/12 hover:text-white"
              >
                Сбросить
              </button>
              <button
                type="button"
                onClick={onSaveTransform}
                disabled={!loggedIn || busyId === -2}
                className="flex-1 rounded-xl bg-[#1ed760] px-3 py-2 text-[12px] font-black text-[#05210e] transition hover:bg-[#2ae06c] disabled:cursor-not-allowed disabled:opacity-40"
              >
                {busyId === -2 ? (
                  <span className="mx-auto block h-4 w-4 animate-spin rounded-full border-2 border-current border-t-transparent" />
                ) : (
                  "Сохранить"
                )}
              </button>
            </div>
            {!loggedIn && (
              <p className="mt-2 text-center text-[10px] leading-3 text-zinc-600">
                Войди, чтобы сохранить положение
              </p>
            )}
          </section>
        )}
      </div>
    </div>
  );
}
