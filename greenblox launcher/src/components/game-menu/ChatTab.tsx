// «Чат» tab — thin wrapper around the existing ChatSection. ChatSection renders
// its own header/close button, so this tab adds no extra chrome on top.

import type { SessionChatMessage } from "../../social/api";
import { ChatSection } from "../ChatSection";

export function ChatTab({
  myUserId,
  placeTitle,
  messages,
  onSend,
  onClose,
  chatDraft,
  setChatDraft,
}: {
  myUserId: number | null;
  placeTitle: string;
  messages: SessionChatMessage[];
  onSend: (text: string) => void;
  onClose: () => void;
  chatDraft: string;
  setChatDraft: (value: string) => void;
}) {
  return (
    <ChatSection
      myUserId={myUserId}
      placeTitle={placeTitle}
      messages={messages}
      onSend={onSend}
      onClose={onClose}
      chatDraft={chatDraft}
      setChatDraft={setChatDraft}
    />
  );
}
