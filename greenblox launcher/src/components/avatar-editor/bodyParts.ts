import type { AvatarBodyPartRow } from "./types";

/**
 * Строки панели «Цвета тела» — части аватара сверху вниз, в том порядке, как
 * они расположены на 3D-модели: голова, торс, футболка, руки, ноги.
 */
export const AVATAR_BODY_PART_ROWS: AvatarBodyPartRow[] = [
  { part: "head", labelKey: "avatarEditorPartHead" },
  { part: "torso", labelKey: "avatarEditorPartTorso" },
  { part: "shirt", labelKey: "avatarEditorPartShirt" },
  { part: "leftArm", labelKey: "avatarEditorPartLeftArm" },
  { part: "rightArm", labelKey: "avatarEditorPartRightArm" },
  { part: "leftLeg", labelKey: "avatarEditorPartLeftLeg" },
  { part: "rightLeg", labelKey: "avatarEditorPartRightLeg" },
];

/** Быстрая палитра для части тела: классические цвета + нейтральные оттенки. */
export const BODY_COLOR_PRESETS: string[] = [
  "#f5cd30",
  "#f3c000",
  "#d97706",
  "#c2410c",
  "#b91c1c",
  "#7c3aed",
  "#0ea5e9",
  "#1ed760",
  "#4b6b3b",
  "#a3a3a3",
  "#f2f3f5",
  "#121214",
];
