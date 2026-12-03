/**
 * Контейнер раздела настроек с поддержкой поиска.
 *
 * Панели описывают свои разделы массивом (`title`, `hint`, `terms`), а этот
 * компонент решает, что показать: только совпавшие разделы, пустое состояние
 * или всё подряд при пустом запросе. Так поиск работает одинаково во всех
 * вкладках, а сами панели остаются обычным JSX.
 */
import type { ReactNode } from "react";
import { useLanguage } from "../../i18n";
import { EmptyState, SettingsPanel, SettingsSection } from "./controls";
import { matchesQuery } from "./query";

export type SettingsSectionDef = {
  /** Стабильный ключ для React. */
  key: string;
  title: string;
  hint?: string;
  icon?: ReactNode;
  /** Подписи строк внутри раздела — тоже участвуют в поиске. */
  terms?: (string | undefined)[];
  content: ReactNode;
};

/** Разделы, совпавшие с поисковым запросом. */
export function visibleSections(
  query: string,
  sections: SettingsSectionDef[]
): SettingsSectionDef[] {
  return sections.filter((section) =>
    matchesQuery(query, section.title, section.hint, ...(section.terms ?? []))
  );
}

type SectionListProps = {
  query: string;
  sections: SettingsSectionDef[];
};

/** Одна панель со всеми подходящими разделами либо пустым состоянием. */
export function SectionList({ query, sections }: SectionListProps) {
  const { t } = useLanguage();
  const visible = visibleSections(query, sections);

  if (visible.length === 0) {
    return (
      <SettingsPanel>
        <EmptyState text={t("settingsNoResults", { query })} />
      </SettingsPanel>
    );
  }

  return (
    <SettingsPanel>
      {visible.map((section) => (
        <SettingsSection
          key={section.key}
          title={section.title}
          hint={section.hint}
          icon={section.icon}
        >
          {section.content}
        </SettingsSection>
      ))}
    </SettingsPanel>
  );
}
