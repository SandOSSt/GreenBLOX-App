/**
 * Раздел «Профиль».
 *
 * Правка имени, ника, статуса, био, цвета аватара и стиля обложки. Черновик
 * живёт локально и уходит наверх только по кнопке «Сохранить» — иначе каждое
 * нажатие клавиши улетало бы на сервер. Акцент шапки профиля — клиентская
 * настройка, поэтому пишется в общее хранилище сразу.
 */
import { useEffect, useState } from "react";
import { useLanguage } from "../../i18n";
import { useSettings } from "../../settings";
import { SettingRow, SettingsButton } from "./controls";
import { SectionList, type SettingsSectionDef } from "./SectionList";
import type { SettingsPanelProps } from "./panels";
import type { ProfileData } from "../types";

/** Быстрые цвета аватара (первый — фирменный зелёный GreenBlox). */
const AVATAR_COLORS = ["#1ed760", "#3b82f6", "#a855f7", "#ec4899", "#f59e0b", "#ef4444"];

/** Стили обложки профиля — ключ хранится в профиле, подпись берётся из i18n. */
const COVER_STYLES: { id: string; labelKey: "coverEmerald" | "coverCyberpunk" | "coverSunset" | "coverMidnight" | "coverRuby" }[] = [
  { id: "emerald", labelKey: "coverEmerald" },
  { id: "cyberpunk", labelKey: "coverCyberpunk" },
  { id: "sunset", labelKey: "coverSunset" },
  { id: "midnight", labelKey: "coverMidnight" },
  { id: "ruby", labelKey: "coverRuby" },
];

/** Раздел профиля: форма сессии плюс клиентские настройки оформления. */
export function ProfilePanel({
  query,
  profile,
  userEmail,
  onSaveProfile,
}: SettingsPanelProps) {
  const { t } = useLanguage();
  const { settings, set } = useSettings();
  const [draft, setDraft] = useState<ProfileData>(profile);

  // Профиль может обновиться снаружи (сервер вернул свежие данные) — тогда
  // черновик нужно подтянуть, иначе в форме останется устаревшее имя.
  useEffect(() => {
    setDraft(profile);
  }, [profile]);

  function save(): void {
    onSaveProfile(draft);
  }

  const identity: SettingsSectionDef = {
    key: "identity",
    title: t("editProfile"),
    hint: t("linkedEmail"),
    terms: [userEmail, t("displayName"), t("nickname"), t("about")],
    content: (
      <div className="stg-form">
        <div className="stg-readonly">
          <span>{t("linkedEmail")}</span>
          <span className="stg-readonly-value">{userEmail}</span>
        </div>

        <div className="stg-grid-2">
          <label className="stg-field">
            <span className="stg-field-label">{t("displayName")}</span>
            <input
              className="gb-input h-11 w-full px-3.5 text-[13px]"
              value={draft.name}
              maxLength={30}
              onChange={(event) => setDraft({ ...draft, name: event.target.value })}
            />
          </label>

          <label className="stg-field">
            <span className="stg-field-label">{t("nickname")}</span>
            <input
              className="gb-input h-11 w-full px-3.5 text-[13px]"
              value={draft.handle}
              maxLength={30}
              onChange={(event) => {
                const value = event.target.value.replace(/\s/g, "");
                setDraft({ ...draft, handle: value.startsWith("@") ? value : `@${value}` });
              }}
            />
          </label>
        </div>

        <label className="stg-field">
          <span className="stg-field-label">{t("statusQuote")}</span>
          <input
            className="gb-input h-11 w-full px-3.5 text-[13px]"
            value={draft.statusQuote}
            maxLength={50}
            placeholder={t("statusQuotePlaceholder")}
            onChange={(event) => setDraft({ ...draft, statusQuote: event.target.value })}
          />
        </label>

        <label className="stg-field">
          <span className="stg-field-label">{t("about")}</span>
          <textarea
            className="gb-input min-h-[96px] w-full resize-none p-3 text-[13px]"
            value={draft.bio}
            maxLength={180}
            onChange={(event) => setDraft({ ...draft, bio: event.target.value })}
          />
        </label>

        <div className="stg-field">
          <span className="stg-field-label">{t("avatarColor")}</span>
          <div className="stg-swatches">
            {AVATAR_COLORS.map((color) => (
              <button
                key={color}
                type="button"
                aria-label={color}
                onClick={() => setDraft({ ...draft, avatarColor: color })}
                style={{ backgroundColor: color }}
                className={`stg-swatch${draft.avatarColor === color ? " is-active" : ""}`}
              />
            ))}
          </div>
        </div>

        <div className="stg-field">
          <span className="stg-field-label">{t("coverStyle")}</span>
          <div className="stg-covers">
            {COVER_STYLES.map((style) => (
              <button
                key={style.id}
                type="button"
                onClick={() => setDraft({ ...draft, coverStyle: style.id })}
                className={`stg-cover stg-cover-${style.id}${
                  draft.coverStyle === style.id ? " is-active" : ""
                }`}
              >
                {t(style.labelKey)}
              </button>
            ))}
          </div>
        </div>

        <div className="stg-form-foot">
          <span
            className="stg-avatar-preview"
            style={{
              background: `linear-gradient(150deg, ${draft.avatarColor}, ${draft.avatarColor}66 60%, #141414)`,
            }}
          >
            {(draft.name.trim()[0] || "?").toUpperCase()}
          </span>
          <SettingsButton variant="primary" onClick={save}>
            {t("saveProfile")}
          </SettingsButton>
        </div>
      </div>
    ),
  };

  const styling: SettingsSectionDef = {
    key: "styling",
    title: t("profilePreview"),
    hint: t("profileAccent"),
    terms: [t("profileAccent"), t("avatarColor"), t("coverStyle")],
    content: (
      <>
        <SettingRow title={t("profileAccent")} desc={t("customAccentClear")}>
          <input
            type="color"
            aria-label={t("profileAccent")}
            value={settings.profileAccent || "#23d97f"}
            onChange={(event) => set("profileAccent", event.target.value)}
            className="stg-color"
          />
        </SettingRow>
        {settings.profileAccent ? (
          <SettingRow title={t("customAccent")} desc={settings.profileAccent}>
            <SettingsButton onClick={() => set("profileAccent", "")}>
              {t("customAccentClear")}
            </SettingsButton>
          </SettingRow>
        ) : null}
      </>
    ),
  };

  return <SectionList query={query} sections={[identity, styling]} />;
}
