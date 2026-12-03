import { useState, type FormEvent } from "react";
import { EmptyState, SectionTitle, SelectPill } from "./controls";
import type { MenuPlayer } from "./types";
import { useGameText } from "../../i18n/game";

export function ReportTab({
  players,
  myUserId,
  onReport,
}: {
  players: MenuPlayer[];
  myUserId: number | null;
  onReport?: (userId: number, report: { reason: string; details: string }) => Promise<boolean>;
}) {
  const text = useGameText();
  const [selectedId, setSelectedId] = useState("");
  const [reason, setReason] = useState("");
  const [details, setDetails] = useState("");
  const [busy, setBusy] = useState(false);
  const targets = players.filter((player) => !(player.isMe ?? player.userId === myUserId));
  const selected = targets.find((player) => player.userId === Number(selectedId)) ?? targets[0];
  const targetOptions = targets.map((player) => String(player.userId));
  const targetLabels: Record<string, string> = {};
  for (const player of targets) targetLabels[String(player.userId)] = player.name;
  const reasonOptions = [
    "",
    text("reportReasonSpam"),
    text("reportReasonAbuse"),
    text("reportReasonCheats"),
    text("reportReasonOther"),
  ];
  const reasonLabels: Record<string, string> = {
    "": text("reportChooseReason"),
    [text("reportReasonSpam")]: text("reportReasonSpam"),
    [text("reportReasonAbuse")]: text("reportReasonAbuse"),
    [text("reportReasonCheats")]: text("reportReasonCheats"),
    [text("reportReasonOther")]: text("reportReasonOther"),
  };

  const submit = async (event: FormEvent<HTMLFormElement>) => {
    event.preventDefault();
    if (!selected || !reason || !onReport || busy) return;
    setBusy(true);
    try {
      if (await onReport(selected.userId, { reason, details: details.trim() })) {
        setReason("");
        setDetails("");
      }
    } finally {
      setBusy(false);
    }
  };

  return (
    <div>
      <SectionTitle>{text("reportDialogTitle")}</SectionTitle>
      {!onReport ? (
        <EmptyState>{text("reportUnavailable")}</EmptyState>
      ) : targets.length === 0 ? (
        <EmptyState>{text("reportNoPlayers")}</EmptyState>
      ) : (
        <form onSubmit={submit} className="rounded-[10px] bg-[#28343c] p-4">
          <label htmlFor="game-report-target" className="mb-2 block text-[13px] font-medium text-[#f4f5f7]">
            {text("reportPlayer")}
          </label>
          <div className="mb-4">
            <SelectPill
            id="game-report-target"
            value={selected ? String(selected.userId) : ""}
              options={targetOptions}
              labels={targetLabels}
              onChange={setSelectedId}
              title={text("reportPlayer")}
              variant="field"
            />
          </div>

          <label htmlFor="game-report-reason" className="mb-2 block text-[13px] font-medium text-[#f4f5f7]">
            {text("reportReason")}
          </label>
          <div className="mb-4">
            <SelectPill
              id="game-report-reason"
              required
              value={reason}
              options={reasonOptions}
              labels={reasonLabels}
              onChange={setReason}
              title={text("reportReason")}
              variant="field"
            />
          </div>

          <label htmlFor="game-report-details" className="mb-2 block text-[13px] font-medium text-[#f4f5f7]">
            {text("reportDetails")}
          </label>
          <textarea
            id="game-report-details"
            maxLength={850}
            rows={4}
            value={details}
            onChange={(event) => setDetails(event.target.value)}
            placeholder={text("reportDetailsPlaceholder")}
            className="w-full resize-y rounded-[10px] bg-[#141b20] px-3 py-2 text-[14px] text-white placeholder:text-white/40 outline-none focus-visible:ring-2 focus-visible:ring-white/40"
          />
          <div className="mt-4 flex justify-end">
            <button
              type="submit"
              disabled={busy || !reason}
              className="h-[38px] rounded-[10px] bg-[#141b20] px-5 text-[14px] font-semibold text-white transition-colors hover:bg-black disabled:cursor-not-allowed disabled:opacity-45"
            >
              {busy ? text("reportSubmitting") : text("reportSubmit")}
            </button>
          </div>
        </form>
      )}
    </div>
  );
}
