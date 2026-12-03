import { SectionTitle } from "./controls";
import { useGameText } from "../../i18n/game";

export function RecordingTab() {
  const text = useGameText();
  return (
    <div>
      <SectionTitle>{text("tabRecording")}</SectionTitle>
      <div className="mb-4 flex min-h-[62px] items-center justify-between gap-4 rounded-[10px] bg-[#28343c] px-3.5">
        <span className="text-[14px] text-[#f4f5f7]">{text("screenshot")}</span>
        <button
          type="button"
          disabled
          title={text("recordingUnavailable")}
          className="h-[38px] cursor-not-allowed rounded-[10px] bg-[#141b20] px-5 text-[14px] font-semibold text-white/45"
        >
          {text("recordAction")}
        </button>
      </div>
      <div className="mb-4 flex min-h-[62px] items-center justify-between gap-4 rounded-[10px] bg-[#28343c] px-3.5">
        <span className="text-[14px] text-[#f4f5f7]">{text("videoRecording")}</span>
        <button
          type="button"
          disabled
          title={text("recordingUnavailable")}
          className="h-[38px] cursor-not-allowed rounded-[10px] bg-[#141b20] px-5 text-[14px] font-semibold text-white/45"
        >
          {text("recordAction")}
        </button>
      </div>
      <p className="rounded-[10px] bg-[#28343c] px-3.5 py-3 text-[13px] leading-relaxed text-[#9fabb3]">
        {text("recordingUnavailable")}
      </p>
    </div>
  );
}
