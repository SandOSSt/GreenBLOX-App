import { StrictMode } from "react";
import { createRoot } from "react-dom/client";
import "./index.css";
import Bootstrap from "./Bootstrap";
import ErrorBoundary from "./components/ErrorBoundary";
import AppUpdateBanner from "./components/AppUpdateBanner";
import { initLanguageFromSystem } from "./i18n";
import { getSetting } from "./settings";

if (window.location.hash === "#native-hud") {
  document.documentElement.style.backgroundColor = "transparent";
  document.body.style.backgroundColor = "transparent";
  document.body.style.filter = "none";
  const root = document.getElementById("root")!;
  root.style.backgroundColor = "transparent";
  root.style.filter = "none";
}

// Первый запуск: если язык ещё не выбирали, а автоопределение включено,
// подставляем язык системы ДО первого рендера — иначе интерфейс успел бы
// мигнуть языком по умолчанию и переключиться на глазах у пользователя.
if (getSetting("autoDetectLanguage")) {
  initLanguageFromSystem();
}

createRoot(document.getElementById("root")!).render(
  <StrictMode>
    <ErrorBoundary>
      <Bootstrap />
      {window.location.hash === "#native-hud" ? null : <AppUpdateBanner />}
    </ErrorBoundary>
  </StrictMode>
);
