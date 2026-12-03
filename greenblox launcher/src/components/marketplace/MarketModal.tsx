import { useLanguage } from "../../i18n";
import type { ModalState } from "./types";

type Props = {
  /** Содержимое модалки или null (тогда окно скрыто). */
  state: ModalState | null;
  /** Идёт запрос к серверу — кнопка подтверждения заблокирована. */
  busy: boolean;
  onCancel: () => void;
  onConfirm: () => void;
};

/** Модальное окно подтверждения покупки (предмет / корзина / GB). */
export default function MarketModal({ state, busy, onCancel, onConfirm }: Props) {
  const { t } = useLanguage();

  return (
    <div className={"gbm-modal-bg" + (state ? " gbm-open" : "")}>
      {state && (
        <div className="gbm-modal">
          <h3>{state.title}</h3>
          <p>{state.text}</p>

          <div className="gbm-row">
            <span>{state.label1}</span>
            <strong>{state.value1}</strong>
          </div>

          {state.label2 && (
            <div className="gbm-row">
              <span>{state.label2}</span>
              <strong>{state.value2}</strong>
            </div>
          )}

          <div className="gbm-btns">
            <button type="button" className="gbm-cancel" onClick={onCancel} disabled={busy}>
              {t("cancel")}
            </button>
            <button
              type="button"
              className={"gbm-ok" + (state.green ? " gbm-green" : "")}
              onClick={onConfirm}
              disabled={busy}
            >
              {state.okText}
            </button>
          </div>
        </div>
      )}
    </div>
  );
}
