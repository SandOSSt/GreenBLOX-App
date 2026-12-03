// One row of the HUD leaderboard: rank, avatar, name, host/winner marks and the
// same coin / death / stage glyphs the Esc-menu «Игроки» tab shows — one roster,
// one visual language.
//
// Deliberately no emoji: 🪙/💀 render as tofu boxes in the packaged Electron/CEF
// window, which is what made the old card look broken.

import { MiniAvatar } from "../MiniAvatar";
import { IconCoin, IconFlag, IconSkull } from "../MenuIcons";
import type { MenuPlayer } from "../game-menu/types";
import { IconCrown, IconTrophy } from "./icons";
import PremiumBadge from "../premium/PremiumBadge";

/** Top three get medal colours; the rest stay muted so the card reads calm. */
function RankBadge({ rank }: { rank: number }) {
  const tone =
    rank === 1
      ? "bg-amber-400/25 text-amber-200"
      : rank === 2
        ? "bg-white/15 text-white/85"
        : rank === 3
          ? "bg-orange-500/25 text-orange-200"
          : "bg-white/6 text-white/40";
  return (
    <span
      className={`flex h-[18px] w-[18px] shrink-0 items-center justify-center rounded-[6px] text-[10px] font-black tabular-nums ${tone}`}
    >
      {rank}
    </span>
  );
}

/** Coins · deaths · stage, in the roster's icon set. */
function StatChips({ player }: { player: MenuPlayer }) {
  const rowClass = "flex items-center gap-1";
  const valueClass = "tabular-nums";
  const hasStage = typeof player.stage === "number" && player.stage > 0;
  return (
    <div className="mt-[3px] flex items-center gap-2 text-[10px] font-bold leading-none text-white/55">
      <span className={rowClass}>
        <IconCoin className="h-3 w-3 shrink-0 text-amber-300" />
        <span className={valueClass}>{player.coins ?? 0}</span>
      </span>
      <span className={rowClass}>
        <IconSkull className="h-3 w-3 shrink-0 text-rose-300" />
        <span className={valueClass}>{player.deaths ?? 0}</span>
      </span>
      {hasStage && (
        <span className={rowClass}>
          <IconFlag className="h-3 w-3 shrink-0 text-emerald-300" />
          <span className={valueClass}>{player.stage}</span>
        </span>
      )}
    </div>
  );
}

/** Name line: name + optional «ТЫ» tag + winner trophy. */
function PlayerName({ player }: { player: MenuPlayer }) {
  return (
    <div className="flex items-center gap-1">
      <span
        title={player.name}
        className={`truncate text-[12px] font-bold leading-tight ${
          player.isMe ? "text-emerald-200" : "text-white"
        }`}
      >
        {player.name}
      </span>
      {player.premium && (
        <span className="shrink-0" title="GreenBlox Premium">
          <PremiumBadge gold size={12} title="Premium" />
        </span>
      )}
      {player.isMe && (
        <span className="shrink-0 rounded-full bg-emerald-400/20 px-[5px] py-[1px] text-[8px] font-black leading-none text-emerald-300">
          ТЫ
        </span>
      )}
      {player.won && <IconTrophy className="h-3 w-3 shrink-0 text-amber-300" />}
    </div>
  );
}

export function LeaderboardRow({ player, rank }: { player: MenuPlayer; rank: number }) {
  const isMe = Boolean(player.isMe);
  return (
    <div className={`relative flex items-center gap-2 px-2.5 py-[7px] ${isMe ? "bg-emerald-400/10" : ""}`}>
      {/* Own row carries a coloured spine — easier to spot than a text tag alone. */}
      {isMe && <span className="absolute inset-y-0 left-0 w-[3px] bg-emerald-400" />}
      <RankBadge rank={rank} />
      <span className={isMe ? "shrink-0 rounded-full ring-2 ring-emerald-400/70" : "shrink-0"}>
        <MiniAvatar name={player.name} color={player.avatarColor} size={26} />
      </span>
      <div className="min-w-0 flex-1">
        <PlayerName player={player} />
        <StatChips player={player} />
      </div>
      {player.isHost && <IconCrown className="h-3.5 w-3.5 shrink-0 text-amber-300" title="Хост" />}
    </div>
  );
}
