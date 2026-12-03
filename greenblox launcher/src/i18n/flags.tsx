/**
 * SVG-флаги языков.
 *
 * Рисуются вектором (не эмодзи), поэтому одинаково выглядят на Windows, где
 * системных эмодзи-флагов нет вовсе, и масштабируются без потери качества.
 * Каждый флаг — прямоугольник 3:2 со скруглением, как в списке языков Discord.
 */
import { useId, type ReactNode } from "react";
import type { LanguageCode } from "./languages";

/** Пропорции флага: ширина 30, высота 20 (3:2). */
const FLAG_W = 30;
const FLAG_H = 20;

type FlagProps = {
  /** Язык, чей флаг нужно показать. */
  code: LanguageCode;
  /** Размеры и внешние классы. */
  className?: string;
  /** Подпись для скринридеров. */
  title?: string;
};

/**
 * Общая рамка: скругляет углы и обрезает по ним содержимое флага,
 * чтобы полосы не вылезали за скругление.
 */
function FlagFrame({
  className,
  label,
  children,
}: {
  className: string;
  label: string;
  children: ReactNode;
}) {
  // Уникальный id на каждый экземпляр: несколько флагов одного языка на
  // странице не должны делить один clipPath.
  const clipId = useId().replace(/[^a-zA-Z0-9_-]/g, "");
  return (
    <svg
      viewBox={`0 0 ${FLAG_W} ${FLAG_H}`}
      className={className}
      role="img"
      aria-label={label}
      focusable="false"
    >
      <clipPath id={clipId}>
        <rect x="0" y="0" width={FLAG_W} height={FLAG_H} rx="4.2" ry="4.2" />
      </clipPath>
      <g clipPath={`url(#${clipId})`}>{children}</g>
    </svg>
  );
}

/** Горизонтальные полосы одинаковой высоты. */
function Stripes({ colors }: { colors: string[] }) {
  const height = FLAG_H / colors.length;
  return (
    <>
      {colors.map((color, index) => (
        <rect
          key={`${color}-${index}`}
          x="0"
          y={index * height}
          width={FLAG_W}
          height={height + 0.01}
          fill={color}
        />
      ))}
    </>
  );
}

/** Пятиконечная звезда единичного радиуса с центром в (0, 0). */
const STAR_PATH =
  "M0 -1 L0.2245 -0.309 L0.9511 -0.309 L0.3633 0.118 L0.5878 0.809 " +
  "L0 0.382 L-0.5878 0.809 L-0.3633 0.118 L-0.9511 -0.309 L-0.2245 -0.309 Z";

/** Кантон флага США с сеткой звёзд. */
function UsCanton() {
  const stars: ReactNode[] = [];
  const cols = 5;
  const rows = 4;
  const stepX = 12 / (cols + 1);
  const stepY = 10.77 / (rows + 1);
  for (let row = 0; row < rows; row += 1) {
    for (let col = 0; col < cols; col += 1) {
      const offset = row % 2 === 0 ? 0 : stepX / 2;
      stars.push(
        <path
          key={`${row}-${col}`}
          d={STAR_PATH}
          fill="#ffffff"
          transform={`translate(${stepX * (col + 1) + offset} ${stepY * (row + 1)}) scale(0.62)`}
        />
      );
    }
  }
  return (
    <>
      <rect x="0" y="0" width="12" height="10.77" fill="#3c3b6e" />
      {stars}
    </>
  );
}

/** Флаг США: 13 полос и звёздный кантон. */
function UsFlag() {
  const stripes: ReactNode[] = [];
  for (let index = 0; index < 13; index += 1) {
    stripes.push(
      <rect
        key={index}
        x="0"
        y={(index * FLAG_H) / 13}
        width={FLAG_W}
        height={FLAG_H / 13 + 0.01}
        fill={index % 2 === 0 ? "#b22234" : "#ffffff"}
      />
    );
  }
  return (
    <>
      {stripes}
      <UsCanton />
    </>
  );
}

/** Флаг Испании: красные полосы сверху и снизу, жёлтая вдвое шире посередине. */
function SpainFlag() {
  return (
    <>
      <rect x="0" y="0" width={FLAG_W} height={FLAG_H / 4} fill="#aa151b" />
      <rect
        x="0"
        y={FLAG_H / 4}
        width={FLAG_W}
        height={FLAG_H / 2 + 0.01}
        fill="#f1bf00"
      />
      <rect
        x="0"
        y={(FLAG_H * 3) / 4}
        width={FLAG_W}
        height={FLAG_H / 4 + 0.01}
        fill="#aa151b"
      />
    </>
  );
}

/** Тело флага — по коду языка. */
function FlagBody({ code }: { code: LanguageCode }) {
  switch (code) {
    case "ru":
      return <Stripes colors={["#ffffff", "#0039a6", "#d52b1e"]} />;
    case "de":
      return <Stripes colors={["#000000", "#dd0000", "#ffce00"]} />;
    case "uk":
      return <Stripes colors={["#005bbb", "#ffd500"]} />;
    case "es":
      return <SpainFlag />;
    case "en":
      return <UsFlag />;
    default:
      return <rect x="0" y="0" width={FLAG_W} height={FLAG_H} fill="#3f3f46" />;
  }
}

/** Флаг языка обычного размера — для строк списка и кнопок. */
export function LanguageFlag({ code, className, title }: FlagProps) {
  return (
    <FlagFrame
      className={className ?? "h-[15px] w-[22px] shrink-0"}
      label={title ?? `${code} flag`}
    >
      <FlagBody code={code} />
    </FlagFrame>
  );
}

/** Крупный флаг — для карточек и превью выбранного языка. */
export function LanguageFlagLarge({ code, className, title }: FlagProps) {
  return (
    <FlagFrame
      className={className ?? "h-[22px] w-[32px] shrink-0"}
      label={title ?? `${code} flag`}
    >
      <FlagBody code={code} />
    </FlagFrame>
  );
}
