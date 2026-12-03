"use strict";

const GAME_PROTOCOL = "greenblox:";

function parseGameLaunchUrl(rawUrl) {
  if (typeof rawUrl !== "string" || rawUrl.length > 4096) return null;
  let url;
  try {
    url = new URL(rawUrl);
  } catch {
    return null;
  }
  if (url.protocol !== GAME_PROTOCOL) return null;
  if (url.hostname === "open" && url.pathname === "/") {
    return { kind: "open" };
  }
  if (url.hostname !== "play" || url.pathname !== "/") return null;
  const placeId = url.searchParams.get("place");
  if (!placeId || placeId.length > 128 ||
      !/^(?:\d{1,20}|catalog:[A-Za-z0-9_-]{1,80})$/.test(placeId)) return null;
  const apiBase = url.searchParams.get("apiBase");
  if (apiBase) {
    try {
      const api = new URL(apiBase);
      if (!["http:", "https:"].includes(api.protocol) || api.username || api.password ||
          api.search || api.hash || api.pathname !== "/") return null;
    } catch {
      return null;
    }
  }
  return {
    kind: "play",
    placeId,
    ...(apiBase ? { apiBase } : {}),
  };
}

module.exports = { parseGameLaunchUrl };
