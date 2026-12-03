import type { Badge, Game, Friend, PlayStat, ProfileData, ProfileStats, UserLevel } from "./types";
import { IconPlay, IconUsers } from "./Icons";
import { useLanguage } from "../i18n";
import type { CreatorProjectCardInfo } from "./CreatorProjectCard";
import PremiumBadge from "./premium/PremiumBadge";

export function UserAvatar({
  name,
  color,
  size = 64,
}: {
  name: string;
  color: string;
  size?: number;
}) {
  return (
    <span
      className="flex shrink-0 items-center justify-center rounded-full font-bold text-white"
      style={{
        width: size,
        height: size,
        fontSize: size * 0.4,
        background: `linear-gradient(150deg, ${color}, ${color}66 60%, #141414)`,
      }}
    >
      {(name.trim()[0] || "?").toUpperCase()}
    </span>
  );
}

type Props = {
  profile: ProfileData;
  email: string;
  /** Активна ли подписка Premium — золотой значок у ника. */
  premium?: boolean;
  userLevel: UserLevel;
  badges: Badge[];
  stats: ProfileStats;
  favoriteGame: Game | null;
  recent: Game[];
  friends: Friend[];
  playStats: Record<string, PlayStat>;
  creatorProjects?: unknown[];
  canLike?: boolean;
  onOpenGame: (game: Game) => void;
  onMessageFriend: (friend: Friend) => void;
  onEditInSettings: () => void;
  onCopyLink: () => void;
  onOpenFriend: (friend: Friend) => void;
  onPlayCreatorProject?: (project: CreatorProjectCardInfo) => void;
  onToggleCreatorProjectLike?: (project: CreatorProjectCardInfo) => void;
};

export default function SocialProfileView({
  profile,
  premium = false,
  userLevel,
  stats,
  recent,
  friends,
  onOpenGame,
  onEditInSettings,
  onCopyLink,
  onOpenFriend,
}: Props) {
  const { language, t } = useLanguage();
  const joined = new Date(stats.joinedAt).toLocaleDateString(language === "en" ? "en-US" : "ru-RU", {
    month: "long",
    year: "numeric",
  });
  const xpPercent =
    userLevel.maxXp > 0
      ? Math.min(100, Math.round((userLevel.currentXp / userLevel.maxXp) * 100))
      : 0;

  return (
    <div className="min-h-full bg-[#2A2A2A] pb-[90px]">
      <main className="relative px-[74px]">
        <section className="relative h-[360px] pt-[70px]">
          <div className="relative z-10 flex items-end gap-[28px]">
            <button
              type="button"
              onClick={onEditInSettings}
              className="flex h-[196px] w-[196px] shrink-0 items-center justify-center rounded-full border border-white/10 bg-[#242424] transition hover:bg-[#2B2B2B]"
            >
              <UserAvatar name={profile.name} color={profile.avatarColor} size={176} />
            </button>
            <div className="pb-[28px]">
              <div className="flex items-center gap-3">
                <h1 className="text-[34px] leading-[40px] font-bold text-white">
                  {profile.name || "GreenBlox user"}
                </h1>
                {premium && (
                  <span className="gb-prem-namebadge" title={t("premiumActive")}>
                    <span className="gb-prem-namebadge-shine" aria-hidden="true" />
                    <span className="gb-prem-namebadge-ico">
                      <PremiumBadge gold size={17} title={t("premiumTitle")} />
                    </span>
                    <span className="gb-prem-namebadge-text">Premium</span>
                  </span>
                )}
              </div>
              <p className="mt-[10px] text-[15px] leading-[22px] font-medium text-white/45">
                {profile.handle || "@user"} · Level {userLevel.level}
              </p>
              <div className="mt-[18px] flex gap-[10px]">
                <button
                  type="button"
                  onClick={onEditInSettings}
                  className="h-[42px] rounded-[12px] border border-white/10 bg-[#181818] px-[18px] text-[13px] font-bold text-white/85 transition hover:bg-[#232323]"
                >
                  {t("editProfile")}
                </button>
                <button
                  type="button"
                  onClick={onCopyLink}
                  className="h-[42px] rounded-[12px] bg-[#00B06F] px-[18px] text-[13px] font-bold text-white transition hover:bg-[#00A265]"
                >
                  {t("share")}
                </button>
              </div>
            </div>
          </div>
        </section>

        <section>
          <h2 className="text-[16px] font-semibold tracking-[0.02em] text-white/55">{t("aboutSection")}</h2>
          <p className="mt-[14px] max-w-[760px] text-[16px] leading-[24px] font-medium text-white/46">
            {profile.bio || "This profile is ready for your GreenBlox adventures."}
          </p>
          <div className="mt-5 flex flex-wrap items-center gap-5 text-[13px] text-white/42">
            <span className="inline-flex items-center gap-2"><IconUsers className="h-4 w-4" /> {friends.length} {t("friendsCount")}</span>
            <span>{stats.totalPlays} {t("plays")}</span>
            <span>{stats.gamesPlayed} {t("experiences")}</span>
            <span>{t("joined")} {joined}</span>
          </div>
          <div className="mt-5 max-w-[360px]">
            <div className="mb-2 flex justify-between text-[11px] font-bold text-white/45">
              <span>Level {userLevel.level}</span>
              <span>{userLevel.currentXp} / {userLevel.maxXp} XP</span>
            </div>
            <div className="h-1.5 overflow-hidden rounded-full bg-white/10">
              <div className="h-full rounded-full bg-[#00B06F]" style={{ width: `${xpPercent}%` }} />
            </div>
          </div>
        </section>

        <section className="mt-[46px]">
          <div className="flex items-center justify-between">
            <h2 className="text-[16px] font-semibold tracking-[0.02em] text-white/55">{t("recentlyPlayed")}</h2>
            {friends.length > 0 && <span className="text-[13px] text-white/35">{friends.length} {t("friendsCount")}</span>}
          </div>
          <div className="mt-[14px] grid grid-cols-2 gap-5 xl:grid-cols-4">
            {recent.slice(0, 4).map((game) => (
              <button key={game.id} type="button" onClick={() => onOpenGame(game)} className="group text-left">
                <span className="relative flex h-[205px] w-full items-center justify-center overflow-hidden rounded-[18px] bg-[#242424]">
                  <img src={game.image} alt={game.title} className="h-full w-full object-cover transition duration-300 group-hover:scale-[1.04]" />
                  <span className="absolute inset-0 flex items-center justify-center bg-black/20 opacity-0 transition group-hover:opacity-100">
                    <IconPlay className="h-12 w-12 text-white/85" />
                  </span>
                </span>
                <span className="mt-[14px] block truncate text-[17px] font-bold text-white">{game.title}</span>
                <span className="mt-[4px] block truncate text-[13px] font-medium text-white/48">
                  By {game.creator}
                </span>
              </button>
            ))}
            {recent.length === 0 && <div className="col-span-full py-16 text-center text-sm text-white/35">{t("noRecentExperiences")}</div>}
          </div>
        </section>

        {friends.length > 0 && (
          <section className="mt-[46px]">
            <h2 className="text-[16px] font-semibold tracking-[0.02em] text-white/55">{t("friends")}</h2>
            <div className="mt-[14px] flex gap-4 overflow-x-auto pb-2">
              {friends.map((friend) => (
                <button key={friend.id} type="button" onClick={() => onOpenFriend(friend)} className="flex w-[96px] shrink-0 flex-col items-center gap-2">
                  <UserAvatar name={friend.name} color={friend.color} size={72} />
                  <span className="w-full truncate text-center text-xs font-semibold text-white/70">{friend.name}</span>
                </button>
              ))}
            </div>
          </section>
        )}
      </main>
    </div>
  );
}
