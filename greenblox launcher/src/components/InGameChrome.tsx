// GreenBlox HUD chrome aligned with the supplied UI Pack's slate glass palette.
//
// This module owns the top-bar glyphs only. The leaderboard card lives in
// `./hud/Leaderboard` — it is a full component tree of its own.
import type { ReactNode } from "react";

type IconProps = { className?: string };

type TopBarButtonProps = {
  icon: ReactNode;
  onClick: () => void;
  title: string;
};

export function TopBarButton({ icon, onClick, title }: TopBarButtonProps) {
  return (
    <button
      type="button"
      onClick={onClick}
      title={title}
      className="flex h-9 w-9 shrink-0 items-center justify-center rounded-full bg-black/70 text-white/95 shadow-[0_2px_10px_rgba(0,0,0,0.35)] backdrop-blur-md transition-all duration-150 hover:bg-black/85 hover:text-white active:scale-95"
    >
      {icon}
    </button>
  );
}

export function MenuIcon({ className = "h-5 w-5" }: IconProps) {
  return (
    <svg viewBox="0 0 24 24" className={className} fill="none" stroke="currentColor" strokeWidth={2.2} strokeLinecap="round" strokeLinejoin="round">
      <path d="M4 6h16M4 12h16M4 18h16" />
    </svg>
  );
}

export function GreenBloxLogoIcon({ className = "h-[25px] w-[25px]" }: IconProps) {
  return (
    <svg viewBox="0 0 24 24" className={className} fill="currentColor" aria-hidden="true">
      <path
        fillRule="evenodd"
        d="M12 2.5 22 21.5H2L12 2.5Zm0 8.3-3.1 5.7h6.2L12 10.8Z"
      />
    </svg>
  );
}

export function MoreIcon({ className = "h-5 w-5" }: IconProps) {
  return (
    <svg viewBox="0 0 24 24" className={className} fill="currentColor">
      <circle cx="5" cy="12" r="1.6" />
      <circle cx="12" cy="12" r="1.6" />
      <circle cx="19" cy="12" r="1.6" />
    </svg>
  );
}

export function ChatIcon({ className = "h-5 w-5" }: IconProps) {
  return (
    <svg viewBox="0 0 24 24" className={className} fill="none" stroke="currentColor" strokeWidth={2.2} strokeLinecap="round" strokeLinejoin="round">
      <path d="M7.6 18.6 4 21.4v-5.9A8.5 8.5 0 1 1 12 20.6c-1.2 0-2.4-.2-3.5-.7z" />
    </svg>
  );
}
