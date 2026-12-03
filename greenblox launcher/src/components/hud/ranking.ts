// Score ordering for the HUD leaderboard.
// Kept separate from the card so the ordering rule (coins → stage → name) lives
// in one place and stays testable without rendering anything.

import type { MenuPlayer } from "../game-menu/types";

/** Rows shown before the list starts scrolling. */
export const LEADERBOARD_VISIBLE_ROWS = 6;

export type RankedPlayers = {
  /** Best-first slice of the roster rendered inside the card. */
  visible: MenuPlayer[];
  /** Our own row when it falls outside `visible` — pinned under the list. */
  me: MenuPlayer | null;
  /** Our 1-based position in the FULL roster, or null when we are not in it. */
  myRank: number | null;
};

/** More coins outranks everything; then a later stage; then the name A→Z. */
function compareRank(a: MenuPlayer, b: MenuPlayer): number {
  const coinGap = (b.coins ?? 0) - (a.coins ?? 0);
  if (coinGap !== 0) return coinGap;
  const stageGap = (b.stage ?? 0) - (a.stage ?? 0);
  if (stageGap !== 0) return stageGap;
  return a.name.localeCompare(b.name);
}

/**
 * Orders the roster and splits off our own row when it is not in the top slice,
 * so a player far down the board still sees their own standing without having to
 * scroll past everybody else.
 */
export function rankPlayers(
  players: MenuPlayer[],
  limit: number = LEADERBOARD_VISIBLE_ROWS
): RankedPlayers {
  const ordered = [...players].sort(compareRank);
  const myIndex = ordered.findIndex((player) => player.isMe);
  return {
    visible: ordered.slice(0, limit),
    me: myIndex >= limit ? ordered[myIndex] : null,
    myRank: myIndex >= 0 ? myIndex + 1 : null,
  };
}
