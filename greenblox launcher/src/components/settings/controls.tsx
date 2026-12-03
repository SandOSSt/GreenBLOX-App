/**
 * Примитивы интерфейса настроек.
 *
 * Один набор мелких компонентов (строка, переключатель, сегменты, слайдер),
 * из которых собираются все вкладки. Держим их отдельно от самих вкладок,
 * чтобы панели оставались читаемыми и не дублировали разметку.
 */
import type { CSSProperties, ReactNode } from "react";

/* ── Контейнеры ──────────────────────────────────────────────────────────── */

export function SettingsPanel({ children }: { children: ReactNode }) {
  return <div className="stg-panel">{children}</div>;
}

export function SettingsSection({
  title,
  hint,
  icon,
  children,
}: {
  title: string;
  hint?: string;
  icon?: ReactNode;
  children: ReactNode;
}) {
  return (
    <section className="stg-section">
      <h3 className="stg-section-head">
        {icon}
        {title}
      </h3>
      {hint ? <p className="stg-section-hint">{hint}</p> : null}
      {children}
    </section>
  );
}

export function SettingsRows({ children }: { children: ReactNode }) {
  return <div className="stg-rows">{children}</div>;
}

/* ── Строка настройки ────────────────────────────────────────────────────── */

export function SettingRow({
  title,
  desc,
  children,
  stacked = false,
}: {
  title: string;
  desc?: string;
  children: ReactNode;
  stacked?: boolean;
}) {
  return (
    <div className={`stg-row${stacked ? " is-stacked" : ""}`}>
      <div className="stg-row-text">
        <div className="stg-row-title">{title}</div>
        {desc ? <div className="stg-row-desc">{desc}</div> : null}
      </div>
      {children}
    </div>
  );
}

/* ── Переключатель ───────────────────────────────────────────────────────── */

export function Switch({
  checked,
  onChange,
  label,
}: {
  checked: boolean;
  onChange: (value: boolean) => void;
  label: string;
}) {
  return (
    <button
      type="button"
      role="switch"
      aria-checked={checked}
      aria-label={label}
      onClick={() => onChange(!checked)}
      className={`settings-switch relative inline-flex h-6 w-11 shrink-0 items-center rounded-full transition-colors ${
        checked ? "is-on" : ""
      }`}
    >
      <span
        className={`inline-block h-5 w-5 transform rounded-full bg-white transition-transform ${
          checked ? "translate-x-6" : "translate-x-0.5"
        }`}
      />
    </button>
  );
}

export function ToggleRow({
  title,
  desc,
  checked,
  onChange,
}: {
  title: string;
  desc?: string;
  checked: boolean;
  onChange: (value: boolean) => void;
}) {
  return (
    <SettingRow title={title} desc={desc}>
      <Switch checked={checked} onChange={onChange} label={title} />
    </SettingRow>
  );
}

/* ── Сегментированный выбор ──────────────────────────────────────────────── */

export type SegmentOption<T extends string> = { value: T; label: string };

export function Segmented<T extends string>({
  options,
  value,
  onChange,
  label,
}: {
  options: SegmentOption<T>[];
  value: T;
  onChange: (value: T) => void;
  label: string;
}) {
  return (
    <div className="stg-seg" role="group" aria-label={label}>
      {options.map((option) => (
        <button
          key={option.value}
          type="button"
          aria-pressed={option.value === value}
          onClick={() => onChange(option.value)}
          className={`stg-seg-item${option.value === value ? " is-active" : ""}`}
        >
          {option.label}
        </button>
      ))}
    </div>
  );
}

export function SegmentedRow<T extends string>({
  title,
  desc,
  options,
  value,
  onChange,
  stacked = true,
}: {
  title: string;
  desc?: string;
  options: SegmentOption<T>[];
  value: T;
  onChange: (value: T) => void;
  stacked?: boolean;
}) {
  return (
    <SettingRow title={title} desc={desc} stacked={stacked}>
      <Segmented options={options} value={value} onChange={onChange} label={title} />
    </SettingRow>
  );
}

/* ── Слайдер ─────────────────────────────────────────────────────────────── */

export function SliderRow({
  title,
  desc,
  value,
  min,
  max,
  step = 1,
  formatValue,
  onChange,
}: {
  title: string;
  desc?: string;
  value: number;
  min: number;
  max: number;
  step?: number;
  formatValue?: (value: number) => string;
  onChange: (value: number) => void;
}) {
  const percent = max === min ? 0 : ((value - min) / (max - min)) * 100;
  return (
    <SettingRow title={title} desc={desc} stacked>
      <div className="stg-slider">
        <div className="stg-slider-head">
          <span className="stg-row-value">
            {formatValue ? formatValue(value) : String(value)}
          </span>
        </div>
        <input
          type="range"
          className="gb-range"
          min={min}
          max={max}
          step={step}
          value={value}
          aria-label={title}
          onChange={(event) => onChange(Number(event.target.value))}
          style={{ "--fill": `${percent}%` } as CSSProperties}
        />
      </div>
    </SettingRow>
  );
}

/* ── Кнопки ──────────────────────────────────────────────────────────────── */

export function SettingsButton({
  children,
  onClick,
  variant = "ghost",
  type = "button",
  disabled,
}: {
  children: ReactNode;
  onClick?: () => void;
  variant?: "primary" | "ghost" | "danger";
  type?: "button" | "submit";
  disabled?: boolean;
}) {
  return (
    <button
      type={type}
      onClick={onClick}
      disabled={disabled}
      className={`stg-btn stg-btn-${variant} disabled:cursor-not-allowed disabled:opacity-50`}
    >
      {children}
    </button>
  );
}

/* ── Пустой результат ────────────────────────────────────────────────────── */

export function EmptyState({ text }: { text: string }) {
  return <div className="stg-empty">{text}</div>;
}
