// «Игроки» tab — roster of the live session, rebuilt from the mockup
// (`Игровое меню (Esc).html` → .p / .av / .pn / .ib).
// Own row: outline only, no action buttons. Other rows: add-friend (+) and
// report (flag). Icons are SVG (MenuIcons) — never emoji.

import { useState, type FormEvent } from "react";
import { MiniAvatar } from "../MiniAvatar";
import { IconCoin, IconFlag as IconFlagStroke, IconSkull } from "../MenuIcons";
import { EmptyState, SectionTitle, SelectPill } from "./controls";
import { IconCheck, IconFlag, IconPlus } from "./icons";
import PremiumBadge from "../premium/PremiumBadge";
import type { MenuPlayer } from "./types";
import { useGameText } from "../../i18n/game";
import { socialApi, type FriendEntry } from "../../social/api";
import { createGameInviteMessage } from "../../social/gameInvite";

/** Player stats line: coins · deaths · stage. */
function PlayerStats({ player }: { player: MenuPlayer }) {
  return (
    <div className="flex items-center gap-2 text-[13px] font-bold text-[#9da3ab]">
      <span className="flex items-center gap-1">
        <IconCoin className="h-3.5 w-3.5 text-yellow-300" />
        {player.coins ?? 0}
      </span>
      <span className="text-white/15">·</span>
      <span className="flex items-center gap-1">
        <IconSkull className="h-3.5 w-3.5 text-rose-300" />
        {player.deaths ?? 0}
      </span>
      {typeof player.stage === "number" && player.stage > 0 && (
        <>
          <span className="text-white/15">·</span>
          <span className="flex items-center gap-1">
            <IconFlagStroke className="h-3.5 w-3.5 text-emerald-300" />
            {player.stage}
          </span>
        </>
      )}
    </div>
  );
}

/** Row action buttons: add friend (turns into a green check) and report. */
function PlayerActions({
  player,
  added,
  onAddFriend,
  onReport,
}: {
  player: MenuPlayer;
  added: boolean;
  onAddFriend: (userId: number) => void;
  onReport: (userId: number) => void;
}) {
  const text = useGameText();
  const buttonClass =
    "flex h-9 w-9 cursor-pointer items-center justify-center rounded-[10px] transition-colors";
  return (
    <div className="flex shrink-0 items-center gap-2">
      <button
        type="button"
        disabled={added}
        onClick={() => onAddFriend(player.userId)}
        title={added ? text("requestSent") : text("addFriend")}
        aria-label={added ? text("requestSent") : text("addFriend")}
        className={`${buttonClass} ${
          added ? "bg-[#00b06f] text-white" : "bg-white/10 text-white hover:bg-white/20"
        }`}
      >
        {added ? <IconCheck className="h-4 w-4" /> : <IconPlus className="h-4 w-4" />}
      </button>
      <button
        type="button"
        onClick={() => onReport(player.userId)}
        title={text("reportPlayer")}
        aria-label={text("reportPlayer")}
        className={`${buttonClass} bg-white/10 text-white hover:bg-white/20`}
      >
        <IconFlag className="h-4 w-4" />
      </button>
    </div>
  );
}

export function PlayersTab({
  players,
  maxPlayers,
  joinCode,
  title,
  gameImage,
  myUserId,
  onAddFriend,
  onReport,
}: {
  players: MenuPlayer[];
  maxPlayers?: number;
  joinCode?: string;
  title: string;
  gameImage?: string;
  myUserId: number | null;
  onAddFriend: (userId: number) => void;
  onReport: (userId: number, report: { reason: string; details: string }) => Promise<boolean>;
}) {
  const text = useGameText();
  // Friend requests are fire-and-forget: the server has no "pending" flag on the
  // roster, so a local set keeps a second click from sending a duplicate and
  // flips the ＋ into the mockup's green ✓.
  const [sentRequests, setSentRequests] = useState<Set<number>>(new Set());
  const [reportTarget, setReportTarget] = useState<MenuPlayer | null>(null);
  const [reportReason, setReportReason] = useState("");
  const [reportDetails, setReportDetails] = useState("");
  const [reportBusy, setReportBusy] = useState(false);
  const [inviteStatus, setInviteStatus] = useState("");
  const [inviteOpen, setInviteOpen] = useState(false);
  const [inviteFriends, setInviteFriends] = useState<FriendEntry[]>([]);
  const [inviteLoading, setInviteLoading] = useState(false);
  const [inviteQuery, setInviteQuery] = useState("");
  const [sendingInviteTo, setSendingInviteTo] = useState<number | null>(null);
  const [sentInviteIds, setSentInviteIds] = useState<Set<number>>(new Set());
  const [inviteFeedback, setInviteFeedback] = useState<{
    message: string;
    tone: "success" | "error";
  } | null>(null);
  const reportReasonOptions = [
    "",
    text("reportReasonSpam"),
    text("reportReasonAbuse"),
    text("reportReasonCheats"),
    text("reportReasonOther"),
  ];
  const reportReasonLabels: Record<string, string> = {
    "": text("reportChooseReason"),
    [text("reportReasonSpam")]: text("reportReasonSpam"),
    [text("reportReasonAbuse")]: text("reportReasonAbuse"),
    [text("reportReasonCheats")]: text("reportReasonCheats"),
    [text("reportReasonOther")]: text("reportReasonOther"),
  };

  const copyInviteCode = async () => {
    if (!joinCode) {
      setInviteStatus(text("inviteUnavailable"));
      return;
    }
    if (!navigator.clipboard?.writeText) {
      setInviteStatus(text("inviteCopyFailed"));
      return;
    }
    try {
      await navigator.clipboard.writeText(joinCode);
      setInviteStatus(text("inviteCopied"));
    } catch {
      setInviteStatus(text("inviteCopyFailed"));
    }
  };

  const loadInviteFriends = async () => {
    setInviteFeedback(null);
    setInviteLoading(true);
    try {
      const response = await socialApi.getFriends();
      setInviteFriends(response.friends);
    } catch (error) {
      setInviteFeedback({
        message: error instanceof Error ? error.message : text("inviteSendFailed"),
        tone: "error",
      });
    } finally {
      setInviteLoading(false);
    }
  };

  const openInviteDialog = () => {
    setInviteOpen(true);
    setInviteQuery("");
    setSentInviteIds(new Set());
    setInviteFeedback(null);
    void loadInviteFriends();
  };

  const sendGameInvite = async (friend: FriendEntry) => {
    if (!joinCode || sendingInviteTo !== null) return;
    setSendingInviteTo(friend.id);
    setInviteFeedback(null);
    try {
      await socialApi.sendChatMessage(
        friend.id,
        createGameInviteMessage({ code: joinCode, title, image: gameImage }),
      );
      setSentInviteIds((current) => new Set(current).add(friend.id));
      setInviteFeedback({
        message: text("inviteSentNotice", { name: friend.name }),
        tone: "success",
      });
    } catch (error) {
      setInviteFeedback({
        message: error instanceof Error ? error.message : text("inviteSendFailed"),
        tone: "error",
      });
    } finally {
      setSendingInviteTo(null);
    }
  };

  const addFriend = (userId: number) => {
    setSentRequests((prev) => {
      if (prev.has(userId)) return prev;
      const next = new Set(prev);
      next.add(userId);
      return next;
    });
    onAddFriend(userId);
  };

  const openReport = (userId: number) => {
    const target = players.find((player) => player.userId === userId);
    if (!target) return;
    setReportTarget(target);
    setReportReason("");
    setReportDetails("");
  };

  const submitReport = async (event: FormEvent<HTMLFormElement>) => {
    event.preventDefault();
    if (!reportTarget || !reportReason || reportBusy) return;
    setReportBusy(true);
    try {
      if (await onReport(reportTarget.userId, { reason: reportReason, details: reportDetails.trim() })) {
        setReportTarget(null);
      }
    } finally {
      setReportBusy(false);
    }
  };

  return (
    <div>
      <SectionTitle>
        {text("serverPlayers", { count: players.length, max: maxPlayers ?? 12 })}
      </SectionTitle>

      <button
        type="button"
        disabled={!joinCode}
        onClick={openInviteDialog}
        aria-label={text("inviteFriends")}
        className="mb-4 flex min-h-[52px] w-full items-center gap-3 rounded-[10px] bg-[#28343c] px-3.5 text-left text-[14px] font-medium text-white transition-colors hover:bg-[#32414a] disabled:cursor-not-allowed disabled:opacity-55"
      >
        <IconPlus className="h-5 w-5 shrink-0" />
        <span className="min-w-0 flex-1 truncate">
          <span className="block truncate">{text("inviteFriends")}</span>
          {!joinCode && <span className="block text-[11px] font-normal text-[#9fabb3]">{text("inviteUnavailable")}</span>}
        </span>
        {joinCode && <span className="font-mono text-[12px] text-[#9fabb3]">{joinCode}</span>}
      </button>
      {inviteStatus && !inviteOpen && (
        <p role="status" aria-live="polite" className="-mt-2 mb-4 text-[12px] text-[#9fabb3]">
          {inviteStatus}
        </p>
      )}

      {players.length === 0 && <EmptyState>{text("aloneInPlace")}</EmptyState>}

      {players.map((player) => {
        const isMe = player.isMe ?? player.userId === myUserId;
        return (
          <div
            key={player.userId}
            className="mb-4 flex min-h-[62px] items-center gap-3 rounded-[10px] bg-[#28343c] px-3.5 py-2"
          >
            <span
              className={`shrink-0 rounded-full ${
                isMe ? "outline outline-2 outline-white/35" : ""
              }`}
            >
              <MiniAvatar name={player.name} color={player.avatarColor} size={44} />
            </span>
            <div className="min-w-0 flex-1">
              <div className="flex items-center gap-1.5">
                <b className="truncate text-[15px] font-extrabold text-[#f4f5f7]">
                  {player.name}
                </b>
                {player.premium && (
                  <span className="shrink-0" title="GreenBlox Premium">
                    <PremiumBadge gold size={14} title="Premium" />
                  </span>
                )}
                {isMe && (
                  <span className="shrink-0 rounded-full bg-sky-500/25 px-1.5 text-[9px] font-black text-sky-300">
                    {text("you")}
                  </span>
                )}
                {player.isHost && (
                  <span className="shrink-0 rounded-full bg-amber-500/25 px-1.5 text-[9px] font-black text-amber-300">
                    {text("host")}
                  </span>
                )}
              </div>
              <PlayerStats player={player} />
            </div>

            {!isMe && (
              <PlayerActions
                player={player}
                added={sentRequests.has(player.userId)}
                onAddFriend={addFriend}
                onReport={openReport}
              />
            )}
          </div>
        );
      })}
      {inviteOpen && (
        <div
          className="fixed inset-0 z-[90] flex items-center justify-center bg-black/70 p-4 backdrop-blur-sm"
          onMouseDown={(event) => {
            if (event.target === event.currentTarget) setInviteOpen(false);
          }}
        >
          <section
            role="dialog"
            aria-modal="true"
            aria-labelledby="game-invite-dialog-title"
            onKeyDownCapture={(event) => {
              if (event.key === "Escape") {
                event.preventDefault();
                event.stopPropagation();
                setInviteOpen(false);
              }
            }}
            className="w-full max-w-[460px] overflow-hidden rounded-2xl border border-white/10 bg-[#151d22] text-white shadow-2xl"
          >
            <header className="flex items-start justify-between gap-4 border-b border-white/8 px-5 py-4">
              <div className="flex min-w-0 items-center gap-3">
                <span className="grid h-11 w-11 shrink-0 place-items-center rounded-xl bg-[#00b06f]/15 text-[#45d69a]">
                  <svg viewBox="0 0 24 24" className="h-5 w-5" fill="none" stroke="currentColor" strokeWidth="1.8" strokeLinecap="round" strokeLinejoin="round" aria-hidden="true">
                    <path d="M12 5v14M5 12h14" />
                  </svg>
                </span>
                <div className="min-w-0">
                  <h2 id="game-invite-dialog-title" className="truncate text-[17px] font-extrabold">
                    {text("inviteDialogTitle")}
                  </h2>
                  <p className="mt-1 text-[12px] leading-5 text-white/55">
                    {text("inviteDialogDescription", { title })}
                  </p>
                </div>
              </div>
              <button
                type="button"
                onClick={() => setInviteOpen(false)}
                aria-label={text("inviteClose")}
                className="grid h-8 w-8 shrink-0 place-items-center rounded-lg text-white/50 transition hover:bg-white/10 hover:text-white"
              >
                <svg viewBox="0 0 16 16" className="h-4 w-4" fill="none" stroke="currentColor" strokeWidth="1.8" strokeLinecap="round" aria-hidden="true">
                  <path d="m3 3 10 10M13 3 3 13" />
                </svg>
              </button>
            </header>

            <div className="px-5 pb-5 pt-4">
              <div className="mb-3 flex gap-2">
                <input
                  type="search"
                  autoFocus
                  value={inviteQuery}
                  onChange={(event) => setInviteQuery(event.target.value)}
                  placeholder={text("inviteSearchPlaceholder")}
                  aria-label={text("inviteSearchPlaceholder")}
                  className="h-10 min-w-0 flex-1 rounded-xl border border-white/10 bg-[#0f1519] px-3 text-[13px] text-white outline-none placeholder:text-white/35 focus:border-[#00b06f]/60"
                />
                <button
                  type="button"
                  onClick={() => void copyInviteCode()}
                  className="h-10 shrink-0 rounded-xl bg-white/8 px-3 text-[11px] font-bold text-white/75 transition hover:bg-white/12"
                  title={text("inviteCopyCode")}
                >
                  {text("inviteCopyCode")}
                </button>
              </div>

              {inviteStatus && (
                <p role="status" aria-live="polite" className="mb-3 text-[12px] text-white/55">
                  {inviteStatus}
                </p>
              )}
              {inviteFeedback && (
                <p
                  role={inviteFeedback.tone === "error" ? "alert" : "status"}
                  aria-live="polite"
                  className={`mb-3 rounded-lg px-3 py-2 text-[12px] ${
                    inviteFeedback.tone === "error"
                      ? "bg-red-500/10 text-red-200"
                      : "bg-[#00b06f]/10 text-[#8ce2bd]"
                  }`}
                >
                  {inviteFeedback.message}
                </p>
              )}

              <div className="gb-scroll max-h-[340px] space-y-1 overflow-y-auto">
                {inviteLoading ? (
                  <div role="status" className="flex items-center justify-center gap-2 py-10 text-[13px] text-white/55">
                    <span className="h-4 w-4 animate-spin rounded-full border-2 border-white/20 border-t-[#00b06f]" />
                    {text("inviteLoading")}
                  </div>
                ) : inviteFriends.length === 0 ? (
                  <p className="py-10 text-center text-[13px] text-white/45">{text("inviteNoFriends")}</p>
                ) : (
                  inviteFriends
                    .filter((friend) => friend.name.toLocaleLowerCase().includes(inviteQuery.trim().toLocaleLowerCase()))
                    .map((friend) => {
                      const alreadyInSession = friend.session?.code === joinCode;
                      const friendStatus = alreadyInSession
                        ? text("inviteAlreadyInGame")
                        : friend.status === "in_game"
                          ? text("inviteInGame", { title: friend.session?.placeTitle || "GreenBlox" })
                          : friend.status === "offline"
                            ? text("inviteOffline")
                            : text("inviteOnline");
                      const wasSent = sentInviteIds.has(friend.id);
                      const isSending = sendingInviteTo === friend.id;
                      return (
                        <div
                          key={friend.id}
                          className="flex items-center gap-3 rounded-xl px-2.5 py-2 transition hover:bg-white/[0.04]"
                        >
                          <MiniAvatar name={friend.name} color={friend.avatarColor} size={40} />
                          <div className="min-w-0 flex-1">
                            <p className="truncate text-[13px] font-bold text-white/90">{friend.name}</p>
                            <p className="mt-0.5 flex items-center gap-1.5 truncate text-[11px] text-white/45">
                              <span className={`h-1.5 w-1.5 shrink-0 rounded-full ${
                                friend.status === "offline" ? "bg-white/25" : "bg-[#00b06f]"
                              }`} />
                              {friendStatus}
                            </p>
                          </div>
                          <button
                            type="button"
                            data-invite-friend-id={friend.id}
                            disabled={alreadyInSession || wasSent || sendingInviteTo !== null}
                            onClick={() => void sendGameInvite(friend)}
                            className={`min-w-[94px] shrink-0 rounded-lg px-3 py-2 text-[11px] font-extrabold transition ${
                              wasSent
                                ? "bg-[#00b06f]/15 text-[#8ce2bd]"
                                : "bg-[#00b06f] text-white hover:bg-[#00a265] disabled:cursor-not-allowed disabled:bg-white/8 disabled:text-white/40"
                            }`}
                          >
                            {isSending
                              ? text("inviteSending")
                              : wasSent
                                ? text("inviteSent")
                                : text("inviteSend")}
                          </button>
                        </div>
                      );
                    })
                )}
                {!inviteLoading && inviteFriends.length > 0 &&
                  !inviteFriends.some((friend) =>
                    friend.name.toLocaleLowerCase().includes(inviteQuery.trim().toLocaleLowerCase()),
                  ) && (
                    <p className="py-8 text-center text-[13px] text-white/45">
                      {text("inviteNoSearchResults")}
                    </p>
                  )}
              </div>
            </div>
          </section>
        </div>
      )}
      {reportTarget && (
        <div
          className="fixed inset-0 z-[80] flex items-center justify-center bg-black/70 p-4 backdrop-blur-sm"
          onMouseDown={(event) => {
            if (event.target === event.currentTarget && !reportBusy) setReportTarget(null);
          }}
        >
          <form
            role="dialog"
            aria-modal="true"
            aria-labelledby="player-report-title"
            onSubmit={submitReport}
            className="w-full max-w-md rounded-2xl border border-white/10 bg-[#181a1d] p-5 shadow-2xl"
          >
            <h2 id="player-report-title" className="text-lg font-extrabold text-white">
              {text("reportDialogTitle")}
            </h2>
            <p className="mt-2 text-sm leading-5 text-white/55">
              {text("reportDialogDescription")}
            </p>
            <p className="mt-3 text-sm text-white/80">{reportTarget.name}</p>
            <label className="mt-4 block text-xs font-bold text-white/65" htmlFor="report-reason">
              {text("reportReason")}
            </label>
            <div className="mt-1">
              <SelectPill
                id="report-reason"
                required
                autoFocus
                value={reportReason}
                options={reportReasonOptions}
                labels={reportReasonLabels}
                onChange={setReportReason}
                title={text("reportReason")}
                variant="field"
              />
            </div>
            <label className="mt-3 block text-xs font-bold text-white/65" htmlFor="report-details">
              {text("reportDetails")}
            </label>
            <textarea
              id="report-details"
              maxLength={850}
              rows={3}
              value={reportDetails}
              onChange={(event) => setReportDetails(event.target.value)}
              placeholder={text("reportDetailsPlaceholder")}
              className="mt-1 w-full resize-y rounded-lg border border-white/10 bg-[#101113] px-3 py-2 text-sm text-white placeholder:text-white/30"
            />
            <div className="mt-4 flex justify-end gap-2">
              <button
                type="button"
                disabled={reportBusy}
                onClick={() => setReportTarget(null)}
                className="rounded-full bg-white/8 px-4 py-2 text-sm font-bold text-white/70 hover:bg-white/12 disabled:opacity-50"
              >
                {text("reportCancel")}
              </button>
              <button
                type="submit"
                disabled={reportBusy || !reportReason}
                className="rounded-full bg-red-500 px-4 py-2 text-sm font-extrabold text-white hover:bg-red-400 disabled:opacity-50"
              >
                {reportBusy ? text("reportSubmitting") : text("reportSubmit")}
              </button>
            </div>
          </form>
        </div>
      )}
    </div>
  );
}
