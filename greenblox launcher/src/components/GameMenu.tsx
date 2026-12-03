import { useRef, useState, type ComponentType } from "react";
import type { AvatarColors } from "../game/Avatar";
import type { ImportInstance, ImportLanguage } from "../game/imports";
import type { GameStats } from "../game/types";
import type { SessionChatMessage } from "../social/api";
import type { ExplorerNode } from "./ExplorerPanel";
import { SettingRow, Slider, Toggle } from "./game-menu/controls";
import { ChatTab } from "./game-menu/ChatTab";
import { HelpTab } from "./game-menu/HelpTab";
import { LookTab } from "./game-menu/LookTab";
import { ModulesTab } from "./game-menu/ModulesTab";
import { PlayersTab } from "./game-menu/PlayersTab";
import { RecordingTab } from "./game-menu/RecordingTab";
import { ReportTab } from "./game-menu/ReportTab";
import { SettingsTab } from "./game-menu/SettingsTab";
import { WorldTab } from "./game-menu/WorldTab";
import {
  IconHelp,
  IconFlag,
  IconLeave,
  IconPlayers,
  IconRecording,
  IconReset,
  IconSettings,
} from "./game-menu/icons";
import type { GameMenuSettings, MenuPlayer, MenuTabId } from "./game-menu/types";
import { useGameText } from "../i18n/game";

export type { GameMenuSettings, GraphicsMode, MenuPlayer, MenuTabId } from "./game-menu/types";

type TabIcon = ComponentType<{ className?: string }>;

type TabDef = {
  id: MenuTabId;
  label: string;
  Icon: TabIcon;
};

export function GameMenu({
  stats,
  title,
  gameImage,
  players,
  maxPlayers,
  joinCode,
  avatarColors,
  settings,
  explorerRoot,
  loadedImports,
  chatMessages,
  chatDraft,
  onChatDraftChange,
  onSendChat,
  onAvatarChange,
  onSettingsChange,
  onLoadImport,
  onUnloadImport,
  on1CBuy,
  onTeleport,
  onRespawn,
  onRestart,
  onLeave,
  onClose,
  muted,
  onToggleMute,
  myUserId,
  onAddFriend,
  onReport,
  voiceEnabled,
  voiceChatEnabled,
  microphoneEnabled,
  micVolume,
  voiceVolume,
  voiceActivation,
  noiseSuppression,
  echoCancellation,
  micOn,
  connectedPeers,
  onToggleMic,
  onVoiceSettingsChange,
  gameAudioSupported = true,
  initialTab = "people",
}: {
  stats: GameStats | null;
  title: string;
  gameImage?: string;
  players: MenuPlayer[];
  maxPlayers?: number;
  joinCode?: string;
  avatarColors: AvatarColors;
  settings: GameMenuSettings;
  explorerRoot: ExplorerNode | null;
  loadedImports: ImportInstance[];
  chatMessages: SessionChatMessage[];
  chatDraft: string;
  onChatDraftChange: (value: string) => void;
  onSendChat: (text: string) => void;
  onAvatarChange: (colors: AvatarColors) => void;
  onSettingsChange: (settings: GameMenuSettings) => void;
  onLoadImport: (language: ImportLanguage) => void;
  onUnloadImport: (language: ImportLanguage) => void;
  on1CBuy: (itemId: string) => void;
  onTeleport: (x: number, y: number, z: number) => void;
  onRespawn: () => void;
  onRestart: () => void;
  onLeave: () => void;
  onClose: () => void;
  muted: boolean;
  onToggleMute: () => void;
  myUserId: number | null;
  onAddFriend?: (userId: number) => void;
  onReport?: (userId: number, report: { reason: string; details: string }) => Promise<boolean>;
  voiceEnabled: boolean;
  voiceChatEnabled: boolean;
  microphoneEnabled: boolean;
  micVolume: number;
  voiceVolume: number;
  voiceActivation: boolean;
  noiseSuppression: boolean;
  echoCancellation: boolean;
  micOn: boolean;
  connectedPeers: number;
  onToggleMic: () => void;
  onVoiceSettingsChange: (patch: Partial<{
    voiceChatEnabled: boolean;
    microphoneEnabled: boolean;
    micVolume: number;
    voiceVolume: number;
    voiceActivation: boolean;
    noiseSuppression: boolean;
    echoCancellation: boolean;
  }>) => void;
  gameAudioSupported?: boolean;
  initialTab?: MenuTabId;
}) {
  const [tab, setTab] = useState<MenuTabId>(initialTab);
  const text = useGameText();
  const legacyChatRef = useRef<HTMLDetailsElement>(null);
  const isMultiplayer = Boolean(joinCode) || chatMessages.length > 0 || players.length > 1;
  const tabs: TabDef[] = [
    { id: "people", label: text("tabPlayers"), Icon: IconPlayers },
    { id: "settings", label: text("tabSettings"), Icon: IconSettings },
    { id: "report", label: text("tabReport"), Icon: IconFlag },
    { id: "help", label: text("tabHelp"), Icon: IconHelp },
    { id: "recording", label: text("tabRecording"), Icon: IconRecording },
  ];

  const activeTab = tabs.some((item) => item.id === tab) ? tab : "people";

  return (
    <div
      className="absolute inset-0 z-50 flex items-center justify-center bg-black/30 p-3"
      onMouseDown={(event) => {
        if (event.target === event.currentTarget) onClose();
      }}
    >
      <div
        role="dialog"
        aria-modal="true"
        aria-label={text("tabSettings")}
        className="flex h-[min(740px,calc(100vh-32px))] w-full max-w-[840px] flex-col overflow-hidden rounded-[16px] bg-[#1d272d] shadow-[0_8px_40px_rgba(0,0,0,0.4)]"
      >
        <div role="tablist" className="flex h-[58px] shrink-0 border-b border-white/[0.14] px-2 sm:px-[22px]">
          {tabs.map(({ id, label, Icon }) => (
            <button
              key={id}
              type="button"
              role="tab"
              aria-selected={activeTab === id}
              onClick={() => setTab(id)}
              className={`-mb-px flex min-w-0 flex-1 items-center justify-center gap-2 border-b-2 px-1 text-[13px] font-medium transition-colors sm:gap-3 sm:text-[15px] ${
                activeTab === id
                  ? "border-white text-white"
                  : "border-transparent text-[#9fabb3] hover:text-white"
              }`}
            >
              <Icon className="h-[22px] w-[22px] shrink-0" />
              <span className="hidden truncate sm:inline">{label}</span>
            </button>
          ))}
        </div>

        <div className="gb-scroll min-h-0 flex-1 overflow-y-auto px-4 py-4 sm:px-5">
          {activeTab === "people" && (
            <PlayersTab
              players={players}
              maxPlayers={maxPlayers}
              joinCode={joinCode}
              title={title}
              gameImage={gameImage}
              myUserId={myUserId}
              onAddFriend={onAddFriend ?? (() => {})}
              onReport={onReport ?? (async () => false)}
            />
          )}

          {activeTab === "settings" && (
            <>
              <SettingsTab
                settings={settings}
                onChange={onSettingsChange}
                stats={stats}
                muted={muted}
                onToggleMute={onToggleMute}
                voiceVolume={voiceVolume}
                onVoiceSettingsChange={(patch) => onVoiceSettingsChange(patch)}
                gameAudioSupported={gameAudioSupported}
              />

              <details className="mt-4 rounded-[10px] bg-[#28343c] px-3.5 py-3">
                <summary className="cursor-pointer text-[14px] font-semibold text-[#f4f5f7]">
                  {text("moreTools")}
                </summary>
                <div className="mt-3 space-y-3">
                  <button
                    type="button"
                    onClick={onRestart}
                    className="min-h-[46px] w-full rounded-[10px] bg-[#141b20] px-3 text-left text-[13px] font-medium text-white transition-colors hover:bg-black"
                  >
                    {text("restart")}
                  </button>
                  <details className="rounded-[10px] bg-black/10 px-3 py-2">
                    <summary className="cursor-pointer text-[13px] font-medium text-white">
                      {text("yourAvatar")}
                    </summary>
                    <div className="pt-3">
                      <LookTab colors={avatarColors} onChange={onAvatarChange} />
                    </div>
                  </details>

                  <details className="rounded-[10px] bg-black/10 px-3 py-2">
                    <summary className="cursor-pointer text-[13px] font-medium text-white">
                      {text("worldMap")}
                    </summary>
                    <div className="pt-3">
                      <WorldTab root={explorerRoot} onTeleport={onTeleport} />
                    </div>
                  </details>

                  <details className="rounded-[10px] bg-black/10 px-3 py-2">
                    <summary className="cursor-pointer text-[13px] font-medium text-white">
                      {text("engineModules")}
                    </summary>
                    <div className="pt-3">
                      <ModulesTab
                        loaded={loadedImports}
                        onLoad={onLoadImport}
                        onUnload={onUnloadImport}
                        on1CBuy={on1CBuy}
                      />
                    </div>
                  </details>

                  {isMultiplayer && (
                    <details ref={legacyChatRef} className="rounded-[10px] bg-black/10 px-3 py-2">
                      <summary className="cursor-pointer text-[13px] font-medium text-white">
                        {text("tabChat")}
                      </summary>
                      <div className="pt-3">
                        <ChatTab
                          myUserId={myUserId}
                          placeTitle={title}
                          messages={chatMessages}
                          onSend={onSendChat}
                          onClose={() => {
                            if (legacyChatRef.current) legacyChatRef.current.open = false;
                          }}
                          chatDraft={chatDraft}
                          setChatDraft={onChatDraftChange}
                        />
                      </div>
                    </details>
                  )}

                  {voiceEnabled && (
                    <details className="rounded-[10px] bg-black/10 px-3 py-2">
                      <summary className="cursor-pointer text-[13px] font-medium text-white">
                        {text("voiceChatCategory")}
                      </summary>
                      <div className="pt-3">
                        <div className="mb-3 flex items-center justify-between gap-3 rounded-[10px] bg-[#28343c] px-3 py-3">
                          <div>
                            <div className="text-[13px] font-semibold text-white">{text("voiceStatus")}</div>
                            <div className="mt-1 text-[11px] text-[#9fabb3]">
                              {connectedPeers > 0
                                ? text("voiceConnectedCount", { count: connectedPeers })
                                : text("voiceWaiting")}
                            </div>
                          </div>
                          <button
                            type="button"
                            disabled={!voiceChatEnabled || !microphoneEnabled || micVolume <= 0}
                            onClick={onToggleMic}
                            className={`h-9 rounded-[10px] px-4 text-[12px] font-semibold transition ${
                              micOn ? "bg-[#3ab31c] text-white" : "bg-[#141b20] text-white hover:bg-black"
                            } disabled:cursor-not-allowed disabled:opacity-40`}
                          >
                            {micOn ? text("micMute") : text("micOpen")}
                          </button>
                        </div>
                        <SettingRow label={text("voiceChatEnabled")}>
                          <Toggle
                            checked={voiceChatEnabled}
                            onChange={(value) => onVoiceSettingsChange({ voiceChatEnabled: value })}
                            label={text("voiceChatEnabled")}
                          />
                        </SettingRow>
                        <SettingRow label={text("microphoneEnabled")}>
                          <Toggle
                            checked={microphoneEnabled}
                            onChange={(value) => onVoiceSettingsChange({ microphoneEnabled: value })}
                            label={text("microphoneEnabled")}
                          />
                        </SettingRow>
                        {voiceChatEnabled && microphoneEnabled && (
                          <>
                            <SettingRow label={text("micVolume")}>
                              <Slider
                                min={0}
                                max={100}
                                value={micVolume}
                                onChange={(value) => onVoiceSettingsChange({ micVolume: value })}
                                ariaLabel={text("micVolume")}
                              />
                            </SettingRow>
                            <SettingRow label={text("voiceActivation")}>
                              <Toggle
                                checked={voiceActivation}
                                onChange={(value) => onVoiceSettingsChange({ voiceActivation: value })}
                                label={text("voiceActivation")}
                              />
                            </SettingRow>
                            <SettingRow label={text("voiceNoiseSuppression")}>
                              <Toggle
                                checked={noiseSuppression}
                                onChange={(value) => onVoiceSettingsChange({ noiseSuppression: value })}
                                label={text("voiceNoiseSuppression")}
                              />
                            </SettingRow>
                            <SettingRow label={text("voiceEchoCancellation")}>
                              <Toggle
                                checked={echoCancellation}
                                onChange={(value) => onVoiceSettingsChange({ echoCancellation: value })}
                                label={text("voiceEchoCancellation")}
                              />
                            </SettingRow>
                          </>
                        )}
                      </div>
                    </details>
                  )}
                </div>
              </details>
            </>
          )}

          {activeTab === "report" && (
            <ReportTab players={players} myUserId={myUserId} onReport={onReport} />
          )}

          {activeTab === "help" && <HelpTab />}
          {activeTab === "recording" && <RecordingTab />}
        </div>

        <div className="flex h-[108px] shrink-0 items-start justify-center gap-6 border-t border-transparent pt-2">
          <button
            type="button"
            onClick={onLeave}
            aria-keyshortcuts="L"
            className="grid w-[112px] justify-items-center gap-1.5 text-center text-[11px] font-medium leading-tight text-white transition-colors"
          >
            <span className="grid h-11 w-11 place-items-center rounded-[10px] bg-[#4b5a64] transition-colors hover:bg-[#ff5457]">
              <IconLeave className="h-[22px] w-[22px]" />
            </span>
            <span className="flex items-center gap-1.5">
              {text("leave")}
              <kbd className="rounded border border-white/20 px-1 py-0.5 font-mono text-[9px] leading-none text-white/65">L</kbd>
            </span>
          </button>
          <button
            type="button"
            onClick={onRespawn}
            aria-keyshortcuts="R"
            className="grid w-[112px] justify-items-center gap-1.5 text-center text-[11px] font-medium leading-tight text-white transition-colors"
          >
            <span className="grid h-11 w-11 place-items-center rounded-[10px] bg-[#4b5a64] transition-colors hover:bg-[#62737e]">
              <IconReset className="h-[22px] w-[22px]" />
            </span>
            <span className="flex items-center gap-1.5">
              {text("resetCharacter")}
              <kbd className="rounded border border-white/20 px-1 py-0.5 font-mono text-[9px] leading-none text-white/65">R</kbd>
            </span>
          </button>
        </div>
      </div>
    </div>
  );
}
