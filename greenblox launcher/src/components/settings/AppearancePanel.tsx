/**
 * Раздел «Внешний вид».
 *
 * Тема, акцент, плотность, типографика, радиусы, фон и эффекты. Почти все эти
 * настройки применяются к документу без перерисовки React — через `data-*`
 * атрибуты и CSS-переменные (см. `settings/applyAppearance.ts`), поэтому здесь
 * достаточно писать значения в хранилище.
 */
import { useLanguage } from "../../i18n";
import { ACCENT_PRESETS, THEMES, useSettings, type ThemeId } from "../../settings";
import {
  SegmentedRow,
  SettingRow,
  SettingsButton,
  SliderRow,
  ToggleRow,
} from "./controls";
import { SectionList, type SettingsSectionDef } from "./SectionList";
import type { SettingsPanelProps } from "./panels";

/** Раздел оформления: тема, акцент, размеры и эффекты. */
export function AppearancePanel({ query }: SettingsPanelProps) {
  const { t } = useLanguage();
  const { settings, set } = useSettings();

  const themes: SettingsSectionDef = {
    key: "themes",
    title: t("interfaceThemes"),
    terms: THEMES.map((theme) => theme.name),
    content: (
      <div className="stg-themes">
        {THEMES.map((theme) => {
          const active = settings.theme === theme.id;
          return (
            <button
              key={theme.id}
              type="button"
              aria-pressed={active}
              onClick={() => set("theme", theme.id as ThemeId)}
              className={`stg-theme${active ? " is-active" : ""}`}
            >
              <span className="stg-theme-preview" style={{ background: theme.bg }}>
                <span className="stg-theme-dot" style={{ background: theme.accent }} />
              </span>
              <span className="stg-theme-text">
                <span className="stg-theme-name">{theme.name}</span>
                <span className="stg-theme-desc">{t(theme.descKey)}</span>
              </span>
            </button>
          );
        })}
      </div>
    ),
  };

  const accent: SettingsSectionDef = {
    key: "accent",
    title: t("accentColor"),
    terms: [t("accentPresets"), t("customAccent"), t("customAccentClear")],
    content: (
      <>
        <SettingRow title={t("accentPresets")} desc={t("customAccentClear")}>
          <div className="stg-accents">
            {ACCENT_PRESETS.map((preset) => {
              const active = settings.accent.toLowerCase() === preset.color.toLowerCase();
              return (
                <button
                  key={preset.id}
                  type="button"
                  aria-label={preset.id}
                  style={{ backgroundColor: preset.color }}
                  onClick={() => set("accent", preset.color)}
                  className={`stg-accent-dot${active ? " is-active" : ""}`}
                />
              );
            })}
            <input
              type="color"
              aria-label={t("customAccent")}
              value={settings.accent || "#23d97f"}
              onChange={(event) => set("accent", event.target.value)}
              className="stg-color"
            />
            {settings.accent ? (
              <SettingsButton onClick={() => set("accent", "")}>
                {t("customAccentClear")}
              </SettingsButton>
            ) : null}
          </div>
        </SettingRow>
        <ToggleRow
          title={t("accentGradient")}
          desc={t("accentGradientDesc")}
          checked={settings.accentGradient}
          onChange={(value) => set("accentGradient", value)}
        />
      </>
    ),
  };

  const layout: SettingsSectionDef = {
    key: "layout",
    title: t("density"),
    terms: [t("fontScale"), t("cornerRadius"), t("sidebarPosition"), t("sidebarLabels"), t("compactRail")],
    content: (
      <>
        <SegmentedRow
          title={t("density")}
          options={[
            { value: "compact", label: t("compact") },
            { value: "normal", label: t("standard") },
            { value: "spacious", label: t("spacious") },
          ]}
          value={settings.density}
          onChange={(value) => set("density", value)}
        />
        <SegmentedRow
          title={t("fontScale")}
          options={[
            { value: "small", label: t("fontSmall") },
            { value: "normal", label: t("fontNormal") },
            { value: "large", label: t("fontLarge") },
            { value: "huge", label: t("fontHuge") },
          ]}
          value={settings.fontScale}
          onChange={(value) => set("fontScale", value)}
        />
        <SegmentedRow
          title={t("cornerRadius")}
          options={[
            { value: "sharp", label: t("radiusSharp") },
            { value: "soft", label: t("radiusSoft") },
            { value: "round", label: t("radiusRound") },
          ]}
          value={settings.cornerRadius}
          onChange={(value) => set("cornerRadius", value)}
        />
        <SegmentedRow
          title={t("sidebarPosition")}
          desc={t("sidebarPositionDesc")}
          options={[
            { value: "left", label: t("positionLeft") },
            { value: "right", label: t("positionRight") },
          ]}
          value={settings.sidebarPosition}
          onChange={(value) => set("sidebarPosition", value)}
        />
        <SegmentedRow
          title={t("avatarShape")}
          desc={t("avatarShapeDesc")}
          options={[
            { value: "circle", label: t("shapeCircle") },
            { value: "squircle", label: t("shapeSquircle") },
          ]}
          value={settings.avatarShape}
          onChange={(value) => set("avatarShape", value)}
        />
        <ToggleRow
          title={t("sidebarLabels")}
          desc={t("sidebarLabelsDesc")}
          checked={settings.sidebarLabels}
          onChange={(value) => set("sidebarLabels", value)}
        />
        <ToggleRow
          title={t("compactRail")}
          desc={t("compactRailDesc")}
          checked={settings.compactRail}
          onChange={(value) => set("compactRail", value)}
        />
      </>
    ),
  };

  const background: SettingsSectionDef = {
    key: "background",
    title: t("background"),
    hint: t("backgroundDesc"),
    terms: [t("panelOpacity"), t("blurStrength"), t("animatedBackground")],
    content: (
      <>
        <SegmentedRow
          title={t("background")}
          desc={t("backgroundDesc")}
          options={[
            { value: "none", label: t("backgroundNone") },
            { value: "grid", label: t("backgroundGrid") },
            { value: "dots", label: t("backgroundDots") },
            { value: "aurora", label: t("backgroundAurora") },
          ]}
          value={settings.background}
          onChange={(value) => set("background", value)}
        />
        <SliderRow
          title={t("panelOpacity")}
          desc={t("panelOpacityDesc")}
          min={40}
          max={100}
          value={settings.panelOpacity}
          formatValue={(value) => `${value}%`}
          onChange={(value) => set("panelOpacity", value)}
        />
        <SliderRow
          title={t("blurStrength")}
          desc={t("blurStrengthDesc")}
          min={0}
          max={40}
          value={settings.blurStrength}
          formatValue={(value) => `${value}px`}
          onChange={(value) => set("blurStrength", value)}
        />
        <ToggleRow
          title={t("animatedBackground")}
          desc={t("animatedBackgroundDesc")}
          checked={settings.animatedBackground}
          onChange={(value) => set("animatedBackground", value)}
        />
      </>
    ),
  };

  const effects: SettingsSectionDef = {
    key: "effects",
    title: t("glassEffects"),
    terms: [
      t("grainOverlay"),
      t("animations"),
      t("reducedMotion"),
      t("showTilesGlow"),
      t("cardShadow"),
      t("compactCards"),
    ],
    content: (
      <>
        <ToggleRow
          title={t("glassEffects")}
          desc={t("glassEffectsDesc")}
          checked={settings.glassEffects}
          onChange={(value) => set("glassEffects", value)}
        />
        <ToggleRow
          title={t("grainOverlay")}
          desc={t("grainOverlayDesc")}
          checked={settings.grainOverlay}
          onChange={(value) => set("grainOverlay", value)}
        />
        <ToggleRow
          title={t("animations")}
          desc={t("animationsDesc")}
          checked={settings.animations}
          onChange={(value) => set("animations", value)}
        />
        <ToggleRow
          title={t("reducedMotion")}
          desc={t("reducedMotionDesc")}
          checked={settings.reducedMotion}
          onChange={(value) => set("reducedMotion", value)}
        />
        <ToggleRow
          title={t("showTilesGlow")}
          desc={t("showTilesGlowDesc")}
          checked={settings.showTilesGlow}
          onChange={(value) => set("showTilesGlow", value)}
        />
        <ToggleRow
          title={t("cardShadow")}
          desc={t("cardShadowDesc")}
          checked={settings.cardShadow}
          onChange={(value) => set("cardShadow", value)}
        />
        <ToggleRow
          title={t("compactCards")}
          desc={t("compactCardsDesc")}
          checked={settings.compactCards}
          onChange={(value) => set("compactCards", value)}
        />
      </>
    ),
  };

  const accessibility: SettingsSectionDef = {
    key: "accessibility",
    title: t("highContrast"),
    terms: [t("colorBlindMode")],
    content: (
      <>
        <ToggleRow
          title={t("highContrast")}
          desc={t("highContrastDesc")}
          checked={settings.highContrast}
          onChange={(value) => set("highContrast", value)}
        />
        <SegmentedRow
          title={t("colorBlindMode")}
          desc={t("colorBlindModeDesc")}
          options={[
            { value: "none", label: t("colorBlindNone") },
            { value: "protanopia", label: t("colorBlindProtanopia") },
            { value: "deuteranopia", label: t("colorBlindDeuteranopia") },
            { value: "tritanopia", label: t("colorBlindTritanopia") },
          ]}
          value={settings.colorBlind}
          onChange={(value) => set("colorBlind", value)}
        />
      </>
    ),
  };

  return (
    <SectionList
      query={query}
      sections={[themes, accent, layout, background, effects, accessibility]}
    />
  );
}
