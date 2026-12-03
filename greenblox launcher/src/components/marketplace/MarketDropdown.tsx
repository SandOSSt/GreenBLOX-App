import { useEffect, useRef, useState, type ReactNode } from "react";

export type DropdownOption = { id: string; label: string };

type Props = {
  /** Подпись на кнопке-триггере (текущее значение). */
  label: string;
  options: DropdownOption[];
  value: string;
  onSelect: (id: string) => void;
  /** Дополнительное содержимое внизу меню (например, поля диапазона цены). */
  children?: ReactNode;
};

/** Выпадающий список фильтра: кнопка + меню с закрытием по клику вне. */
export default function MarketDropdown({ label, options, value, onSelect, children }: Props) {
  const [open, setOpen] = useState(false);
  const wrapRef = useRef<HTMLDivElement>(null);

  useEffect(() => {
    if (!open) return;
    const onOutside = (event: MouseEvent) => {
      if (!wrapRef.current?.contains(event.target as Node)) setOpen(false);
    };
    document.addEventListener("mousedown", onOutside);
    return () => document.removeEventListener("mousedown", onOutside);
  }, [open]);

  return (
    <div className="gbm-dd-wrap" ref={wrapRef}>
      <button type="button" className="gbm-dd" onClick={() => setOpen((v) => !v)}>
        {label}
      </button>
      <div className={"gbm-menu" + (open ? " gbm-open" : "")}>
        {options.map((option) => (
          <button
            key={option.id}
            type="button"
            className={option.id === value ? "gbm-on" : undefined}
            onClick={() => {
              onSelect(option.id);
              setOpen(false);
            }}
          >
            {option.label}
          </button>
        ))}
        {children}
      </div>
    </div>
  );
}
