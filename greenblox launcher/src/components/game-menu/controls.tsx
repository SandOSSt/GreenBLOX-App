// Layout primitives for the in-game (Esc) menu.
// Every metric here is taken verbatim from the mockup
// `Игровое меню (Esc).html` so the panel matches it pixel-for-pixel.

import { useId, useLayoutEffect, useRef, useState, type KeyboardEvent, type ReactNode } from "react";
import { createPortal } from "react-dom";

/** Uppercase muted section heading (mockup `h3`). */
export function SectionTitle({ children }: { children: ReactNode }) {
  return (
    <h3 className="m-0 mb-3 text-[13px] font-extrabold uppercase tracking-[0.06em] text-[#9da3ab]">
      {children}
    </h3>
  );
}

/** One setting row: label on the left, control on the right (mockup `.r`). */
export function SettingRow({ label, children }: { label: ReactNode; children: ReactNode }) {
  return (
    <div className="mb-4 flex min-h-[62px] items-center justify-between gap-4 rounded-[10px] bg-[#28343c] px-3.5 font-medium last:mb-0">
      <span className="min-w-0 text-[14px] text-[#f4f5f7]">{label}</span>
      <span className="shrink-0">{children}</span>
    </div>
  );
}

/** In-DOM dropdown keeps option hit testing inside the transparent HUD window. */
export function SelectPill<T extends string>({
  value,
  options,
  labels,
  onChange,
  title,
  id,
  autoFocus = false,
  required = false,
  variant = "pill",
}: {
  value: T;
  options: T[];
  labels: Record<T, string>;
  onChange: (value: T) => void;
  title?: string;
  id?: string;
  autoFocus?: boolean;
  required?: boolean;
  variant?: "pill" | "field";
}) {
  const generatedId = useId();
  const listboxId = `${generatedId}-options`;
  const rootRef = useRef<HTMLDivElement>(null);
  const triggerRef = useRef<HTMLButtonElement>(null);
  const listboxRef = useRef<HTMLDivElement>(null);
  const [open, setOpen] = useState(false);
  const [activeIndex, setActiveIndex] = useState(Math.max(0, options.indexOf(value)));
  const [position, setPosition] = useState<{
    top: number;
    left: number;
    width: number;
    maxHeight: number;
  } | null>(null);
  const selectedIndex = Math.max(0, options.indexOf(value));

  useLayoutEffect(() => {
    if (!open) return;
    const updatePosition = () => {
      const rect = triggerRef.current?.getBoundingClientRect();
      if (!rect) return;
      const maxHeight = Math.min(240, Math.max(80, window.innerHeight - 16));
      const menuHeight = Math.min(Math.max(36, options.length * 36), maxHeight);
      const openAbove = window.innerHeight - rect.bottom < menuHeight + 8;
      const width = Math.min(
        Math.max(rect.width, variant === "pill" ? 150 : 220),
        Math.max(120, window.innerWidth - 16),
      );
      setPosition({
        top: openAbove
          ? Math.max(8, rect.top - menuHeight - 4)
          : Math.min(rect.bottom + 4, window.innerHeight - menuHeight - 8),
        left: Math.max(8, Math.min(rect.left, window.innerWidth - width - 8)),
        width,
        maxHeight,
      });
    };
    updatePosition();
    window.addEventListener("resize", updatePosition);
    window.addEventListener("scroll", updatePosition, true);
    return () => {
      window.removeEventListener("resize", updatePosition);
      window.removeEventListener("scroll", updatePosition, true);
    };
  }, [open, options.length, variant]);

  useLayoutEffect(() => {
    if (!open) return;
    const closeOnOutsidePointer = (event: PointerEvent) => {
      const target = event.target;
      if (!(target instanceof Node)) return;
      if (rootRef.current?.contains(target) || listboxRef.current?.contains(target)) return;
      setOpen(false);
    };
    document.addEventListener("pointerdown", closeOnOutsidePointer);
    return () => document.removeEventListener("pointerdown", closeOnOutsidePointer);
  }, [open]);

  const openListbox = () => {
    setActiveIndex(selectedIndex);
    setOpen(true);
  };

  const chooseOption = (option: T) => {
    onChange(option);
    setOpen(false);
    triggerRef.current?.focus();
  };

  const handleKeyDown = (event: KeyboardEvent<HTMLButtonElement>) => {
    if (event.key === "Escape" && open) {
      event.preventDefault();
      event.stopPropagation();
      setOpen(false);
      triggerRef.current?.focus();
      return;
    }

    if (event.key === "ArrowDown" || event.key === "ArrowUp") {
      event.preventDefault();
      if (!open) {
        openListbox();
      } else {
        const direction = event.key === "ArrowDown" ? 1 : -1;
        setActiveIndex((current) =>
          Math.max(0, Math.min(options.length - 1, current + direction)),
        );
      }
      return;
    }

    if (event.key === "Home" || event.key === "End") {
      event.preventDefault();
      if (!open) openListbox();
      setActiveIndex(event.key === "Home" ? 0 : options.length - 1);
      return;
    }

    if (event.key === "Enter" || event.key === " ") {
      event.preventDefault();
      if (!open) {
        openListbox();
      } else if (options[activeIndex] !== undefined) {
        chooseOption(options[activeIndex]);
      }
    }
  };

  const triggerClassName = variant === "field"
    ? "flex h-10 w-full items-center justify-between rounded-[10px] bg-[#141b20] px-3 text-left text-[14px] font-semibold text-[#f4f5f7] outline-none transition-colors hover:bg-black focus-visible:ring-2 focus-visible:ring-white/40"
    : "flex min-w-[110px] cursor-pointer items-center justify-between rounded-[10px] bg-[#141b20] py-2 pl-3.5 pr-2.5 text-center text-[14px] font-semibold text-[#f4f5f7] outline-none transition-colors hover:bg-black focus-visible:ring-2 focus-visible:ring-white/40 sm:min-w-[150px]";

  return (
    <div ref={rootRef} className={variant === "field" ? "relative w-full" : "relative inline-block"}>
      <button
        ref={triggerRef}
        id={id}
        type="button"
        role="combobox"
        aria-haspopup="listbox"
        aria-expanded={open}
        aria-controls={listboxId}
        aria-activedescendant={open ? `${listboxId}-${activeIndex}` : undefined}
        aria-label={title}
        aria-required={required || undefined}
        autoFocus={autoFocus}
        title={title}
        onClick={() => (open ? setOpen(false) : openListbox())}
        onKeyDown={handleKeyDown}
        className={triggerClassName}
      >
        <span className={variant === "field" ? "min-w-0 flex-1 truncate text-left" : "min-w-0 flex-1 truncate text-center"}>
          {labels[value]}
        </span>
      <span aria-hidden="true" className="ml-2 shrink-0 text-[10px] text-[#9da3ab]">
        ▾
      </span>
      </button>
      {open && position && createPortal(
        <div
          ref={listboxRef}
          id={listboxId}
          role="listbox"
          aria-label={title}
          className="overflow-y-auto rounded-[10px] border border-white/10 bg-[#141b20] p-1 text-white shadow-xl"
          style={{
            position: "fixed",
            top: position.top,
            left: position.left,
            width: position.width,
            maxHeight: position.maxHeight,
            zIndex: 2147483647,
          }}
        >
          {options.map((option, index) => (
            <button
              key={option}
              id={`${listboxId}-${index}`}
              type="button"
              role="option"
              aria-selected={option === value}
              tabIndex={-1}
              onMouseEnter={() => setActiveIndex(index)}
              onClick={() => chooseOption(option)}
              className={`block min-h-9 w-full rounded-md px-3 py-2 text-left text-[14px] transition-colors ${
                index === activeIndex ? "bg-white/15" : "hover:bg-white/10"
              }`}
            >
              {labels[option]}
            </button>
          ))}
        </div>,
        document.body,
      )}
    </div>
  );
}

/** Slider row control (mockup `input[type=range]`).
 *
 *  `disabled` используется слайдером «Качество графики» в режиме «Авто»:
 *  уровнем владеет движок, игрок его только наблюдает. */
export function Slider({
  min,
  max,
  step = 1,
  value,
  onChange,
  ariaLabel,
  disabled = false,
}: {
  min: number;
  max: number;
  step?: number;
  value: number;
  onChange: (value: number) => void;
  ariaLabel?: string;
  disabled?: boolean;
}) {
  return (
    <div className="flex items-center gap-3">
      <input
        type="range"
        aria-label={ariaLabel}
        min={min}
        max={max}
        step={step}
        value={value}
        disabled={disabled}
        onChange={(e) => onChange(Number(e.target.value))}
        className="h-1.5 w-[120px] cursor-pointer appearance-none rounded-full bg-white/20 accent-white outline-none disabled:cursor-not-allowed disabled:opacity-40 sm:w-[220px] [&::-webkit-slider-thumb]:h-4 [&::-webkit-slider-thumb]:w-4 [&::-webkit-slider-thumb]:appearance-none [&::-webkit-slider-thumb]:rounded-full [&::-webkit-slider-thumb]:bg-white"
      />
      <span className="w-6 shrink-0 text-center font-mono text-[12px] font-extrabold text-[#9da3ab]">
        {value}
      </span>
    </div>
  );
}

/** Pill switch (mockup `.tg` / `.tg.on`). */
export function Toggle({
  checked,
  onChange,
  label,
}: {
  checked: boolean;
  onChange: (checked: boolean) => void;
  label: string;
}) {
  return (
    <button
      type="button"
      role="switch"
      aria-checked={checked}
      aria-label={label}
      onClick={() => onChange(!checked)}
      className={`relative h-[26px] w-[48px] shrink-0 cursor-pointer rounded-full transition-colors duration-150 ${
        checked ? "bg-[#3ab31c]" : "bg-[#4b5a64]"
      }`}
    >
      <span
        className={`absolute top-[3px] h-[20px] w-[20px] rounded-full bg-white transition-all duration-150 ${
          checked ? "left-[25px]" : "left-[3px]"
        }`}
      />
    </button>
  );
}

/** Keycap chip (mockup `.key`). */
export function KeyChip({ children }: { children: ReactNode }) {
  return (
    <span className="ml-1 inline-block min-w-[34px] rounded-[8px] bg-white/12 px-2.5 py-1 text-center text-[13px] font-bold text-[#f4f5f7]">
      {children}
    </span>
  );
}

/** Help-tab row: action on the left, keys on the right (mockup `.h`). */
export function HelpRow({ action, children }: { action: ReactNode; children: ReactNode }) {
  return (
    <div className="mb-3 flex min-h-[62px] items-center justify-between gap-4 rounded-[10px] bg-[#28343c] px-3.5 font-medium">
      <span className="text-[14px] text-[#f4f5f7]">{action}</span>
      <span className="flex flex-wrap items-center justify-end">{children}</span>
    </div>
  );
}

/** Footer button (mockup `.btn` / `.btn.pri`) with an inline hotkey hint. */
export function FooterButton({
  label,
  hotkey,
  onClick,
  primary = false,
  tone = "default",
}: {
  label: string;
  hotkey?: string;
  onClick: () => void;
  primary?: boolean;
  tone?: "default" | "danger";
}) {
  const base =
    "flex h-12 min-w-0 flex-1 cursor-pointer items-center justify-center gap-2 rounded-[12px] px-3 text-[15px] font-black transition-colors active:scale-[0.98]";
  const look = primary
    ? "bg-white text-[#111] hover:bg-white/90"
    : tone === "danger"
      ? "bg-rose-500/85 text-white hover:bg-rose-500"
      : "bg-white/12 text-white hover:bg-white/20";
  return (
    <button type="button" onClick={onClick} className={`${base} ${look}`}>
      <span className="truncate">{label}</span>
      {hotkey && (
        <small className="shrink-0 rounded-[5px] border border-current px-1.5 text-[11px] font-black opacity-60">
          {hotkey}
        </small>
      )}
    </button>
  );
}

/** Empty-state card shown when a tab has nothing to render yet. */
export function EmptyState({ children }: { children: ReactNode }) {
  return (
    <div className="rounded-[12px] bg-white/6 px-5 py-10 text-center text-[13px] font-bold text-[#9da3ab]">
      {children}
    </div>
  );
}
