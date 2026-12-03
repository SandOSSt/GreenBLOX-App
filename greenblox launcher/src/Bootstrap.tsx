import { useEffect, useState } from "react";
import App from "./App";
import NativeGameHud from "./components/NativeGameHud";
import ServerConnectScreen from "./components/ServerConnectScreen";
import { normalizeServerBase, pingServer, setApiBase } from "./config/server";

type Phase = "checking" | "needs-server" | "ready";

function SplashScreen() {
  return (
    <div className="font-poppins flex min-h-screen flex-col items-center justify-center gap-5 bg-[#242729] text-white">
      <img src="/favicon.svg" alt="GreenBlox" className="h-16 w-16 rounded-[18px] shadow-lg" />
      <span className="h-6 w-6 animate-spin rounded-full border-2 border-white/25 border-t-[#00B06F]" />
      <span className="text-[13px] text-white/60">Подключение к серверу…</span>
    </div>
  );
}

/**
 * Decides what to render first.
 *
 * • Web build (the page is served over http) — unchanged: render the app and let
 *   src/config/server.ts derive the backend from the page host.
 * • Desktop build (Electron preload present) — read the saved server, ping it,
 *   and either boot the app or ask the user which server to connect to. This is
 *   the piece that lets a friend point their launcher at the host's Radmin IP.
 */
export default function Bootstrap() {
  const [phase, setPhase] = useState<Phase>("checking");
  const isNativeHud = window.location.hash === "#native-hud";

  useEffect(() => {
    window.__gbReconnect = () => setPhase("needs-server");
    return () => {
      delete window.__gbReconnect;
    };
  }, []);

  useEffect(() => {
    let cancelled = false;

    async function boot() {
      const bridge = window.greenbloxDesktop;
      if (!bridge) {
        setPhase("ready");
        return;
      }
      let base: string | null = null;
      try {
        const config = await bridge.loadConfig();
        base = normalizeServerBase(config?.apiBase);
      } catch {
        base = null;
      }
      if (cancelled) return;
      if (!base) {
        setPhase("needs-server");
        return;
      }
      setApiBase(base);
      const reachable = await pingServer(base);
      if (cancelled) return;
      setPhase(reachable ? "ready" : "needs-server");
    }

    void boot();
    return () => {
      cancelled = true;
    };
  }, []);

  if (isNativeHud) return <NativeGameHud />;

  if (phase === "checking") return <SplashScreen />;

  if (phase === "needs-server") {
    return (
      <ServerConnectScreen
        onConnected={async (base) => {
          setApiBase(base);
          try {
            await window.greenbloxDesktop?.saveConfig({ apiBase: base });
          } catch {
            /* persistence is best-effort; the in-memory override already applies */
          }
          setPhase("ready");
        }}
      />
    );
  }

  return <App />;
}
