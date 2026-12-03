import { type FormEvent, useEffect, useRef, useState } from "react";
import type { ChatState } from "../social/useChat";
import { parseGameInviteMessage } from "../social/gameInvite";
import { Avatar } from "./Avatar";
import { useLanguage } from "../i18n";
import { useGameText } from "../i18n/game";

type Props = {
  chat: ChatState;
  myUserId: number | null;
  onClose: () => void;
  onJoinByCode?: (code: string, placeTitle: string) => void;
  onOpenFriendProfile?: (peerId: number) => void;
};

function bubbleTime(iso: string): string {
  try {
    return new Date(iso).toLocaleTimeString("ru-RU", { hour: "2-digit", minute: "2-digit" });
  } catch {
    return "";
  }
}

function GameInviteCard({
  invitation,
  inviterName,
  mine,
  onJoin,
  joinEnabled,
}: {
  invitation: NonNullable<ReturnType<typeof parseGameInviteMessage>>;
  inviterName: string;
  mine: boolean;
  onJoin: () => void;
  joinEnabled: boolean;
}) {
  const text = useGameText();
  const [imageFailed, setImageFailed] = useState(false);
  return (
    <article className="w-full max-w-[280px] overflow-hidden rounded-[14px] border border-white/10 bg-[#1d272d] shadow-[0_8px_24px_rgba(0,0,0,0.28)]">
      <div className="relative h-[118px] overflow-hidden bg-gradient-to-br from-[#135f46] via-[#18352f] to-[#10171b]">
        {invitation.image && !imageFailed ? (
          <img
            src={invitation.image}
            alt=""
            loading="lazy"
            onError={() => setImageFailed(true)}
            className="h-full w-full object-cover"
          />
        ) : (
          <div className="flex h-full flex-col items-center justify-center gap-2 text-[#a2f1ce]/75">
            <svg viewBox="0 0 24 24" className="h-8 w-8" fill="none" stroke="currentColor" strokeWidth="1.5" strokeLinecap="round" strokeLinejoin="round" aria-hidden="true">
              <path d="M6 9h12a3 3 0 0 1 2.8 4.1l-1.1 2.8a2 2 0 0 1-3.3.7l-1.7-1.6h-5.4l-1.7 1.6a2 2 0 0 1-3.3-.7l-1.1-2.8A3 3 0 0 1 6 9Z" />
              <path d="M8 11v4m-2-2h4m6-1h.01M18 14h.01" />
            </svg>
            <span className="text-[9px] font-black tracking-[0.2em]">GREENBLOX</span>
          </div>
        )}
        <div className="absolute inset-x-0 bottom-0 h-12 bg-gradient-to-t from-black/60 to-transparent" />
        <span className="absolute bottom-2 left-3 rounded-full border border-white/20 bg-black/35 px-2 py-1 text-[9px] font-extrabold uppercase tracking-[0.12em] text-white/85 backdrop-blur-sm">
          GreenBlox
        </span>
      </div>
      <div className="p-3">
        <p className="text-[11px] font-medium text-white/55">
          {text(mine ? "inviteCardSent" : "inviteCardMessage", { name: inviterName })}
        </p>
        <h3 className="mt-1 truncate text-[14px] font-extrabold text-white">{invitation.title}</h3>
        {mine ? (
          <p className="mt-3 rounded-lg bg-[#00b06f]/10 px-3 py-2 text-center text-[11px] font-bold text-[#8ce2bd]">
            {text("inviteSent")}
          </p>
        ) : (
          <button
            type="button"
            disabled={!joinEnabled}
            onClick={onJoin}
            className="mt-3 h-9 w-full rounded-lg bg-[#00b06f] text-[12px] font-extrabold text-white transition hover:bg-[#00a265] disabled:cursor-not-allowed disabled:bg-white/10 disabled:text-white/40"
          >
            {text("inviteJoinGame")}
          </button>
        )}
      </div>
    </article>
  );
}

export default function OnlineChat({ chat, myUserId, onClose, onJoinByCode }: Props) {
  const { t } = useLanguage();
  const gameText = useGameText();
  const [draft, setDraft] = useState("");
  const scrollRef = useRef<HTMLDivElement>(null);
  // Length from the PREVIOUS render, so auto-scroll fires only when the list
  // actually grew. A per-render variable would always equal the current length
  // inside the effect, and the scroll would never happen.
  const prevMessagesLenRef = useRef(0);

  useEffect(() => {
    const el = scrollRef.current;
    if (!el) return;
    const prev = prevMessagesLenRef.current;
    prevMessagesLenRef.current = chat.messages.length;
    if (chat.messages.length !== prev) {
      el.scrollTop = el.scrollHeight;
    }
  }, [chat.messages.length]);

  const send = async (e: FormEvent) => {
    e.preventDefault();
    const text = draft.trim();
    if (!text || chat.activePeerId === null) return;
    try {
      await chat.sendMessage(text);
      setDraft("");
    } catch {
      // Error is exposed in the chat banner below.
    }
  };

  return (
    <aside className="gb-flyout animate-scale-in absolute right-5 bottom-5 z-30 flex h-[460px] w-[360px] max-h-[calc(100vh-96px)] max-w-[calc(100vw-24px)] flex-col overflow-hidden rounded-[16px] border border-white/10 bg-[#181818] shadow-[0_24px_70px_rgba(0,0,0,0.55)]">
      <div className="flex h-[50px] shrink-0 items-center gap-2 border-b border-white/6 px-[14px]">
        {chat.activePeerId !== null && (
          <button
            type="button"
            onClick={chat.closeThread}
            className="flex h-[30px] w-[30px] items-center justify-center rounded-[8px] text-white/60 transition hover:bg-white/8 hover:text-white"
            aria-label={t("backToMessages")}
          >
            <svg className="h-4 w-4" viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth="2" strokeLinecap="round">
              <path d="m15 18-6-6 6-6" />
            </svg>
          </button>
        )}
        {chat.activePeerId !== null && <Avatar name={chat.activeName} color={chat.activeColor} size="xs" />}
        <span className="min-w-0 flex-1 truncate text-[14px] font-semibold text-white/90">
          {chat.activePeerId !== null ? chat.activeName : t("messages")}
        </span>
        {chat.activePeerId !== null && (
          <button
            type="button"
            title={t("clear")}
            onClick={() => chat.deleteThread(chat.activePeerId!).catch(() => {})}
            className="rounded-[8px] px-2 py-1 text-[10px] font-semibold text-white/35 transition hover:bg-red-500/15 hover:text-red-300"
          >
            {t("clear")}
          </button>
        )}
        <button type="button" onClick={onClose} className="flex h-[30px] w-[30px] items-center justify-center rounded-[8px] text-white/55 transition hover:bg-white/8 hover:text-white" aria-label={t("closeMessages")}>
          <svg viewBox="0 0 12 12" width={11} height={11} fill="none">
            <path d="M1.5 1.5L10.5 10.5M10.5 1.5L1.5 10.5" stroke="currentColor" strokeWidth={1.6} strokeLinecap="round" />
          </svg>
        </button>
      </div>

      {chat.activePeerId === null ? (
        <div className="gb-scroll flex-1 overflow-y-auto py-1.5">
          {chat.threads.length === 0 && (
            <div className="px-4 py-12 text-center text-[12px] text-white/35">
              {t("messagesEmpty")}
            </div>
          )}
          {chat.threads.map((thread) => (
            <button
              key={thread.peerId}
              type="button"
              onClick={() => chat.openThread(thread.peerId, thread.name, thread.avatarColor).catch(() => {})}
              className="flex w-full items-center gap-3 px-3 py-2.5 text-left transition hover:bg-white/5"
            >
              <Avatar name={thread.name} color={thread.avatarColor} size="sm" />
              <span className="min-w-0 flex-1">
                <span className="flex items-center justify-between gap-2">
                  <span className="block truncate text-[13px] font-semibold text-white/85">{thread.name}</span>
                  {thread.unread > 0 && <span className="flex h-4 min-w-4 items-center justify-center rounded-full bg-[#00B06F] px-1 text-[9px] font-black text-white">{thread.unread}</span>}
                </span>
                <span className="block truncate text-[12px] font-medium text-white/45">
                  {parseGameInviteMessage(thread.lastMessage)
                    ? gameText("inviteThreadPreview", {
                        title: parseGameInviteMessage(thread.lastMessage)!.title,
                      })
                    : thread.lastMessage || "Нет сообщений"}
                </span>
              </span>
            </button>
          ))}
        </div>
      ) : (
        <>
          <div ref={scrollRef} className="gb-scroll flex flex-1 flex-col gap-2 overflow-y-auto px-3 py-3">
            {chat.messages.length === 0 && <div className="pt-16 text-center text-[12px] text-white/35">{t("startDialog")} {chat.activeName}</div>}
            {chat.messages.map((message) => {
              const mine = message.fromId === myUserId;
              const invitation = parseGameInviteMessage(message.text);
              return (
                <div key={message.id} className={`flex flex-col ${mine ? "items-end" : "items-start"}`}>
                  {invitation ? (
                    <GameInviteCard
                      invitation={invitation}
                      inviterName={chat.activeName}
                      mine={mine}
                      joinEnabled={Boolean(onJoinByCode)}
                      onJoin={() => {
                        onJoinByCode?.(invitation.code, invitation.title);
                        onClose();
                      }}
                    />
                  ) : (
                    <div className={`max-w-[82%] rounded-[12px] px-3 py-2 text-[13px] leading-[18px] font-medium ${mine ? "rounded-br-[4px] border border-[rgba(0,176,111,0.35)] bg-[rgba(0,176,111,0.14)] text-white/90" : "rounded-bl-[4px] border border-white/6 bg-[#242424] text-white/85"}`}>
                      {message.text}
                    </div>
                  )}
                  <span className="mt-[3px] px-[2px] text-[10px] font-medium text-white/30">{bubbleTime(message.createdAt)}</span>
                </div>
              );
            })}
          </div>
          {chat.error && (
            <div className="mx-3 mb-2 rounded-[10px] border border-red-500/20 bg-red-500/10 px-3 py-2 text-[11px] font-semibold text-red-200">
              {chat.error}
            </div>
          )}
          <form className="flex shrink-0 items-center gap-2 border-t border-white/6 p-2.5" onSubmit={send}>
            <input
              value={draft}
              onChange={(e) => setDraft(e.target.value)}
              placeholder={t("writeMessage")}
              className="h-[38px] min-w-0 flex-1 rounded-[12px] border border-white/10 bg-[#1F1F1F] px-3 text-[13px] font-medium text-white outline-none placeholder:text-white/35 focus:border-white/25"
            />
            <button type="submit" disabled={!draft.trim()} className="flex h-[38px] w-[38px] shrink-0 items-center justify-center rounded-[12px] bg-[#00B06F] text-white transition hover:bg-[#00A265] disabled:bg-[#242424] disabled:opacity-60" title={t("send")}>
              <svg className="h-4 w-4" viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth="2.5" strokeLinecap="round" strokeLinejoin="round">
                <path d="M22 2 11 13" />
                <path d="M22 2 15 22l-4-9-9-4 20-7z" />
              </svg>
            </button>
          </form>
        </>
      )}
    </aside>
  );
}
