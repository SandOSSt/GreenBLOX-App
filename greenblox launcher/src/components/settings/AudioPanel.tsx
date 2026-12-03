/**
 * Раздел «Звук».
 *
 * Громкости, голосовой чат, вывод и звуковые эффекты. Все значения лежат в
 * общем хранилище настроек, поэтому панель только читает их и пишет обратно —
 * никакого собственного состояния здесь нет.
 */
import { useLanguage } from "../../i18n";
import { useSettings } from "../../settings";
import { SegmentedRow, SliderRow, ToggleRow } from "./controls";
import { SectionList, type SettingsSectionDef } from "./SectionList";
import type { SettingsPanelProps } from "./panels";

/** Разделы вкладки: громкость, голос, вывод и эффекты. */
export function AudioPanel({ query }: SettingsPanelProps) {
  const { t } = useLanguage();
  const { settings, set } = useSettings();

  const volume: SettingsSectionDef = {
    key: "volume",
    title: t("sectionVolume"),
    terms: [t("masterVolume"), t("musicVolume"), t("voiceVolume"), t("micVolume")],
    content: (
      <>
        <SliderRow
          title={t("masterVolume")}
          min={0}
          max={100}
          value={settings.masterVolume}
          formatValue={(value) => `${value}%`}
          onChange={(value) => set("masterVolume", value)}
        />
        <SliderRow
          title={t("musicVolume")}
          desc={t("menuMusicDesc")}
          min={0}
          max={100}
          value={settings.musicVolume}
          formatValue={(value) => `${value}%`}
          onChange={(value) => set("musicVolume", value)}
        />
        <SliderRow
          title={t("voiceVolume")}
          min={0}
          max={100}
          value={settings.voiceVolume}
          formatValue={(value) => `${value}%`}
          onChange={(value) => set("voiceVolume", value)}
        />
        <SliderRow
          title={t("micVolume")}
          min={0}
          max={100}
          value={settings.micVolume}
          formatValue={(value) => `${value}%`}
          onChange={(value) => set("micVolume", value)}
        />
      </>
    ),
  };

  const voice: SettingsSectionDef = {
    key: "voice",
    title: t("sectionVoiceChat"),
    terms: [
      t("voiceChatEnabled"),
      t("microphoneEnabled"),
      t("voiceActivation"),
      t("voiceNoiseSuppression"),
      t("voiceEchoCancellation"),
      t("muteOnFocusLoss"),
    ],
    content: (
      <>
      <ToggleRow
        title={t("voiceChatEnabled")}
        desc={t("voiceChatEnabledDesc")}
        checked={settings.voiceChatEnabled}
        onChange={(value) => set("voiceChatEnabled", value)}
      />
      <ToggleRow
        title={t("microphoneEnabled")}
        desc={t("microphoneEnabledDesc")}
        checked={settings.microphoneEnabled}
        onChange={(value) => set("microphoneEnabled", value)}
      />
        <ToggleRow
          title={t("voiceActivation")}
          desc={t("voiceActivationDesc")}
          checked={settings.voiceActivation}
          onChange={(value) => set("voiceActivation", value)}
        />
        <ToggleRow
          title={t("voiceNoiseSuppression")}
          desc={t("voiceNoiseSuppressionDesc")}
          checked={settings.noiseSuppression}
          onChange={(value) => set("noiseSuppression", value)}
        />
        <ToggleRow
          title={t("voiceEchoCancellation")}
          desc={t("voiceEchoCancellationDesc")}
          checked={settings.echoCancellation}
          onChange={(value) => set("echoCancellation", value)}
        />
        <ToggleRow
          title={t("muteOnFocusLoss")}
          desc={t("muteOnFocusLossDesc")}
          checked={settings.muteOnFocusLoss}
          onChange={(value) => set("muteOnFocusLoss", value)}
        />
      </>
    ),
  };

  const output: SettingsSectionDef = {
    key: "output",
    title: t("sectionAudioOutput"),
    hint: t("audioOutputDesc"),
    terms: [t("audioOutput"), t("outputStereo"), t("outputMono"), t("spatialAudio")],
    content: (
      <>
        <SegmentedRow
          title={t("audioOutput")}
          options={[
            { value: "stereo", label: t("outputStereo") },
            { value: "mono", label: t("outputMono") },
          ]}
          value={settings.audioOutput}
          onChange={(value) => set("audioOutput", value)}
        />
        <ToggleRow
          title={t("spatialAudio")}
          desc={t("spatialAudioDesc")}
          checked={settings.spatialAudio}
          onChange={(value) => set("spatialAudio", value)}
        />
      </>
    ),
  };

  const effects: SettingsSectionDef = {
    key: "effects",
    title: t("sectionSoundEffects"),
    terms: [
      t("launchSounds"),
      t("uiSounds"),
      t("chatSounds"),
      t("notifySounds"),
      t("menuMusic"),
    ],
    content: (
      <>
        <ToggleRow
          title={t("launchSounds")}
          desc={t("launchSoundsDesc")}
          checked={settings.launchSounds}
          onChange={(value) => set("launchSounds", value)}
        />
        <ToggleRow
          title={t("uiSounds")}
          desc={t("uiSoundsDesc")}
          checked={settings.uiSounds}
          onChange={(value) => set("uiSounds", value)}
        />
        <ToggleRow
          title={t("chatSounds")}
          desc={t("chatSoundsDesc")}
          checked={settings.chatSounds}
          onChange={(value) => set("chatSounds", value)}
        />
        <ToggleRow
          title={t("notifySounds")}
          desc={t("notifySoundsDesc")}
          checked={settings.notifySounds}
          onChange={(value) => set("notifySounds", value)}
        />
        <ToggleRow
          title={t("menuMusic")}
          desc={t("menuMusicDesc")}
          checked={settings.menuMusic}
          onChange={(value) => set("menuMusic", value)}
        />
      </>
    ),
  };

  return <SectionList query={query} sections={[volume, voice, output, effects]} />;
}
