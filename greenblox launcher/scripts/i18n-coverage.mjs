/**
 * Проверка полноты переводов GreenBlox Launcher.
 *
 * Эталон — `src/i18n/en.ts`: он объявляет тип TranslationKey, поэтому любой
 * ключ, которого нет в другом словаре, означает английский текст в интерфейсе.
 * Скрипт читает словари как текст (regex по строкам верхнего уровня) — так он
 * не зависит от сборки TypeScript и работает мгновенно.
 *
 * Запуск: npm run i18n:check
 */
import { readFileSync, readdirSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const here = dirname(fileURLToPath(import.meta.url));
const i18nDir = resolve(here, "..", "src", "i18n");

/** Ключи словаря: строки вида `  someKey: "…"` на верхнем уровне объекта. */
function keysOf(file) {
  const text = readFileSync(file, "utf8");
  const keys = new Set();
  for (const line of text.split(/\r?\n/)) {
    const match = /^ {2}([A-Za-z0-9_]+):/.exec(line);
    if (match) keys.add(match[1]);
  }
  return keys;
}

/** Код языка из имени файла (`ru.ts` → `ru`). */
function localeFiles() {
  return readdirSync(i18nDir)
    .filter((name) => /^[a-z]{2}\.ts$/.test(name))
    .sort();
}

const reference = keysOf(join(i18nDir, "en.ts"));
if (reference.size === 0) {
  console.error("Не удалось прочитать ключи из src/i18n/en.ts");
  process.exit(1);
}

const rows = [];
let incomplete = 0;

for (const file of localeFiles()) {
  const code = file.replace(/\.ts$/, "");
  const keys = keysOf(join(i18nDir, file));
  const missing = [...reference].filter((key) => !keys.has(key));
  const extra = [...keys].filter((key) => !reference.has(key));
  const percent = ((reference.size - missing.length) / reference.size) * 100;
  if (missing.length > 0 || extra.length > 0) incomplete += 1;
  rows.push({ code, total: keys.size, missing, extra, percent });
}

const pad = (value, width) => String(value).padEnd(width, " ");
console.log(`Эталон en.ts: ${reference.size} ключей\n`);
console.log(`${pad("Язык", 6)}${pad("Ключей", 8)}${pad("Покрытие", 10)}Пропущено`);
console.log("-".repeat(46));
for (const row of rows) {
  console.log(
    `${pad(row.code, 6)}${pad(row.total, 8)}${pad(`${row.percent.toFixed(1)}%`, 10)}${row.missing.length}`
  );
}

for (const row of rows) {
  if (row.missing.length === 0 && row.extra.length === 0) continue;
  console.log(`\n── ${row.code} ─────────────────────────────`);
  if (row.missing.length > 0) console.log(`  нет ключей (${row.missing.length}): ${row.missing.join(", ")}`);
  if (row.extra.length > 0) console.log(`  лишние ключи (${row.extra.length}): ${row.extra.join(", ")}`);
}

console.log(
  `\nИтог: ${rows.length - incomplete} из ${rows.length} словарей полностью совпадают с английским.`
);
process.exit(incomplete === 0 ? 0 : 1);
