import { useCallback, useEffect, useMemo, useRef, useState } from "react";
import { DEFAULT_AVATAR, type AvatarColors } from "../game/Avatar";
import type { ImportLanguage } from "../game/imports";
import { GameMenu, type GameMenuSettings, type MenuPlayer, type MenuTabId } from "./GameMenu";
import { useGameText } from "../i18n/game";
import { menuSettingsFromLauncher } from "./game-menu/types";
import { ChatIcon, GreenBloxLogoIcon } from "./InGameChrome";
import { InGameChat } from "./InGameChat";
import { Leaderboard } from "./hud/Leaderboard";
import { useSettings } from "../settings";
import { games } from "../data";
import { GAME_INVITE_IMAGE_STORAGE_KEY } from "../social/gameInvite";
import { socialApi, type SessionChatMessage } from "../social/api";
import { useVoiceChat } from "../social/useVoiceChat";
import type { NativeHudCommand, NativeHudState } from "../config/server";

function MicrophoneIcon({ muted }: { muted: boolean }) {
  return (
    <svg viewBox="0 0 24 24" className="h-5 w-5" fill="none" stroke="currentColor" strokeWidth={1.9} strokeLinecap="round" strokeLinejoin="round">
      <rect x="9" y="3" width="6" height="11" rx="3" />
      <path d="M5.5 11.5a6.5 6.5 0 0 0 13 0M12 18v3M8.5 21h7" />
      {muted && <path d="m4 4 16 16" />}
    </svg>
  );
}

function avatarColorsToHex(colors: AvatarColors): Record<string, string> {
  return Object.fromEntries(
    Object.entries(colors).map(([key, value]) => [key, `#${value.toString(16).padStart(6, "0")}`]),
  );
}

function launcherQualityForLevel(level: number): "low" | "medium" | "high" | "ultra" {
  if (level <= 3) return "low";
  if (level <= 6) return "medium";
  if (level <= 8) return "high";
  return "ultra";
}

export default function NativeGameHud() {
  const text = useGameText();
  const { settings: launcherSettings, update: updateLauncherSettings } = useSettings();
  const [state, setState] = useState<NativeHudState | null>(null);
  const [showMenu, setShowMenu] = useState(false);
  const [showChat, setShowChat] = useState(false);
  const [menuTab, setMenuTab] = useState<MenuTabId>("people");
  const [menuSettings, setMenuSettings] = useState<GameMenuSettings>(() =>
    ({
      ...menuSettingsFromLauncher(launcherSettings.quality, launcherSettings.shadows),
      showFps: launcherSettings.fpsCounter,
      volume: Math.round(launcherSettings.masterVolume / 10),
      fullscreen: launcherSettings.displayMode !== "windowed",
    })
  );
  const [avatarColors, setAvatarColors] = useState<AvatarColors>(DEFAULT_AVATAR);
  const [chatDraft, setChatDraft] = useState("");
  const [toast, setToast] = useState("");
  const gameImage = useMemo(
    () =>
      localStorage.getItem(GAME_INVITE_IMAGE_STORAGE_KEY) ||
      games.find((game) => game.title === state?.title)?.image,
    [state?.title],
  );
  const toastTimer = useRef<number | null>(null);
  const previousVolumeRef = useRef<number | null>(null);
  const keyboardCaptureRef = useRef(false);
  keyboardCaptureRef.current = showMenu || showChat;

  const flash = useCallback((message: string) => {
    setToast(message);
    if (toastTimer.current !== null) window.clearTimeout(toastTimer.current);
    toastTimer.current = window.setTimeout(() => setToast(""), 3200);
  }, []);

  const sendCommand = useCallback(async (command: NativeHudCommand) => {
    const result = await window.greenbloxDesktop?.nativeHudCommand?.(command);
    if (!result?.ok) flash(result?.error || "Не удалось выполнить действие Native Engine.");
  }, [flash]);

  useEffect(() => {
    const unsubscribe = window.greenbloxDesktop?.onNativeHudState?.(setState);
    return () => unsubscribe?.();
  }, []);

  useEffect(() => {
    if (!state?.settings) return;
    setMenuSettings((current) => ({ ...current, ...state.settings }));
  }, [state?.settings]);

  const handleHudKey = useCallback((key: "Escape" | "Slash") => {
    if (key === "Escape") {
      setShowChat(false);
      setShowMenu((open) => !open);
    } else if (!showMenu && menuSettings.showChat) {
      setShowChat(true);
    }
  }, [menuSettings.showChat, showMenu]);

  useEffect(() => {
    const onKeyDown = (event: KeyboardEvent) => {
      if (event.code === "Escape") {
        event.preventDefault();
        handleHudKey("Escape");
      } else if (event.code === "Slash" && !showMenu) {
        event.preventDefault();
        handleHudKey("Slash");
      }
    };
    window.addEventListener("keydown", onKeyDown);
    const unsubscribe = window.greenbloxDesktop?.onNativeHudKey?.(handleHudKey);
    return () => {
      window.removeEventListener("keydown", onKeyDown);
      unsubscribe?.();
    };
  }, [handleHudKey, showMenu]);

  useEffect(() => {
    if (!showMenu) return;
    const onMenuShortcut = (event: KeyboardEvent) => {
      if (event.repeat || event.altKey || event.ctrlKey || event.metaKey || event.shiftKey) return;
      const target = event.target;
      if (
        target instanceof HTMLElement &&
        (target.isContentEditable ||
          target.closest("input, textarea, select, [role='combobox'], [role='listbox'], [contenteditable='true']"))
      ) {
        return;
      }
      if (document.querySelector('[role="listbox"]')) return;

      const key = event.key.toLowerCase();
      if (key === "l") {
        event.preventDefault();
        void sendCommand({ type: "close" });
      } else if (key === "r") {
        event.preventDefault();
        void sendCommand({ type: "respawn" });
      }
    };
    window.addEventListener("keydown", onMenuShortcut);
    return () => window.removeEventListener("keydown", onMenuShortcut);
  }, [sendCommand, showMenu]);

  useEffect(() => {
    void sendCommand({ type: "menu", open: showMenu });
  }, [sendCommand, showMenu]);

  useEffect(() => {
    const previous = {
      html: document.documentElement.style.backgroundColor,
      body: document.body.style.backgroundColor,
      root: document.getElementById("root")?.style.backgroundColor ?? "",
    };
    document.documentElement.style.backgroundColor = "transparent";
    document.body.style.backgroundColor = "transparent";
    const root = document.getElementById("root");
    if (root) root.style.backgroundColor = "transparent";
    return () => {
      document.documentElement.style.backgroundColor = previous.html;
      document.body.style.backgroundColor = previous.body;
      if (root) root.style.backgroundColor = previous.root;
    };
  }, []);

  useEffect(() => {
    const publishHitAreas = () => {
      const areas = Array.from(document.querySelectorAll<HTMLElement>(
        "[data-native-hud-hit], button, input, textarea, select, [role='button']",
      )).flatMap((element) => {
        const bounds = element.getBoundingClientRect();
        if (bounds.width <= 0 || bounds.height <= 0) return [];
        return [{
          x: bounds.left,
          y: bounds.top,
          width: bounds.width,
          height: bounds.height,
        }];
      });
      window.greenbloxDesktop?.reportNativeHudHitAreas?.(areas, keyboardCaptureRef.current);
    };
    const observer = new MutationObserver(publishHitAreas);
    observer.observe(document.getElementById("root") ?? document.body, {
      childList: true,
      subtree: true,
      attributes: true,
    });
    const interval = window.setInterval(publishHitAreas, 250);
    window.addEventListener("resize", publishHitAreas);
    publishHitAreas();
    return () => {
      observer.disconnect();
      window.clearInterval(interval);
      window.removeEventListener("resize", publishHitAreas);
      window.greenbloxDesktop?.reportNativeHudHitAreas?.([], false);
    };
  }, []);

  useEffect(() => () => {
    if (toastTimer.current !== null) window.clearTimeout(toastTimer.current);
  }, []);

  const multiplayer = Boolean(state?.sessionId && state.connected);
  const myUserId = state?.userId || null;
  const players: MenuPlayer[] = useMemo(() => (state?.players ?? []).map((player) => ({
    userId: player.userId,
    name: player.name,
    avatarColor: player.avatarColor || "#23d97f",
    coins: player.coins,
    deaths: player.deaths,
    stage: player.stage,
    won: player.won,
    isMe: player.userId === myUserId,
  })), [myUserId, state?.players]);
  const chatMessages: SessionChatMessage[] = useMemo(() => (state?.messages ?? []).map((message) => ({
    ...message,
    sessionId: state?.sessionId ?? "",
  })), [state?.messages, state?.sessionId]);
  const voiceChat = useVoiceChat({
    enabled:
      multiplayer &&
      Boolean(state?.voiceEnabled) &&
      launcherSettings.voiceChatEnabled &&
      launcherSettings.microphoneEnabled &&
      launcherSettings.micVolume > 0,
    sessionId: state?.sessionId || null,
    myUserId,
    peerIds: (state?.players ?? []).map((player) => player.userId),
    micEnabled: launcherSettings.microphoneEnabled,
    micVolume: launcherSettings.micVolume,
    voiceVolume: launcherSettings.voiceVolume * (launcherSettings.masterVolume / 100),
    voiceActivation: launcherSettings.voiceActivation,
    noiseSuppression: launcherSettings.noiseSuppression,
    echoCancellation: launcherSettings.echoCancellation,
  });

  useEffect(() => {
    if (voiceChat.error) flash(voiceChat.error);
  }, [flash, voiceChat.error]);

  const sendChat = useCallback(async (message: string) => {
    if (!state?.sessionId) return;
    try {
      await socialApi.sendSessionChat(state.sessionId, message);
      setChatDraft("");
    } catch (error) {
      flash(error instanceof Error ? error.message : "Не удалось отправить сообщение.");
    }
  }, [flash, state?.sessionId]);

  const handleAddFriend = useCallback(async (userId: number) => {
    try {
      await socialApi.sendFriendRequest(userId);
      flash("✓ Заявка в друзья отправлена");
    } catch (error) {
      flash(error instanceof Error ? error.message : "Не удалось отправить заявку в друзья.");
    }
  }, [flash]);

  const handleReport = useCallback(async (
    userId: number,
    report: { reason: string; details: string },
  ) => {
    const target = players.find((player) => player.userId === userId);
    try {
      await socialApi.report(userId, {
        reason: report.reason,
        details: [
          `Контекст: игра «${state?.title ?? "GreenBlox"}»`,
          `Цель: ${target?.name ?? userId}`,
          report.details.trim(),
        ].filter(Boolean).join("\n"),
        severity: "medium",
      });
      flash(text("reportSent", { name: target?.name ?? String(userId) }));
      return true;
    } catch (error) {
      flash(error instanceof Error ? error.message : text("reportFailed"));
      return false;
    }
  }, [flash, players, state?.title, text]);

  return (
    <main
      className={`pointer-events-none fixed inset-0 overflow-hidden bg-transparent text-white ${
        menuSettings.cameraMode === "first" && !showMenu && !showChat
          ? "gb-native-hud-first-person"
          : ""
      }`}
    >
      <div className="pointer-events-auto absolute left-3 top-3 z-30 flex items-center gap-1 rounded-full bg-[#243038]/95 px-2.5 py-1 shadow-[0_4px_16px_rgba(0,0,0,0.2)] backdrop-blur-md">
        <button
          type="button"
          onClick={() => {
            setShowChat(false);
            setMenuTab("people");
            setShowMenu(true);
          }}
          title={text("tabPlayers")}
          className="flex h-11 w-11 shrink-0 items-center justify-center rounded-full text-white/95 transition-colors hover:bg-white/10 hover:text-white"
        >
          <GreenBloxLogoIcon />
        </button>
        {multiplayer && menuSettings.showChat && (
          <button
            type="button"
            onClick={() => {
              setShowMenu(false);
              setShowChat((open) => !open);
            }}
            title={text("tabChat")}
            className="flex h-11 w-11 shrink-0 items-center justify-center rounded-full text-white/95 transition-colors hover:bg-white/10 hover:text-white"
          >
            <ChatIcon className="h-5 w-5" />
          </button>
        )}
        {multiplayer && state?.voiceEnabled && launcherSettings.voiceChatEnabled &&
          launcherSettings.microphoneEnabled && launcherSettings.micVolume > 0 && (
            <button
              type="button"
              onClick={() => void voiceChat.toggleMic()}
              title={voiceChat.micOn ? "Выключить микрофон" : "Включить микрофон"}
              aria-label={voiceChat.micOn ? "Выключить микрофон" : "Включить микрофон"}
              aria-pressed={voiceChat.micOn}
              className={`flex h-11 w-11 shrink-0 items-center justify-center rounded-full transition-colors ${
                voiceChat.micOn ? "bg-[#00B06F] text-white" : "text-white/95 hover:bg-white/10"
              }`}
            >
              <MicrophoneIcon muted={!voiceChat.micOn} />
            </button>
          )}
      </div>

      <div className="pointer-events-auto">
        <Leaderboard
          players={players}
          sessionCode={state?.code || undefined}
          collapsed={!menuSettings.showLeaderboard}
          onToggleCollapsed={() =>
            setMenuSettings((current) => ({
              ...current,
              showLeaderboard: !current.showLeaderboard,
            }))
          }
        />
      </div>

      {showChat && menuSettings.showChat && multiplayer && (
        <InGameChat
          myUserId={myUserId}
          messages={chatMessages}
          onSend={(message) => void sendChat(message)}
          draft={chatDraft}
          setDraft={setChatDraft}
          onClose={() => setShowChat(false)}
        />
      )}

      {showMenu && (
        <div data-native-hud-hit className="absolute inset-0 z-50 pointer-events-auto">
          <GameMenu
            stats={null}
            title={state?.title ?? "GreenBlox"}
            gameImage={gameImage}
            players={players}
            maxPlayers={8}
            joinCode={state?.code || undefined}
            avatarColors={avatarColors}
            settings={menuSettings}
            explorerRoot={null}
            loadedImports={[]}
            chatMessages={chatMessages}
            chatDraft={chatDraft}
            onChatDraftChange={setChatDraft}
            onSendChat={(message) => void sendChat(message)}
            onAvatarChange={(colors) => {
              setAvatarColors(colors);
              void sendCommand({ type: "avatar", colors: avatarColorsToHex(colors) });
            }}
            onSettingsChange={(next) => {
              if (!next.showChat) setShowChat(false);
              const settingsPatch: Partial<typeof launcherSettings> = {};
              if (next.shadows !== menuSettings.shadows) {
                settingsPatch.shadows = next.shadows;
              }
              if (next.showFps !== menuSettings.showFps) {
                settingsPatch.fpsCounter = next.showFps;
              }
              if (next.fullscreen !== menuSettings.fullscreen) {
                settingsPatch.displayMode = next.fullscreen
                  ? launcherSettings.displayMode === "borderless" ? "borderless" : "fullscreen"
                  : "windowed";
              }
              if (next.quality !== menuSettings.quality) {
                settingsPatch.quality = launcherQualityForLevel(next.quality);
              } else if (
                next.graphicsMode !== menuSettings.graphicsMode &&
                next.graphicsMode !== "auto"
              ) {
                settingsPatch.quality = next.graphicsMode;
              }
              if (Object.keys(settingsPatch).length > 0) {
                updateLauncherSettings(settingsPatch);
              }

              setMenuSettings(next);
              void sendCommand({
                type: "settings",
                shadows: next.shadows,
                showFps: next.showFps,
                sensitivity: next.sensitivity,
                cameraMode: next.cameraMode,
                controlScheme: next.controlScheme,
                fullscreen: next.fullscreen,
                quality: next.quality,
                clouds: next.clouds,
              });
            }}
            onLoadImport={(language: ImportLanguage) =>
              flash(`Импорт ${language} пока недоступен в Native Engine.`)
            }
            onUnloadImport={(language: ImportLanguage) =>
              flash(`Импорт ${language} пока недоступен в Native Engine.`)
            }
            on1CBuy={() => flash("Покупки из внутриигрового меню пока недоступны в Native Engine.")}
            onTeleport={(x, y, z) => void sendCommand({ type: "teleport", x, y, z })}
            onRespawn={() => void sendCommand({ type: "respawn" })}
            onRestart={() => flash("Полный перезапуск игры пока недоступен в Native Engine.")}
            onLeave={() => void sendCommand({ type: "close" })}
            onClose={() => setShowMenu(false)}
            muted={launcherSettings.masterVolume === 0}
            onToggleMute={() => {
              if (launcherSettings.masterVolume === 0) {
                updateLauncherSettings({ masterVolume: previousVolumeRef.current ?? 80 });
                previousVolumeRef.current = null;
              } else {
                previousVolumeRef.current = launcherSettings.masterVolume;
                updateLauncherSettings({ masterVolume: 0 });
              }
            }}
            myUserId={myUserId}
            voiceEnabled={Boolean(state?.voiceEnabled)}
            voiceChatEnabled={launcherSettings.voiceChatEnabled}
            microphoneEnabled={launcherSettings.microphoneEnabled}
            micVolume={launcherSettings.micVolume}
            voiceVolume={launcherSettings.voiceVolume}
            voiceActivation={launcherSettings.voiceActivation}
            noiseSuppression={launcherSettings.noiseSuppression}
            echoCancellation={launcherSettings.echoCancellation}
            micOn={voiceChat.micOn}
            connectedPeers={voiceChat.connectedPeers}
            onToggleMic={() => void voiceChat.toggleMic()}
            onVoiceSettingsChange={(patch) => updateLauncherSettings(patch)}
            onAddFriend={handleAddFriend}
            onReport={handleReport}
            gameAudioSupported={false}
            initialTab={menuTab}
          />
        </div>
      )}

      {toast && (
        <div role="status" className="pointer-events-none absolute left-1/2 top-16 z-[70] -translate-x-1/2 rounded-xl border border-white/10 bg-black/75 px-4 py-2 text-sm text-white shadow-xl backdrop-blur-md">
          {toast}
        </div>
      )}
    </main>
  );
}
