import { useState } from "react";
import type { ItemTransform } from "../../social/api";
import { useLanguage } from "../../i18n";
import { TransformSliders } from "../TransformSliders";

type Props = {
  /** Имя надетого предмета — подпись в шапке панели. */
  itemName: string;
  /** Текущий (черновой) transform — общий с 3D-превью и ползунками. */
  value: ItemTransform;
  /** Изменение черновика (ползунки или перетаскивание в 3D). */
  onChange: (next: ItemTransform) => void;
  /** Сбросить к исходному положению от создателя предмета. */
  onReset: () => void;
  /** Сохранить положение на сервере. */
  onSave: (next: ItemTransform) => Promise<void> | void;
  /** Гость — сохранять нечего. */
  disabled?: boolean;
};

/**
 * Панель «Положение»: ползунки сдвига/поворота/масштаба для надетого подвижного
 * предмета (hat/accessory/gear). Ползунки берутся из существующего
 * `TransformSliders`; панель добавляет шапку, сброс и сохранение на сервере.
 */
export function ItemPositionPanel({
  itemName,
  value,
  onChange,
  onReset,
  onSave,
  disabled,
}: Props) {
  const { t } = useLanguage();
  const [saving, setSaving] = useState(false);

  const handleSave = async () => {
    setSaving(true);
    try {
      await onSave(value);
    } finally {
      setSaving(false);
    }
  };

  return (
    <div className="gbae-position">
      <div className="gbae-position-head">
        <span className="gbae-position-title">{t("avatarEditorPosition")}</span>
        <span className="gbae-position-badge" title={itemName}>
          {itemName}
        </span>
      </div>

      <TransformSliders value={value} onChange={onChange} />

      <div className="gbae-save-row">
        <button
          type="button"
          className="gbae-reset"
          onClick={onReset}
          disabled={disabled || saving}
        >
          {t("avatarEditorReset")}
        </button>
        <button
          type="button"
          className="gbae-save"
          onClick={handleSave}
          disabled={disabled || saving}
        >
          {t("save")}
        </button>
      </div>
    </div>
  );
}
