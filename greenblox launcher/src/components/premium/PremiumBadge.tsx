/**
 * Значок GreenBlox Premium — треугольник с молнией.
 *
 * Оригинальные иконки лежат в корне репозитория (`premium-triangle.svg`,
 * `premium-triangle-gold.svg`). Здесь они встроены как React-компонент,
 * чтобы значок красился через CSS (`currentColor`) и не тянул отдельный
 * файл по сети. `gold` включает золотой градиент (для обладателей подписки),
 * обычный вариант — однотонный, наследует цвет текста.
 */
type Props = {
  /** Золотой (золотой градиент) — у действующих подписчиков. */
  gold?: boolean;
  /** Размер значка в пикселях (квадрат). */
  size?: number;
  /** Подпись для скринридера. */
  title?: string;
  className?: string;
};

let gradientSeq = 0;

export default function PremiumBadge({ gold = false, size = 16, title = "Premium", className }: Props) {
  // Уникальный id градиента на каждый экземпляр: на странице может быть
  // несколько золотых значков, и повтор id заставил бы их делить один градиент.
  const gradientId = gold ? `gb-premium-gold-${++gradientSeq}` : "";

  return (
    <svg
      xmlns="http://www.w3.org/2000/svg"
      viewBox="0 0 200 200"
      width={size}
      height={size}
      role="img"
      aria-label={title}
      className={className}
      style={{ display: "inline-block", verticalAlign: "-0.15em", flex: "none" }}
    >
      <title>{title}</title>
      {gold && (
        <defs>
          <linearGradient id={gradientId} x1="0" y1="0" x2="1" y2="1">
            <stop offset="0" stopColor="#FFE27A" />
            <stop offset="0.5" stopColor="#F5B301" />
            <stop offset="1" stopColor="#C77D00" />
          </linearGradient>
        </defs>
      )}
      <g stroke={gold ? `url(#${gradientId})` : "currentColor"} strokeLinejoin="round" strokeLinecap="round">
        <path fill="none" strokeWidth="13" d="M100.0 29.5 L181.4 170.5 L18.6 170.5 Z" />
        <path
          fill="none"
          strokeWidth="11"
          d="M72.0 170.5 L72.0 154.0 L47.2 154.0 L100.0 62.5 L152.8 154.0 L92.0 154.0 L92.0 139.5"
        />
        <path
          fill={gold ? `url(#${gradientId})` : "currentColor"}
          fillRule="evenodd"
          strokeWidth="1"
          d="M86.5 139.5 L86.5 105.5 L122.0 119.5 L97.5 133.5 L97.5 139.5 Z M97.5 114.5 L107.0 119.5 L97.5 124.5 Z"
        />
      </g>
    </svg>
  );
}
