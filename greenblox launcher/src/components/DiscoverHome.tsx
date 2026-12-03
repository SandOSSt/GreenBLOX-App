import { useEffect, useMemo, useRef, useState } from "react";
import type { Game } from "../data";
import AvatarCircle from "./AvatarCircle";
import { IconBell, IconPlay, IconPlus } from "./Icons";
import { useLanguage } from "../i18n";

type FriendCard = {
  id: string;
  name: string;
  color: string;
  activity?: string;
  status?: string;
  session?: { code: string; placeTitle?: string };
};

type Props = {
  allGames: Game[];
  recents: Game[];
  featured: Game;
  onlineFriends: FriendCard[];
  balance?: number;
  unread?: number;
  userName: string;
  userColor: string;
  roleLabel?: string | null;
  onPlay: (game: Game) => void;
  onOpenGame: (game: Game) => void;
  onOpenFriend: (friend: FriendCard) => void;
  onMessageFriend?: (friend: FriendCard) => void;
  onJoinFriend?: (friend: FriendCard) => void;
  onAddFriend?: () => void;
  onOpenStudio?: () => void;
  onOpenProfile?: () => void;
  onOpenNotifications?: () => void;
};

function PlayOverlay() {
  return (
    <span className="pointer-events-none absolute inset-0 flex items-center justify-center bg-black/20 opacity-0 transition group-hover:opacity-100">
      <span className="flex h-16 w-16 items-center justify-center rounded-full bg-black/50">
        <IconPlay className="h-7 w-7 text-white" />
      </span>
    </span>
  );
}

function RowArrow({
  side,
  onClick,
}: {
  side: "left" | "right";
  onClick: () => void;
}) {
  return (
    <button
      type="button"
      aria-label={side === "left" ? "Scroll row left" : "Scroll row right"}
      onClick={onClick}
      className={`absolute top-[100px] z-10 flex h-9 w-9 -translate-y-1/2 items-center justify-center rounded-full bg-[#3b3b3b]/90 text-white/80 opacity-80 shadow-sm transition hover:bg-[#505050] hover:opacity-100 ${
        side === "left" ? "left-0" : "right-0"
      }`}
    >
      <svg viewBox="0 0 24 24" className={`h-4 w-4 ${side === "left" ? "rotate-180" : ""}`} fill="none">
        <path d="m9 5 7 7-7 7" stroke="currentColor" strokeWidth="2" strokeLinecap="round" strokeLinejoin="round" />
      </svg>
    </button>
  );
}

function GameRow({
  title,
  games,
  onOpenGame,
  onPlay,
}: {
  title: string;
  games: Game[];
  onOpenGame: (game: Game) => void;
  onPlay: (game: Game) => void;
}) {
  const { t } = useLanguage();
  const ref = useRef<HTMLDivElement>(null);
  const scrollRow = (direction: -1 | 1) => {
    const row = ref.current;
    if (!row) return;
    row.scrollBy({ left: direction * row.clientWidth * 0.8, behavior: "smooth" });
  };
  return (
    <section className="relative mt-11">
      <h2 className="mb-4 text-base font-semibold tracking-[0.02em] text-white/60">{title}</h2>
      <div className="relative">
        <div ref={ref} className="gb-hide-scroll flex gap-5 overflow-x-auto px-1 pb-2">
          {games.map((game) => (
            <div key={game.id} className="w-[200px] shrink-0">
              <button
                type="button"
                onClick={() => onOpenGame(game)}
                className="group relative block aspect-square w-full overflow-hidden rounded-[18px] bg-[#242424] text-left"
              >
                <img src={game.image} alt={game.title} loading="lazy" className="h-full w-full object-cover transition duration-300 group-hover:scale-[1.04]" />
                <PlayOverlay />
              </button>
              <button type="button" onClick={() => onOpenGame(game)} className="mt-3 block w-full text-left">
                <span className="block truncate text-[16px] font-bold text-white">{game.title}</span>
                <span className="mt-1 block truncate text-[13px] font-medium text-white/45">{t("by")} {game.creator}</span>
              </button>
              <button
                type="button"
                onClick={() => onPlay(game)}
                className="mt-2 inline-flex items-center gap-1.5 text-[11px] font-bold text-[#00B06F] opacity-0 transition group-hover:opacity-100"
              >
                <IconPlay className="h-3 w-3" /> {t("play")}
              </button>
            </div>
          ))}
        </div>
        {games.length > 5 && (
          <>
            <RowArrow side="left" onClick={() => scrollRow(-1)} />
            <RowArrow side="right" onClick={() => scrollRow(1)} />
          </>
        )}
      </div>
    </section>
  );
}

export default function DiscoverHome({
  allGames,
  recents,
  featured,
  onlineFriends,
  balance,
  unread = 0,
  userName,
  userColor,
  roleLabel,
  onPlay,
  onOpenGame,
  onOpenFriend,
  onMessageFriend,
  onJoinFriend,
  onAddFriend,
  onOpenProfile,
  onOpenNotifications,
}: Props) {
  const { t } = useLanguage();
  const [query, setQuery] = useState("");
  const [focused, setFocused] = useState(false);
  const [selectedFriend, setSelectedFriend] = useState<{ friend: FriendCard; left: number; top: number } | null>(null);
  const inputRef = useRef<HTMLInputElement>(null);

  useEffect(() => {
    const onKey = (event: KeyboardEvent) => {
      if (event.key === "/" && document.activeElement?.tagName !== "INPUT") {
        event.preventDefault();
        inputRef.current?.focus();
      }
    };
    window.addEventListener("keydown", onKey);
    return () => window.removeEventListener("keydown", onKey);
  }, []);

  useEffect(() => {
    if (!selectedFriend) return;
    const closeOnScroll = () => setSelectedFriend(null);
    window.addEventListener("scroll", closeOnScroll, true);
    window.addEventListener("resize", closeOnScroll);
    return () => {
      window.removeEventListener("scroll", closeOnScroll, true);
      window.removeEventListener("resize", closeOnScroll);
    };
  }, [selectedFriend]);

  const results = useMemo(() => {
    const value = query.trim().toLowerCase();
    return value
      ? allGames.filter((game) => `${game.title} ${game.creator}`.toLowerCase().includes(value))
      : [];
  }, [allGames, query]);

  const popular = useMemo(
    () => [...allGames].sort((a, b) => (parseInt(b.players ?? "0", 10) || 0) - (parseInt(a.players ?? "0", 10) || 0)),
    [allGames]
  );
  const recommended = popular.filter((game) => !recents.some((recent) => recent.id === game.id));

  return (
    <div
      className="min-h-full bg-[#2A2A2A] pb-24"
      onClick={(event) => {
        const target = event.target as HTMLElement;
        if (!target.closest("[data-friend-popover]") && !target.closest("[data-friend-trigger]")) {
          setSelectedFriend(null);
        }
      }}
    >
      <header className="relative h-[296px] border-b border-white/[0.04] bg-[rgba(24,24,24,0.28)] px-14 pt-7">
        <div className="flex items-start justify-between gap-8">
          <div className="relative w-full max-w-[466px]">
            <div className={`flex h-[46px] items-center gap-3 rounded-[23px] border ${focused ? "border-white/25 bg-[#1F1F1F]" : "border-white/10 bg-[#181818]"}`}>
              <svg viewBox="0 0 20 20" className="ml-[18px] h-[18px] w-[18px] shrink-0 text-white/55" fill="none">
                <circle cx="9" cy="9" r="6.2" stroke="currentColor" strokeWidth="1.7" />
                <path d="m13.6 13.6 3.6 3.6" stroke="currentColor" strokeWidth="1.7" strokeLinecap="round" />
              </svg>
              <input
                ref={inputRef}
                value={query}
                onChange={(event) => setQuery(event.target.value)}
                onFocus={() => setFocused(true)}
                onBlur={() => setTimeout(() => setFocused(false), 140)}
                onKeyDown={(event) => {
                  if (event.key === "Enter" && results[0]) onOpenGame(results[0]);
                  if (event.key === "Escape") setQuery("");
                }}
                placeholder={t("searchExperiences")}
                className="min-w-0 flex-1 bg-transparent text-[15px] font-medium text-white outline-none placeholder:text-white/40"
              />
              {!query && <kbd className="mr-4 rounded-md border border-white/10 px-2 py-1 text-[11px] text-white/45">/</kbd>}
            </div>
            {focused && query.trim() && (
              <div className="absolute top-[54px] z-30 w-full overflow-hidden rounded-[14px] border border-white/10 bg-[#181818] shadow-2xl">
                {results.length === 0 && <div className="px-4 py-3 text-sm text-white/45">{t("noExperiences")}</div>}
                {results.map((game) => (
                  <button key={game.id} type="button" onMouseDown={() => onOpenGame(game)} className="flex w-full items-center gap-3 px-3 py-2.5 text-left hover:bg-white/[0.08]">
                    <img src={game.image} alt="" className="h-10 w-10 rounded-lg object-cover" />
                    <span className="min-w-0"><span className="block truncate text-sm font-semibold">{game.title}</span><span className="block truncate text-xs text-white/45">By {game.creator}</span></span>
                  </button>
                ))}
              </div>
            )}
          </div>
          <div className="flex shrink-0 items-center gap-4">
            <button type="button" aria-label="Notifications" onClick={onOpenNotifications} className="relative flex h-10 w-10 items-center justify-center rounded-full text-white/65 hover:bg-white/10 hover:text-white">
              <IconBell className="h-5 w-5" />
              {unread > 0 && <span className="absolute right-2 top-2 h-2 w-2 rounded-full bg-[#00B06F]" />}
            </button>
            <button type="button" aria-label="Profile" onClick={onOpenProfile} className="flex h-[50px] w-[50px] items-center justify-center rounded-full border border-white/10" style={{ background: userColor }}>
              <span className="text-lg font-extrabold text-[#05210e]">{(userName[0] || "G").toUpperCase()}</span>
            </button>
            <button type="button" onClick={() => undefined} className="flex h-[46px] items-center gap-2 rounded-[23px] border border-white/10 bg-[#181818] px-4 text-sm font-semibold text-white/85">
              <img src="/GBX.svg" alt="" className="h-5 w-5" /> {balance?.toLocaleString("ru-RU") ?? 0}
            </button>
            {roleLabel && <span className="rounded-full bg-[#00B06F]/15 px-3 py-1 text-[10px] font-extrabold uppercase tracking-wide text-[#00B06F]">{roleLabel}</span>}
          </div>
        </div>

        <div className="gb-hide-scroll absolute inset-x-14 bottom-9 flex items-center gap-4 overflow-x-auto">
          {onlineFriends.length === 0 && <div className="text-sm text-white/35">{t("noFriendsOnline")}</div>}
          {onAddFriend && (
          <div className="friend-add-hint">
            <button
              type="button"
              onClick={onAddFriend}
              className="group flex h-[135px] w-[112px] shrink-0 flex-col items-center justify-end gap-2"
            >
              <span className="flex h-[92px] w-[92px] items-center justify-center rounded-full border-2 border-dashed border-white/20 text-white/45 transition group-hover:border-[#00B06F] group-hover:text-[#00B06F]">
                <IconPlus className="h-7 w-7" />
              </span>
              <span className="w-full truncate text-center text-[12px] font-semibold text-white/55">{t("addFriend")}</span>
            </button>
          </div>
          )}
          {onlineFriends.map((friend) => (
            <button
              key={friend.id}
              type="button"
              onClick={(event) => {
                const rect = event.currentTarget.getBoundingClientRect();
                const left = Math.min(Math.max(rect.left + rect.width / 2, 135), window.innerWidth - 135);
                setSelectedFriend((current) =>
                  current?.friend.id === friend.id
                    ? null
                    : { friend, left, top: rect.bottom + 10 }
                );
              }}
              data-friend-trigger
              className="group flex h-[135px] w-[112px] shrink-0 flex-col items-center justify-end gap-2"
            >
              <span className="relative transition group-hover:scale-105">
                <AvatarCircle name={friend.name} color={friend.color} size={92} status={friend.status === "offline" ? undefined : friend.status} />
              </span>
              <span className="w-full truncate text-center text-[12px] font-semibold text-white/75">{friend.name}</span>
            </button>
          ))}
        </div>
      </header>

      {selectedFriend && (
        <div
          data-friend-popover
          className="fixed z-[80] w-[250px] -translate-x-1/2 rounded-2xl border border-white/10 bg-[#171717] p-3.5 shadow-2xl"
          style={{ left: selectedFriend.left, top: selectedFriend.top }}
        >
          <div className="flex items-center gap-3">
            <AvatarCircle
              name={selectedFriend.friend.name}
              color={selectedFriend.friend.color}
              size={46}
              status={selectedFriend.friend.status === "offline" ? undefined : selectedFriend.friend.status}
            />
            <div className="min-w-0">
              <div className="truncate text-[14px] font-bold text-white">{selectedFriend.friend.name}</div>
              <div className="text-[11px] text-white/45">
                {selectedFriend.friend.session
                  ? selectedFriend.friend.session.placeTitle || "GreenBlox Place"
                  : selectedFriend.friend.status === "offline"
                    ? "Не в сети"
                    : "Друг GreenBlox"}
              </div>
            </div>
          </div>
          {selectedFriend.friend.session && onJoinFriend && (
            <button
              type="button"
              onClick={() => {
                onJoinFriend(selectedFriend.friend);
                setSelectedFriend(null);
              }}
              className="mt-3 flex w-full items-center justify-center rounded-xl bg-[#1ed760] px-2 py-2 text-[11px] font-bold text-[#05210e] transition hover:bg-[#2ae06c]"
            >
              {t("joinFriend")}
            </button>
          )}
          <div className="mt-3 grid grid-cols-2 gap-2">
            <button
              type="button"
              onClick={() => {
                onOpenFriend(selectedFriend.friend);
                setSelectedFriend(null);
              }}
              className="rounded-xl bg-white/[0.08] px-2 py-2 text-[11px] font-bold text-white/80 transition hover:bg-white/[0.14]"
            >
              {t("friendProfile")}
            </button>
            {onMessageFriend && (
              <button
                type="button"
                onClick={() => {
                  onMessageFriend(selectedFriend.friend);
                  setSelectedFriend(null);
                }}
                className="rounded-xl bg-white/[0.08] px-2 py-2 text-[11px] font-bold text-white/80 transition hover:bg-white/[0.14]"
              >
                {t("messageFriend")}
              </button>
            )}
          </div>
        </div>
      )}

      <main className="mx-auto max-w-[1500px] px-14">
        <GameRow title={t("continuePlaying")} games={recents.length ? recents : [featured, ...allGames].filter(Boolean).slice(0, 8)} onOpenGame={onOpenGame} onPlay={onPlay} />
        <GameRow title={t("recommendedForYou")} games={recommended.length ? recommended : popular} onOpenGame={onOpenGame} onPlay={onPlay} />
        <GameRow title={t("popularOnGreenBlox")} games={popular} onOpenGame={onOpenGame} onPlay={onPlay} />
      </main>
    </div>
  );
}
