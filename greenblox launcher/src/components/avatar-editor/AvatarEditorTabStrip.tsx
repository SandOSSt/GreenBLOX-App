import { useRef } from "react";
import { useLanguage } from "../../i18n";
import { AVATAR_EDITOR_TABS } from "./avatarEditorTabs";
import type { AvatarEditorTabId } from "./types";

/** На сколько пикселей кнопка-шеврон прокручивает полосу вкладок. */
const SCROLL_STEP = 140;

type Props = {
  active: AvatarEditorTabId;
  onChange: (id: AvatarEditorTabId) => void;
  /** Сколько предметов доступно во вкладке (значок-счётчик, если > 0). */
  counts?: Partial<Record<AvatarEditorTabId, number>>;
};

/**
 * Полоса вкладок редактора аватара + круглая кнопка `›`, которая прокручивает
 * её вправо на 140px (как в Roblox-редакторе). У активной вкладки — подчёркивание.
 */
export function AvatarEditorTabStrip({ active, onChange, counts }: Props) {
  const { t } = useLanguage();
  const stripRef = useRef<HTMLDivElement>(null);

  const scrollNext = () => {
    stripRef.current?.scrollBy({ left: SCROLL_STEP, behavior: "smooth" });
  };

  return (
    <div className="gbae-tabs-row">
      <div className="gbae-tabs" ref={stripRef} role="tablist">
        {AVATAR_EDITOR_TABS.map((tab) => {
          const count = counts?.[tab.id] ?? 0;
          const isActive = tab.id === active;
          return (
            <button
              key={tab.id}
              type="button"
              role="tab"
              aria-selected={isActive}
              className={`gbae-tab${isActive ? " is-active" : ""}`}
              onClick={() => onChange(tab.id)}
            >
              {t(tab.labelKey)}
              <span className="gbae-tab-chev" aria-hidden="true">
                ▾
              </span>
              {count > 0 && <span className="gbae-tab-count">{count}</span>}
            </button>
          );
        })}
      </div>
      <button
        type="button"
        className="gbae-tab-next"
        onClick={scrollNext}
        aria-label={t("avatarEditorScrollTabs")}
        title={t("avatarEditorScrollTabs")}
      >
        ›
      </button>
    </div>
  );
}
