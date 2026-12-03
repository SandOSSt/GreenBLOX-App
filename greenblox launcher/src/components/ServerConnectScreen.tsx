import { useState, type FormEvent } from "react";
import { DEFAULT_API_PORT, getApiBase, normalizeServerBase, pingServer } from "../config/server";

type Props = {
  /** Called with the normalised origin once the server answers. */
  onConnected: (apiBase: string) => void;
  /** Optional replacement for the default explanatory line. */
  subtitle?: string;
};

function PlugIcon() {
  return (
    <svg width={24} height={24} viewBox="0 0 24 24" fill="none" aria-hidden="true">
      <path
        d="M9 2v5M15 2v5M7 7h10v3a5 5 0 0 1-5 5 5 5 0 0 1-5-5V7ZM12 15v7"
        stroke="currentColor"
        strokeWidth={1.8}
        strokeLinecap="round"
        strokeLinejoin="round"
      />
    </svg>
  );
}

/**
 * Shown before the launcher boots when the app runs as a desktop build and
 * either no backend has been chosen yet or the last one did not answer.
 *
 * The host enters their own machine (localhost / "Этот компьютер"); a friend
 * enters the host's Radmin VPN address (e.g. 26.12.34.56). The studio backend
 * binds 0.0.0.0:3001 and answers with wildcard CORS, so a remote origin works.
 */
export default function ServerConnectScreen({ onConnected, subtitle }: Props) {
  const [value, setValue] = useState(getApiBase());
  const [status, setStatus] = useState<"idle" | "checking">("idle");
  const [error, setError] = useState("");

  async function connect(raw: string) {
    const normalised = normalizeServerBase(raw);
    if (!normalised) {
      setError("Введи адрес, например 26.12.34.56 или localhost");
      return;
    }
    setError("");
    setStatus("checking");
    const ok = await pingServer(normalised);
    setStatus("idle");
    if (!ok) {
      setError(
        `Сервер ${normalised} не отвечает. Проверь, что на нём запущен GreenBlox и открыт порт ${DEFAULT_API_PORT} (Radmin VPN / брандмауэр).`
      );
      return;
    }
    onConnected(normalised);
  }

  function submit(e: FormEvent) {
    e.preventDefault();
    void connect(value);
  }

  const busy = status === "checking";
  const inputBase =
    "h-[48px] w-full rounded-[13px] border border-white/[0.06] bg-[#1f2324] px-4 font-poppins text-[14px] font-normal text-white outline-none transition-colors duration-150 placeholder:text-white/35 focus:border-[#00B06F]/60 focus:bg-[#222829]";

  return (
    <div className="font-poppins relative flex min-h-screen items-center justify-center overflow-hidden bg-[#242729] px-4">
      <div className="pointer-events-none absolute inset-0 bg-[radial-gradient(circle_at_50%_35%,rgba(70,80,84,0.7),rgba(18,20,21,0.92)_78%)]" />

      <div className="animate-fade-up relative z-10 w-full max-w-[460px] rounded-[24px] border border-white/[0.08] bg-[#292d2f] px-9 pt-8 pb-8 shadow-[0_24px_70px_rgba(0,0,0,0.42)]">
        <div className="mb-6 flex flex-col items-center">
          <img src="/favicon.svg" alt="GreenBlox" className="mb-4 h-14 w-14 rounded-[16px] shadow-lg" />
          <span className="mb-2 flex items-center gap-2 font-poppins text-[23px] leading-[1.2] font-medium tracking-[-0.02em] text-white">
            <PlugIcon />
            Подключение к серверу
          </span>
          <p className="max-w-[350px] text-center font-poppins text-[13px] leading-[1.5] text-white/60">
            {subtitle ??
              "Введи адрес компьютера, на котором запущен GreenBlox. Чтобы играть с другом — адрес его Radmin VPN."}
          </p>
        </div>

        <form className="space-y-4" onSubmit={submit}>
          <input
            value={value}
            onChange={(e) => setValue(e.target.value)}
            placeholder="localhost или 26.12.34.56"
            spellCheck={false}
            autoCapitalize="off"
            autoCorrect="off"
            aria-label="Адрес сервера"
            className={inputBase}
          />

          {error && <p className="text-[13px] leading-[1.5] font-semibold text-red-400">{error}</p>}

          <button
            type="submit"
            disabled={busy}
            className="flex h-[52px] w-full items-center justify-center rounded-[17px] bg-[#00B06F] font-poppins text-[15px] font-normal text-white shadow-[0px_4px_4px_1px_rgba(0,176,111,0.25)] transition-colors duration-150 hover:bg-[#00A265] disabled:opacity-70"
          >
            {busy ? (
              <span className="h-5 w-5 animate-spin rounded-full border-2 border-white/30 border-t-white" />
            ) : (
              "Подключиться"
            )}
          </button>

          <button
            type="button"
            disabled={busy}
            onClick={() => {
              const local = `localhost:${DEFAULT_API_PORT}`;
              setValue(local);
              void connect(local);
            }}
            className="flex h-[44px] w-full items-center justify-center rounded-[13px] border border-white/[0.08] bg-transparent font-poppins text-[13px] font-medium text-white/80 transition-colors duration-150 hover:border-white/20 hover:bg-white/[0.03] disabled:opacity-60"
          >
            Этот компьютер (хост)
          </button>
        </form>
      </div>
    </div>
  );
}
