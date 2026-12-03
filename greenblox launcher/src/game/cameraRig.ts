// GreenBlox — модель камеры от третьего лица.
//
// Вынесена из RobloxEngine: там она занимала полторы сотни строк внутри класса
// на 2600 строк, и её нельзя было ни измерить, ни проверить без браузера. Здесь
// это ЧИСТАЯ функция (состояние + вход + время → новое состояние), поэтому её
// гоняет стенд gb_cam_verify.mjs прямо в Node на настоящих сценариях ходьбы.
//
// Модель одна на все режимы: есть направление ВЗГЛЯДА (yaw/pitch) и длина бума
// (dist). Третье лицо ставит камеру позади взгляда на dist, первое лицо — в
// самую точку глаза (dist = 0). Отсюда бесшовный переход 3-е ⇄ 1-е лицо.
import * as THREE from "three";

// ----------------------------------------------------------------- константы --

/** Ближняя граница бума: ноль — камера ровно в глазу игрока. */
export const CAM_DIST_MIN = 0;
/** Дальняя граница бума третьего лица. */
export const CAM_DIST_MAX = 22;
/** Доля текущей длины бума, на которую сдвигает колесо ОДИН щелчок. Зум в
 *  Roblox мультипликативный: вдали шаг крупный, у персонажа — мелкий. */
export const CAM_ZOOM_FRACTION = 0.16;
/** Минимальный шаг колеса (юниты): у самой головы зум не должен «залипать». */
export const CAM_ZOOM_MIN_STEP = 0.25;
/** Бум ближе этой дистанции = первое лицо (камера в глазу, аватар скрыт). */
export const FIRST_PERSON_DIST = 0.35;
/** С какой дистанции начинается обратный выезд из первого лица. */
export const FIRST_PERSON_EXIT_DIST = 1.6;
/** Минимум, до которого коллизия классической камеры поджимает бум: у стены
 *  камера подходит почти к лицу, а тело в этот момент уже почти прозрачно. */
export const CAM_COLLIDE_MIN = 0.9;
/** С какой дистанции сглаживание слежения считается «третьим лицом». */
export const CAM_FOLLOW_BLEND_DIST = 4;
/** Наклон взгляда по умолчанию: слегка вниз — вид от третьего лица чуть сверху. */
export const PITCH_DEFAULT = -0.3;
/** Пределы наклона взгляда. ОДНИ на все режимы, иначе на упоре камера дёрнется. */
export const PITCH_MIN = -1.35;
export const PITCH_MAX = 1.35;
/** Высота глаз над центром капсулы игрока. */
export const CAM_EYE_OFFSET = 0.44;

// -------------------------------------------------------------------- числа --

/**
 * Все числа, которыми настраивается поведение камеры.
 *
 * `decayBase` — ГЛАВНАЯ ловушка этого модуля. Фильтр вида
 * `value += (target - value) * (1 - pow(base, dt / halfLife))` при base = 0.5
 * даёт честный полураспад: половина зазора закрывается ровно за halfLife.
 * При base = 0.0001 тот же код закрывает за halfLife 99.99% зазора, то есть
 * фильтрует в ~13 раз быстрее заявленного — сглаживание превращается в
 * пропускание шума 1:1. Поэтому у каждого фильтра своя база, и она названа.
 */
export interface CameraTuning {
  /** База фильтра ПОВОРОТА (мышь). 1e-4 — как было: обзор обязан отзываться
   *  мгновенно, игрок ведёт его сам, шума в нём нет. */
  rotDecayBase: number;
  rotHalfLife: number;

  /** База фильтра АНИМАЦИИ БУМА (колесо). 1e-4 — как было: зум обязан быть
   *  мгновенным, его тоже ведёт игрок. Менять эти два числа нельзя: зум уже
   *  настроен и признан идеальным. */
  zoomDecayBase: number;
  zoomHalfLife: number;

  /** База фильтра ОТПУСКАНИЯ бума после препятствия. */
  clampDecayBase: number;
  clampOutHalfLife: number;
  /** Предельная скорость выезда бума из-за укрытия (юниты/с). */
  clampOutSpeed: number;
  /** Мёртвая зона (юниты): разницу меньше этой считаем тем же лучом. Луч
   *  скользит по кромке блока, и соседний блок выше всего на сантиметры, но
   *  именно он «выигрывает» тест — без зоны длина бума меняется на эти
   *  сантиметры каждый кадр. */
  clampEps: number;
  /** Запас, на который камера отступает от найденной стены (юниты). */
  hitMargin: number;
  /** Сколько кадров держать САМЫЙ КОРОТКИЙ из последних замеров луча.
   *  Одиночный кадр, «увидевший» ближний блок, не должен дёргать камеру:
   *  в опасную сторону (короче) минимум срабатывает сразу, а в безопасную
   *  (длиннее) отпускает только когда короткий замер не повторяется N кадров. */
  hitHoldFrames: number;

  /** База фильтра СЛЕЖЕНИЯ. 1e-4 — как было (слежение почти мгновенное:
   *  персонаж обязан отзываться на WASD в тот же кадр). */
  followDecayBase: number;
  /** Полураспад слежения у лица и вдали (с). */
  followHalfNear: number;
  followHalfFar: number;
  /** Сглаживать ПИВОТ (true) или ПОЗИЦИЮ камеры (false).
   *
   *  Сглаживание позиции в мировых координатах — источник «плавающей» камеры:
   *  бум едет по ДУГЕ вокруг головы, а лерп тянет точку по ХОРДЕ, поэтому при
   *  повороте камера уходит внутрь орбиты, и величина этого ухода зависит от
   *  длины бума. Сглаживание пивота этого не делает: бум прикладывается ПОСЛЕ
   *  сглаживания, камера остаётся ровно на окружности, а лаг остаётся чисто
   *  поступательным. */
  smoothPivot: boolean;
}

/** Рабочие числа камеры. */
export const CAMERA_TUNING: CameraTuning = {
  rotDecayBase: 1e-4,
  rotHalfLife: 0.028,

  zoomDecayBase: 1e-4,
  zoomHalfLife: 0.08,

  clampDecayBase: 0.5,
  clampOutHalfLife: 0.35,
  clampOutSpeed: 3,
  clampEps: 0.005,
  hitMargin: 0.2,
  hitHoldFrames: 4,

  followDecayBase: 1e-4,
  followHalfNear: 0.03,
  followHalfFar: 0.075,
  smoothPivot: true,
};

/** Прежние числа — ровно те, что стояли в RobloxEngine до этой правки.
 *  Нужны стенду: он гоняет ОБА набора на одних сценариях и показывает, что
 *  именно дёргалось. В игре не используются. */
export const LEGACY_CAMERA_TUNING: CameraTuning = {
  ...CAMERA_TUNING,
  // Стена фильтровалась «полураспадом» 60/400 мс, который из-за базы 1e-4
  // отрабатывал за 4.5/30 мс, то есть почти не фильтровал.
  clampDecayBase: 1e-4,
  clampOutHalfLife: 0.4,
  clampOutSpeed: 3,
  clampEps: 0.02,
  hitHoldFrames: 1,
  // Позиция камеры сглаживалась напрямую — хорда вместо дуги.
  smoothPivot: false,
};

// ------------------------------------------------------------------ состояние --

/** Состояние камеры. Всё, что переживает кадр, лежит здесь. */
export interface CameraRigState {
  /** Сглаженный угол обзора (рад). */
  yaw: number;
  /** Сглаженный наклон взгляда (рад, + вверх). */
  pitch: number;
  /** Анимированная длина бума (юниты). */
  boom: number;
  /** Сглаженный предел, который накладывает МИР (стены). */
  collideDist: number;
  /** Был ли луч заблокирован в прошлом кадре. */
  wasBlocked: boolean;
  /** Идёт плавный ВЫЕЗД из-за укрытия. */
  releasing: boolean;
  /** Командная длина бума в момент, когда стена пропала. */
  releaseTarget: number;
  /** Первый кадр: позицию ставим сразу, без «доезда» из нуля. */
  initialized: boolean;
  /** Сглаженный центр орбиты (пивот) — когда smoothPivot включён. */
  center: THREE.Vector3;
  /** Позиция камеры в мире. */
  position: THREE.Vector3;
  /** Точка, в которую камера смотрит. */
  lookAt: THREE.Vector3;
  /** Кольцевой буфер последних замеров луча (для удержания минимума). */
  hitHold: Float64Array;
  hitCursor: number;
  hitCount: number;
}

export function smoothCameraPivot(
  center: THREE.Vector3,
  pivot: THREE.Vector3,
  mix: number,
): void {
  center.lerp(pivot, mix);
}

export function normalizeYaw(yaw: number): number {
  let normalized = yaw;
  while (normalized > Math.PI) normalized -= Math.PI * 2;
  while (normalized < -Math.PI) normalized += Math.PI * 2;
  return normalized;
}

export function alignYaw(current: number, target: number, dt: number, maxSpeed = 12): number {
  const diff = normalizeYaw(target - current);
  const step = Math.sign(diff) * Math.min(Math.abs(diff), maxSpeed * dt);
  return normalizeYaw(current + step);
}

export function minimumRecentHit(values: Float64Array, cursor: number, count: number): number {
  let minimum = Number.POSITIVE_INFINITY;
  const start = (cursor - count + values.length) % values.length;
  for (let i = 0; i < count; i++) {
    minimum = Math.min(minimum, values[(start + i) % values.length]);
  }
  return minimum;
}

/** Новое состояние камеры. */
export function createCameraRigState(dist = 10): CameraRigState {
  return {
    yaw: 0,
    pitch: PITCH_DEFAULT,
    boom: dist,
    collideDist: CAM_DIST_MAX,
    wasBlocked: false,
    releasing: false,
    releaseTarget: 0,
    initialized: false,
    center: new THREE.Vector3(),
    position: new THREE.Vector3(),
    lookAt: new THREE.Vector3(),
    hitHold: new Float64Array(8),
    hitCursor: 0,
    hitCount: 0,
  };
}

/** Что камере нужно знать о мире в этом кадре. */
export interface CameraRigInput {
  /** Точка вращения — голова игрока (обычно pos + CAM_EYE_OFFSET). */
  pivot: THREE.Vector3;
  /** Куда игрок хочет смотреть (мышь). */
  yawTarget: number;
  pitchTarget: number;
  /** Командная длина бума: её задаёт колесо. */
  dist: number;
  /** Коллизия мира включена (только классическая камера). */
  collide: boolean;
  /** Шаг времени (с). */
  dt: number;
}

/** Луч от пивота вдоль бума. Возвращает дистанцию до стены или null. */
export type BoomCast = (
  origin: THREE.Vector3,
  dir: THREE.Vector3,
  maxDist: number,
) => number | null;

// --- рабочие векторы (нуль аллокаций на кадр) ---
const dirTmp = new THREE.Vector3();
const backTmp = new THREE.Vector3();
const desiredTmp = new THREE.Vector3();

function pushHit(state: CameraRigState, value: number, frames: number): void {
  const size = state.hitHold.length;
  state.hitHold[state.hitCursor] = value;
  state.hitCursor = (state.hitCursor + 1) % size;
  if (state.hitCount < frames) state.hitCount++;
}

/** Шаг экспоненциального фильтра к цели за dt при заданном полураспаде. */
function approach(current: number, target: number, halfLife: number, base: number, dt: number): number {
  if (halfLife <= 0) return target;
  return current + (target - current) * (1 - Math.pow(base, dt / halfLife));
}

/**
 * Один кадр камеры.
 *
 * `cast` вызывается только когда коллизия включена и камера не в первом лице.
 */
export function stepCameraRig(
  state: CameraRigState,
  input: CameraRigInput,
  cast: BoomCast,
  tuning: CameraTuning = CAMERA_TUNING,
): void {
  const dt = Math.max(0, input.dt);

  // 1) Взгляд: цель от мыши, фактический угол догоняет её.
  state.yaw = approach(state.yaw, input.yawTarget, tuning.rotHalfLife, tuning.rotDecayBase, dt);
  state.pitch = approach(state.pitch, input.pitchTarget, tuning.rotHalfLife, tuning.rotDecayBase, dt);

  const firstPerson = input.dist <= FIRST_PERSON_DIST;

  // Направление ВЗГЛЯДА (единичный вектор): +pitch — «вверх».
  const cp = Math.cos(state.pitch);
  const sp = Math.sin(state.pitch);
  dirTmp.set(Math.sin(state.yaw) * cp, sp, Math.cos(state.yaw) * cp);
  // Бум уезжает ровно назад, поэтому и коллизию проверяем вдоль -dir.
  backTmp.set(-dirTmp.x, -dirTmp.y, -dirTmp.z);

  // 2) Командная длина бума: колесо задаёт цель, бум едет к ней.
  state.boom = state.initialized
    ? approach(state.boom, input.dist, tuning.zoomHalfLife, tuning.zoomDecayBase, dt)
    : input.dist;
  if (Math.abs(state.boom - input.dist) < 1e-4) state.boom = input.dist;

  const followMix = Math.min(1, state.boom / CAM_FOLLOW_BLEND_DIST);
  const followHalf = THREE.MathUtils.lerp(tuning.followHalfNear, tuning.followHalfFar, followMix);
  const followT = 1 - Math.pow(tuning.followDecayBase, dt / followHalf);
  if (!state.initialized) state.center.copy(input.pivot);
  else if (tuning.smoothPivot) smoothCameraPivot(state.center, input.pivot, followT);
  else state.center.copy(input.pivot);

  // 3) Предел, который накладывает МИР.
  if (!firstPerson && input.collide) {
    const hitDistance = cast(tuning.smoothPivot ? state.center : input.pivot, backTmp, state.boom);
    const limit =
      hitDistance === null
        ? state.boom
        : Math.min(
            CAM_DIST_MAX,
            Math.max(CAM_COLLIDE_MIN, hitDistance - tuning.hitMargin),
          );

    // Держим самый короткий замер последних кадров: один «увидевший» ближний
    // блок кадр не должен дёргать камеру, а настоящая стена срабатывает сразу.
    if (tuning.hitHoldFrames > 1) {
      pushHit(state, limit, tuning.hitHoldFrames);
      state.hitCount = Math.max(state.hitCount, 1);
    } else {
      state.hitHold[0] = limit;
      state.hitCount = 1;
    }
    const held =
      tuning.hitHoldFrames > 1
        ? minimumRecentHit(state.hitHold, state.hitCursor, state.hitCount)
        : limit;

    if (hitDistance !== null) state.releasing = false;
    else if (state.wasBlocked) {
      state.releasing = true;
      state.releaseTarget = state.boom;
    }
    state.wasBlocked = hitDistance !== null;
    if (state.releasing && state.collideDist >= state.releaseTarget - 1e-3) state.releasing = false;

    if (Math.abs(held - state.collideDist) >= tuning.clampEps) {
      const goingIn = held < state.collideDist;
      if (goingIn) {
        // A wall must never remain behind the camera for even one smoothed
        // frame. Microscopic hit noise is already filtered by hitHold/EPS;
        // once a real closer limit is confirmed, snap the collision limit.
        state.collideDist = held;
      } else {
        let step =
          approach(state.collideDist, held, tuning.clampOutHalfLife, tuning.clampDecayBase, dt) -
          state.collideDist;
        const cap = tuning.clampOutSpeed * dt;
        if (Number.isFinite(cap) && Math.abs(step) > cap) step = Math.sign(step) * cap;
        state.collideDist += step;
      }
    }
  } else if (state.collideDist !== CAM_DIST_MAX) {
    // Свободная камера видит сквозь стены, у глаза бума нет вовсе: предел
    // отпускаем, чтобы возврат в классическую не начинался с чужого поджатия.
    state.collideDist = approach(
      state.collideDist,
      CAM_DIST_MAX,
      tuning.clampOutHalfLife,
      tuning.clampDecayBase,
      dt,
    );
    if (CAM_DIST_MAX - state.collideDist < 1e-3) state.collideDist = CAM_DIST_MAX;
  }

  const dist = Math.min(state.boom, state.collideDist);
  desiredTmp.copy(tuning.smoothPivot ? state.center : input.pivot).addScaledVector(backTmp, dist);

  // 4) Слежение.
  if (!state.initialized) {
    state.position.copy(desiredTmp);
    state.initialized = true;
  } else {
    if (tuning.smoothPivot) {
      // Сглаживаем ЦЕНТР орбиты, а бум прикладываем после — камера остаётся
      // ровно на окружности радиуса dist, дуга не спрямляется.
      state.position.copy(state.center).addScaledVector(backTmp, dist);
    } else {
      // Прежнее поведение: сглаживание позиции камеры в мировых координатах.
      state.position.lerp(desiredTmp, followT);
    }
  }

  // Смотрим ВСЕГДА вдоль взгляда — одна формула на оба режима, переход между
  // ними не разворачивает и не дёргает обзор.
  state.lookAt.copy(state.position).add(dirTmp);
}
