"use strict";

const assert = require("node:assert/strict");
const fs = require("node:fs");
const { createServer } = require("node:http");
const path = require("node:path");
const { app, BrowserWindow } = require("electron");

const rendererPath = process.env.GREENBLOX_TEST_RENDERER_PATH
  ? path.resolve(process.env.GREENBLOX_TEST_RENDERER_PATH)
  : path.resolve(__dirname, "..", "dist", "index.html");
const rendererHtml = fs.readFileSync(rendererPath, "utf8");
const testBridge = `<script>
  window.__greenbloxHudStateHandler = null;
  window.greenbloxDesktop = {
    onNativeHudState(handler) {
      window.__greenbloxHudStateHandler = handler;
      return () => {};
    },
    nativeHudCommand: async () => ({ ok: true }),
  };
</script>`;
const testRendererHtml = rendererHtml.replace("<head>", `<head>${testBridge}`);
assert.notEqual(testRendererHtml, rendererHtml, "test bridge is injected before the renderer boots");
const delay = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

async function waitForInPage(window, expression, description) {
  const deadline = Date.now() + 10000;
  while (Date.now() < deadline) {
    const result = await window.webContents.executeJavaScript(expression);
    if (result) return result;
    await delay(50);
  }
  const diagnostics = await window.webContents.executeJavaScript(`({
    href: location.href,
    readyState: document.readyState,
    hitCount: document.querySelectorAll("[data-native-hud-hit]").length,
    bodyText: document.body.innerText.slice(0, 1000),
    bodyHtml: document.body.innerHTML.slice(0, 600),
    buttons: [...document.querySelectorAll("button")].map((button) => {
      const rect = button.getBoundingClientRect();
      const style = getComputedStyle(button);
      return {
        width: rect.width,
        height: rect.height,
        display: style.display,
        visibility: style.visibility,
        opacity: style.opacity,
      };
    }),
    scripts: [...document.scripts].map((script) => ({
      type: script.type,
      source: script.src,
      inlineLength: script.textContent.length,
    })),
    html: document.documentElement.outerHTML.slice(0, 500),
  })`);
  throw new Error(`Timed out waiting for ${description}: ${JSON.stringify(diagnostics)}.`);
}

async function main() {
  await app.whenReady();
  const server = createServer((request, response) => {
    if (request.url !== "/index.html") {
      response.writeHead(404);
      response.end();
      return;
    }
    response.writeHead(200, { "Content-Type": "text/html; charset=utf-8" });
    response.end(testRendererHtml);
  });
  await new Promise((resolve, reject) => {
    server.once("error", reject);
    server.listen(0, "127.0.0.1", resolve);
  });
  const address = server.address();
  assert.ok(address && typeof address !== "string", "renderer test server is listening");
  const window = new BrowserWindow({
    show: false,
    width: 1280,
    height: 720,
    transparent: true,
    backgroundColor: "#00000000",
    webPreferences: {
      backgroundThrottling: false,
      contextIsolation: true,
      nodeIntegration: false,
    },
  });
  window.webContents.on("console-message", (details) => {
    if (details.level >= 2) console.error(`Renderer console: ${details.message}`);
  });
  window.webContents.on("did-fail-load", (_event, code, description, url) => {
    console.error(`Renderer load failed (${code}): ${description} — ${url}`);
  });
  window.webContents.on("render-process-gone", (_event, details) => {
    console.error(`Renderer process exited: ${details.reason} (${details.exitCode})`);
  });

  try {
    const rendererUrl = `http://127.0.0.1:${address.port}/index.html#native-hud`;
    console.log(`Loading Native HUD renderer from ${rendererUrl}`);
    await window.loadURL(rendererUrl);
    console.log(`Native HUD renderer document ready: ${await window.webContents.executeJavaScript("document.readyState")}`);
    const initial = await waitForInPage(
      window,
      `(() => {
        const main = document.querySelector("main.fixed.inset-0");
        const buttons = [...document.querySelectorAll("button")].map((button) => {
          const rect = button.getBoundingClientRect();
          const style = getComputedStyle(button);
          return {
            width: rect.width,
            height: rect.height,
            display: style.display,
            visibility: style.visibility,
            opacity: Number(style.opacity),
          };
        });
        return main && buttons.length >= 1 && buttons.every((button) =>
          button.width > 0 && button.height > 0 &&
          button.display !== "none" && button.visibility !== "hidden" &&
          button.opacity > 0
        ) ? {
          htmlBackground: document.documentElement.style.backgroundColor,
          bodyBackground: document.body.style.backgroundColor,
          bodyFilter: getComputedStyle(document.body).filter,
          rootFilter: getComputedStyle(document.getElementById("root")).filter,
          mainBackground: getComputedStyle(main).backgroundColor,
          buttonCount: buttons.length,
        } : null;
      })()`,
      "visible Native HUD controls",
    );

    assert.equal(initial.htmlBackground, "transparent");
    assert.equal(initial.bodyBackground, "transparent");
    assert.equal(initial.bodyFilter, "none", "global appearance filters are disabled for the HUD layer");
    assert.equal(initial.rootFilter, "none", "the transparent HUD root is not flattened by brightness effects");
    assert.equal(initial.mainBackground, "rgba(0, 0, 0, 0)");
    assert.ok(initial.buttonCount >= 1, "the GreenBlox menu control is rendered");

    await delay(100);
    const escapeWasHandled = await window.webContents.executeJavaScript(`
      window.dispatchEvent(new KeyboardEvent("keydown", {
        key: "Escape",
        code: "Escape",
        bubbles: true,
        cancelable: true,
      }));
    `);
    assert.equal(escapeWasHandled, false, "Escape is intercepted by the Native HUD keyboard handler");
    const openedMenu = await waitForInPage(
      window,
      `(() => {
        const text = document.body.innerText;
        return text.includes("Report") && text.includes("Recording") &&
          text.includes("Reset character") ? text : null;
      })()`,
      "UI Pack menu after Escape",
    );
    assert.ok(openedMenu.includes("Report"), "the UI Pack report tab is visible");
    assert.ok(openedMenu.includes("Recording"), "the UI Pack recording tab is visible");
    await delay(100);
    const menuImage = await window.webContents.capturePage();
    const menuSize = menuImage.getSize();
    const menuBitmap = menuImage.toBitmap();
    const centerPixel = (Math.floor(menuSize.height / 2) * menuSize.width + Math.floor(menuSize.width / 2)) * 4;
    const centerColor = menuBitmap.subarray(centerPixel, centerPixel + 4);
    assert.ok(
      centerColor[3] > 0 && centerColor[0] + centerColor[1] + centerColor[2] > 0,
      `the open menu paints visible pixels in the transparent Native HUD window (center RGBA ${Array.from(centerColor).join(",")})`,
    );

    await window.webContents.executeJavaScript(`
      window.__greenbloxHudCommands = [];
      window.greenbloxDesktop = {
        nativeHudCommand: async (command) => {
          window.__greenbloxHudCommands.push(command);
          return { ok: true };
        },
      };
      [...document.querySelectorAll('[role="tab"]')]
        .find((tab) => tab.innerText.trim() === "Settings")
        .click();
    `);
    await waitForInPage(
      window,
      'document.querySelector(\'[role="switch"][aria-label="Show chat"]\') !== null',
      "settings controls",
    );
    await window.webContents.executeJavaScript(`
      document.querySelector('[role="switch"][aria-label="Show chat"]').click();
    `);
    await waitForInPage(
      window,
      'document.querySelector(\'[role="switch"][aria-label="Show chat"]\')?.getAttribute("aria-checked") === "false"',
      "chat visibility setting",
    );
    await window.webContents.executeJavaScript(`
      document.querySelector('[role="switch"][aria-label="Show leaderboard"]').click();
    `);
    const settingsState = await waitForInPage(
      window,
      `(() => {
        const chat = document.querySelector('[role="switch"][aria-label="Show chat"]');
        const leaderboard = document.querySelector('[role="switch"][aria-label="Show leaderboard"]');
        const gameVolume = document.querySelector('input[aria-label="Volume"]');
        const voiceVolume = document.querySelector('input[aria-label="Voice volume"]');
        const commands = window.__greenbloxHudCommands.filter((command) => command.type === "settings");
        return chat && leaderboard && gameVolume && voiceVolume && commands.length
          ? {
              chatVisible: chat.getAttribute("aria-checked"),
              leaderboardVisible: leaderboard.getAttribute("aria-checked"),
              gameAudioDisabled: gameVolume.disabled,
              voiceAudioEnabled: !voiceVolume.disabled,
              command: commands[commands.length - 1],
            }
          : null;
      })()`,
      "settings linked to Native HUD",
    );
    assert.equal(settingsState.chatVisible, "false");
    assert.equal(settingsState.leaderboardVisible, "false");
    assert.equal(settingsState.gameAudioDisabled, true, "unsupported Native game audio is not presented as active");
    assert.equal(settingsState.voiceAudioEnabled, true, "voice volume remains configurable");
    assert.equal(settingsState.command.type, "settings", "settings changes are sent through the Native HUD bridge");
    assert.equal(typeof settingsState.command.sensitivity, "number");
    assert.equal(typeof settingsState.command.quality, "number");
    assert.equal(typeof settingsState.command.clouds, "boolean");

    const dropdownCount = await window.webContents.executeJavaScript(
      'document.querySelectorAll(\'[role="combobox"]\').length',
    );
    assert.ok(dropdownCount >= 4, "settings dropdowns are rendered as in-DOM comboboxes");
    await window.webContents.executeJavaScript(
      'document.querySelectorAll(\'[role="combobox"]\')[0].click()',
    );
    await waitForInPage(
      window,
      'document.querySelectorAll(\'[role="listbox"] [role="option"]\').length >= 5',
      "graphics preset options",
    );
    const selectedPreset = await window.webContents.executeJavaScript(`(() => {
      const option = document.querySelectorAll('[role="listbox"] [role="option"]')[3];
      const label = option.innerText.trim();
      option.click();
      return label;
    })()`);
    const graphicsDropdownState = await waitForInPage(
      window,
      `(() => {
        const preset = document.querySelectorAll('[role="combobox"]')[0];
        return preset && !document.querySelector('[role="listbox"]') &&
          document.body.innerText.includes("Reset character")
          ? preset.innerText.replace("▾", "").trim()
          : null;
      })()`,
      "graphics preset selection without closing the menu",
    );
    assert.equal(graphicsDropdownState, selectedPreset);

    await window.webContents.executeJavaScript(`(() => {
      const camera = document.querySelectorAll('[role="combobox"]')[1];
      camera.focus();
      camera.dispatchEvent(new KeyboardEvent("keydown", {
        key: "ArrowDown", bubbles: true, cancelable: true,
      }));
    })()`);
    await waitForInPage(
      window,
      'document.querySelectorAll(\'[role="listbox"] [role="option"]\').length === 3',
      "camera dropdown keyboard navigation",
    );
    const firstPersonLabel = await window.webContents.executeJavaScript(
      'document.querySelectorAll(\'[role="listbox"] [role="option"]\')[2].innerText.trim()',
    );
    for (let index = 0; index < 2; index += 1) {
      await window.webContents.executeJavaScript(`document.querySelectorAll('[role="combobox"]')[1]
        .dispatchEvent(new KeyboardEvent("keydown", {
          key: "ArrowDown", bubbles: true, cancelable: true,
        }))`);
    }
    await window.webContents.executeJavaScript(`(() => {
      const camera = document.querySelectorAll('[role="combobox"]')[1];
      camera.dispatchEvent(new KeyboardEvent("keydown", {
        key: "Enter", bubbles: true, cancelable: true,
      }));
    })()`);
    await waitForInPage(
      window,
      `document.querySelectorAll('[role="combobox"]')[1].innerText.replace("▾", "").trim() === ${JSON.stringify(firstPersonLabel)} &&
        !document.querySelector('[role="listbox"]')`,
      "keyboard selection in camera dropdown",
    );
    await window.webContents.executeJavaScript(
      'document.querySelectorAll(\'[role="combobox"]\')[1].click()',
    );
    await waitForInPage(
      window,
      'document.querySelector(\'[role="listbox"]\') !== null',
      "camera dropdown reopened",
    );
    await window.webContents.executeJavaScript(`(() => {
      const camera = document.querySelectorAll('[role="combobox"]')[1];
      camera.dispatchEvent(new KeyboardEvent("keydown", {
        key: "Escape", bubbles: true, cancelable: true,
      }));
    })()`);
    const escapeDropdownState = await waitForInPage(
      window,
      `!document.querySelector('[role="listbox"]') &&
        document.body.innerText.includes("Reset character")`,
      "dropdown Escape to preserve the open menu",
    );
    assert.ok(escapeDropdownState);

    const footerState = await window.webContents.executeJavaScript(`(() => {
      const leave = document.querySelector('button[aria-keyshortcuts="L"]');
      const reset = document.querySelector('button[aria-keyshortcuts="R"]');
      const footer = leave?.parentElement;
      const footerRect = footer?.getBoundingClientRect();
      const leaveRect = leave?.getBoundingClientRect();
      const resetRect = reset?.getBoundingClientRect();
      return {
        leave: Boolean(leave),
        reset: Boolean(reset),
        footerHeight: footerRect?.height ?? 0,
        buttonsFit: Boolean(footerRect && leaveRect && resetRect &&
          leaveRect.bottom <= footerRect.bottom && resetRect.bottom <= footerRect.bottom),
      };
    })()`);
    assert.ok(footerState.leave && footerState.reset, "menu actions show their L/R keybinds");
    assert.ok(footerState.footerHeight >= 100, "action footer has enough vertical space");
    assert.ok(footerState.buttonsFit, "action labels are not clipped by the footer");

    for (const [key, command] of [["l", "close"], ["r", "respawn"]]) {
      await window.webContents.executeJavaScript(`window.dispatchEvent(new KeyboardEvent("keydown", {
        key: "${key}", code: "Key${key.toUpperCase()}", bubbles: true, cancelable: true,
      }));`);
      const shortcutCommand = await waitForInPage(
        window,
        `window.__greenbloxHudCommands.some((item) => item.type === "${command}")`,
        `${key.toUpperCase()} menu shortcut`,
      );
      assert.ok(shortcutCommand, `${key.toUpperCase()} sends ${command}`);
    }

    await window.webContents.executeJavaScript(`
      window.dispatchEvent(new KeyboardEvent("keydown", {
        key: "Escape",
        code: "Escape",
        bubbles: true,
        cancelable: true,
      }));
    `);
    await waitForInPage(
      window,
      '!document.body.innerText.includes("Reset character")',
      "pause menu to close after Escape",
    );
    const firstPersonCursor = await window.webContents.executeJavaScript(`(() => {
      const main = document.querySelector("main.fixed.inset-0");
      const control = document.querySelector("main.fixed.inset-0 button");
      return {
        active: main?.classList.contains("gb-native-hud-first-person") ?? false,
        cursor: control ? getComputedStyle(control).cursor : "",
      };
    })()`);
    assert.equal(firstPersonCursor.active, true, "first-person mode hides the idle HUD cursor");
    assert.equal(firstPersonCursor.cursor, "none", "first-person cursor is hidden for HUD descendants");

    await window.webContents.executeJavaScript('document.querySelector("button").click()');
    await waitForInPage(
      window,
      'document.body.innerText.includes("Reset character")',
      "menu button to open the pause menu",
    );
    const inviteDialogReady = await window.webContents.executeJavaScript(`(() => {
      localStorage.setItem("greenblox-game-invite-image", "/images/games/test-cover.jpg");
      window.__greenbloxHudStateHandler({
        title: "Integration Place",
        code: "A1B2C3",
        voiceEnabled: false,
        connecting: false,
        connected: true,
        userId: 1,
        sessionId: "test-session",
        error: "",
        players: [],
        messages: [],
      });
      window.__sentGameInvites = [];
      window.fetch = async (input, init = {}) => {
        const url = typeof input === "string" ? input : input.url;
        if (url.includes("/api/friends")) {
          return new Response(JSON.stringify({
            friends: [{
              id: 42, name: "Invite Test Friend", avatarColor: "#00b06f", status: "online",
            }],
            incoming: [],
            outgoing: [],
          }), { status: 200, headers: { "content-type": "application/json" } });
        }
        if (url.includes("/api/chat") && init.method === "POST") {
          const body = JSON.parse(init.body);
          window.__sentGameInvites.push(body);
          return new Response(JSON.stringify({ message: { id: 1 } }), {
            status: 201,
            headers: { "content-type": "application/json" },
          });
        }
        throw new Error("Unexpected invitation test request: " + url);
      };
      return true;
    })()`);
    assert.ok(inviteDialogReady, "the native HUD test session has a join code");
    await window.webContents.executeJavaScript(
      'document.querySelector(\'button[aria-label="Invite friends to the game"]\').click()',
    );
    await waitForInPage(
      window,
      'document.querySelector(\'[data-invite-friend-id="42"]\') !== null',
      "friend picker and friends list",
    );
    await window.webContents.executeJavaScript(
      'document.querySelector(\'[data-invite-friend-id="42"]\').click()',
    );
    const sentInvite = await waitForInPage(
      window,
      'window.__sentGameInvites[0] || null',
      "private game invitation delivery",
    );
    assert.equal(sentInvite.toId, 42);
    assert.ok(sentInvite.text.startsWith("GBX_GAME_INVITE_V1:"));
    const invitePayload = JSON.parse(sentInvite.text.slice("GBX_GAME_INVITE_V1:".length));
    assert.equal(String.fromCharCode(...invitePayload.c), "A1B2C3");
    assert.equal(invitePayload.t, "Integration Place");
    assert.equal(invitePayload.i, "/images/games/test-cover.jpg");
    await waitForInPage(
      window,
      'document.querySelector(\'[data-invite-friend-id="42"]\')?.innerText.includes("Sent")',
      "sent invitation confirmation",
    );
    await window.webContents.executeJavaScript(
      'document.querySelector(\'[role="dialog"] [aria-label="Close invite dialog"]\').click()',
    );
    console.log("Native HUD renderer integration passed.");
  } finally {
    if (!window.isDestroyed()) window.destroy();
    server.close();
    app.quit();
  }
}

main().catch((error) => {
  console.error(error);
  app.exit(1);
});
