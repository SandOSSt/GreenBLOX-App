// Glyphs used only by the in-game HUD (leaderboard card).
// Stat glyphs (coin / skull / flag) are intentionally NOT duplicated here — the
// card imports them from MenuIcons so the HUD and the Esc-menu «Игроки» roster
// share one icon set, exactly like they share one roster.

import type { ReactNode } from "react";

type IconProps = {
  className?: string;
  /** Accessible label; also becomes the hover tooltip. */
  title?: string;
};

/** Filled 24×24 glyph — the shape is the icon, no stroke pass. */
function Glyph({ className = "h-4 w-4", title, children }: IconProps & { children: ReactNode }) {
  return (
    <svg
      className={className}
      viewBox="0 0 24 24"
      fill="currentColor"
      role={title ? "img" : undefined}
      aria-label={title}
      aria-hidden={title ? undefined : "true"}
    >
      {title && <title>{title}</title>}
      {children}
    </svg>
  );
}

/** Outline 24×24 glyph — for shapes whose interior must stay open. */
function StrokeGlyph({
  className = "h-4 w-4",
  title,
  strokeWidth = 2,
  children,
}: IconProps & { strokeWidth?: number; children: ReactNode }) {
  return (
    <svg
      className={className}
      viewBox="0 0 24 24"
      fill="none"
      stroke="currentColor"
      strokeWidth={strokeWidth}
      strokeLinecap="round"
      strokeLinejoin="round"
      role={title ? "img" : undefined}
      aria-label={title}
      aria-hidden={title ? undefined : "true"}
    >
      {title && <title>{title}</title>}
      {children}
    </svg>
  );
}

/** Host marker — the player who created the session. */
export function IconCrown({ className, title }: IconProps) {
  return (
    <Glyph className={className} title={title}>
      <path d="M3 8.4 6.7 11 12 3.8 17.3 11 21 8.4l-1.7 9.2a1.6 1.6 0 0 1-1.6 1.3H7.3a1.6 1.6 0 0 1-1.6-1.3L3 8.4z" />
    </Glyph>
  );
}

/** Collapse / expand affordance for the leaderboard header. */
export function IconChevron({ className, title }: IconProps) {
  return (
    <StrokeGlyph className={className} title={title} strokeWidth={2.6}>
      <path d="M6 9.5 12 15.5 18 9.5" />
    </StrokeGlyph>
  );
}

/** Copy the session code to the clipboard. */
export function IconCopy({ className, title }: IconProps) {
  return (
    <StrokeGlyph className={className} title={title}>
      <rect x="9" y="9" width="12" height="12" rx="2.6" />
      <path d="M15 5.6A2.6 2.6 0 0 0 12.4 3H6.6A3.6 3.6 0 0 0 3 6.6v5.8A2.6 2.6 0 0 0 5.6 15" />
    </StrokeGlyph>
  );
}

/** Confirmation tick shown right after the code was copied. */
export function IconTick({ className, title }: IconProps) {
  return (
    <StrokeGlyph className={className} title={title} strokeWidth={2.8}>
      <path d="M5 13l4.5 4.5L19 7" />
    </StrokeGlyph>
  );
}

/** Winner marker — the player who finished the run. */
export function IconTrophy({ className, title }: IconProps) {
  return (
    <StrokeGlyph className={className} title={title}>
      <path d="M7.5 3h9v6a4.5 4.5 0 0 1-9 0V3z" />
      <path d="M7.5 4.6H4.4v1.2a4.1 4.1 0 0 0 3.1 3.9M16.5 4.6h3.1v1.2a4.1 4.1 0 0 1-3.1 3.9" />
      <path d="M12 13.5V17M9.6 17h4.8v3.4H9.6zM7.6 20.4h8.8" />
    </StrokeGlyph>
  );
}
