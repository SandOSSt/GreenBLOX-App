const GAME_INVITE_PREFIX = "GBX_GAME_INVITE_V1:";
const CHAT_MESSAGE_LIMIT = 500;

export const GAME_INVITE_IMAGE_STORAGE_KEY = "greenblox-game-invite-image";

export type GameInvite = {
  code: string;
  title: string;
  image?: string;
};

function cleanTitle(value: unknown): string | null {
  if (typeof value !== "string") return null;
  const title = Array.from(value.replace(/[\u0000-\u001f\u007f]/g, " ").replace(/\s+/g, " ").trim())
    .slice(0, 80)
    .join("");
  return title || null;
}

function safeInviteImage(value: unknown): string | undefined {
  if (typeof value !== "string" || value.length > 200) return undefined;
  const image = value.trim();
  if (!image) return undefined;
  if (image.startsWith("/") && !image.startsWith("//")) return image;
  try {
    return new URL(image).protocol === "https:" ? image : undefined;
  } catch {
    return undefined;
  }
}

export function createGameInviteMessage(invite: GameInvite): string {
  const code = invite.code.trim().toUpperCase();
  const title = cleanTitle(invite.title);
  if (!/^[A-Z0-9]{4,12}$/.test(code) || !title) {
    throw new Error("Cannot create a game invitation without a valid session code and title.");
  }

  const payload: { v: 1; c: number[]; t: string; i?: string } = {
    v: 1,
    c: Array.from(code, (character) => character.charCodeAt(0)),
    t: title,
    i: safeInviteImage(invite.image),
  };
  let message = `${GAME_INVITE_PREFIX}${JSON.stringify(payload)}`;
  if (message.length > CHAT_MESSAGE_LIMIT) {
    delete payload.i;
    message = `${GAME_INVITE_PREFIX}${JSON.stringify(payload)}`;
  }
  if (message.length > CHAT_MESSAGE_LIMIT) {
    throw new Error("Game invitation exceeds the direct-message size limit.");
  }
  return message;
}

export function parseGameInviteMessage(message: string): GameInvite | null {
  if (!message.startsWith(GAME_INVITE_PREFIX) || message.length > CHAT_MESSAGE_LIMIT) return null;
  try {
    const payload: unknown = JSON.parse(message.slice(GAME_INVITE_PREFIX.length));
    if (!payload || typeof payload !== "object" || Array.isArray(payload)) return null;
    const data = payload as Record<string, unknown>;
    if (
      data.v !== 1 ||
      !Array.isArray(data.c) ||
      data.c.length < 4 ||
      data.c.length > 12 ||
      !data.c.every((character) =>
        Number.isInteger(character) &&
        ((character as number) >= 48 && (character as number) <= 57 ||
          (character as number) >= 65 && (character as number) <= 90)
      )
    ) {
      return null;
    }

    const code = String.fromCharCode(...data.c as number[]);
    const title = cleanTitle(data.t);
    if (!/^[A-Z0-9]{4,12}$/.test(code) || !title) return null;
    return { code, title, image: safeInviteImage(data.i) };
  } catch {
    return null;
  }
}
