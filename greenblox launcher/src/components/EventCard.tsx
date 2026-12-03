import type { ReactNode } from "react";
import type { GreenbloxEvent } from "../social/api";
import { IconBell, IconClock, IconSparkles, IconTrophy, IconUsers } from "./Icons";

type EventStyle = {
  color: string;
  bg: string;
  text: string;
  icon: ReactNode;
  label: string;
};

const EVENT_STYLES: Record<string, EventStyle> = {
  double_xp: {
    color: "#f59e0b",
    bg: "bg-amber-500/15",
    text: "text-amber-300",
    icon: <IconSparkles className="h-4 w-4" />,
    label: "Двойной опыт",
  },
  competition: {
    color: "#a855f7",
    bg: "bg-purple-500/15",
    text: "text-purple-300",
    icon: <IconTrophy className="h-4 w-4" />,
    label: "Конкурс",
  },
  community: {
    color: "#1ed760",
    bg: "bg-[#1ed760]/15",
    text: "text-[#1ed760]",
    icon: <IconUsers className="h-4 w-4" />,
    label: "Событие сообщества",
  },
  default: {
    color: "#38bdf8",
    bg: "bg-sky-500/15",
    text: "text-sky-300",
    icon: <IconBell className="h-4 w-4" />,
    label: "Событие",
  },
};

function eventStyle(type: string): EventStyle {
  return EVENT_STYLES[type] ?? EVENT_STYLES.default;
}

/** Человекочитаемая строка периода события: «Старт …», «Завершится …». */
function formatEventPeriod(ev: GreenbloxEvent): string {
  const start = new Date(ev.startAt);
  const end = new Date(ev.endAt);
  const startStr = start.toLocaleString("ru-RU", {
    day: "numeric",
    month: "short",
    hour: "2-digit",
    minute: "2-digit",
  });
  const endStr = end.toLocaleString("ru-RU", {
    day: "numeric",
    month: "short",
    hour: "2-digit",
    minute: "2-digit",
  });
  if (ev.status === "active") return `Завершится ${endStr}`;
  if (ev.status === "completed") return `Прошло ${startStr}`;
  return `Старт ${startStr}`;
}

/** Боковая карточка событий, запущенных в админ-панели. Показывается сбоку
 *  на главной странице лаунчера: активные («Идёт сейчас») и запланированные. */
export default function EventCard({ events }: { events: GreenbloxEvent[] }) {
  return (
    <div className="rounded-2xl border border-white/8 bg-[#121212] p-4 shadow-xl">
      <div className="mb-3 flex items-center gap-2">
        <IconSparkles className="h-4 w-4 text-[#1ed760]" />
        <h2 className="text-[15px] font-extrabold">События</h2>
      </div>
      <div className="space-y-3">
        {events.map((ev) => (
          <EventItem key={ev.id} event={ev} />
        ))}
      </div>
    </div>
  );
}

function EventItem({ event }: { event: GreenbloxEvent }) {
  const style = eventStyle(event.type);
  const isActive = event.status === "active";
  const isScheduled = event.status === "scheduled";

  return (
    <div className="relative overflow-hidden rounded-xl border border-white/8 bg-white/3 p-3.5">
      <span className="absolute inset-y-0 left-0 w-1" style={{ background: style.color }} />
      <div className="flex items-start gap-2.5 pl-1">
        <span
          className={`flex h-9 w-9 shrink-0 items-center justify-center rounded-full ${style.bg} ${style.text}`}
        >
          {style.icon}
        </span>
        <div className="min-w-0 flex-1">
          <div className="flex items-center justify-between gap-2">
            <span className="truncate text-[13.5px] font-bold">{event.title}</span>
            {event.reward > 0 && (
              <span className="inline-flex shrink-0 items-center gap-1 rounded-full bg-black/25 px-1.5 py-0.5 text-[10px] font-extrabold text-[#EEDFA2]">
                <img src="/GBX.svg" alt="" className="h-3 w-3" />
                {event.reward.toLocaleString("ru-RU")}
              </span>
            )}
          </div>
          <span
            className={`mt-1 inline-flex items-center gap-1.5 rounded-full px-2 py-0.5 text-[10px] font-extrabold tracking-wide uppercase ${
              isActive
                ? "bg-[#1ed760]/15 text-[#1ed760]"
                : isScheduled
                  ? "bg-amber-500/15 text-amber-300"
                  : "bg-white/8 text-zinc-400"
            }`}
          >
            {isActive && <span className="h-1.5 w-1.5 animate-pulse rounded-full bg-[#1ed760]" />}
            {isScheduled && <IconClock className="h-3 w-3" />}
            {isActive ? "Идёт сейчас" : isScheduled ? "Скоро" : "Завершено"}
          </span>
          <p
            className="mt-1.5 text-[12px] leading-snug text-zinc-400"
            style={{ display: "-webkit-box", WebkitLineClamp: 2, WebkitBoxOrient: "vertical", overflow: "hidden" }}
          >
            {event.description}
          </p>
          <div className="mt-2 flex items-center gap-1 text-[11px] text-zinc-500">
            <IconClock className="h-3 w-3" />
            {formatEventPeriod(event)}
          </div>
        </div>
      </div>
    </div>
  );
}
