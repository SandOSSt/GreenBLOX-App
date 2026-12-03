// «Модули» tab — thin wrapper around the existing ImportsSection so the live
// Lua / 1C module loading stays available after the mockup rebuild.

import type { ImportInstance, ImportLanguage } from "../../game/imports";
import { ImportsSection } from "../ImportsSection";
import { SectionTitle } from "./controls";
import { useGameText } from "../../i18n/game";

export function ModulesTab({
  loaded,
  onLoad,
  onUnload,
  on1CBuy,
}: {
  loaded: ImportInstance[];
  onLoad: (language: ImportLanguage) => void;
  onUnload: (language: ImportLanguage) => void;
  on1CBuy: (itemId: string) => void;
}) {
  const text = useGameText();
  return (
    <div>
      <SectionTitle>{text("engineModules")}</SectionTitle>
      <ImportsSection
        loaded={loaded}
        onLoad={onLoad}
        onUnload={onUnload}
        on1CBuy={on1CBuy}
      />
    </div>
  );
}
