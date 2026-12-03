import type { ItemTransform } from "../game/catalogRender";
import { useLanguage, type TranslationKey } from "../i18n";
import "./transform-sliders.css";

type AxisKey = "x" | "y" | "z";

type GroupConfig = {
  key: keyof ItemTransform;
  labelKey: TranslationKey;
  min: number;
  max: number;
  step: number;
  /** Значение хранится в радианах, а ползунок показывает градусы. */
  degrees?: boolean;
};

const GROUPS: GroupConfig[] = [
  { key: "offset", labelKey: "avatarEditorTransformMove", min: -3, max: 3, step: 0.05 },
  {
    key: "rotation",
    labelKey: "avatarEditorTransformRotate",
    min: -180,
    max: 180,
    step: 1,
    degrees: true,
  },
  { key: "scale", labelKey: "avatarEditorTransformScale", min: 0.1, max: 12, step: 0.05 },
];

const AXES: AxisKey[] = ["x", "y", "z"];

type AxisSliderProps = {
  axis: AxisKey;
  value: number;
  min: number;
  max: number;
  step: number;
  degrees?: boolean;
  onChange: (raw: number) => void;
};

/** Ползунок одной оси: подпись X/Y/Z слева, сам `input[type=range]` справа. */
function AxisSlider({ axis, value, min, max, step, degrees, onChange }: AxisSliderProps) {
  return (
    <label className="gbtf-axis">
      <span className="gbtf-axis-label">{axis.toUpperCase()}</span>
      <input
        type="range"
        min={min}
        max={max}
        step={step}
        value={degrees ? (value * 180) / Math.PI : value}
        onChange={(event) => {
          const next = Number(event.target.value);
          onChange(degrees ? (next * Math.PI) / 180 : next);
        }}
      />
    </label>
  );
}

/**
 * Ползунки для offset/rotation/scale редактируемого предмета. Поворот
 * отображается в градусах (хранится в радианах), смещение и масштаб — как есть.
 * Цвета берутся из токенов темы `--gb-*`, поэтому панель читается и в тёмной,
 * и в светлой теме лаунчера.
 */
export function TransformSliders({
  value,
  onChange,
}: {
  value: ItemTransform;
  onChange: (t: ItemTransform) => void;
}) {
  const { t } = useLanguage();

  const setAxis = (group: keyof ItemTransform, axis: AxisKey, raw: number) => {
    onChange({ ...value, [group]: { ...value[group], [axis]: raw } });
  };

  const format = (raw: number, degrees?: boolean) =>
    degrees ? Math.round((raw * 180) / Math.PI) : Number(raw.toFixed(2));

  return (
    <div className="gbtf">
      {GROUPS.map((group) => (
        <div className="gbtf-group" key={group.key}>
          <div className="gbtf-head">
            <span className="gbtf-label">{t(group.labelKey)}</span>
            <span className="gbtf-readout">
              {AXES.map(
                (axis) => `${axis.toUpperCase()} ${format(value[group.key][axis], group.degrees)}`
              ).join(" · ")}
            </span>
          </div>
          <div className="gbtf-axes">
            {AXES.map((axis) => (
              <AxisSlider
                key={axis}
                axis={axis}
                value={value[group.key][axis]}
                min={group.min}
                max={group.max}
                step={group.step}
                degrees={group.degrees}
                onChange={(raw) => setAxis(group.key, axis, raw)}
              />
            ))}
          </div>
        </div>
      ))}
    </div>
  );
}
