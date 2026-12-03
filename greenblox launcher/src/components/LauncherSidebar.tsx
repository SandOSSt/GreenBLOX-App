import type { ReactNode } from "react";
import {
  IconBell,
  IconBox,
  IconChat,
  IconCompass,
  IconHome,
  IconLock,
  IconSettings,
  IconServer,
  IconShop,
  IconUsers,
} from "./Icons";
import { useLanguage } from "../i18n";
import PremiumBadge from "./premium/PremiumBadge";

export type LauncherNavKey =
  | "home"
  | "recs"
  | "shop"
  | "friends"
  | "profile"
  | "settings";

type Props = {
  active: LauncherNavKey;
  chatOpen: boolean;
  unread: number;
  userName: string;
  userColor: string;
  /** Активна ли подписка Premium — золотой значок на аватаре игрока. */
  premium?: boolean;
  onNavigate: (key: LauncherNavKey) => void;
  onToggleChat: () => void;
  onToggleNotifications: () => void;
  onOpenStudio?: () => void;
  /** Открыть экран выбора сервера заново (десктоп-клиент). */
  onChangeServer?: () => void;
  onJoinByCode: () => void;
  toast: (message: string) => void;
};

/** Единый сайдбар лаунчера в стилистике home-page-concept:
 *  тёмная левая рейка 90px, активный пункт подсвечен зелёной полоской #00B06F. */
export default function LauncherSidebar({
  active,
  chatOpen,
  unread,
  userName,
  userColor,
  premium = false,
  onNavigate,
  onToggleChat,
  onToggleNotifications,
  onOpenStudio,
  onChangeServer,
  onJoinByCode,
  toast,
}: Props) {
  const { t } = useLanguage();
  const slot = (
    label: string,
    isActive: boolean,
    onClick: () => void,
    glyph: ReactNode,
    dot = false
  ) => (
    <button
      type="button"
      title={label}
      aria-label={label}
      aria-current={isActive ? "page" : undefined}
      onClick={onClick}
      className="group relative flex h-[62px] w-full items-center justify-center"
    >
      <span
        className={`relative flex h-[46px] w-[46px] items-center justify-center rounded-[14px] transition-colors ${
          isActive ? "bg-white/10" : "group-hover:bg-white/6"
        }`}
      >
        <span
          className={`transition-opacity ${
            isActive ? "opacity-100" : "opacity-60 group-hover:opacity-90"
          }`}
        >
          {glyph}
        </span>
        {dot && (
          <span className="absolute right-[6px] top-[6px] h-[7px] w-[7px] rounded-full bg-[#00B06F] ring-2 ring-[#181818]" />
        )}
      </span>
    </button>
  );

  const userNavKey: LauncherNavKey = "profile";

  return (
    <div className="gb-navrail relative z-50 flex h-full w-[90px] shrink-0 flex-col bg-[#181818]">
      <div className="flex flex-col items-center pt-[12px]">
        {slot(
          t("discover"),
          active === "home",
          () => onNavigate("home"),
          <IconHome className="h-[26px] w-[26px]" />
        )}
        {slot(
          t("messages"),
          chatOpen,
          onToggleChat,
          <IconChat className="h-[24px] w-[27px]" />,
          unread > 0 && !chatOpen
        )}

        {/* В концепте профиль находится между сообщениями и магазином. */}
        <div className="flex h-[62px] w-full items-center justify-center">
          <button
            type="button"
            title={t("profile")}
            aria-label={t("profile")}
            aria-current={active === userNavKey ? "page" : undefined}
            onClick={() => onNavigate(userNavKey)}
            className={`relative flex h-[44px] w-[44px] items-center justify-center rounded-full border transition ${
              active === userNavKey
                ? "border-white/20 bg-white/10"
                : "border-white/10 bg-[#242424] hover:border-white/20 hover:bg-[#2B2B2B]"
            }`}
          >
            <span
              className="flex h-[30px] w-[30px] items-center justify-center rounded-full text-[13px] font-extrabold text-[#05210e]"
              style={{ background: userColor }}
            >
              {(userName[0] || "G").toUpperCase()}
            </span>
            {premium && (
              <span
                className="absolute -right-px -bottom-px flex h-[18px] w-[18px] items-center justify-center rounded-full bg-[#181818]"
                title={t("premiumActive")}
              >
                <PremiumBadge gold size={14} title={t("premiumTitle")} />
              </span>
            )}
          </button>
        </div>

        {slot(
          t("store"),
          active === "shop",
          () => onNavigate("shop"),
          <IconShop className="h-[24px] w-[24px]" />
        )}
        {slot(
          t("friends"),
          active === "friends",
          () => onNavigate("friends"),
          <IconUsers className="h-[25px] w-[25px]" />
        )}
        {slot(
          t("recommendations"),
          active === "recs",
          () => onNavigate("recs"),
          <IconCompass className="h-[25px] w-[25px]" />
        )}
      </div>

      <div className="flex-1" />

      <div className="flex flex-col items-center pb-[86px]">
        {slot(
          t("notifications"),
          false,
          onToggleNotifications,
          <IconBell className="h-[24px] w-[24px]" />,
          unread > 0
        )}
        {slot(
          t("settings"),
          active === "settings",
          () => onNavigate("settings"),
          <IconSettings className="h-[24px] w-[24px]" />
        )}
        {onOpenStudio &&
          slot(
            t("studio"),
            false,
            onOpenStudio,
            <IconBox className="h-[24px] w-[24px]" />
          )}
        {onChangeServer &&
          slot(
            t("changeServer"),
            false,
            onChangeServer,
            <IconServer className="h-[23px] w-[23px]" />
          )}
        {slot(
          t("joinByCode"),
          false,
          onJoinByCode,
          <IconLock className="h-[22px] w-[22px]" />
        )}
      </div>

      {/* логотип снизу */}
      <button
        type="button"
        title="GreenBlox"
        aria-label="GreenBlox"
        onClick={() => toast("GreenBlox · концепт 0.1")}
        className="absolute bottom-[14px] left-1/2 -translate-x-1/2 transition hover:scale-[1.05] active:scale-[0.96]"
      >
        <img src="/favicon.svg" alt="GreenBlox" className="h-[32px] w-[32px] rounded-[10px]" />
      </button>
    </div>
  );
}
