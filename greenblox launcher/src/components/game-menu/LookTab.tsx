// «Образ» tab — thin wrapper around the existing AvatarEditor so the in-game
// menu keeps the working live-avatar feature it had before the mockup rebuild.

import type { AvatarColors } from "../../game/Avatar";
import { AvatarEditor } from "../AvatarEditor";
import { SectionTitle } from "./controls";
import { useGameText } from "../../i18n/game";

export function LookTab({
  colors,
  onChange,
}: {
  colors: AvatarColors;
  onChange: (colors: AvatarColors) => void;
}) {
  const text = useGameText();
  return (
    <div>
      <SectionTitle>{text("yourAvatar")}</SectionTitle>
      <p className="mb-4 text-[13px] font-semibold text-[#9da3ab]">{text("avatarDescription")}</p>
      <AvatarEditor colors={colors} onChange={onChange} />
    </div>
  );
}
