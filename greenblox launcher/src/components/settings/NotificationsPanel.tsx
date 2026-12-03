/**
 * Раздел «Уведомления».
 *
 * Какие события присылают оповещения, как они выглядят на экране и когда
 * клиент молчит. Значения живут в общем хранилище настроек.
 */
import { useLanguage } from "../../i18n";
import { useSettings } from "../../settings";
import { SegmentedRow, SliderRow, ToggleRow } from "./controls";
import { SectionList, type SettingsSectionDef } from "./SectionList";
import type { SettingsPanelProps } from "./panels";

/** Разделы вкладки: события, вид оповещений и тихие часы. */
export function NotificationsPanel({ query }: SettingsPanelProps) {
  const { t } = useLanguage();
  const { settings, set } = useSettings();

  const events: SettingsSectionDef = {
    key: "events",
    title: t("notificationsSection"),
    terms: [
      t("friendActivity"),
      t("launcherUpdates"),
      t("notifyFriendOnline"),
      t("notifyGifts"),
      t("notifyRoles"),
      t("notifyEvents"),
    ],
    content: (
      <>
        <ToggleRow
          title={t("friendActivity")}
          desc={t("friendActivityDesc")}
          checked={settings.notifFriends}
          onChange={(value) => set("notifFriends", value)}
        />
        <ToggleRow
          title={t("notifyFriendOnline")}
          desc={t("notifyFriendOnlineDesc")}
          checked={settings.notifyFriendOnline}
          onChange={(value) => set("notifyFriendOnline", value)}
        />
        <ToggleRow
          title={t("launcherUpdates")}
          desc={t("launcherUpdatesDesc")}
          checked={settings.notifGames}
          onChange={(value) => set("notifGames", value)}
        />
        <ToggleRow
          title={t("notifyGifts")}
          desc={t("notifyGiftsDesc")}
          checked={settings.notifyGifts}
          onChange={(value) => set("notifyGifts", value)}
        />
        <ToggleRow
          title={t("notifyRoles")}
          desc={t("notifyRolesDesc")}
          checked={settings.notifyRoles}
          onChange={(value) => set("notifyRoles", value)}
        />
        <ToggleRow
          title={t("notifyEvents")}
          desc={t("notifyEventsDesc")}
          checked={settings.notifyEvents}
          onChange={(value) => set("notifyEvents", value)}
        />
      </>
    ),
  };

  const appearance: SettingsSectionDef = {
    key: "appearance",
    title: t("sectionAlerts"),
    terms: [
      t("inAppToasts"),
      t("toastPosition"),
      t("posTopRight"),
      t("posBottomRight"),
      t("posBottomLeft"),
      t("toastDuration"),
      t("notificationSound"),
      t("soundChime"),
      t("soundPop"),
      t("soundNone"),
      t("badgeOnTaskbar"),
    ],
    content: (
      <>
        <ToggleRow
          title={t("inAppToasts")}
          desc={t("inAppToastsDesc")}
          checked={settings.inAppToasts}
          onChange={(value) => set("inAppToasts", value)}
        />
        <ToggleRow
          title={t("notifyOnMention")}
          desc={t("notifyOnMentionDesc")}
          checked={settings.notifyOnMention}
          onChange={(value) => set("notifyOnMention", value)}
        />
        <SegmentedRow
          title={t("toastPosition")}
          desc={t("toastPositionDesc")}
          options={[
            { value: "top-right", label: t("posTopRight") },
            { value: "bottom-right", label: t("posBottomRight") },
            { value: "bottom-left", label: t("posBottomLeft") },
          ]}
          value={settings.toastPosition}
          onChange={(value) => set("toastPosition", value)}
        />
        <SliderRow
          title={t("toastDuration")}
          desc={t("toastDurationDesc")}
          min={2}
          max={15}
          value={settings.toastDuration}
          formatValue={(value) => t("toastDurationValue", { seconds: value })}
          onChange={(value) => set("toastDuration", value)}
        />
        <SegmentedRow
          title={t("notificationSound")}
          desc={t("notificationSoundDesc")}
          options={[
            { value: "chime", label: t("soundChime") },
            { value: "pop", label: t("soundPop") },
            { value: "silent", label: t("soundNone") },
          ]}
          value={settings.notificationSound}
          onChange={(value) => set("notificationSound", value)}
        />
      </>
    ),
  };

  const system: SettingsSectionDef = {
    key: "system",
    title: t("sectionQuiet"),
    terms: [
      t("desktopNotifications"),
      t("badgeOnTaskbar"),
      t("quietHours"),
      t("doNotDisturb"),
    ],
    content: (
      <>
        <ToggleRow
          title={t("desktopNotifications")}
          desc={t("desktopNotificationsDesc")}
          checked={settings.desktopNotifications}
          onChange={(value) => set("desktopNotifications", value)}
        />
        <ToggleRow
          title={t("badgeOnTaskbar")}
          desc={t("badgeOnTaskbarDesc")}
          checked={settings.badgeOnTaskbar}
          onChange={(value) => set("badgeOnTaskbar", value)}
        />
        <ToggleRow
          title={t("quietHours")}
          desc={t("quietHoursDesc")}
          checked={settings.quietHours}
          onChange={(value) => set("quietHours", value)}
        />
        <ToggleRow
          title={t("doNotDisturb")}
          desc={t("doNotDisturbDesc")}
          checked={settings.doNotDisturb}
          onChange={(value) => set("doNotDisturb", value)}
        />
      </>
    ),
  };

  return <SectionList query={query} sections={[events, appearance, system]} />;
}
