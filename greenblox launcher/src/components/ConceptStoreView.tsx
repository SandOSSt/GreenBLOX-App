import { IconShop, LogoMark } from "./Icons";
import { useLanguage } from "../i18n";

type Props = {
  balance?: number;
  toast: (message: string) => void;
};

const bundles = [
  { name: "Starter Credits", price: "99", tone: "from-[#3A3A3A] to-[#2B2B2B]" },
  { name: "Creator Pack", price: "299", tone: "from-[#2F4B3C] to-[#24342D]" },
  { name: "Premium Access", price: "799", tone: "from-[#4B412F] to-[#302A20]" },
];

const passes = ["Private Servers", "Avatar Effects", "Early Builds", "Extra Saves"];

export default function ConceptStoreView({ balance = 0, toast }: Props) {
  const { t } = useLanguage();
  return (
    <div className="min-h-full bg-[#2A2A2A]">
      <div className="absolute inset-x-0 top-0 h-[220px] bg-[rgba(24,24,24,0.28)]" />
      <main className="relative overflow-y-auto px-[74px] pb-[90px] pt-[58px]">
        <div className="flex items-start justify-between">
          <div>
            <div className="flex items-center gap-[14px]">
              <span className="flex h-[50px] w-[50px] items-center justify-center rounded-[16px] border border-white/10 bg-[#181818]">
                <IconShop className="h-[26px] w-[26px] opacity-85" />
              </span>
              <h1 className="text-[34px] leading-[40px] font-bold text-white">{t("store")}</h1>
            </div>
            <p className="mt-[12px] max-w-[560px] text-[15px] leading-[22px] font-medium text-white/45">
              {t("purchaseDescription")}
            </p>
          </div>
          <div className="flex h-[46px] items-center gap-[9px] rounded-[23px] border border-white/10 bg-[#181818] px-[16px]">
            <img src="/GBX.svg" alt="" className="h-5 w-5" />
            <span className="text-[14px] font-semibold text-white/85">{balance.toLocaleString("ru-RU")}</span>
          </div>
        </div>

        <section className="mt-[62px]">
          <h2 className="text-[16px] font-semibold tracking-[0.02em] text-white/55">{t("featuredBundles")}</h2>
          <div className="mt-[14px] grid grid-cols-1 gap-[22px] xl:grid-cols-3">
            {bundles.map((bundle) => (
              <button
                key={bundle.name}
                type="button"
                onClick={() => toast(`${bundle.name}: ${t("locked")}`)}
                className={`bundle-card group relative h-[236px] overflow-hidden rounded-[18px] border border-white/8 bg-gradient-to-br ${bundle.tone} text-left transition hover:border-white/20`}
              >
                <div className="pointer-events-none absolute right-[-60px] top-[-60px] z-[1] h-[170px] w-[170px] rounded-full bg-white/[0.06] transition group-hover:bg-white/10" />
                <div className="absolute left-[26px] top-[24px] z-[2] flex h-[70px] w-[70px] items-center justify-center rounded-[18px] border border-white/10 bg-[#181818]/80">
                  <LogoMark className="h-11 w-11 text-[#00B06F]" />
                </div>
                <div className="absolute bottom-[24px] left-[26px] right-[26px] z-[2]">
                  <p className="text-[21px] leading-[25px] font-bold text-white">{bundle.name}</p>
                  <div className="mt-[14px] flex items-center justify-between">
                    <span className="text-[16px] font-semibold text-white/80">GBX {bundle.price}</span>
                    <span className="rounded-[12px] bg-[#00B06F] px-[16px] py-[8px] text-[13px] font-bold text-white transition group-hover:bg-[#00A265]">{t("buy")}</span>
                  </div>
                </div>
              </button>
            ))}
          </div>
        </section>

        <section className="mt-[54px]">
          <h2 className="text-[16px] font-semibold tracking-[0.02em] text-white/55">{t("gamePasses")}</h2>
          <div className="mt-[14px] grid grid-cols-1 gap-[18px] sm:grid-cols-2 xl:grid-cols-4">
            {passes.map((pass, index) => (
              <button
                key={pass}
                type="button"
                onClick={() => toast(`${pass}: ${t("locked")}`)}
                className="group h-[190px] rounded-[18px] border border-white/8 bg-[#242424] p-[18px] text-left transition hover:border-white/18 hover:bg-[#292929]"
              >
                <div className="flex h-[86px] w-[86px] items-center justify-center rounded-[16px] bg-white/[0.12]">
                  <IconShop className="h-8 w-8 text-white/70" />
                </div>
                <p className="mt-[18px] text-[16px] font-bold text-white">{pass}</p>
                <p className="mt-[5px] text-[13px] font-medium text-white/42">Pass #{String(index + 1).padStart(2, "0")}</p>
              </button>
            ))}
          </div>
        </section>
      </main>
    </div>
  );
}
