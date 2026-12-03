/**
 * Поиск по настройкам.
 *
 * Строка из шапки настроек сравнивается с названием раздела и подписями его
 * строк: если совпал хотя бы один термин, раздел показывается целиком. Так
 * пользователь находит «громкость», не помня, в каком разделе она лежит, а
 * разметка строк остаётся обычным JSX без фильтрации каждой строки.
 */

/** Привести поисковый запрос к сравнимому виду. */
export function normaliseQuery(query: string): string {
  return query.trim().toLowerCase();
}

/** Совпадает ли запрос хотя бы с одним из переданных текстов. */
export function matchesQuery(
  query: string,
  ...texts: (string | undefined)[]
): boolean {
  const needle = normaliseQuery(query);
  if (!needle) return true;
  return texts.some((text) => text?.toLowerCase().includes(needle) ?? false);
}
