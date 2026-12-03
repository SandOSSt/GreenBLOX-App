// Compact, translucent in-game chat overlay, opened independently of the menu.

import { useEffect, useRef, type FormEvent } from "react";
import type { SessionChatMessage } from "../social/api";
import { IconSend } from "./MenuIcons";
import { useGameText } from "../i18n/game";

const NAME_COLORS = ["#ff5b5b", "#ffb84d", "#5bff9d", "#5bb8ff", "#c05bff", "#ff5bd8", "#9dff5b"];

function nameColor(name: string) {
  let h = 0;
  for (let i = 0; i < name.length; i++) h = (h * 31 + name.charCodeAt(i)) >>> 0;
  return NAME_COLORS[h % NAME_COLORS.length];
}

function MoreDots({ className = "h-5 w-5" }: { className?: string }) {
  return (
    <svg viewBox="0 0 24 24" className={className} fill="currentColor">
      <circle cx="5" cy="12" r="1.6" />
      <circle cx="12" cy="12" r="1.6" />
      <circle cx="19" cy="12" r="1.6" />
    </svg>
  );
}

export function InGameChat({
  myUserId,
  messages,
  onSend,
  draft,
  setDraft,
  onClose,
}: {
  myUserId: number | null;
  messages: SessionChatMessage[];
  onSend: (text: string) => void;
  draft: string;
  setDraft: (v: string) => void;
  onClose: () => void;
}) {
  const text = useGameText();
  const scrollRef = useRef<HTMLDivElement>(null);
  const inputRef = useRef<HTMLInputElement>(null);
  const prevLenRef = useRef(0);

  useEffect(() => {
    const el = scrollRef.current;
    if (!el) return;
    const prev = prevLenRef.current;
    prevLenRef.current = messages.length;
    if (messages.length !== prev) el.scrollTop = el.scrollHeight;
  }, [messages.length]);

  useEffect(() => {
    inputRef.current?.focus();
  }, []);

  const submit = (e: FormEvent) => {
    e.preventDefault();
    const text = draft.trim();
    if (!text) return;
    onSend(text);
  };

  return (
    <div className="pointer-events-none absolute left-3 top-[74px] z-40">
      <div
        className="pointer-events-auto flex h-[min(276px,calc(100vh-90px))] w-[390px] max-w-[calc(100vw-24px)] flex-col overflow-hidden rounded-[16px] bg-[#364853]/[0.68] shadow-[0_4px_16px_rgba(0,0,0,0.2)] backdrop-blur-[12px]"
        style={{ fontFamily: "'Roboto', sans-serif" }}
      >
        <div className="flex shrink-0 items-center justify-between px-3.5 pb-1 pt-2.5">
          <div className="text-[11px] font-bold uppercase tracking-[0.12em] text-white/55">
            {text("tabChat")}
          </div>
          <button
            type="button"
            onClick={onClose}
            className="flex h-7 w-7 items-center justify-center rounded-full text-white/60 transition-colors hover:bg-white/10 hover:text-white"
            title={text("closeChat")}
          >
            <MoreDots className="h-[18px] w-[18px]" />
          </button>
        </div>

        {/* Messages */}
        <div ref={scrollRef} className="gb-scroll min-h-0 flex-1 space-y-1 overflow-y-auto px-3.5 pb-2 pt-1">
          {messages.length === 0 && (
            <div className="py-4 text-[12px] font-medium text-white/55 [text-shadow:0_1px_3px_rgba(0,0,0,0.8)]">
              {text("noChatMessages")}
            </div>
          )}
          {messages.map((m) => {
            const mine = m.userId === myUserId;
            return (
              <div
                key={m.id}
                className="break-words text-[13px] leading-[1.4] text-white [text-shadow:0_1px_3px_rgba(0,0,0,0.9)]"
              >
                <span className="font-bold" style={{ color: mine ? "#23d97f" : nameColor(m.name) }}>
                  {m.name}:{" "}
                </span>
                <span>{m.text}</span>
              </div>
            );
          })}
        </div>

        {/* Input */}
        <form className="flex shrink-0 items-center gap-2 px-2.5 pb-2.5 pt-1" onSubmit={submit}>
          <input
            ref={inputRef}
            value={draft}
            onChange={(e) => setDraft(e.target.value)}
            placeholder={text("chatPlaceholder")}
            className="h-9 min-w-0 flex-1 rounded-full border border-white/[0.08] bg-black/25 px-3.5 text-[12.5px] font-medium text-white placeholder:text-white/55 focus:border-white/20 focus:bg-black/35 focus:outline-none"
          />
          <button
            type="submit"
            disabled={!draft.trim()}
            className="flex h-9 w-9 shrink-0 items-center justify-center rounded-full text-white/80 transition-colors hover:bg-white/10 hover:text-white disabled:opacity-35"
            title={text("send")}
          >
            <IconSend className="h-[18px] w-[18px]" />
          </button>
        </form>
      </div>
    </div>
  );
}
