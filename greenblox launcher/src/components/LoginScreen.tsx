import { useState, type FormEvent } from "react";
import { LANGUAGES, useLanguage } from "../i18n";
import { useGameText, type GameTextKey } from "../i18n/game";

type Props = {
  onLogin: (name: string, email: string, password: string, birthDate?: string, gender?: string) => Promise<void>;
};

function GreenBloxLogo({ title }: { title: string }) {
  return (
    <div className="mb-7 flex flex-col items-center">
      <img src="/favicon.svg" alt="GreenBlox" className="mb-4 h-14 w-14 rounded-[16px] shadow-lg" />
      <span className="font-poppins text-center text-[30px] leading-[1.2] font-medium tracking-[-0.03em] text-white">
        {title}
      </span>
    </div>
  );
}

export default function LoginScreen({ onLogin }: Props) {
  const { language, setLanguage } = useLanguage();
  const text = useGameText();
  const [tab, setTab] = useState<"login" | "register">("login");
  const [email, setEmail] = useState("");
  const [password, setPassword] = useState("");
  const [confirmPassword, setConfirmPassword] = useState("");
  const [showPassword, setShowPassword] = useState(false);
  const [name, setName] = useState("");
  const [birthDate, setBirthDate] = useState("");
  const [gender, setGender] = useState("");
  const [tos, setTos] = useState(false);
  const [error, setError] = useState<GameTextKey | null>(null);
  const [loading, setLoading] = useState(false);

  async function submit(e: FormEvent) {
    e.preventDefault();
    if (!email.trim() || !password.trim() || (tab === "register" && (!name.trim() || !birthDate || !gender))) {
      setError("allFieldsRequired");
      return;
    }
    if (!/^[^\s@]+@[^\s@]+\.[^\s@]+$/.test(email.trim())) {
      setError("invalidEmail");
      return;
    }
    if (tab === "register" && name.trim().length < 2) {
      setError("nameTooShort");
      return;
    }
    if (tab === "register" && password.length < 8) {
      setError("passwordTooShort");
      return;
    }
    if (tab === "register" && password !== confirmPassword) {
      setError("passwordMismatch");
      return;
    }
    if (tab === "register" && !tos) {
      setError("tosRequired");
      return;
    }
    setError(null);
    setLoading(true);
    try {
      await onLogin(tab === "register" ? name.trim() : "", email.trim(), password.trim(), tab === "register" ? birthDate : undefined, tab === "register" ? gender : undefined);
    } catch (err: any) {
      const message = String(err?.message ?? "");
      const knownErrors: Record<string, GameTextKey> = {
        "Неверный пароль": "loginError",
        "Пользователь не найден": "loginError",
        "Ваш аккаунт заблокирован администратором": "accountBlocked",
        "Пользователь заблокирован": "accountBlocked",
        "Пароль должен содержать минимум 8 символов": "passwordTooShort",
        "Регистрация временно закрыта": "registrationClosed",
        "Некорректный email": "invalidEmail",
        "Имя должно содержать минимум 2 символа": "nameTooShort",
      };
      setError(message.startsWith("Слишком много попыток входа") ? "tooManyAttempts" : knownErrors[message] ?? "loginUnavailable");
    } finally {
      setLoading(false);
    }
  }

  const inputBase =
    "h-[48px] w-full rounded-[13px] border border-white/[0.06] bg-[#1f2324] px-4 font-poppins text-[14px] font-normal text-white outline-none transition-colors duration-150 placeholder:text-white/35 focus:border-[#00B06F]/60 focus:bg-[#222829]";

  return (
    <div className="font-poppins relative flex min-h-screen items-center justify-center overflow-hidden bg-[#242729] px-4">
      {/* soft vignette to keep the card readable on the grey concept bg */}
      <div className="pointer-events-none absolute inset-0 bg-[radial-gradient(circle_at_50%_35%,rgba(70,80,84,0.7),rgba(18,20,21,0.92)_78%)]" />

      <label className="absolute right-5 top-5 z-20">
        <span className="sr-only">{text("language")}</span>
        <select
          value={language}
          onChange={(event) => setLanguage(event.target.value as typeof language)}
          aria-label={text("language")}
          className="rounded-lg border border-white/15 bg-[#292d2f] px-3 py-2 text-sm text-white outline-none focus-visible:ring-2 focus-visible:ring-[#00B06F]"
        >
          {LANGUAGES.map((item) => (
            <option key={item.code} value={item.code}>{item.nativeName}</option>
          ))}
        </select>
      </label>

      <div className="animate-fade-up relative z-10 w-full max-w-[440px] rounded-[24px] border border-white/[0.08] bg-[#292d2f] px-10 pb-9 pt-9 shadow-[0_24px_70px_rgba(0,0,0,0.42)]">
        <GreenBloxLogo title={tab === "register" ? text("welcome") : text("welcomeBack")} />

        <h1 className="text-center font-poppins text-[30px] leading-[1.2] font-medium text-white">
          {tab === "register" ? text("signUp") : text("signIn")}
        </h1>

        <form className="mt-8 space-y-4" onSubmit={submit}>
          {tab === "register" && (
            <input
              value={name}
              onChange={(e) => setName(e.target.value)}
              placeholder={text("username")}
              maxLength={30}
              autoComplete="nickname"
              aria-label={text("username")}
              className={inputBase}
            />
          )}

          {tab === "register" && (
            <div className="grid grid-cols-2 gap-3">
              <label className="min-w-0">
                <span className="mb-1.5 block px-1 text-[11px] font-semibold text-white/55">{text("birthDate")}</span>
                <input
                  type="date"
                  value={birthDate}
                  onChange={(e) => setBirthDate(e.target.value)}
                  max={new Date().toISOString().slice(0, 10)}
                  autoComplete="bday"
                  aria-label={text("birthDate")}
                  className={inputBase}
                />
              </label>
              <label className="min-w-0">
                <span className="mb-1.5 block px-1 text-[11px] font-semibold text-white/55">{text("gender")}</span>
                <select
                  value={gender}
                  onChange={(e) => setGender(e.target.value)}
                  aria-label={text("gender")}
                  className={`${inputBase} appearance-none`}
                >
                  <option value="" disabled>{text("select")}</option>
                  <option value="male">{text("male")}</option>
                  <option value="female">{text("female")}</option>
                  <option value="other">{text("other")}</option>
                  <option value="unspecified">{text("preferNotSay")}</option>
                </select>
              </label>
            </div>
          )}

          <input
            type="email"
            value={email}
            onChange={(e) => setEmail(e.target.value)}
            placeholder={text("email")}
            autoComplete="email"
            aria-label={text("email")}
            className={inputBase}
          />

          <input
            type={showPassword ? "text" : "password"}
            value={password}
            onChange={(e) => setPassword(e.target.value)}
            placeholder={text("password")}
            minLength={tab === "register" ? 8 : undefined}
            maxLength={128}
            autoComplete={tab === "login" ? "current-password" : "new-password"}
            aria-label={text("password")}
            className={inputBase}
          />

          {tab === "register" && (
            <input
              type={showPassword ? "text" : "password"}
              value={confirmPassword}
              onChange={(e) => setConfirmPassword(e.target.value)}
              placeholder={text("confirmPassword")}
              minLength={8}
              maxLength={128}
              autoComplete="new-password"
              aria-label={text("confirmPassword")}
              className={inputBase}
            />
          )}

          <button
            type="button"
            onClick={() => setShowPassword((visible) => !visible)}
            className="block text-[12px] font-semibold text-white/55 transition-colors hover:text-white"
          >
            {showPassword ? text("hidePassword") : text("showPassword")}
          </button>

          {tab === "register" && (
            <label className="flex cursor-pointer items-center gap-[19px] pl-[10px]">
              <span
                className={`flex h-6 w-6 shrink-0 items-center justify-center rounded-[4px] border transition-colors ${
                  tos ? "border-[#0487FF] bg-[#0487FF]" : "border-[#696969] bg-transparent"
                }`}
              >
                {tos && (
                  <svg viewBox="0 0 12 10" width={12} height={10} className="text-white">
                    <path
                      d="M1 5.2L4.4 8.6L11 1.6"
                      fill="none"
                      stroke="currentColor"
                      strokeWidth={2}
                      strokeLinecap="round"
                      strokeLinejoin="round"
                    />
                  </svg>
                )}
              </span>
              <input type="checkbox" className="sr-only" checked={tos} onChange={(e) => setTos(e.target.checked)} />
              <span className="text-[15px] font-normal text-white/90">{text("agreeTos")}</span>
            </label>
          )}

          {error && <p className="text-[13px] font-semibold text-red-400">{text(error)}</p>}

          <button
            type="submit"
            disabled={loading}
            className="mt-[12px] flex h-[53px] w-full items-center justify-center rounded-[17px] bg-[#00B06F] font-poppins text-[15px] font-normal text-white shadow-[0px_4px_4px_1px_rgba(0,176,111,0.25)] transition-colors duration-150 hover:bg-[#00A265] disabled:opacity-70"
          >
            {loading ? (
              <span className="h-5 w-5 animate-spin rounded-full border-2 border-white/30 border-t-white" />
            ) : tab === "register" ? (
              text("signUp")
            ) : (
              text("signIn")
            )}
          </button>
        </form>

        <p className="mt-[24px] text-center font-poppins text-[15px] font-normal text-white">
          {tab === "register" ? text("haveAccount") : text("needAccount")}
          <button
            type="button"
            className="font-semibold underline decoration-white/40 underline-offset-2 hover:decoration-white"
            onClick={() => {
              setTab(tab === "register" ? "login" : "register");
              setConfirmPassword("");
              setShowPassword(false);
              setError(null);
            }}
          >
            {tab === "register" ? text("signIn") : text("signUp")}
          </button>
        </p>
      </div>
    </div>
  );
}
