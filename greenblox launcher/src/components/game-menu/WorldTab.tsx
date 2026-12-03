// «Мир» tab — thin wrapper around the existing ExplorerTree so the working
// click-to-teleport feature survives the mockup rebuild.

import { ExplorerTree, type ExplorerNode } from "../ExplorerPanel";
import { EmptyState, SectionTitle } from "./controls";
import { useGameText } from "../../i18n/game";

export function WorldTab({
  root,
  onTeleport,
}: {
  root: ExplorerNode | null;
  onTeleport: (x: number, y: number, z: number) => void;
}) {
  const text = useGameText();
  return (
    <div>
      <SectionTitle>{text("worldMap")}</SectionTitle>
      {root ? (
        <ExplorerTree root={root} onTeleport={onTeleport} />
      ) : (
        <EmptyState>{text("worldNotLoaded")}</EmptyState>
      )}
    </div>
  );
}
