/**
 * Раздел «Графика».
 *
 * Качество рендера, экран, визуальные эффекты и железо. Часть значений (яркость,
 * размытие) применяется к документу через `applyAppearance`, поэтому панели
 * достаточно записать значение в хранилище.
 */
import { useLanguage } from "../../i18n";
import { useSettings } from "../../settings";
import { SegmentedRow, SliderRow, ToggleRow } from "./controls";
import { SectionList, type SettingsSectionDef } from "./SectionList";
import type { SettingsPanelProps } from "./panels";

/** Разделы вкладки: качество, экран, рендеринг, эффекты и железо. */
export function GraphicsPanel({ query }: SettingsPanelProps) {
  const { t } = useLanguage();
  const { settings, set } = useSettings();

  const quality: SettingsSectionDef = {
    key: "quality",
    title: t("quality"),
    terms: [
      t("qualityLow"),
      t("qualityMedium"),
      t("qualityHigh"),
      t("qualityUltra"),
      t("resolutionScale"),
      t("textureQuality"),
      t("shadowQuality"),
      t("characterQuality"),
      t("renderDistance"),
    ],
    content: (
      <>
        <SegmentedRow
          title={t("quality")}
          options={[
            { value: "low", label: t("qualityLow") },
            { value: "medium", label: t("qualityMedium") },
            { value: "high", label: t("qualityHigh") },
            { value: "ultra", label: t("qualityUltra") },
          ]}
          value={settings.quality}
          onChange={(value) => set("quality", value)}
        />
        <SliderRow
          title={t("resolutionScale")}
          desc={t("resolutionScaleDesc")}
          min={50}
          max={100}
          value={settings.resolutionScale}
          formatValue={(value) => `${value}%`}
          onChange={(value) => set("resolutionScale", value)}
        />
        <SegmentedRow
          title={t("textureQuality")}
          options={[
            { value: "low", label: t("texturesLow") },
            { value: "medium", label: t("texturesMedium") },
            { value: "high", label: t("texturesHigh") },
          ]}
          value={settings.textureQuality}
          onChange={(value) => set("textureQuality", value)}
        />
        <SegmentedRow
          title={t("shadowQuality")}
          desc={t("shadowQualityDesc")}
          options={[
            { value: "low", label: t("qualityLow") },
            { value: "medium", label: t("qualityMedium") },
            { value: "high", label: t("qualityHigh") },
          ]}
          value={settings.shadowQuality}
          onChange={(value) => set("shadowQuality", value)}
        />
        <SegmentedRow
          title={t("characterQuality")}
          desc={t("characterQualityDesc")}
          options={[
            { value: "low", label: t("qualityLow") },
            { value: "medium", label: t("qualityMedium") },
            { value: "high", label: t("qualityHigh") },
          ]}
          value={settings.characterQuality}
          onChange={(value) => set("characterQuality", value)}
        />
        <SegmentedRow
          title={t("renderDistance")}
          options={[
            { value: "near", label: t("renderDistanceNear") },
            { value: "normal", label: t("renderDistanceNormal") },
            { value: "far", label: t("renderDistanceFar") },
            { value: "extreme", label: t("renderDistanceExtreme") },
          ]}
          value={settings.renderDistance}
          onChange={(value) => set("renderDistance", value)}
        />
      </>
    ),
  };

  const display: SettingsSectionDef = {
    key: "display",
    title: t("sectionDisplay"),
    terms: [
      t("displayMode"),
      t("windowed"),
      t("borderless"),
      t("fullscreen"),
      t("fps"),
      t("unlimited"),
      t("backgroundFpsLimit"),
      t("vsync"),
      t("fpsCounter"),
    ],
    content: (
      <>
        <SegmentedRow
          title={t("displayMode")}
          options={[
            { value: "windowed", label: t("windowed") },
            { value: "borderless", label: t("borderless") },
            { value: "fullscreen", label: t("fullscreen") },
          ]}
          value={settings.displayMode}
          onChange={(value) => set("displayMode", value)}
        />
        <SegmentedRow
          title={t("fps")}
          options={[
            { value: "30", label: "30" },
            { value: "60", label: "60" },
            { value: "120", label: "120" },
            { value: "unlimited", label: t("unlimited") },
          ]}
          value={settings.fpsLimit}
          onChange={(value) => set("fpsLimit", value)}
        />
        <ToggleRow
          title={t("backgroundFpsLimit")}
          desc={t("backgroundFpsLimitDesc")}
          checked={settings.backgroundFpsLimit}
          onChange={(value) => set("backgroundFpsLimit", value)}
        />
        <ToggleRow
          title={t("vsync")}
          desc={t("vsyncDesc")}
          checked={settings.vsync}
          onChange={(value) => set("vsync", value)}
        />
        <ToggleRow
          title={t("fpsCounter")}
          desc={t("fpsCounterDesc")}
          checked={settings.fpsCounter}
          onChange={(value) => set("fpsCounter", value)}
        />
      </>
    ),
  };

  const rendering: SettingsSectionDef = {
    key: "rendering",
    title: t("sectionRendering"),
    terms: [
      t("shadows"),
      t("antiAliasing"),
      t("ambientOcclusion"),
      t("waterReflections"),
      t("fieldOfView"),
      t("brightness"),
    ],
    content: (
      <>
        <ToggleRow
          title={t("shadows")}
          desc={t("shadowsDesc")}
          checked={settings.shadows}
          onChange={(value) => set("shadows", value)}
        />
        <ToggleRow
          title={t("antiAliasing")}
          desc={t("antiAliasingDesc")}
          checked={settings.antiAliasing}
          onChange={(value) => set("antiAliasing", value)}
        />
        <ToggleRow
          title={t("ambientOcclusion")}
          desc={t("ambientOcclusionDesc")}
          checked={settings.ambientOcclusion}
          onChange={(value) => set("ambientOcclusion", value)}
        />
        <ToggleRow
          title={t("waterReflections")}
          desc={t("waterReflectionsDesc")}
          checked={settings.waterReflections}
          onChange={(value) => set("waterReflections", value)}
        />
        <SliderRow
          title={t("fieldOfView")}
          desc={t("fieldOfViewDesc")}
          min={55}
          max={120}
          value={settings.fieldOfView}
          formatValue={(value) => `${value}°`}
          onChange={(value) => set("fieldOfView", value)}
        />
        <SliderRow
          title={t("brightness")}
          desc={t("brightnessDesc")}
          min={60}
          max={140}
          value={settings.brightness}
          formatValue={(value) => `${value}%`}
          onChange={(value) => set("brightness", value)}
        />
      </>
    ),
  };

  const effects: SettingsSectionDef = {
    key: "effects",
    title: t("sectionEffects"),
    terms: [t("motionBlur"), t("bloom"), t("cameraShake"), t("particleEffects")],
    content: (
      <>
        <ToggleRow
          title={t("motionBlur")}
          desc={t("motionBlurDesc")}
          checked={settings.motionBlur}
          onChange={(value) => set("motionBlur", value)}
        />
        <ToggleRow
          title={t("bloom")}
          desc={t("bloomDesc")}
          checked={settings.bloom}
          onChange={(value) => set("bloom", value)}
        />
        <ToggleRow
          title={t("cameraShake")}
          desc={t("cameraShakeDesc")}
          checked={settings.cameraShake}
          onChange={(value) => set("cameraShake", value)}
        />
        <ToggleRow
          title={t("particleEffects")}
          desc={t("particleEffectsDesc")}
          checked={settings.particleEffects}
          onChange={(value) => set("particleEffects", value)}
        />
      </>
    ),
  };

  const hardware: SettingsSectionDef = {
    key: "hardware",
    title: t("hardware"),
    terms: [t("hardwareDesc")],
    content: (
      <ToggleRow
        title={t("hardware")}
        desc={t("hardwareDesc")}
        checked={settings.hardwareAccel}
        onChange={(value) => set("hardwareAccel", value)}
      />
    ),
  };

  return (
    <SectionList
      query={query}
      sections={[quality, display, rendering, effects, hardware]}
    />
  );
}
