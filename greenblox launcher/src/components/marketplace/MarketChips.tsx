import { useCallback, useEffect, useRef, useState } from "react";
import { useLanguage } from "../../i18n";

type Props = {
  /** Реальные создатели предметов текущей витрины. */
  creators: string[];
  /** Текущий выбранный создатель ("all" — без фильтра). */
  value: string;
  onChange: (creator: string) => void;
};

/** Шаг прокрутки ленты чипов, px. */
const SCROLL_STEP = 240;

/**
 * Лента чипов-фильтров по создателям: «Все» + по чипу на каждого реального
 * автора предметов. Стрелки прокручивают ленту и гаснут на её краях.
 */
export default function MarketChips({ creators, value, onChange }: Props) {
  const { t } = useLanguage();
  const scrollerRef = useRef<HTMLDivElement>(null);
  const [atStart, setAtStart] = useState(true);
  const [atEnd, setAtEnd] = useState(true);

  const syncArrows = useCallback(() => {
    const el = scrollerRef.current;
    if (!el) {
      setAtStart(true);
      setAtEnd(true);
      return;
    }
    const max = el.scrollWidth - el.clientWidth;
    setAtStart(el.scrollLeft <= 1);
    setAtEnd(max <= 1 || el.scrollLeft >= max - 1);
  }, []);

  useEffect(() => {
    syncArrows();
    window.addEventListener("resize", syncArrows);
    return () => window.removeEventListener("resize", syncArrows);
  }, [syncArrows, creators]);

  const scrollBy = (delta: number) => {
    scrollerRef.current?.scrollBy({ left: delta, behavior: "smooth" });
  };

  return (
    <div className="gbm-chip-bar">
      <button
        type="button"
        className="gbm-chip-arrow"
        onClick={() => scrollBy(-SCROLL_STEP)}
        disabled={atStart}
        aria-label="previous"
      >
        ‹
      </button>
      <div className="gbm-chips" ref={scrollerRef} onScroll={syncArrows}>
        <button
          type="button"
          className={"gbm-chip" + (value === "all" ? " gbm-active" : "")}
          onClick={() => onChange("all")}
        >
          {t("all")}
        </button>
        {creators.map((creator) => (
          <button
            key={creator}
            type="button"
            className={"gbm-chip" + (value === creator ? " gbm-active" : "")}
            onClick={() => onChange(creator)}
          >
            {creator}
          </button>
        ))}
      </div>
      <button
        type="button"
        className="gbm-chip-arrow"
        onClick={() => scrollBy(SCROLL_STEP)}
        disabled={atEnd}
        aria-label="next"
      >
        ›
      </button>
    </div>
  );
}
