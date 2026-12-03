// Tab and action icons for the in-game UI Pack menu.

import type { ReactNode } from "react";

type IconProps = { className?: string };

function Glyph({ className, children }: IconProps & { children: ReactNode }) {
  return (
    <svg className={className} viewBox="0 0 24 24" fill="currentColor" aria-hidden="true">
      {children}
    </svg>
  );
}

/** Игроки — two people (mockup path). */
export function IconPlayers({ className }: IconProps) {
  return (
    <Glyph className={className}>
      <path d="M9 11a4 4 0 100-8 4 4 0 000 8zm8 0a3 3 0 100-6 3 3 0 000 6zM9 13c-3.3 0-7 1.7-7 4v3h14v-3c0-2.3-3.7-4-7-4zm8 0c-.4 0-.8 0-1.2.1 1.4.9 2.2 2.1 2.2 3.9v3h5v-3c0-2-3.3-4-6-4z" />
    </Glyph>
  );
}

/** Образ — single person silhouette (avatar editor). */
export function IconLook({ className }: IconProps) {
  return (
    <Glyph className={className}>
      <path d="M12 12a5 5 0 100-10 5 5 0 000 10zm0 2c-4.4 0-8 2.5-8 5.6V22h16v-2.4c0-3.1-3.6-5.6-8-5.6z" />
    </Glyph>
  );
}

/** Мир — blocky cube (mirrors the Workspace explorer tree). */
export function IconWorld({ className }: IconProps) {
  return (
    <Glyph className={className}>
      <path d="M12 2 3 7v10l9 5 9-5V7l-9-5zm0 2.3 6.2 3.4L12 11.1 5.8 7.7 12 4.3zM5 9.4l6 3.3v6.6l-6-3.3V9.4zm8 9.9v-6.6l6-3.3v6.6l-6 3.3z" />
    </Glyph>
  );
}

/** Модули — chip with pins. */
export function IconModules({ className }: IconProps) {
  return (
    <Glyph className={className}>
      <path d="M11 1h2v3h-2zM11 20h2v3h-2zM1 11h3v2H1zM20 11h3v2h-3z" />
      <path d="M8 4h8a4 4 0 014 4v8a4 4 0 01-4 4H8a4 4 0 01-4-4V8a4 4 0 014-4zm1 3a1 1 0 00-1 1v8a1 1 0 001 1h6a1 1 0 001-1V8a1 1 0 00-1-1H9z" />
    </Glyph>
  );
}

/** Чат — speech bubble. */
export function IconChat({ className }: IconProps) {
  return (
    <Glyph className={className}>
      <path d="M12 3c5 0 9 3.1 9 7s-4 7-9 7c-.9 0-1.8-.1-2.6-.3L5 20l1.2-3.4C4.2 15.2 3 13.2 3 10c0-3.9 4-7 9-7z" />
    </Glyph>
  );
}

/** Голосовой чат — микрофон в едином силуэте вкладок меню. */
export function IconVoiceChat({ className }: IconProps) {
  return (
    <Glyph className={className}>
      <rect x="9" y="2" width="6" height="12" rx="3" />
      <path d="M5 11.5a7 7 0 0 0 14 0h-2.5a4.5 4.5 0 0 1-9 0H5zM11 19h2v3h-2z" />
    </Glyph>
  );
}

/** Настройки — gear (mockup path). */
export function IconSettings({ className }: IconProps) {
  return (
    <Glyph className={className}>
      <path d="M19.4 13a7.5 7.5 0 000-2l2.1-1.6-2-3.5-2.5 1a7.6 7.6 0 00-1.7-1L14.9 3h-4l-.4 2.9a7.6 7.6 0 00-1.7 1l-2.5-1-2 3.5L6.6 11a7.5 7.5 0 000 2l-2.1 1.6 2 3.5 2.5-1c.5.4 1.1.7 1.7 1l.4 2.9h4l.4-2.9c.6-.3 1.2-.6 1.7-1l2.5 1 2-3.5L19.4 13zM12.9 15.5a3.5 3.5 0 110-7 3.5 3.5 0 010 7z" />
    </Glyph>
  );
}

/** Справка — question mark in a circle (mockup path). */
export function IconHelp({ className }: IconProps) {
  return (
    <Glyph className={className}>
      <path d="M12 2a10 10 0 100 20 10 10 0 000-20zm1 17h-2v-2h2v2zm2.1-7.8-.9.9c-.7.7-1.2 1.3-1.2 2.9h-2v-.5c0-1.1.5-2.1 1.2-2.8l1.2-1.3c.4-.3.6-.8.6-1.3 0-1.1-.9-2-2-2s-2 .9-2 2H8a4 4 0 118 0c0 .9-.4 1.7-.9 2.1z" />
    </Glyph>
  );
}

/** Recording — framed capture indicator from the UI Pack. */
export function IconRecording({ className }: IconProps) {
  return (
    <svg className={className} viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth={1.9} strokeLinecap="round" strokeLinejoin="round" aria-hidden="true">
      <path d="M8 3H4v4M16 3h4v4M20 16v4h-4M8 20H4v-4" />
      <circle cx="12" cy="12" r="3" fill="currentColor" stroke="none" />
    </svg>
  );
}

export function IconLeave({ className }: IconProps) {
  return (
    <svg className={className} viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth={1.9} strokeLinecap="round" strokeLinejoin="round" aria-hidden="true">
      <path d="M14 4h5v16h-5M10 8l-4 4 4 4M6 12h11" />
    </svg>
  );
}

export function IconReset({ className }: IconProps) {
  return (
    <svg className={className} viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth={1.9} strokeLinecap="round" strokeLinejoin="round" aria-hidden="true">
      <path d="M20 12a8 8 0 1 1-2.5-5.8M20 4v5h-5" />
    </svg>
  );
}

/** Plus used by the "add friend" player-row button. */
export function IconPlus({ className }: IconProps) {
  return (
    <svg className={className} viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth={3} strokeLinecap="round" aria-hidden="true">
      <path d="M12 5v14M5 12h14" />
    </svg>
  );
}

/** Small check mark used by the "friend added" player-row button. */
export function IconCheck({ className }: IconProps) {
  return (
    <svg className={className} viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth={3} strokeLinecap="round" strokeLinejoin="round" aria-hidden="true">
      <path d="M5 13l4.5 4.5L19 7" />
    </svg>
  );
}

/** Flag used by the player-row report button. */
export function IconFlag({ className }: IconProps) {
  return (
    <Glyph className={className}>
      <path d="M5 3.5a1 1 0 011 1V21a1 1 0 11-2 0V4.5a1 1 0 011-1z" />
      <path d="M6 4h11.6a1 1 0 01.8 1.6L16.4 9l2 3.4a1 1 0 01-.8 1.6H6V4z" />
    </Glyph>
  );
}
