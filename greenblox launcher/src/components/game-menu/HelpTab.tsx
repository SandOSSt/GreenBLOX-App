// «Справка» tab — key reference built from the mockup's `.h` / `.key` rows.
// Only shortcuts that are actually wired up appear here: movement, jump,
// camera, zoom, sprint, build mode, checkpoint respawn, chat, menu, exit.

import { HelpRow, KeyChip, SectionTitle } from "./controls";
import { useGameText } from "../../i18n/game";

type HelpEntry = {
  action: string;
  keys: string[];
};

function KeyList({ keys }: { keys: string[] }) {
  return (
    <>
      {keys.map((key) => (
        <KeyChip key={key}>{key}</KeyChip>
      ))}
    </>
  );
}

export function HelpTab() {
  const text = useGameText();
  const movementKeys: HelpEntry[] = [
    { action: text("movement"), keys: ["W", "A", "S", "D"] },
    { action: text("jump"), keys: [text("spacebar")] },
    { action: text("cameraTurn"), keys: [text("rightMouse")] },
    { action: text("zoom"), keys: [text("mouseWheel")] },
    { action: text("sprint"), keys: ["Shift"] },
  ];
  const actionKeys: HelpEntry[] = [
    { action: text("buildMode"), keys: ["B"] },
    { action: text("checkpoint"), keys: ["R"] },
    { action: text("tabChat"), keys: ["/"] },
    { action: text("tabSettings"), keys: ["Esc"] },
    { action: text("exitGame"), keys: ["L"] },
  ];
  return (
    <div>
      <SectionTitle>{text("controls")}</SectionTitle>
      {movementKeys.map((entry) => (
        <HelpRow key={entry.action} action={entry.action}>
          <KeyList keys={entry.keys} />
        </HelpRow>
      ))}

      <div className="mt-5">
        <SectionTitle>{text("actions")}</SectionTitle>
        {actionKeys.map((entry) => (
          <HelpRow key={entry.action} action={entry.action}>
            <KeyList keys={entry.keys} />
          </HelpRow>
        ))}
      </div>

      <div className="mt-4 rounded-[12px] border border-[#00b06f]/25 bg-[#00b06f]/10 p-3.5">
        <div className="text-[12px] font-extrabold text-[#00d97e]">{text("tip")}</div>
        <div className="mt-1 text-[12px] font-semibold leading-relaxed text-[#c9cdd3]">
          {text("helpTip")}
        </div>
      </div>
    </div>
  );
}
