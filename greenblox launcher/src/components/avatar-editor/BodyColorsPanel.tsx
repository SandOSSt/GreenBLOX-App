import { AvatarColors, hexToNumber, numberToHex } from "../../game/Avatar";
import { useLanguage } from "../../i18n";
import { IconPalette } from "../Icons";
import { AVATAR_BODY_PART_ROWS, BODY_COLOR_PRESETS } from "./bodyParts";
import type { AvatarBodyPart } from "./types";

type Props = {
  /** Текущие цвета всех частей тела (числа 0xRRGGBB). */
  colors: AvatarColors;
  /** Изменение любого цвета — сразу уходит в сессию и в 3D-превью. */
  onChange: (colors: AvatarColors) => void;
  /** Пересобрать 3D-превью (кнопка «Обновить» и подпись «Redraw»). */
  onRedraw: () => void;
};

/**
 * Панель «Цвета тела»: 7 строк (голова, торс, футболка, руки, ноги), в каждой —
 * палитра быстрых цветов и пипетка с произвольным цветом. Внизу — подпись
 * «Аватар отображается некорректно?» со ссылкой «Обновить». Палитра повторяет
 * левый столбец Roblox-редактора (`greenblocks-avatar (1).html`).
 */
export function BodyColorsPanel({ colors, onChange, onRedraw }: Props) {
  const { t } = useLanguage();

  const setPart = (part: AvatarBodyPart, hex: string) => {
    onChange({ ...colors, [part]: hexToNumber(hex) });
  };

  return (
    <div className="gbae-colors">
      <div className="gbae-colors-title">
        <IconPalette className="h-4 w-4" />
        {t("avatarEditorBodyColors")}
      </div>

      {AVATAR_BODY_PART_ROWS.map(({ part, labelKey }) => {
        const current = numberToHex(colors[part]);
        return (
          <div className="gbae-partrow" key={part}>
            <div className="gbae-partrow-head">
              <span className="gbae-partrow-label">{t(labelKey)}</span>
              <span className="gbae-partrow-value">{current}</span>
            </div>
            <div className="gbae-swatches">
              {BODY_COLOR_PRESETS.map((hex) => (
                <button
                  key={hex}
                  type="button"
                  className={`gbae-swatch${hex.toLowerCase() === current.toLowerCase() ? " is-on" : ""}`}
                  style={{ background: hex }}
                  onClick={() => setPart(part, hex)}
                  aria-label={hex}
                  title={hex}
                />
              ))}
              <span className="gbae-swatch-input">
                <input
                  type="color"
                  value={current}
                  onChange={(event) => setPart(part, event.target.value)}
                  aria-label={t(labelKey)}
                  title={current}
                />
              </span>
            </div>
          </div>
        );
      })}

      <p className="gbae-redraw">
        {t("avatarEditorRedrawHint")}{" "}
        <button type="button" className="gbae-redraw-btn" onClick={onRedraw}>
          {t("avatarEditorRedraw")}
        </button>
      </p>
    </div>
  );
}
