/**
 * Раздел «Чат».
 *
 * Поведение сообщений, оформление окна чата и работа с медиа: вложениями,
 * ссылками и переводами. Все значения читаются и пишутся через общее
 * хранилище настроек — собственного состояния у панели нет.
 */
import { useLanguage } from "../../i18n";
import { useSettings } from "../../settings";
import { SegmentedRow, SliderRow, ToggleRow } from "./controls";
import { SectionList, type SettingsSectionDef } from "./SectionList";
import type { SettingsPanelProps } from "./panels";

/** Разделы вкладки: поведение, вид окна и медиа. */
export function ChatPanel({ query }: SettingsPanelProps) {
  const { t } = useLanguage();
  const { settings, set } = useSettings();

  const behaviour: SettingsSectionDef = {
    key: "behaviour",
    title: t("chatSettings"),
    terms: [
      t("enterToSend"),
      t("messageGrouping"),
      t("typingIndicatorSetting"),
      t("chatTimestamps"),
      t("saveChatHistory"),
      t("profanityFilter"),
      t("blockStrangerChat"),
    ],
    content: (
      <>
        <ToggleRow
          title={t("enterToSend")}
          desc={t("enterToSendDesc")}
          checked={settings.enterToSend}
          onChange={(value) => set("enterToSend", value)}
        />
        <ToggleRow
          title={t("messageGrouping")}
          desc={t("messageGroupingDesc")}
          checked={settings.messageGrouping}
          onChange={(value) => set("messageGrouping", value)}
        />
        <ToggleRow
          title={t("typingIndicatorSetting")}
          desc={t("typingIndicatorSettingDesc")}
          checked={settings.typingIndicator}
          onChange={(value) => set("typingIndicator", value)}
        />
        <ToggleRow
          title={t("chatTimestamps")}
          desc={t("chatTimestampsDesc")}
          checked={settings.chatTimestamps}
          onChange={(value) => set("chatTimestamps", value)}
        />
        <ToggleRow
          title={t("saveChatHistory")}
          desc={t("saveChatHistoryDesc")}
          checked={settings.saveChatHistory}
          onChange={(value) => set("saveChatHistory", value)}
        />
      </>
    ),
  };

  const appearance: SettingsSectionDef = {
    key: "appearance",
    title: t("sectionChatAppearance"),
    terms: [
      t("chatFontSize"),
      t("chatFontSmall"),
      t("chatFontNormal"),
      t("chatFontLarge"),
      t("chatOpacity"),
      t("chatWidth"),
      t("widthNarrow"),
      t("widthNormal"),
      t("widthWide"),
      t("chatAvatars"),
      t("chatBubbles"),
    ],
    content: (
      <>
        <SegmentedRow
          title={t("chatFontSize")}
          options={[
            { value: "small", label: t("chatFontSmall") },
            { value: "normal", label: t("chatFontNormal") },
            { value: "large", label: t("chatFontLarge") },
          ]}
          value={settings.chatFontSize}
          onChange={(value) => set("chatFontSize", value)}
        />
        <SegmentedRow
          title={t("chatWidth")}
          desc={t("chatWidthDesc")}
          options={[
            { value: "narrow", label: t("widthNarrow") },
            { value: "normal", label: t("widthNormal") },
            { value: "wide", label: t("widthWide") },
          ]}
          value={settings.chatWidth}
          onChange={(value) => set("chatWidth", value)}
        />
        <SliderRow
          title={t("chatOpacity")}
          desc={t("chatOpacityDesc")}
          min={20}
          max={100}
          value={settings.chatOpacity}
          formatValue={(value) => `${value}%`}
          onChange={(value) => set("chatOpacity", value)}
        />
        <ToggleRow
          title={t("chatAvatars")}
          desc={t("chatAvatarsDesc")}
          checked={settings.chatAvatars}
          onChange={(value) => set("chatAvatars", value)}
        />
        <ToggleRow
          title={t("chatBubbles")}
          desc={t("chatBubblesDesc")}
          checked={settings.chatBubbles}
          onChange={(value) => set("chatBubbles", value)}
        />
      </>
    ),
  };

  const media: SettingsSectionDef = {
    key: "media",
    title: t("sectionChatMedia"),
    terms: [
      t("linkPreviews"),
      t("autoLoadImages"),
      t("autoTranslateChat"),
      t("profanityFilter"),
      t("blockStrangerChat"),
    ],
    content: (
      <>
        <ToggleRow
          title={t("linkPreviews")}
          desc={t("linkPreviewsDesc")}
          checked={settings.linkPreviews}
          onChange={(value) => set("linkPreviews", value)}
        />
        <ToggleRow
          title={t("autoLoadImages")}
          desc={t("autoLoadImagesDesc")}
          checked={settings.autoLoadImages}
          onChange={(value) => set("autoLoadImages", value)}
        />
        <ToggleRow
          title={t("autoTranslateChat")}
          desc={t("autoTranslateChatDesc")}
          checked={settings.autoTranslateChat}
          onChange={(value) => set("autoTranslateChat", value)}
        />
      </>
    ),
  };

  const safety: SettingsSectionDef = {
    key: "safety",
    title: t("privacySecurity"),
    terms: [t("profanityFilter"), t("blockStrangerChat")],
    content: (
      <>
        <ToggleRow
          title={t("profanityFilter")}
          desc={t("profanityFilterDesc")}
          checked={settings.profanityFilter}
          onChange={(value) => set("profanityFilter", value)}
        />
        <ToggleRow
          title={t("blockStrangerChat")}
          desc={t("blockStrangerChatDesc")}
          checked={settings.blockStrangerChat}
          onChange={(value) => set("blockStrangerChat", value)}
        />
      </>
    ),
  };

  return (
    <SectionList query={query} sections={[behaviour, appearance, media, safety]} />
  );
}
