// HUD leaderboard — the glass card in the top-right corner of a running game.
//
// It renders the same roster the Esc-menu «Игроки» tab does (GameSession's
// menuPlayers), so ranking, stats and glyphs can never drift apart between the
// two surfaces. The header folds the card into a pill; in-game settings control
// that state, while standalone previews remember it in localStorage.

import { useCallback, useEffect, useMemo, useState } from "react";
import type { MenuPlayer } from "../game-menu/types";
import { LeaderboardRow } from "./LeaderboardRow";
import { IconChevron, IconCopy, IconCrown, IconTick } from "./icons";
import { rankPlayers } from "./ranking";

const COLLAPSED_KEY = "gb-hud-leaderboard-collapsed";
/** How long the footer shows the "copied" tick before going back to the icon. */
const COPY_FEEDBACK_MS = 1400;

/** localStorage can throw in a locked-down/private window — never let it crash. */
function readCollapsed(): boolean {
  try {
    return localStorage.getItem(COLLAPSED_KEY) === "1";
  } catch {
    return false;
  }
}

function writeCollapsed(collapsed: boolean): void {
  try {
    localStorage.setItem(COLLAPSED_KEY, collapsed ? "1" : "0");
  } catch {
    /* not worth surfacing — the card just won't remember the choice */
  }
}

/** Header: crown + title + player count + fold chevron. */
function LeaderboardHeader({
  count,
  collapsed,
  onToggle,
}: {
  count: number;
  collapsed: boolean;
  onToggle: () => void;
}) {
  return (
    <button
      type="button"
      onClick={onToggle}
      aria-expanded={!collapsed}
      title={collapsed ? "Развернуть таблицу лидеров" : "Свернуть таблицу лидеров"}
      className="flex w-full items-center gap-1.5 px-2.5 py-2 text-left transition-colors hover:bg-white/5"
    >
      <IconCrown className="h-3.5 w-3.5 shrink-0 text-amber-300" />
      <span className="text-[10px] font-black uppercase tracking-[0.14em] text-white/70">
        Лидеры
      </span>
      <span className="rounded-full bg-white/10 px-1.5 py-[1px] text-[10px] font-bold tabular-nums text-white/65">
        {count}
      </span>
      <IconChevron
        className={`ml-auto h-3.5 w-3.5 shrink-0 text-white/45 transition-transform duration-200 ${
          collapsed ? "" : "rotate-180"
        }`}
      />
    </button>
  );
}

/** Footer: the session code, click to copy (only hosts/guests in a session). */
function SessionCodeBar({ code }: { code: string }) {
  const [copied, setCopied] = useState(false);

  useEffect(() => {
    if (!copied) return;
    const timer = window.setTimeout(() => setCopied(false), COPY_FEEDBACK_MS);
    return () => clearTimeout(timer);
  }, [copied]);

  const copy = useCallback(() => {
    // navigator.clipboard is unavailable on insecure origins — fall back to a
    // silent no-op rather than throwing inside the click handler.
    navigator.clipboard
      ?.writeText(code)
      .then(() => setCopied(true))
      .catch(() => {});
  }, [code]);

  return (
    <button
      type="button"
      onClick={copy}
      title="Скопировать код сессии"
      className="flex w-full items-center gap-1.5 border-t border-white/10 px-2.5 py-1.5 text-left transition-colors hover:bg-white/5"
    >
      <span className="text-[9px] font-bold uppercase tracking-wider text-white/40">Код</span>
      <span className="font-mono text-[11px] font-black tracking-[0.18em] text-emerald-300">
        {code}
      </span>
      {copied ? (
        <IconTick className="ml-auto h-3 w-3 shrink-0 text-emerald-300" title="Скопировано" />
      ) : (
        <IconCopy className="ml-auto h-3 w-3 shrink-0 text-white/40" />
      )}
    </button>
  );
}

export function Leaderboard({
  players,
  sessionCode,
  collapsed: controlledCollapsed,
  onToggleCollapsed,
}: {
  players: MenuPlayer[];
  /** Live session code shown in the footer; omitted in solo play. */
  sessionCode?: string;
  /** Optional controlled state, used by the in-game settings switch. */
  collapsed?: boolean;
  onToggleCollapsed?: () => void;
}) {
  const [localCollapsed, setLocalCollapsed] = useState(readCollapsed);
  const collapsed = controlledCollapsed ?? localCollapsed;
  const { visible, me, myRank } = useMemo(() => rankPlayers(players), [players]);

  const toggle = useCallback(() => {
    if (onToggleCollapsed) {
      onToggleCollapsed();
      return;
    }
    setLocalCollapsed((prev) => {
      writeCollapsed(!prev);
      return !prev;
    });
  }, [onToggleCollapsed]);

  // Solo play has no roster — an empty card in the corner would just be noise.
  if (players.length === 0) return null;

  return (
    <div className="absolute right-3 top-3 z-20 w-[min(250px,44vw)] overflow-hidden rounded-[16px] bg-[#364853]/[0.68] text-[13px] shadow-[0_4px_16px_rgba(0,0,0,0.2)] backdrop-blur-[12px]">
      <LeaderboardHeader count={players.length} collapsed={collapsed} onToggle={toggle} />

      {!collapsed && (
        <div className="border-t border-white/10">
          <div className="max-h-[250px] overflow-y-auto overscroll-contain">
            <div className="divide-y divide-white/[0.06]">
              {visible.map((player, index) => (
                <LeaderboardRow key={player.userId} player={player} rank={index + 1} />
              ))}
            </div>

            {/* Our own standing, pinned when we are not in the visible slice. */}
            {me && myRank !== null && (
              <div className="border-t border-dashed border-white/20">
                <LeaderboardRow player={me} rank={myRank} />
              </div>
            )}
          </div>

          {sessionCode && <SessionCodeBar code={sessionCode} />}
        </div>
      )}
    </div>
  );
}
