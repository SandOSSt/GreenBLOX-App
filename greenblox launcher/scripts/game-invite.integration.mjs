import assert from "node:assert/strict";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { createServer } from "vite";

const scriptDirectory = path.dirname(fileURLToPath(import.meta.url));
const launcherRoot = path.resolve(scriptDirectory, "..");
const vite = await createServer({
  root: launcherRoot,
  configFile: path.join(launcherRoot, "vite.config.ts"),
  server: { middlewareMode: true, hmr: false },
  appType: "custom",
  logLevel: "error",
});

try {
  const { createGameInviteMessage, parseGameInviteMessage } =
    await vite.ssrLoadModule("/src/social/gameInvite.ts");

  const message = createGameInviteMessage({
    code: "a1b2c3",
    title: "GreenBlox Test World 🌱",
    image: "/images/games/test-cover.jpg",
  });
  assert.ok(message.length <= 500, "invite data fits the direct-message size limit");
  assert.deepEqual(parseGameInviteMessage(message), {
    code: "A1B2C3",
    title: "GreenBlox Test World 🌱",
    image: "/images/games/test-cover.jpg",
  });

  const profanityLikeCode = createGameInviteMessage({
    code: "FUCK12",
    title: "Game",
    image: "javascript:alert(1)",
  });
  assert.deepEqual(parseGameInviteMessage(profanityLikeCode), {
    code: "FUCK12",
    title: "Game",
    image: undefined,
  }, "numeric code encoding survives chat word filtering and unsafe images are omitted");
  assert.equal(parseGameInviteMessage(`${message} trailing data`), null);
  assert.equal(parseGameInviteMessage("regular message"), null);
  assert.throws(
    () => createGameInviteMessage({ code: "bad code", title: "Game" }),
    /valid session code and title/,
  );
  console.log("Game invitation message integration passed.");
} finally {
  await vite.close();
}
