import { useEffect, useMemo, useRef, useState } from "react";
import { socialApi, type SearchResult, type FriendEntry } from "../social/api";
import type { SocialState } from "../social/useSocial";
import { statusLabel } from "../social/useSocial";
import { Avatar } from "./Avatar";
import { IconSearch, IconUsers, IconX, IconPlus, IconCheck, IconPlay, IconChat } from "./Icons";
import { useLanguage } from "../i18n";
import PremiumBadge from "./premium/PremiumBadge";

type Props = {
  social: SocialState;
  myName: string;
  onJoinGame: (code: string, placeTitle: string) => void;
  onMessage?: (friend: { id: number; name: string; avatarColor: string }) => void;
  onOpenProfile?: (friend: FriendEntry) => void;
};

function StatusDot({ status }: { status: string }) {
  const color =
    status === "in_game" ? "#2ae06c" : status === "in_studio" ? "#4d9fff" : status === "online" ? "#34d399" : "#555";
  return (
    <span
      className="inline-block h-2.5 w-2.5 rounded-full"
      style={{ background: color }}
    />
  );
}

function FriendRowCard({
  friend,
  onJoin,
  onMessage,
  onRemove,
  onOpenProfile,
}: {
  friend: FriendEntry;
  onJoin: (f: FriendEntry) => void;
  onMessage?: (f: FriendEntry) => void;
  onRemove: (f: FriendEntry) => void;
  onOpenProfile?: (f: FriendEntry) => void;
}) {
  const { t } = useLanguage();
  return (
    <div className="flex items-center justify-between rounded-[18px] border border-white/8 bg-[#242424] px-5 py-4 transition hover:border-white/15 hover:bg-[#292929]">
      <div className="flex min-w-0 items-center gap-4">
        <div className="relative">
          <Avatar
            name={friend.name}
            color={friend.avatarColor}
            size="lg"
          />
        </div>
        <div className="min-w-0">
          <div className="flex items-center gap-1.5 text-[17px] font-bold text-white">
            <span className="truncate">{friend.name}</span>
            {friend.premium && <PremiumBadge gold size={15} title="GreenBlox Premium" className="shrink-0" />}
          </div>
          <div className="flex items-center gap-1.5 text-[13px] text-white/45">
            <StatusDot status={friend.status} />
            {statusLabel(friend.status)}
          </div>
          {friend.session && (
            <div className="mt-2 flex w-fit items-center gap-1.5 rounded-[12px] bg-[#00B06F]/15 px-2.5 py-1 text-[11px] font-bold text-[#00B06F]">
              <IconPlay className="h-3 w-3" />
              <span className="max-w-[140px] truncate">{friend.session.placeTitle || "GreenBlox Place"}</span>
              <span className="font-mono text-[#00B06F]">#{friend.session.code}</span>
            </div>
          )}
        </div>
      </div>
      <div className="flex shrink-0 items-center gap-1.5">
        {friend.session && (
          <button
            type="button"
            onClick={() => onJoin(friend)}
            className="rounded-[12px] bg-[#00B06F] px-4 py-2 text-[12px] font-extrabold text-white hover:bg-[#00A265]"
            title={`Присоединиться к ${friend.session.placeTitle || "игре"}`}
          >
            {t("play")}
          </button>
        )}
        {onOpenProfile && (
          <button
            type="button"
            onClick={() => onOpenProfile(friend)}
            className="flex h-9 w-9 items-center justify-center rounded-[12px] bg-white/6 text-white/45 hover:bg-[#00B06F]/20 hover:text-[#00B06F]"
            title="Открыть профиль"
          >
            <svg viewBox="0 0 24 24" className="h-4 w-4" fill="none" stroke="currentColor" strokeWidth="1.8" strokeLinecap="round" strokeLinejoin="round">
              <circle cx="12" cy="8" r="3.2" />
              <path d="M5 19.2c.8-3.4 3.3-5 7-5s6.2 1.6 7 5" />
            </svg>
          </button>
        )}
        {onMessage && (
          <button
            type="button"
            onClick={() => onMessage(friend)}
            className="flex h-9 w-9 items-center justify-center rounded-[12px] bg-white/6 text-white/45 hover:bg-[#00B06F]/20 hover:text-[#00B06F]"
            title="Написать сообщение"
          >
            <IconChat className="h-4 w-4" />
          </button>
        )}
        <button
          type="button"
          onClick={() => onRemove(friend)}
          className="flex h-9 w-9 items-center justify-center rounded-[12px] bg-white/6 text-white/45 hover:bg-red-500/20 hover:text-red-300"
          title="Удалить из друзей"
        >
          <IconX className="h-4 w-4" />
        </button>
      </div>
    </div>
  );
}

export function SocialSection({ social, myName, onJoinGame, onMessage, onOpenProfile }: Props) {
  const { t } = useLanguage();
  const [tab, setTab] = useState<"friends" | "incoming" | "outgoing">("friends");
  const [query, setQuery] = useState("");
  const [results, setResults] = useState<SearchResult[]>([]);
  const [searching, setSearching] = useState(false);
  const [busyUserId, setBusyUserId] = useState<number | null>(null);
  const [toast, setToast] = useState<string | null>(null);
  const toastTimer = useRef(0);

  const friendIds = useMemo(() => new Set(social.friends.map((f) => f.id)), [social.friends]);
  const outgoingIds = useMemo(() => new Set(social.outgoing.map((r) => r.id)), [social.outgoing]);
  const incomingIds = useMemo(() => new Set(social.incoming.map((r) => r.id)), [social.incoming]);

  useEffect(() => {
    if (!toast) return;
    const t = window.setTimeout(() => setToast(null), 2200);
    return () => window.clearTimeout(t);
  }, [toast]);

  useEffect(() => {
    const q = query.trim();
    if (!q) {
      setResults([]);
      setSearching(false);
      return;
    }
    setSearching(true);
    const timer = window.setTimeout(async () => {
      try {
        const found = await socialApi.search(q);
        setResults(found.filter((r) => r.name.toLowerCase() !== myName.toLowerCase()));
      } catch {
        setResults([]);
      } finally {
        setSearching(false);
      }
    }, 250);
    return () => window.clearTimeout(timer);
  }, [query, myName]);

  const flash = (msg: string) => {
    setToast(msg);
    clearTimeout(toastTimer.current);
    toastTimer.current = window.setTimeout(() => setToast(null), 2200);
  };

  const handleSend = async (userId: number) => {
    setBusyUserId(userId);
    try {
      await social.sendRequest(userId);
      flash("Заявка в друзья отправлена");
    } catch (err: any) {
      flash(err?.message ?? "Не удалось отправить заявку");
    } finally {
      setBusyUserId(null);
    }
  };

  const handleAccept = async (requestId: number) => {
    setBusyUserId(requestId);
    try {
      await social.acceptRequest(requestId);
      flash("Заявка принята");
    } catch (err: any) {
      flash(err?.message ?? "Ошибка");
    } finally {
      setBusyUserId(null);
    }
  };

  const handleDecline = async (requestId: number) => {
    setBusyUserId(requestId);
    try {
      await social.declineRequest(requestId);
      flash("Заявка отклонена");
    } catch (err: any) {
      flash(err?.message ?? "Ошибка");
    } finally {
      setBusyUserId(null);
    }
  };

  const handleCancel = async (requestId: number) => {
    setBusyUserId(requestId);
    try {
      await social.cancelRequest(requestId);
      flash("Заявка отменена");
    } catch (err: any) {
      flash(err?.message ?? "Ошибка");
    } finally {
      setBusyUserId(null);
    }
  };

  const handleRemove = async (friend: FriendEntry) => {
    try {
      await social.removeFriend(friend.id);
      flash(`${friend.name} удалён из друзей`);
    } catch (err: any) {
      flash(err?.message ?? "Ошибка");
    }
  };

  const handleJoin = (friend: FriendEntry) => {
    if (!friend.session) return;
    onJoinGame(friend.session.code, friend.session.placeTitle || "GreenBlox Place");
  };

  const handleMessage = (friend: FriendEntry) => {
    onMessage?.({ id: friend.id, name: friend.name, avatarColor: friend.avatarColor });
  };

  const handleOpenProfile = (friend: FriendEntry) => {
    onOpenProfile?.(friend);
  };

  const renderUserActions = (user: { id: number; name: string; avatarColor: string }) => {
    if (friendIds.has(user.id)) {
      return (
        <span className="rounded-full bg-[#00B06F]/15 px-3 py-1.5 text-[11px] font-bold text-[#00B06F]">
          ✓ {t("inFriends")}
        </span>
      );
    }
    if (outgoingIds.has(user.id)) {
      const req = social.outgoing.find((r) => r.id === user.id);
      return (
        <button
          type="button"
          disabled={busyUserId === user.id}
          onClick={() => req && handleCancel(req.requestId)}
          className="rounded-full bg-white/6 px-3 py-1.5 text-[11.5px] font-bold text-[#aaa] hover:bg-red-500/15 hover:text-red-300 disabled:opacity-50"
        >
          {t("cancelRequest")}
        </button>
      );
    }
    if (incomingIds.has(user.id)) {
      const req = social.incoming.find((r) => r.id === user.id);
      return (
        <div className="flex items-center gap-1.5">
          <button
            type="button"
            disabled={busyUserId === user.id}
            onClick={() => req && handleAccept(req.requestId)}
            className="flex h-8 w-8 items-center justify-center rounded-full bg-[#00B06F] text-white hover:bg-[#00A265] disabled:opacity-50"
            title={t("accept")}
          >
            <IconCheck className="h-4 w-4" />
          </button>
          <button
            type="button"
            disabled={busyUserId === user.id}
            onClick={() => req && handleDecline(req.requestId)}
            className="flex h-8 w-8 items-center justify-center rounded-full bg-white/6 text-[#999] hover:bg-red-500/20 hover:text-red-300 disabled:opacity-50"
            title={t("decline")}
          >
            <IconX className="h-4 w-4" />
          </button>
        </div>
      );
    }
    return (
      <button
        type="button"
        disabled={busyUserId === user.id}
        onClick={() => handleSend(user.id)}
        className="rounded-full bg-white/8 px-3 py-1.5 text-[11.5px] font-bold text-white hover:bg-[#00B06F] disabled:opacity-50"
      >
        <IconPlus className="mr-1 inline h-3.5 w-3.5" />
        В друзья
      </button>
    );
  };

  const tabs: { id: "friends" | "incoming" | "outgoing"; label: string; count: number }[] = [
    { id: "friends", label: t("friends"), count: social.friends.length },
    { id: "incoming", label: t("incoming"), count: social.incoming.length },
    { id: "outgoing", label: t("outgoing"), count: social.outgoing.length },
  ];

  return (
    <div className="animate-fade-up">
      <div className="flex items-start justify-between">
        <div>
          <h1 className="text-[34px] leading-[40px] font-bold text-white">{t("friends")}</h1>
          <p className="mt-[10px] text-[15px] leading-[22px] font-medium text-white/45">
            {t("friendsDescription")}
          </p>
        </div>
        <span className="rounded-full bg-[#242424] px-4 py-2 text-[13px] font-semibold text-white/55">
          {social.friends.length} {t("friendsCount")}
        </span>
      </div>

      {/* Поиск игроков */}
      <div className="mt-[46px] mb-6">
        <div className="mb-3 flex items-center gap-2 text-[16px] font-semibold tracking-[0.02em] text-white/55">
          <IconSearch className="h-4 w-4 text-[#00B06F]" />
          {t("findPlayer")}
        </div>
        <div className="relative">
          <input
            value={query}
            onChange={(e) => setQuery(e.target.value)}
            placeholder={t("searchPlayerPlaceholder")}
            className="h-[46px] w-full rounded-[12px] border border-white/8 bg-[#242424] px-4 pr-11 text-[13px] text-white placeholder:text-white/30 focus:border-[#00B06F]/70"
          />
          {searching && (
            <span className="absolute right-4 top-1/2 h-4 w-4 -translate-y-1/2 animate-spin rounded-full border-2 border-[#00B06F] border-t-transparent" />
          )}
        </div>
        {results.length > 0 && (
          <div className="mt-3 space-y-1.5">
            {results.map((user) => {
              // Живой статус/сессия: предпочитаем свежий список друзей (пулл 5с),
              // fallback на то, что вернул поиск.
              const liveFriend = social.friends.find((f) => f.id === user.id);
              const liveStatus = liveFriend?.status ?? user.status ?? "offline";
              return (
              <div key={user.id} className="flex items-center justify-between rounded-[16px] bg-white/4 px-3 py-2">
                <div className="flex min-w-0 items-center gap-3">
                  <Avatar
                    name={user.name}
                    color={user.avatarColor}
                    size="sm"
                    showOnline
                    online={liveStatus !== "offline"}
                    status={liveStatus}
                  />
                  <div className="min-w-0">
                    <div className="truncate text-[13px] font-bold text-white">{user.name}</div>
                    <div className="text-[11px] text-[#888]">{t("player")}</div>
                  </div>
                </div>
                  <div className="flex shrink-0 items-center gap-1.5">
                    {renderUserActions(user)}
                  </div>
                </div>
              );
            })}
          </div>
        )}
        {query.trim() && !searching && results.length === 0 && (
          <div className="mt-3 rounded-[16px] bg-white/3 px-3 py-4 text-center text-[12.5px] text-[#888]">
            {t("noSearchResults")}: «{query.trim()}»
          </div>
        )}
      </div>

      {/* Вкладки */}
      <div className="mb-6 flex gap-2 border-b border-white/8 pb-3">
        {tabs.map((t) => (
          <button
            key={t.id}
            type="button"
            onClick={() => setTab(t.id)}
            className={`flex items-center gap-1.5 rounded-full px-4 py-2 text-[12.5px] font-bold transition-all ${
              tab === t.id
                ? "bg-[#00B06F] text-white"
                : "bg-transparent text-white/45 hover:bg-[#242424] hover:text-white"
            }`}
          >
            {t.label}
            {t.count > 0 && (
              <span
                className={`rounded-full px-1.5 py-0.5 text-[10px] font-black ${
                  tab === t.id ? "bg-white/20 text-white" : "bg-[#00B06F]/20 text-[#00B06F]"
                }`}
              >
                {t.count}
              </span>
            )}
          </button>
        ))}
      </div>

      {social.error && (
        <div className="mb-3 rounded-[16px] border border-red-500/30 bg-red-500/10 px-4 py-2.5 text-[12.5px] font-bold text-red-300">
          {social.error} — убедись, что сервер GreenBlox Studio запущен на :3001
        </div>
      )}

      {tab === "friends" && (
        <div>
          {social.loading ? (
            <div className="rounded-[24px] border border-dashed border-white/10 bg-[#141414] py-16 text-center text-[13px] text-[#888]">
              {t("loadingFriends")}
            </div>
          ) : social.friends.length === 0 ? (
            <div className="rounded-[24px] border border-dashed border-white/10 bg-[#141414] py-16 text-center">
              <div className="mx-auto mb-3 flex h-14 w-14 items-center justify-center rounded-full bg-white/5 text-[#00B06F]">
                <IconUsers className="h-7 w-7" />
              </div>
              <div className="text-[15px] font-bold">{t("noFriends")}</div>
              <p className="mx-auto mt-1 max-w-xs text-[13px] text-[#888]">
                {t("noFriendsDescription")}
              </p>
            </div>
          ) : (
            <div className="grid gap-5 md:grid-cols-2 xl:grid-cols-3">
              {social.friends.map((friend) => (
                <FriendRowCard
                  key={friend.id}
                  friend={friend}
                  onJoin={handleJoin}
                  onMessage={onMessage ? handleMessage : undefined}
                  onOpenProfile={onOpenProfile ? handleOpenProfile : undefined}
                  onRemove={handleRemove}
                />
              ))}
            </div>
          )}
        </div>
      )}

      {tab === "incoming" && (
        <div>
          {social.incoming.length === 0 ? (
            <div className="rounded-[24px] border border-dashed border-white/10 bg-[#141414] py-16 text-center text-[13px] text-[#888]">
              {t("incomingEmpty")}
            </div>
          ) : (
            <div className="grid gap-5 md:grid-cols-2 xl:grid-cols-3">
              {social.incoming.map((req) => (
                <div key={req.requestId} className="flex items-center justify-between rounded-[18px] border border-white/8 bg-[#242424] px-5 py-4">
                  <div className="flex min-w-0 items-center gap-3">
                    <Avatar name={req.name} color={req.avatarColor} size="md" />
                    <div className="min-w-0">
                      <div className="truncate text-[14px] font-bold text-white">{req.name}</div>
                      <div className="text-[11.5px] text-[#00B06F]">{t("wantsToBeFriends")}</div>
                    </div>
                  </div>
                  <div className="flex shrink-0 items-center gap-1.5">
                    <button
                      type="button"
                      disabled={busyUserId === req.requestId}
                      onClick={() => handleAccept(req.requestId)}
                      className="rounded-[12px] bg-[#00B06F] px-3.5 py-1.5 text-[12px] font-extrabold text-white hover:bg-[#00A265] disabled:opacity-50"
                    >
                      {t("accept")}
                    </button>
                    <button
                      type="button"
                      disabled={busyUserId === req.requestId}
                      onClick={() => handleDecline(req.requestId)}
                      className="rounded-full bg-white/6 px-3 py-1.5 text-[12px] font-bold text-[#aaa] hover:bg-red-500/15 hover:text-red-300 disabled:opacity-50"
                    >
                      {t("decline")}
                    </button>
                  </div>
                </div>
              ))}
            </div>
          )}
        </div>
      )}

      {tab === "outgoing" && (
        <div>
          {social.outgoing.length === 0 ? (
            <div className="rounded-[24px] border border-dashed border-white/10 bg-[#141414] py-16 text-center text-[13px] text-[#888]">
              {t("outgoingEmpty")}
            </div>
          ) : (
            <div className="grid gap-5 md:grid-cols-2 xl:grid-cols-3">
              {social.outgoing.map((req) => (
                <div key={req.requestId} className="flex items-center justify-between rounded-[18px] border border-white/8 bg-[#242424] px-5 py-4">
                  <div className="flex min-w-0 items-center gap-3">
                    <Avatar name={req.name} color={req.avatarColor} size="md" />
                    <div className="min-w-0">
                      <div className="truncate text-[14px] font-bold text-white">{req.name}</div>
                      <div className="text-[11.5px] text-[#888]">ждёт ответа</div>
                    </div>
                  </div>
                  <button
                    type="button"
                    disabled={busyUserId === req.requestId}
                    onClick={() => handleCancel(req.requestId)}
                    className="rounded-full bg-white/6 px-3 py-1.5 text-[12px] font-bold text-[#aaa] hover:bg-red-500/15 hover:text-red-300 disabled:opacity-50"
                  >
                    {t("cancelRequest")}
                  </button>
                </div>
              ))}
            </div>
          )}
        </div>
      )}

      {toast && (
        <div className="fixed bottom-20 left-1/2 z-50 -translate-x-1/2 rounded-full border border-[#00B06F]/40 bg-[#181818] px-4 py-2 text-[13px] font-bold md:bottom-6">
          {toast}
        </div>
      )}
    </div>
  );
}
