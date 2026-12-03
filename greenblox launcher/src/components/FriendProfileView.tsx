import { useEffect, useMemo, useState } from "react";
import type { FriendEntry, PublicProfile } from "../social/api";
import { type SocialState } from "../social/useSocial";
import { games } from "../data";
import { UserAvatar } from "./SocialProfileView";
import PremiumBadge from "./premium/PremiumBadge";
import type { CreatorProjectCardInfo } from "./CreatorProjectCard";
import {
  IconChat,
  IconChevronLeft,
  IconPlus,
  IconPlay,
  IconX,
} from "./Icons";

type Props = {
  friend: FriendEntry;
  profile: PublicProfile | null;
  loading: boolean;
  myName: string;
  social?: SocialState;
  onBack: () => void;
  onMessage: (friend: FriendEntry) => void;
  onJoin: (friend: FriendEntry) => void;
  onRemove: (friend: FriendEntry) => void;
  onSendRequest: (userId: number) => Promise<void> | void;
  onCancelRequest: (requestId: number) => Promise<void> | void;
  onAcceptRequest: (requestId: number) => Promise<void> | void;
  onDeclineRequest: (requestId: number) => Promise<void> | void;
  onOpenFriendProfile?: (userId: number) => void;
  /** Может ли зритель ставить лайки на картах (нужен вход). */
  canLike?: boolean;
  onPlayCreatorProject?: (project: CreatorProjectCardInfo) => void;
  onToggleCreatorProjectLike?: (project: CreatorProjectCardInfo) => void;
  /** Текущий баланс GBX зрителя — для подарка. */
  myBalance?: number;
  /** Подарить GBX игроку. */
  onGift?: (friend: FriendEntry, amount: number) => Promise<void> | void;
  /** Пожаловаться на игрока. */
  onReport?: (
    friend: FriendEntry,
    payload: { reason: string; details: string; severity: "low" | "medium" | "high" }
  ) => Promise<void> | void;
  onSafety?: (friend: FriendEntry, mode: "block" | "mute") => Promise<void> | void;
  onUnSafety?: (friend: FriendEntry, mode: "block" | "mute") => Promise<void> | void;
  onGetSafety?: () => Promise<Array<{ userId: number; mode: string }>>;
};

/** Человеческое название игры по gameId: catalog-идентификатор, студийный
 *  проект или fallback на сам id. */
function gameTitleOf(gameId: string): string {
  if (!gameId) return "GreenBlox Place";
  const catalog = games.find((g) => g.id === gameId);
  if (catalog) return catalog.title;
  if (gameId.startsWith("catalog:")) {
    const slug = gameId.slice("catalog:".length);
    const bySlug = games.find((g) => g.id === slug || g.title === slug);
    if (bySlug) return bySlug.title;
  }
  if (gameId.startsWith("studio-")) return gameId.slice("studio-".length);
  return gameId;
}

const fmt = (n: number) => new Intl.NumberFormat("ru-RU").format(n || 0);

export default function FriendProfileView({
  friend,
  profile,
  loading,
  social,
  onBack,
  onMessage,
  onJoin,
  onRemove,
  onSendRequest,
  onCancelRequest,
  onAcceptRequest,
  onDeclineRequest,
  onOpenFriendProfile,
  myBalance,
  onGift,
  onReport,
  onSafety,
  onUnSafety,
  onGetSafety,
}: Props) {
  // Живой статус/сессия: страница живёт за счёт 5-секундного пулла friends,
  // поэтому берём свежую запись друга, а не ту, что была при открытии.
  const liveFriend = social?.friends.find((f) => f.id === friend.id) ?? friend;

  const avatarColor = profile?.avatarColor || liveFriend.avatarColor;

  // Статус и сессия приоритетно из живого списка друзей; для не-друзей
  // (открыты из поиска) — из свежего ответа /api/profile, который уже
  // содержит live presence ({ status, session }).
  const session =
    profile?.session && !social?.friends.some((f) => f.id === friend.id)
      ? profile.session
      : liveFriend.session;

  const isFriend =
    profile !== null
      ? profile.isFriend
      : social?.friends.some((f) => f.id === liveFriend.id) ?? false;
  const friendRequest = isFriend
    ? "accepted"
    : (profile?.friendRequest ?? social?.incoming.some((r) => r.id === liveFriend.id)
        ? (profile?.friendRequest ?? "pending_in")
        : (profile?.friendRequest ?? "none"));

  const canSendRequest = !isFriend && friendRequest === "none";

  const friendsList = useMemo(() => profile?.friendsList ?? [], [profile]);

  // Три точки: меню действий (подарок / жалоба).
  const [menuOpen, setMenuOpen] = useState(false);
  const [showGift, setShowGift] = useState(false);
  const [showReport, setShowReport] = useState(false);
  const [giftAmount, setGiftAmount] = useState("");
  const [reportReason, setReportReason] = useState("");
  const [reportDetails, setReportDetails] = useState("");
  const [reportSeverity, setReportSeverity] = useState<"low" | "medium" | "high">("medium");
  const [busy, setBusy] = useState(false);
  const [safetyMode, setSafetyMode] = useState<"block" | "mute" | null>(null);

  useEffect(() => {
    let cancelled = false;
    onGetSafety?.().then((blocks) => {
      if (cancelled) return;
      const item = blocks.find((block) => block.userId === liveFriend.id);
      setSafetyMode(item?.mode === "block" || item?.mode === "mute" ? item.mode : null);
    }).catch(() => {
      if (!cancelled) setSafetyMode(null);
    });
    return () => { cancelled = true; };
  }, [liveFriend.id, onGetSafety]);

  const submitGift = async () => {
    const amount = Math.floor(Number(giftAmount));
    if (!Number.isInteger(amount) || amount <= 0) return;
    setBusy(true);
    try {
      await onGift?.(liveFriend, amount);
      setShowGift(false);
      setGiftAmount("");
    } catch {
      // Ошибка показывается тостом в Launcher (onGift).
    } finally {
      setBusy(false);
    }
  };

  const submitReport = async () => {
    if (!reportReason.trim()) return;
    setBusy(true);
    try {
      await onReport?.(liveFriend, {
        reason: reportReason.trim(),
        details: reportDetails.trim(),
        severity: reportSeverity,
      });
      setShowReport(false);
      setReportReason("");
      setReportDetails("");
      setReportSeverity("medium");
    } catch {
      // Ошибка показывается тостом в Launcher (onReport).
    } finally {
      setBusy(false);
    }
  };

  return (
    <div className="anim-fade-up min-h-full bg-[#2A2A2A] pb-[90px]">
      <main className="relative px-[74px]">
        <section className="relative h-[360px] pt-[70px]">
          <button
            type="button"
            onClick={onBack}
            className="absolute top-5 left-0 z-20 flex h-9 w-9 items-center justify-center rounded-[12px] bg-[#242424] text-white/65 transition hover:bg-[#2B2B2B] hover:text-white"
            aria-label="Назад"
          >
            <IconChevronLeft className="h-4 w-4" />
          </button>
          <div className="flex items-end gap-[28px]">
            <div className="flex h-[196px] w-[196px] shrink-0 items-center justify-center rounded-full border border-white/10 bg-[#242424]">
              <UserAvatar name={liveFriend.name} color={avatarColor} size={176} />
            </div>
            <div className="relative min-w-0 pb-[28px] text-left">
          {/* Три точки: меню действий (подарок / жалоба) */}
          <div className="absolute top-3 right-3">
            <button
              type="button"
              onClick={() => setMenuOpen((v) => !v)}
              className="flex h-9 w-9 items-center justify-center rounded-[12px] bg-white/6 text-[#aaa] transition hover:bg-white/12 hover:text-white"
              title="Действия"
            >
              <svg viewBox="0 0 24 24" className="h-4 w-4" fill="currentColor">
                <circle cx="5" cy="12" r="1.6" />
                <circle cx="12" cy="12" r="1.6" />
                <circle cx="19" cy="12" r="1.6" />
              </svg>
            </button>
            {menuOpen && (
              <div className="anim-pop absolute top-10 right-0 z-20 w-52 overflow-hidden rounded-xl border border-white/8 bg-[#222] py-1 shadow-xl">
                <button
                  type="button"
                  className="flex w-full items-center gap-2 px-3 py-2.5 text-left text-sm text-white hover:bg-white/5"
                  onClick={() => {
                    setMenuOpen(false);
                    setShowGift(true);
                  }}
                >
                  <span className="flex h-5 w-5 items-center justify-center rounded bg-[#EEDFA2]/20 text-[#EEDFA2]">
                    <svg viewBox="0 0 24 24" className="h-3.5 w-3.5" fill="none" stroke="currentColor" strokeWidth="1.8" strokeLinecap="round" strokeLinejoin="round">
                      <rect x="3.5" y="8" width="17" height="4" rx="1" />
                      <path d="M5 12v8a1 1 0 0 0 1 1h12a1 1 0 0 0 1-1v-8" />
                      <path d="M12 8v13" />
                      <path d="M12 8c-1.5 0-3.5-1-3.5-2.5S10 3 12 6c2-3 3.5-2 3.5-.5S13.5 8 12 8z" />
                    </svg>
                  </span>
                  Подарить GBX
                </button>
                <button
                  type="button"
                  className="flex w-full items-center gap-2 px-3 py-2.5 text-left text-sm text-red-300 hover:bg-red-500/10"
                  onClick={() => {
                    setMenuOpen(false);
                    setShowReport(true);
                  }}
                >
                  <span className="flex h-5 w-5 items-center justify-center rounded bg-red-500/15 text-red-400">
                    <svg viewBox="0 0 24 24" className="h-3.5 w-3.5" fill="none" stroke="currentColor" strokeWidth="1.8" strokeLinecap="round" strokeLinejoin="round">
                      <path d="M5 3v18" />
                      <path d="M5 4h12l-2 4 2 4H5" />
                    </svg>
                  </span>
                  Пожаловаться
                </button>
                <button
                  type="button"
                  className="flex w-full items-center gap-2 px-3 py-2.5 text-left text-sm text-orange-300 hover:bg-orange-500/10"
                  onClick={async () => {
                    setMenuOpen(false);
                    if (safetyMode === "mute") {
                      await onUnSafety?.(liveFriend, "mute");
                      setSafetyMode(null);
                    } else {
                      await onSafety?.(liveFriend, "mute");
                      setSafetyMode("mute");
                    }
                  }}
                >
                  <span className="flex h-5 w-5 items-center justify-center rounded bg-orange-500/15 text-orange-400">×</span>
                  {safetyMode === "mute" ? "Снять заглушку" : "Заглушить"}
                </button>
                <button
                  type="button"
                  className="flex w-full items-center gap-2 px-3 py-2.5 text-left text-sm text-red-300 hover:bg-red-500/10"
                  onClick={async () => {
                    setMenuOpen(false);
                    if (safetyMode === "block") {
                      await onUnSafety?.(liveFriend, "block");
                      setSafetyMode(null);
                    } else {
                      await onSafety?.(liveFriend, "block");
                      setSafetyMode("block");
                    }
                  }}
                >
                  <span className="flex h-5 w-5 items-center justify-center rounded bg-red-500/15 text-red-400">!</span>
                  {safetyMode === "block" ? "Разблокировать" : "Заблокировать"}
                </button>
              </div>
            )}
          </div>

          <div className="flex items-center gap-3">
            <h1 className="text-[34px] leading-[40px] font-bold text-white">{liveFriend.name}</h1>
            {(profile?.premium ?? liveFriend.premium) && (
              <span className="gb-prem-namebadge" title="GreenBlox Premium">
                <span className="gb-prem-namebadge-shine" aria-hidden="true" />
                <span className="gb-prem-namebadge-ico">
                  <PremiumBadge gold size={17} title="GreenBlox Premium" />
                </span>
                <span className="gb-prem-namebadge-text">Premium</span>
              </span>
            )}
          </div>
          <div className="mt-[10px] text-[15px] leading-[22px] font-medium text-white/45">
            {profile?.handle || `@${liveFriend.name.toLowerCase().replace(/\s+/g, "_")}`} · Level {profile?.level.level ?? 1}
          </div>

          {/* Actions */}
          <div className="mt-[18px] flex max-w-[620px] flex-row flex-wrap gap-[10px]">
            {isFriend ? (
              <>
                <button
                  type="button"
                  onClick={() => onMessage(liveFriend)}
                  className="inline-flex h-[42px] items-center justify-center gap-2 rounded-[12px] bg-[#00B06F] px-[18px] text-[13px] font-bold text-white transition hover:bg-[#00A265]"
                >
                  <IconChat className="h-4 w-4" />
                  Написать сообщение
                </button>
                {session && (
                  <button
                    type="button"
                    onClick={() => onJoin(liveFriend)}
                    className="inline-flex h-11 items-center justify-center gap-2 rounded-[12px] bg-white/8 px-5 text-[14px] font-bold text-white transition hover:bg-white/12"
                  >
                    <IconPlay className="h-4 w-4" />
                    Играть в {session.placeTitle || "GreenBlox Place"}
                  </button>
                )}
                <button
                  type="button"
                  onClick={() => onRemove(liveFriend)}
                  className="inline-flex h-[42px] items-center justify-center gap-2 rounded-[12px] border border-white/10 bg-[#181818] px-[18px] text-[13px] font-bold text-red-300 transition hover:bg-[#232323]"
                >
                  <IconX className="h-4 w-4" />
                  Удалить из друзей
                </button>
              </>
            ) : (
              <>
                {friendRequest === "pending_out" && (
                  <>
                    <div className="inline-flex h-11 items-center justify-center gap-2 rounded-full bg-[#1ed760]/10 px-5 text-[14px] font-bold text-[#2ae06c]">
                      <IconPlus className="h-4 w-4" />
                      Заявка отправлена
                    </div>
                    <button
                      type="button"
                      onClick={async () => {
                        const req = social?.outgoing.find((r) => r.id === liveFriend.id);
                        if (req) {
                          try {
                            await onCancelRequest(req.requestId);
                            onBack();
                          } catch {}
                        }
                      }}
                      className="inline-flex h-11 items-center justify-center gap-2 rounded-full bg-white/6 px-5 text-[14px] font-semibold text-amber-300 transition hover:bg-amber-400/10"
                    >
                      <IconX className="h-4 w-4" />
                      Отменить заявку
                    </button>
                  </>
                )}
                {friendRequest === "pending_in" && (
                  <>
                    <div className="inline-flex h-11 items-center justify-center gap-2 rounded-full bg-amber-400/10 px-5 text-[14px] font-bold text-amber-300">
                      {profile?.name || liveFriend.name} хочет дружить с тобой
                    </div>
                    <div className="flex gap-2">
                      <button
                        type="button"
                        onClick={async () => {
                          const req = social?.incoming.find((r) => r.id === liveFriend.id);
                          if (req) {
                            try {
                              await onAcceptRequest(req.requestId);
                              onBack();
                            } catch {}
                          }
                        }}
                        className="inline-flex h-11 flex-1 items-center justify-center gap-2 rounded-[12px] bg-[#00B06F] px-5 text-[14px] font-extrabold text-white transition hover:bg-[#00A265]"
                      >
                        <IconPlus className="h-4 w-4" />
                        Принять
                      </button>
                      <button
                        type="button"
                        onClick={async () => {
                          const req = social?.incoming.find((r) => r.id === liveFriend.id);
                          if (req) {
                            try {
                              await onDeclineRequest(req.requestId);
                              onBack();
                            } catch {}
                          }
                        }}
                        className="inline-flex h-11 flex-1 items-center justify-center gap-2 rounded-full bg-white/6 px-5 text-[14px] font-semibold text-red-300 transition hover:bg-red-500/15"
                      >
                        <IconX className="h-4 w-4" />
                        Отклонить
                      </button>
                    </div>
                  </>
                )}
                {canSendRequest && (
                  <button
                    type="button"
                    onClick={async () => {
                      try {
                        await onSendRequest(liveFriend.id);
                        onBack();
                      } catch {}
                    }}
                    className="inline-flex h-11 items-center justify-center gap-2 rounded-[12px] bg-[#00B06F] px-5 text-[14px] font-extrabold text-white transition hover:bg-[#00A265]"
                  >
                    <IconPlus className="h-4 w-4" />
                    Добавить в друзья
                  </button>
                )}
                <button
                  type="button"
                  onClick={() => onMessage(liveFriend)}
                  className="inline-flex h-11 items-center justify-center gap-2 rounded-[12px] bg-white/8 px-5 text-[14px] font-bold text-white transition hover:bg-white/12"
                >
                  <IconChat className="h-4 w-4" />
                  Написать сообщение
                </button>
              </>
            )}
              </div>
            </div>
          </div>
          </section>
      <section>
        <h2 className="text-[16px] font-semibold tracking-[0.02em] text-white/55">About</h2>
        <p className="mt-[14px] max-w-[760px] text-[16px] leading-[24px] font-medium text-white/46">
          {loading ? "Загружаем профиль…" : profile?.bio || `${liveFriend.name} пока ничего не написал о себе.`}
        </p>
      </section>

      <section className="mt-[46px]">
        <h2 className="text-[16px] font-semibold tracking-[0.02em] text-white/55">Recently played</h2>
        <div className="mt-[14px] grid grid-cols-2 gap-5 xl:grid-cols-4">
          {(profile?.stats.playedGames ?? []).slice(0, 4).map((played) => {
            const game = games.find((item) => item.id === played.gameId);
            return (
              <div key={played.gameId} className="group text-left">
                <span className="relative flex h-[205px] w-full items-center justify-center overflow-hidden rounded-[18px] bg-[#242424]">
                  {game && <img src={game.image} alt={game.title} className="h-full w-full object-cover transition duration-300 group-hover:scale-[1.04]" />}
                  <span className="absolute inset-0 flex items-center justify-center bg-black/20">
                    <IconPlay className="h-12 w-12 text-white/85" />
                  </span>
                </span>
                <span className="mt-[14px] block truncate text-[17px] font-bold text-white">{game?.title ?? gameTitleOf(played.gameId)}</span>
                <span className="mt-[4px] block truncate text-[13px] font-medium text-white/48">By {game?.creator ?? "GreenBlox"}</span>
              </div>
            );
          })}
          {!loading && (!profile || profile.stats.playedGames.length === 0) && (
            <div className="col-span-full py-16 text-center text-sm text-white/35">No recently played experiences</div>
          )}
        </div>
      </section>

      {friendsList.length > 0 && (
        <section className="mt-[46px]">
          <h2 className="text-[16px] font-semibold tracking-[0.02em] text-white/55">Friends</h2>
          <div className="mt-[14px] flex gap-4 overflow-x-auto pb-2">
            {friendsList.slice(0, 12).map((friendItem) => (
              <button key={friendItem.id} type="button" onClick={() => onOpenFriendProfile?.(friendItem.id)} className="flex w-[96px] shrink-0 flex-col items-center gap-2">
                <UserAvatar name={friendItem.name} color={friendItem.avatarColor} size={72} />
                <span className="w-full truncate text-center text-xs font-semibold text-white/70">{friendItem.name}</span>
              </button>
            ))}
          </div>
        </section>
      )}

      </main>

      {/* Gift GBX dialog */}
      {showGift && (
        <div
          className="absolute inset-0 z-50 flex items-center justify-center bg-black/60 p-4 backdrop-blur-sm"
          onClick={() => setShowGift(false)}
        >
          <div
            className="anim-pop w-full max-w-md rounded-3xl glass-panel p-5"
            onClick={(e) => e.stopPropagation()}
          >
            <div className="mb-4 flex items-center justify-between">
              <h3 className="text-[16px] font-bold">Подарить GBX</h3>
              <button type="button" onClick={() => setShowGift(false)} className="text-zinc-500 hover:text-white">
                <IconX className="h-5 w-5" />
              </button>
            </div>
            <p className="mb-4 text-[13px] text-zinc-500">
              Отправишь GBX игроку <span className="font-bold text-white">{liveFriend.name}</span>. Подарок спишется с твоего баланса.
            </p>
            <div className="mb-3 flex items-center justify-between rounded-xl bg-[#121212] px-3 py-2.5">
              <span className="text-[12px] text-zinc-500">Твой баланс</span>
              <span className="inline-flex items-center gap-1 text-[14px] font-bold text-[#EEDFA2]">
                <img src="/GBX.svg" alt="" className="h-4 w-4" />
                {fmt(myBalance ?? 0)} GBX
              </span>
            </div>
            <label className="mb-1 block text-[11px] font-bold tracking-wider text-zinc-500 uppercase">Сумма</label>
            <input
              type="number"
              min={1}
              max={myBalance ?? 0}
              value={giftAmount}
              onChange={(e) => setGiftAmount(e.target.value)}
              autoFocus
              placeholder="Например, 100"
              className="mb-4 h-11 w-full rounded-xl border border-white/8 bg-[#111] px-4 text-[15px] text-white placeholder:text-[#6b6b6b] focus:border-[#EEDFA2]/70"
            />
            <div className="flex gap-2">
              <button
                type="button"
                onClick={() => setShowGift(false)}
                className="flex-1 rounded-full bg-white/6 py-2.5 text-[13px] font-semibold text-zinc-300 hover:bg-white/10"
              >
                Отмена
              </button>
              <button
                type="button"
                disabled={busy || !(Number(giftAmount) > 0)}
                onClick={submitGift}
                className="flex-1 rounded-full bg-[#EEDFA2] py-2.5 text-[13px] font-extrabold text-[#1a1500] hover:brightness-110 disabled:opacity-40"
              >
                {busy ? "Отправляем..." : "Подарить"}
              </button>
            </div>
          </div>
        </div>
      )}

      {/* Report dialog */}
      {showReport && (
        <div
          className="absolute inset-0 z-50 flex items-center justify-center bg-black/60 p-4 backdrop-blur-sm"
          onClick={() => setShowReport(false)}
        >
          <div
            className="anim-pop w-full max-w-md rounded-3xl glass-panel p-5"
            onClick={(e) => e.stopPropagation()}
          >
            <div className="mb-4 flex items-center justify-between">
              <h3 className="text-[16px] font-bold">Пожаловаться на игрока</h3>
              <button type="button" onClick={() => setShowReport(false)} className="text-zinc-500 hover:text-white">
                <IconX className="h-5 w-5" />
              </button>
            </div>
            <p className="mb-4 text-[13px] text-zinc-500">
              Жалоба на <span className="font-bold text-white">{liveFriend.name}</span> будет отправлена модераторам.
            </p>
            <label className="mb-1 block text-[11px] font-bold tracking-wider text-zinc-500 uppercase">Причина</label>
            <select
              value={reportReason}
              onChange={(e) => setReportReason(e.target.value)}
              className="mb-3 h-11 w-full rounded-xl border border-white/8 bg-[#111] px-3 text-[14px] text-white focus:border-red-500/60"
            >
              <option value="">Выбери причину</option>
              <option value="Читы">Читы / нечестная игра</option>
              <option value="Оскорбления">Оскорбления / токсичность</option>
              <option value="Скам">Скам / мошенничество</option>
              <option value="Реклама">Реклама / спам</option>
              <option value="Другое">Другое</option>
            </select>
            <label className="mb-1 block text-[11px] font-bold tracking-wider text-zinc-500 uppercase">Серьёзность</label>
            <select
              value={reportSeverity}
              onChange={(e) => setReportSeverity(e.target.value as "low" | "medium" | "high")}
              className="mb-3 h-11 w-full rounded-xl border border-white/8 bg-[#111] px-3 text-[14px] text-white focus:border-red-500/60"
            >
              <option value="low">Низкая</option>
              <option value="medium">Средняя</option>
              <option value="high">Высокая</option>
            </select>
            <label className="mb-1 block text-[11px] font-bold tracking-wider text-zinc-500 uppercase">Подробности</label>
            <textarea
              value={reportDetails}
              onChange={(e) => setReportDetails(e.target.value)}
              rows={3}
              placeholder="Опиши, что произошло (необязательно)"
              className="mb-4 w-full rounded-xl border border-white/8 bg-[#111] px-3 py-2.5 text-[14px] text-white placeholder:text-[#6b6b6b] focus:border-red-500/60"
            />
            <div className="flex gap-2">
              <button
                type="button"
                onClick={() => setShowReport(false)}
                className="flex-1 rounded-full bg-white/6 py-2.5 text-[13px] font-semibold text-zinc-300 hover:bg-white/10"
              >
                Отмена
              </button>
              <button
                type="button"
                disabled={busy || !reportReason}
                onClick={submitReport}
                className="flex-1 rounded-full bg-red-500 py-2.5 text-[13px] font-extrabold text-white hover:bg-red-400 disabled:opacity-40"
              >
                {busy ? "Отправляем..." : "Пожаловаться"}
              </button>
            </div>
          </div>
        </div>
      )}
    </div>
  );
}
