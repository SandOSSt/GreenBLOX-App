// «Настройки» tab — every row from the mockup, in mockup order, plus the
// existing audio-mute and camera-sensitivity levers so no working setting is
// lost. Rows use the shared `.r` primitive (SettingRow).

import { useMemo } from "react";
import type { GameStats } from "../../game/types";
import { SelectPill, SectionTitle, SettingRow, Slider, Toggle } from "./controls";
import { LANGUAGES, useLanguage, type LanguageCode } from "../../i18n";
import { useGameText } from "../../i18n/game";
import {
  CAMERA_MODES,
  CONTROL_SCHEMES,
  GRAPHICS_MODES,
  GRAPHICS_PRESETS,
  MAX_QUALITY,
  MAX_VOLUME,
  type GameMenuSettings,
  type GraphicsMode,
} from "./types";

/** Sensitivity bounds, mirrored from RobloxEngine.cameraSensitivity. */
const SENSITIVITY_MIN = 0.0006;
const SENSITIVITY_MAX = 0.0042;
const SENSITIVITY_RANGE = SENSITIVITY_MAX - SENSITIVITY_MIN;
const LANGUAGE_OPTIONS = LANGUAGES.map((item) => item.code);
const LANGUAGE_LABELS = LANGUAGES.reduce<Record<LanguageCode, string>>(
  (labels, item) => {
    labels[item.code] = item.nativeName;
    return labels;
  },
  { ru: "", en: "", uk: "", de: "", es: "" }
);

/** Sensitivity is stored as radians/pixel but shown as a 0..100 % slider. */
function sensitivityToPercent(sensitivity: number): number {
  const ratio = (sensitivity - SENSITIVITY_MIN) / SENSITIVITY_RANGE;
  return Math.round(Math.max(0, Math.min(1, ratio)) * 100);
}

function percentToSensitivity(percent: number): number {
  return SENSITIVITY_MIN + (percent / 100) * SENSITIVITY_RANGE;
}

function formatElapsed(seconds: number): string {
  const minutes = Math.floor(seconds / 60);
  const rest = Math.floor(seconds % 60);
  return `${minutes}:${rest.toString().padStart(2, "0")}`;
}

/** FPS / parts / session-time readout under the settings list. */
function StatsBlock({ stats, text }: { stats: GameStats | null; text: ReturnType<typeof useGameText> }) {
  const cells = useMemo(
    () => [
      { key: "fps", label: "FPS", value: stats ? String(stats.fps) : "—", tone: "text-emerald-300" },
      { key: "parts", label: text("parts"), value: stats ? String(stats.parts) : "—", tone: "text-white" },
      {
        key: "time",
        label: text("time"),
        value: stats ? formatElapsed(stats.time) : "—",
        tone: "text-sky-300",
      },
    ],
    [stats, text]
  );

  return (
    <div className="grid grid-cols-3 gap-2">
      {cells.map((cell) => (
        <div key={cell.key} className="rounded-[12px] bg-white/6 p-3 text-center">
          <div className={`font-mono text-[15px] font-black ${cell.tone}`}>{cell.value}</div>
          <div className="mt-0.5 text-[9px] font-bold uppercase tracking-wider text-[#9da3ab]">
            {cell.label}
          </div>
        </div>
      ))}
    </div>
  );
}

export function SettingsTab({
  settings,
  onChange,
  stats,
  muted,
  onToggleMute,
  voiceVolume,
  onVoiceSettingsChange,
  gameAudioSupported,
}: {
  settings: GameMenuSettings;
  onChange: (settings: GameMenuSettings) => void;
  stats: GameStats | null;
  muted: boolean;
  onToggleMute: () => void;
  voiceVolume: number;
  onVoiceSettingsChange: (patch: { voiceVolume: number }) => void;
  gameAudioSupported: boolean;
}) {
  const text = useGameText();
  const { language, setLanguage } = useLanguage();
  // Selecting a preset writes quality/shadows/clouds in one shot; nudging one of
  // those levers by hand drops the preset back to "Авто" so it never claims to
  // describe a combination it no longer represents.
  const applyPreset = (mode: GraphicsMode) => {
    onChange({ ...settings, graphicsMode: mode, ...GRAPHICS_PRESETS[mode] });
  };

  const patch = (partial: Partial<GameMenuSettings>) => onChange({ ...settings, ...partial });
  const clearPreset: Pick<GameMenuSettings, "graphicsMode"> = { graphicsMode: "auto" };
  // В режиме «Авто» уровнем владеет движок: слайдер только показывает
  // подобранное значение (движок присылает его через onAutoQuality).
  const autoMode = settings.graphicsMode === "auto";

  return (
    <div>
      <SettingRow
        label={
          <span>
            {text("volume")}
            {!gameAudioSupported && (
              <span className="mt-1 block text-[11px] font-normal text-[#9fabb3]">
                {text("nativeAudioUnavailable")}
              </span>
            )}
          </span>
        }
      >
        <Slider
          min={0}
          max={MAX_VOLUME}
          value={settings.volume}
          disabled={!gameAudioSupported}
          onChange={(volume) => patch({ volume })}
          ariaLabel={text("volume")}
        />
      </SettingRow>

      <SettingRow label={text("voiceVolume")}>
        <Slider
          min={0}
          max={100}
          value={voiceVolume}
          onChange={(value) => onVoiceSettingsChange({ voiceVolume: value })}
          ariaLabel={text("voiceVolume")}
        />
      </SettingRow>

      <SettingRow label={text("showChat")}>
        <Toggle
          checked={settings.showChat}
          onChange={(showChat) => patch({ showChat })}
          label={text("showChat")}
        />
      </SettingRow>

      <SettingRow label={text("showLeaderboard")}>
        <Toggle
          checked={settings.showLeaderboard}
          onChange={(showLeaderboard) => patch({ showLeaderboard })}
          label={text("showLeaderboard")}
        />
      </SettingRow>

      <SettingRow label={text("graphicsMode")}>
        <SelectPill
          value={settings.graphicsMode}
          options={GRAPHICS_MODES}
          labels={{
            auto: text("presetAuto"),
            low: text("presetLow"),
            medium: text("presetMedium"),
            high: text("presetHigh"),
            ultra: text("presetUltra"),
          }}
          onChange={applyPreset}
          title={text("graphicsPresetTitle")}
        />
      </SettingRow>

      <SettingRow
        label={
          <span className="flex items-baseline gap-2">
            {text("graphicsQuality")}
            {autoMode && (
              <span className="text-[11px] font-bold text-[#9da3ab]">{text("autoLevel", { level: settings.quality })}</span>
            )}
          </span>
        }
      >
        <Slider
          min={1}
          max={MAX_QUALITY}
          value={settings.quality}
          disabled={autoMode}
          onChange={(quality) => patch({ quality, ...clearPreset })}
          ariaLabel={text("graphicsQuality")}
        />
      </SettingRow>

      <SettingRow label={text("cameraMode")}>
        <SelectPill
          value={settings.cameraMode}
          options={CAMERA_MODES}
          labels={{ classic: text("cameraClassic"), free: text("cameraFree"), first: text("cameraFirstPerson") }}
          onChange={(cameraMode) => patch({ cameraMode })}
          title={text("cameraMode")}
        />
      </SettingRow>

      <SettingRow label={text("controlScheme")}>
        <SelectPill
          value={settings.controlScheme}
          options={CONTROL_SCHEMES}
          labels={{ keyboard: text("controlsKeyboard"), arrows: text("controlsArrows"), mouse: text("controlsMouse") }}
          onChange={(controlScheme) => patch({ controlScheme })}
          title={text("controlScheme")}
        />
      </SettingRow>

      <SettingRow label={text("fullscreen")}>
        <Toggle
          checked={settings.fullscreen}
          onChange={(fullscreen) => patch({ fullscreen })}
          label={text("fullscreen")}
        />
      </SettingRow>

      <SettingRow label={text("shadows")}>
        <Toggle
          checked={settings.shadows}
          onChange={(shadows) => patch({ shadows, ...clearPreset })}
          label={text("shadows")}
        />
      </SettingRow>

      <SettingRow label={text("showFps")}>
        <Toggle
          checked={settings.showFps}
          onChange={(showFps) => patch({ showFps })}
          label={text("showFps")}
        />
      </SettingRow>

      <SettingRow label={text("cameraSensitivity")}>
        <Slider
          min={0}
          max={100}
          value={sensitivityToPercent(settings.sensitivity)}
          onChange={(percent) => patch({ sensitivity: percentToSensitivity(percent) })}
          ariaLabel={text("cameraSensitivity")}
        />
      </SettingRow>

      {gameAudioSupported && (
        <SettingRow label={text("mute")}>
          <Toggle checked={muted} onChange={onToggleMute} label={text("mute")} />
        </SettingRow>
      )}

      <SettingRow label={text("language")}>
        <SelectPill
          value={language}
          options={LANGUAGE_OPTIONS}
          labels={LANGUAGE_LABELS}
          onChange={setLanguage}
          title={text("language")}
        />
      </SettingRow>

      <div className="mt-4">
        <SectionTitle>{text("statistics")}</SectionTitle>
        <StatsBlock stats={stats} text={text} />
      </div>
    </div>
  );
}
