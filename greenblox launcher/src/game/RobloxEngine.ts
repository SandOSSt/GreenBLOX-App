// GreenBlox engine — Roblox-style third person controller.
// Camera: orbit with RIGHT-MOUSE drag (no pointer lock needed).
// Movement: WASD always works, direction relative to camera.
// Jump: Space. Gravity + AABB collision.

import * as THREE from "three";
import { mergeGeometries } from "three/addons/utils/BufferGeometryUtils.js";
import { GLTFLoader } from "three/addons/loaders/GLTFLoader.js";
import { OBJLoader } from "three/addons/loaders/OBJLoader.js";
import { STLLoader } from "three/addons/loaders/STLLoader.js";
import { FBXLoader } from "three/addons/loaders/FBXLoader.js";
import { Avatar, DEFAULT_AVATAR, AvatarColors } from "./Avatar";
import { Part, GameStats, MATERIAL_PROPS, PartMaterial } from "./types";
import { buildObby, shapeGeometry, BuiltWorld } from "./WorldBuilder";
import { ParticleEffects } from "./ParticleEffects";
import {
  terrainBlocksUpwardMotion,
  terrainBounds,
  terrainPenetrationDepth,
  MAX_WALKABLE_TERRAIN_GRADE,
  terrainRaycastDistance,
  terrainSlopeAllowsMovement,
  terrainSurfaceHeightAt,
  shouldFollowTerrainSurface,
} from "./terrain";
import { buildModelCollision, transformCollisionBoxes, type CollisionBox } from "./modelCollision";
import { RemotePlayers } from "./RemotePlayers";
import { SpatialGrid } from "./SpatialGrid";
import { alignYaw, minimumRecentHit, smoothCameraPivot } from "./cameraRig";
import { applyAvatarItems, disposeTree } from "./catalogRender";
import type { CatalogItem } from "../social/api";
import {
  applyMaterialMaps,
  getMaterialMapUrl,
  materialAppearanceKey,
  normalizeOffset,
  normalizeTiling,
  type AppearanceMaterial,
  type TextureRequest,
} from "./surfaceAppearance";
import { applyPartOverrides } from "./modelPartOverrides";
import { AvatarFade, avatarFadeAlpha } from "./avatarFade";
import {
  AutoQualityController,
  probeDevice,
  recommendedQuality,
} from "./autoQuality";

/** Linear colour space for data maps (normals/roughness/metalness/emissive).
 *  three r185 renamed `LinearSRGBColorSpace` to `NoColorSpace`; either works,
 *  but the newer name signals "do not decode". */
const LINEAR_COLOR_SPACE =
  (THREE as unknown as { NoColorSpace?: THREE.ColorSpace }).NoColorSpace ??
  THREE.LinearSRGBColorSpace;

export interface EngineCallbacks {
  onStats: (s: GameStats) => void;
  onCheckpoint: (stage: number) => void;
  onCoin: (total: number) => void;
  onDeath: () => void;
  onWin: () => void;
  onLocked: (locked: boolean) => void;
  /** Камеру перевёл НЕ пункт меню, а колёсико (докрутили до упора → первое лицо,
   *  крутанули назад → третье). Меню подхватывает значение, чтобы выпадающий
   *  список «Режим камеры» не расходился с тем, что игрок видит на экране. */
  onCameraModeChange?: (mode: CameraMode) => void;
  /** Только для режима «Авто»: движок сам подобрал уровень качества под это
   *  железо. Меню показывает его в слайдере «Качество графики». */
  onAutoQuality?: (level: number) => void;
}

export interface SceneSettings {
  skyColor?: string;
  skyboxUrl?: string;
  autoAtmosphere?: boolean;
  timeOfDay?: number;
  latitude?: number;
  atmosphereDensity?: number;
  atmosphereOffset?: number;
  atmosphereColor?: string;
  atmosphereDecay?: string;
  atmosphereGlare?: number;
  atmosphereHaze?: number;
  fogColor?: string;
  fogNear?: number;
  fogFar?: number;
  fogEnabled?: boolean;
  ambientColor?: string;
  ambientIntensity?: number;
  sunColor?: string;
  sunIntensity?: number;
  sunDirection?: { x: number; y: number; z: number };
  shadowsEnabled?: boolean;
  exposure?: number;
  enableHDR?: boolean;
  voidLevel?: number;
  waterLevel?: number;
  waterColor?: string;
}

function makeAtmosphereSky(settings: SceneSettings): { texture: THREE.CanvasTexture; horizon: THREE.Color } {
  const hour = THREE.MathUtils.euclideanModulo(settings.timeOfDay ?? 12, 24);
  const stops = [
    { hour: 0, top: "#08142b", horizon: "#18294a" },
    { hour: 4, top: "#192541", horizon: "#754c68" },
    { hour: 6, top: "#526f9b", horizon: "#f0a27d" },
    { hour: 8, top: "#6ca9d4", horizon: "#c5d9e8" },
    { hour: 12, top: "#5c9fd1", horizon: "#c3deef" },
    { hour: 16, top: "#6097c5", horizon: "#eac19c" },
    { hour: 18, top: "#465f8b", horizon: "#ed906c" },
    { hour: 20, top: "#222744", horizon: "#815276" },
    { hour: 24, top: "#08142b", horizon: "#18294a" },
  ];
  let next = stops.findIndex((stop) => stop.hour >= hour);
  if (next <= 0) next = 1;
  const from = stops[next - 1];
  const to = stops[next];
  const alpha = (hour - from.hour) / Math.max(0.001, to.hour - from.hour);
  const density = THREE.MathUtils.clamp(settings.atmosphereDensity ?? 0.3, 0, 1);
  const glare = THREE.MathUtils.clamp(settings.atmosphereGlare ?? 0, 0, 10);
  const top = new THREE.Color(from.top).lerp(new THREE.Color(to.top), alpha);
  const horizon = new THREE.Color(from.horizon).lerp(new THREE.Color(to.horizon), alpha);
  if (settings.autoAtmosphere === false) {
    top.set(settings.atmosphereDecay || settings.skyColor || "#87ceeb");
    horizon.set(settings.atmosphereColor || settings.skyColor || "#87ceeb");
  } else {
    top.lerp(new THREE.Color(settings.atmosphereDecay || "#7f9ec2"), density * 0.18);
    horizon.lerp(new THREE.Color(settings.atmosphereColor || "#c8dfff"), density * 0.55);
  }
  horizon.lerp(new THREE.Color("#fff4d6"), Math.min(0.22, glare * 0.022));

  const canvas = document.createElement("canvas");
  canvas.width = 512;
  canvas.height = 256;
  const context = canvas.getContext("2d");
  if (!context) throw new Error("Could not create the atmosphere sky gradient.");
  const gradient = context.createLinearGradient(0, 0, 0, canvas.height);
  const offset = THREE.MathUtils.clamp(settings.atmosphereOffset ?? 0, -1, 1) * 0.12;
  const horizonTop = THREE.MathUtils.clamp(0.48 + offset, 0.2, 0.75);
  const horizonBottom = THREE.MathUtils.clamp(0.57 + offset, horizonTop + 0.02, 0.85);
  gradient.addColorStop(0, `#${top.getHexString()}`);
  gradient.addColorStop(horizonTop, `#${horizon.getHexString()}`);
  gradient.addColorStop(horizonBottom, `#${horizon.getHexString()}`);
  gradient.addColorStop(1, `#${horizon.clone().multiplyScalar(0.42).getHexString()}`);
  context.fillStyle = gradient;
  context.fillRect(0, 0, canvas.width, canvas.height);
  const texture = new THREE.CanvasTexture(canvas);
  texture.mapping = THREE.EquirectangularReflectionMapping;
  texture.colorSpace = THREE.SRGBColorSpace;
  return { texture, horizon };
}

/** Camera behaviour selectable from the in-game menu (Настройки → Режим камеры). */
export type CameraMode = "classic" | "free" | "first";

/** Movement scheme selectable from the in-game menu (Настройки → Управление). */
export type ControlScheme = "keyboard" | "arrows" | "mouse";

interface BuildState {
  active: boolean;
  color: number;
  material: PartMaterial;
}

// Pre-compute AABB for each part so we don't clone() every frame.
interface CachedAABB { minX: number; minY: number; minZ: number; maxX: number; maxY: number; maxZ: number; }

// The raycast hit "face" carries just what the camera/build ghost needs —
// declared locally because the legacy THREE.Face type was removed from three.
interface RayHitFaceLike {
  a: number;
  b: number;
  c: number;
  normal: THREE.Vector3;
  materialIndex: number;
}

/** Shared result of an AABB raycast (one reusable object, zero allocations). */
interface RayHitResult {
  distance: number;
  point: THREE.Vector3;
  face: RayHitFaceLike | null;
  object: THREE.Object3D;
}

/** A loaded imported model plus the measurements needed to fit it into a part. */
interface ModelTemplate {
  root: THREE.Object3D;
  /** Bounding-box size of the model in its own units. */
  size: THREE.Vector3;
  /** Bounding-box centre in the model's own units. */
  center: THREE.Vector3;
  /** The model's own collision shape — its surface rasterised into axis-aligned
   *  boxes, in the model's local units. Empty when the file was too heavy to
   *  decompose, in which case parts keep their bounding-box collider. */
  collision: CollisionBox[];
}

/** Tiny WebAudio synth for gameplay SFX (coin ping, death, checkpoint, win) — no external assets. */
export class Sfx {
  private ctx: AudioContext | null = null;
  enabled = true;
  volume = 0.8;

  private ensure(): AudioContext | null {
    if (!this.enabled) return null;
    if (!this.ctx) {
      const Ctor = window.AudioContext ?? (window as unknown as { webkitAudioContext?: typeof AudioContext }).webkitAudioContext;
      if (!Ctor) return null;
      this.ctx = new Ctor();
    }
    if (this.ctx.state === "suspended") void this.ctx.resume();
    return this.ctx;
  }

  /** Coin pickup — bright short ping. */
  coin() {
    const ctx = this.ensure();
    if (!ctx) return;
    const t = ctx.currentTime;
    const osc = ctx.createOscillator();
    const gain = ctx.createGain();
    osc.type = "sine";
    osc.frequency.setValueAtTime(1320, t);
    osc.frequency.setValueAtTime(1760, t + 0.06);
    gain.gain.setValueAtTime(0.0001, t);
    gain.gain.exponentialRampToValueAtTime(0.32 * this.volume, t + 0.012);
    gain.gain.exponentialRampToValueAtTime(0.0001, t + 0.22);
    osc.connect(gain).connect(ctx.destination);
    osc.start(t);
    osc.stop(t + 0.24);
  }

  /** Death / fall into the void — descending buzz. */
  death() {
    const ctx = this.ensure();
    if (!ctx) return;
    const t = ctx.currentTime;
    const osc = ctx.createOscillator();
    const gain = ctx.createGain();
    osc.type = "sawtooth";
    osc.frequency.setValueAtTime(220, t);
    osc.frequency.exponentialRampToValueAtTime(55, t + 0.28);
    gain.gain.setValueAtTime(0.18 * this.volume, t);
    gain.gain.exponentialRampToValueAtTime(0.0001, t + 0.3);
    osc.connect(gain).connect(ctx.destination);
    osc.start(t);
    osc.stop(t + 0.32);
  }

  /** Checkpoint flag — quick two-note chime. */
  checkpoint() {
    const ctx = this.ensure();
    if (!ctx) return;
    const t = ctx.currentTime;
    for (const [freq, at] of [[660, 0], [880, 0.09]] as const) {
      const osc = ctx.createOscillator();
      const gain = ctx.createGain();
      osc.type = "triangle";
      osc.frequency.setValueAtTime(freq, t + at);
      gain.gain.setValueAtTime(0.0001, t + at);
      gain.gain.exponentialRampToValueAtTime(0.24 * this.volume, t + at + 0.015);
      gain.gain.exponentialRampToValueAtTime(0.0001, t + at + 0.18);
      osc.connect(gain).connect(ctx.destination);
      osc.start(t + at);
      osc.stop(t + at + 0.2);
    }
  }

  /** Win fanfare — rising arpeggio. */
  win() {
    const ctx = this.ensure();
    if (!ctx) return;
    const t = ctx.currentTime;
    const notes = [523.25, 659.25, 783.99, 1046.5];
    notes.forEach((freq, i) => {
      const at = t + i * 0.09;
      const osc = ctx.createOscillator();
      const gain = ctx.createGain();
      osc.type = "triangle";
      osc.frequency.setValueAtTime(freq, at);
      gain.gain.setValueAtTime(0.0001, at);
      gain.gain.exponentialRampToValueAtTime(0.26 * this.volume, at + 0.015);
      gain.gain.exponentialRampToValueAtTime(0.0001, at + 0.3);
      osc.connect(gain).connect(ctx.destination);
      osc.start(at);
      osc.stop(at + 0.32);
    });
  }

  dispose() {
    if (this.ctx) {
      void this.ctx.close().catch(() => {});
      this.ctx = null;
    }
  }
}

export class RobloxEngine {
  scene = new THREE.Scene();
  private atmosphereSkyTexture: THREE.CanvasTexture | null = null;
  private skyboxTexture: THREE.Texture | null = null;
  camera: THREE.PerspectiveCamera;
  renderer: THREE.WebGLRenderer;
  container: HTMLElement;
  cb: EngineCallbacks;

  avatar: Avatar;
  /** Base avatar colors — reapplied before each item set so worn items reset cleanly. */
  private avatarColors: AvatarColors;
  /** Catalog item meshes currently applied to the in-game avatar (dispose on re-apply). */
  private avatarItemMeshes: THREE.Object3D[] = [];
  /** Cancels a pending async imported-model apply (late-resolving model drop). */
  private avatarItemsApplyCancel: (() => void) | null = null;
  /** The currently-worn items — re-applied when avatar colors change. */
  private currentAvatarItems: CatalogItem[] = [];
  world: BuiltWorld;
  parts: Part[] = [];
  aabbs: CachedAABB[] = []; // parallel to parts
  /** Parallel to parts: the individual mesh for animated parts (coins), else
   *  null. Static parts are merged into `batchGroup` and have no per-part
   *  mesh — that is what turns thousands of Studio parts into a handful of
   *  draw calls instead of one per part (the #1 slideshow cause). */
  meshRefs: (THREE.Mesh | null)[] = [];
  /** Animated coin meshes (spin + bob) — kept out of the static batch. */
  partGroup = new THREE.Group();
  /** Merged static world geometry: one mesh per (shape, material, color). */
  batchGroup = new THREE.Group();
  /** The actual merged meshes (cast shadows, receive shadows, raycast targets). */
  private batchMeshes: THREE.Mesh[] = [];
  /** Player-built parts (runtime placement) — rendered individually. */
  buildGroup = new THREE.Group();
  /** Coin meshes + their bob data — animation iterates ONLY these instead of
   *  scanning the full part list every frame (O(all parts) → O(coins)). */
  private coinMeshes: THREE.Mesh[] = [];
  private coinBaseYs: number[] = [];
  private coinIds: number[] = [];
  private particleEffects: ParticleEffects | null = null;

  /** Imported 3D models: loaded once per URL and cloned into every part that
   *  references them. `modelWaiting` collects the parts that asked for a URL
   *  while it was still downloading, so one request serves them all. */
  private modelTemplates = new Map<string, ModelTemplate>();
  private modelLoading = new Set<string>();
  private modelFailed = new Set<string>();
  private modelWaiting = new Map<string, { holder: THREE.Group; size: THREE.Vector3; part: Part }[]>();
  /** Synthetic parts that exist only as the collision shape of a decomposed
   *  model. Counted separately so the HUD reports the authored part count. */
  private collisionPartCount = 0;
  /** Ids of synthetic collision parts are negative, so they can never collide
   *  with an authored `id` or a build-placed `Date.now()` id. */
  private collisionPartSeq = 0;
  /** Every holder created for a model part, so dispose() can drop them all. */
  private modelHolders: THREE.Group[] = [];
  /** Set by dispose(); keeps a late-resolving model out of a dead scene. */
  private disposed = false;

  // Multiplayer: remote players rendered in the shared scene.
  remotePlayers: RemotePlayers;

  // Player physics
  pos = new THREE.Vector3();
  vel = new THREE.Vector3();
  grounded = false;
  facing = 0;

  // Camera (current values are smoothed; *Target are raw mouse targets)
  camYaw = 0;
  /** Наклон ВЗГЛЯДА: + вверх, − вниз. Величина одна на все режимы, поэтому
   *  переход 3-е ⇄ 1-е лицо не разворачивает управление. */
  camPitch = RobloxEngine.PITCH_DEFAULT;
  /** Длина бума: 0 — камера стоит в глазу игрока (первое лицо), CAM_DIST_MAX —
   *  самый дальний план. Отдельной «камеры первого лица» нет: первый режим это
   *  предельное приближение третьего, отсюда бесшовность входа и выхода. */
  camDist = 10;
  /** Анимированная длина бума: колесо задаёт ЦЕЛЬ (camDist), а камера едет к
   *  ней этим значением. Без него каждый щелчок колеса сдвигал камеру сразу на
   *  весь шаг, и фейд срабатывал раньше, чем камера реально подъезжала — тело
   *  гасло «на полпути». */
  private boomDist = 10;
  /** Сглаженный предел, который накладывает МИР (стены), а не колесо.
   *
   *  Раньше поджатие стеной уходило в позицию камеры напрямую: луч считается
   *  каждый кадр заново, а он дискретный (AABB-ы), поэтому у любой постройки
   *  длина бума мелко дрожала, и обзор подрагивал. Теперь дрожит только этот
   *  сглаженный предел, а командная длина бума (boomDist) — нетронута. */
  private collideDist = RobloxEngine.CAM_DIST_MAX;
  /** Был ли луч заблокирован в ПРОШЛОМ кадре. По переходу «стена → простор»
   *  узнаётся начало выезда — скорость ограничивается только на нём. */
  private wasBlocked = false;
  private cameraHitHold = new Float64Array(8);
  private cameraHitCursor = 0;
  private cameraHitCount = 0;
  /** Идёт плавный ВЫЕЗД из-за укрытия. Ограничение скорости отпускания бума
   *  действует только здесь: зум колесом и плавный отход от стены в него не
   *  попадают, иначе ограничение упиралось бы в зум и он стал бы вязким. */
  private releasing = false;
  /** Командная длина бума в момент, когда стена пропала. До неё выезд идёт с
   *  ограниченной скоростью, а дальше — свободно: если игрок в это время
   *  крутанул колесо, зум обязан остаться мгновенным. */
  private releaseTarget = 0;
  rightDown = false; // is right mouse held

  /** Ближняя граница бума: ноль — камера ровно в глазу игрока. */
  static readonly CAM_DIST_MIN = 0;
  /** Дальняя граница бума третьего лица. */
  static readonly CAM_DIST_MAX = 22;
  /** Доля текущей длины бума, на которую сдвигает колесо ОДИН щелчок.
   *
   *  Зум в Roblox МУЛЬТИПЛИКАТИВНЫЙ: вдали шаг крупный, у персонажа — мелкий.
   *  Прежний фиксированный шаг 1.2 юнита означал, что у самой головы одно
   *  деление колеса проскакивало половину окна гашения, и переход в первое лицо
   *  выглядел рывком. Теперь у персонажа камера подъезжает мелкими шагами, как
   *  в РБ. */
  static readonly CAM_ZOOM_FRACTION = 0.16;
  /** Минимальный шаг колеса (юниты): у самой головы зум не должен «залипать». */
  static readonly CAM_ZOOM_MIN_STEP = 0.25;
  /** Бум ближе этой дистанции = первое лицо (камера в глазу, аватар скрыт). */
  static readonly FIRST_PERSON_DIST = 0.35;
  /** С какой дистанции начинается обратный выезд из первого лица — камера
   *  обязана отойти от головы, иначе осталась бы внутри черепа. */
  static readonly FIRST_PERSON_EXIT_DIST = 1.6;
  /** Минимум, до которого коллизия классической камеры поджимает бум.
   *
   *  Прежние 1.5 были ЖЁСТКИМ упором: у стены бум не доезжал до головы, и вход
   *  в первое лицо выглядел как рывок на полтора юнита. Теперь стена поджимает
   *  камеру почти к лицу (как в Roblox, где стена сама вжимает камеру в
   *  персонажа), а тело в этот момент уже почти прозрачно. */
  static readonly CAM_COLLIDE_MIN = 0.9;
  /** Мёртвая зона предела коллизии (юниты).
   *
   *  Луч камеры упирается в AABB-ы, а не в меш, и скользит по кромке блока:
   *  соседний блок фасада выше/ниже всего на сантиметры, но именно он «выигры-
   *  вает» тест — и длина бума каждый кадр меняется на эти сантиметры. Позиция
   *  камеры стояла РОВНО на такой дрожащей длине, поэтому обзор всё время
   *  мелко подрагивал. Разницу меньше этой зоны считаем тем же лучом. */
  static readonly CAM_COLLIDE_EPS = 0.005;
  static readonly CAM_COLLIDE_HOLD_FRAMES = 4;
  /** Полураспад ОТПУСКАНИЯ бума (с): стена кончилась — камера отъезжает
   *  плавно. Без этого бум прыгал наружу на всю длину за один кадр. Работает
   *  только на «хвосте» выезда (последние ~1.5 юнита): основную часть пути
   *  ограничивает по скорости CAM_COLLIDE_OUT_SPEED. */
  static readonly CAM_COLLIDE_OUT_HALF_LIFE = 0.4;
  /** Предельная скорость ВЫЕЗДА бума (юниты/с).
   *
   *  Одного полураспада мало. Когда стена кончилась, зазор между текущим и
   *  командным бумом бывает 4-5 юнитов, и первая же ступень экспоненты проходит
   *  больше половины зазора — камера прыгает наружу почти на всю длину за один
   *  кадр. Замер стендом (tmp/gb_cam_probe3.mjs, «выйти из-за угла»): рывок
   *  3.28 юнита/кадр² — это и есть то самое «почти незаметное дрыгание».
   *  Ограничение скорости делает выезд ровным (0.05 юнита за кадр при 60 Гц),
   *  а экспонента доделывает плавное довыравнивание в конце. */
  static readonly CAM_COLLIDE_OUT_SPEED = 3;
  /** Полураспад анимации бума (с): одно деление колеса проезжается плавно, но
   *  не «плывёт». Чуть медленнее, чем слежение камеры (75 мс в третьем лице),
   *  поэтому гашение никогда не убегает вперёд самой камеры. */
  private static readonly CAM_ZOOM_HALF_LIFE = 0.08;
  /** С какой дистанции сглаживание слежения считается «третьим лицом».
   *  Постоянные времени интерполируются по удалению, поэтому на границе
   *  первого лица камера больше не меняет характер движения скачком. */
  static readonly CAM_FOLLOW_BLEND_DIST = 4;
  /** Наклон взгляда по умолчанию: слегка вниз — классический вид от третьего
   *  лица чуть сверху и позади персонажа, как при входе в Roblox. */
  static readonly PITCH_DEFAULT = -0.3;
  /** Пределы наклона взгляда. ОДНИ на все режимы: разный диапазон в 3-м и 1-м
   *  лице обрезал бы наклон при переходе, и камера дёргалась бы на упоре. */
  static readonly PITCH_MIN = -1.35;
  static readonly PITCH_MAX = 1.35;
  /** Высота глаз над центром капсулы игрока. Макушка аватара — центр +0.61,
   *  глаза на лице — +0.44; камера обязана стоять ЗДЕСЬ, иначе обзор висит над
   *  головой персонажа и первый режим «не сходится» с третьим. */
  static readonly CAM_EYE_OFFSET = 0.44;
  /** Дистанции гашения аватара живут в avatarFade.ts (AVATAR_FADE_START_DIST /
   *  AVATAR_FADE_END_DIST): там же и кривая, поэтому движок и тесты не могут
   *  разойтись в том, «где начинается затемнение». */
  /** Режим, из которого колесо увело камеру в первое лицо. Возврат наружу
   *  обязан вернуть именно его («классическая» ИЛИ «свободная»), а не всегда
   *  «классическую». */
  private previousCameraMode: CameraMode = "classic";
  /** Фейд локального аватара: прозрачность + затемнение при приближении бума. */
  private avatarFade = new AvatarFade();
  /** Сглаженная альфа аватара (1 = плотный, 0 = невидим). */
  private avatarFadeAlpha = 1;

  // User-facing settings, tunable live from the in-game menu.
  cameraSensitivity = 0.0018;
  pixelRatioCap = 1.5;
  cloudsVisible = true;
  /** Highest value the in-game quality slider exposes (Качество графики). */
  static readonly MAX_QUALITY = 10;
  /** Ниже этого уровня качества тени выключены ЦЕЛИКОМ.
   *
   *  Теневой проход рендерит весь мир второй раз из позиции солнца. На
   *  студийной карте это половина стоимости кадра, поэтому «минимальные»
   *  настройки обязаны его снимать, а не только уменьшать карту теней —
   *  иначе слайдер не влияет на главный расход (жалоба «низкие настройки
   *  не спасают»). */
  static readonly SHADOW_MIN_QUALITY = 3;
  /** Направление солнца и его удаление от цели. Теневая камера ортографическая
   *  и едет за игроком (см. updateSunFollow), поэтому направление света
   *  остаётся неизменным — меняется только точка, на которую он смотрит. */
  private static readonly SUN_DIR = new THREE.Vector3(40, 80, 30).normalize();
  private static readonly SUN_DISTANCE = 170;
  /** Graphics quality 1..10 from the menu (Настройки → Качество графики). */
  qualityLevel = 6;
  /** Shadow pass on/off (Настройки → Тени) — independent of the quality level. */
  shadowsEnabled = true;
  /** Square resolution of the sun's shadow map, derived from qualityLevel. */
  private shadowMapSize = 2048;
  /** Texture anisotropy currently applied, so setGraphicsQuality can diff it. */
  private anisotropy = 4;
  /** Теневая карта перерисовывается только по требованию (autoUpdate = false). */
  private shadowDirty = true;
  /** Позиция цели теневой камеры в прошлом кадре (округлённая до текселя).
   *  Сравнение с ней и есть признак «игрок сдвинулся» — включая телепорт и
   *  респавн, которые не двигают игрока обычной физикой. */
  private sunTarget = new THREE.Vector3(NaN, NaN, NaN);
  /** Двигались ли в этом кадре удалённые игроки (их тень тоже надо обновить). */
  private shadowCastersMoved = false;
  /** Авто-подбор качества (Настройки → Режим графики → Авто). null = выключен. */
  private autoQuality: AutoQualityController | null = null;
  /** Последний уровень, запрошенный меню, пока авто владело качеством: при
   *  выходе из авто применяем именно его, а не подобранный контроллером. */
  private pendingQuality: number | null = null;
  /** Последнее применённое состояние теневого прохода (null = ещё не применяли).
   *  Меню вызывает setGraphicsQuality/setShadowsEnabled на КАЖДОЕ изменение
   *  настроек, поэтому без этой проверки карта теней пересоздавалась бы и
   *  материалы перекомпилировались на каждое движение любого слайдера. */
  private shadowsApplied: boolean | null = null;
  /** Эффективно ли включён теневой проход (учитывает и тумблер, и уровень). */
  private get shadowsActive(): boolean {
    return this.shadowsEnabled && this.qualityLevel >= RobloxEngine.SHADOW_MIN_QUALITY;
  }
  /** Camera behaviour (Настройки → Режим камеры). */
  cameraMode: CameraMode = "classic";
  /** Movement scheme (Настройки → Управление). */
  controlScheme: ControlScheme = "keyboard";
  /** The sun light — kept so the shadows toggle can flip castShadow live. */
  sun: THREE.DirectionalLight | null = null;
  /** Cursor position in normalized device coords — drives the "Мышь" scheme. */
  private pointerNdc = new THREE.Vector2(0, 0);
  /** Click-to-move destination for the "Мышь" control scheme (null = idle). */
  private moveTarget: THREE.Vector3 | null = null;
  /** WASD codes ignored while the "Стрелки" control scheme is selected. */
  private static readonly WASD_KEYS = new Set(["KeyW", "KeyA", "KeyS", "KeyD"]);
  /** Low-end heuristic (weak laptop / Edge with integrated GPU / low RAM). */
  private lowEnd: boolean;


  /** Freeze gameplay+motion while a UI overlay (menu/chat) is open. */
  paused = false;

  // Sound
  sfx = new Sfx();

  // Input
  keys = new Set<string>();
  private touchMovement = new THREE.Vector2();

  setTouchMovement(x: number, z: number) {
    if (!Number.isFinite(x) || !Number.isFinite(z)) return;
    this.touchMovement.set(
      THREE.MathUtils.clamp(x, -1, 1),
      THREE.MathUtils.clamp(z, -1, 1)
    );
  }

  jumpFromTouch() {
    if (!this.paused) this.jumpBuffer = RobloxEngine.JUMP_BUFFER;
  }

  rotateFromTouch(deltaX: number, deltaY: number) {
    if (this.paused) return;
    const sensitivity = this.cameraSensitivity;
    this.camYawTarget -= deltaX * sensitivity;
    this.camPitchTarget = this.clampPitch(this.camPitchTarget - deltaY * sensitivity);
  }

  // Time (performance.now-based to avoid deprecated THREE.Clock in r184+)
  private lastFrameTime = 0;
  fpsAcc = 0; fpsFrames = 0; fpsValue = 0;
  elapsed = 0;
  statsAcc = 0;

  // Gameplay
  stage = 0;
  coins = 0;
  collectedCoins = new Set<number>();
  deaths = 0;
  won = false;

  // Build mode
  build: BuildState = { active: false, color: 0xc4281c, material: "plastic" };
  ghostMesh: THREE.Mesh;
  raycaster = new THREE.Raycaster();
  buildSize = new THREE.Vector3(4, 1, 4);

  // Player dimensions
  playerRadius = 0.45;
  playerHeight = 2.4;

  /** Part the player is currently standing on (feet contact) — drives ice/surface feel. */
  groundPart: Part | null = null;

  // Coyote time + jump buffering (modern Roblox obby feel).
  //   Coyote: after walking off a ledge the player may still jump for
  //   COYOTE_TIME seconds — forgiving edge falls.
  //   Buffer: pressing Space up to JUMP_BUFFER seconds BEFORE landing queues
  //   the jump, so it fires the instant the feet touch ground.
  private static readonly COYOTE_TIME = 0.12;   // seconds after leaving ground
  private static readonly JUMP_BUFFER = 0.12;   // seconds a jump press is remembered
  /** Sprint multiplier applied to walk speed while Shift is held. */
  private static readonly SPRINT_MULT = 1.45;
  private coyoteTime = 0;
  private jumpBuffer = 0;

  /** Spatial hash grid — keeps physics/zone/camera queries O(region) instead of
   *  O(all parts), which matters most in big Studio worlds (thousands of parts). */
  private spatialGrid = new SpatialGrid(8);
  /** Reusable query scratch buffers (filled by the grid, zero per-frame allocs). */
  private queryBuf: number[] = [];
  /** Reusable end-point vector for the AABB camera/build raycast (zero allocs). */
  private rayEnd = new THREE.Vector3();
  /** Shared hit-result buffers — the camera/build raycast returns these without
   *  allocating vectors every frame. updateGhost clones its point before using
   *  it, so reusing the same objects across frames is safe. */
  private rayHitPoint = new THREE.Vector3();
  private rayHitNormal = new THREE.Vector3();
  private rayHitFace: RayHitFaceLike = { a: 0, b: 0, c: 0, normal: this.rayHitNormal, materialIndex: 0 };
  private rayHitTarget = new THREE.Group();
  /** Shared materials: one MeshStandardMaterial per (material, color, texture)
   *  triplet instead of one per part — thousands of parts were creating
   *  thousands of program switches per frame (a big GPU stall on Studio
   *  worlds). Texture URLs are part of the key so parts that use different
   *  Studio textures never share a material. */
  private materialCache = new Map<string, AppearanceMaterial>();
  private waterMaterials = new Set<THREE.MeshPhysicalMaterial>();
  private waterMesh: THREE.Mesh | null = null;
  private waterParts: Part[] = [];
  /** Texture loader + two caches, split by colour space: colour maps are
   *  decoded in sRGB, data maps (normal/roughness/metalness/emissive) must stay
   *  linear. Repeat/offset live on the texture, so the key also carries the
   *  tiling — two parts with different tiling never share one instance. */
  private textureLoader = new THREE.TextureLoader();
  private colorTextureCache = new Map<string, THREE.Texture>();
  private dataTextureCache = new Map<string, THREE.Texture>();

  settings: SceneSettings = {};

  constructor(
    container: HTMLElement,
    cb: EngineCallbacks,
    colors: AvatarColors = DEFAULT_AVATAR,
    customWorld?: BuiltWorld,
    settings?: SceneSettings
  ) {
    this.container = container;
    this.cb = cb;
    this.settings = settings ?? this.settings;

    const atmosphere = makeAtmosphereSky(this.settings);
    this.atmosphereSkyTexture = atmosphere.texture;
    this.scene.background = this.atmosphereSkyTexture;
    const atmosphereFactor = Math.max(
      0.1,
      (1 + (settings?.atmosphereDensity ?? 0.3) * 0.35 + (settings?.atmosphereHaze ?? 0) * 0.06) *
        (1 - (settings?.atmosphereOffset ?? 0) * 0.4),
    );
    this.scene.fog = settings?.fogEnabled === false
      ? null
      : new THREE.Fog(
        settings?.autoAtmosphere === false ? settings?.fogColor ?? settings?.skyColor ?? 0x87ceeb : atmosphere.horizon,
        (settings?.fogNear ?? 80) / atmosphereFactor,
        (settings?.fogFar ?? 250) / atmosphereFactor
      );

    // Rough low-end detection (same heuristic as Studio): few cores or low RAM
    // budget → default renderer without MSAA and with pixelRatio 1. Weak
    // laptops (especially with Edge and HiDPI screens) were running 4K
    // supersampling + antialiasing for no visible gain — a huge FPS hit.
    const nav = typeof navigator !== "undefined" ? navigator : undefined;
    const cores = nav?.hardwareConcurrency ?? 8;
    const mem = (nav as unknown as { deviceMemory?: number })?.deviceMemory ?? 8;
    this.lowEnd = cores <= 4 || mem <= 4;

    this.camera = new THREE.PerspectiveCamera(65, container.clientWidth / container.clientHeight, 0.1, 600);
    this.renderer = new THREE.WebGLRenderer({
      antialias: !this.lowEnd,
      powerPreference: "high-performance",
    });
    const dpr = Math.min(window.devicePixelRatio, this.pixelRatioCap);
    this.renderer.setPixelRatio(this.lowEnd ? Math.min(dpr, 1) : dpr);
    this.renderer.setSize(container.clientWidth, container.clientHeight);
    this.renderer.shadowMap.enabled = true;
    // PCFSoftShadowMap в three r185 устарел и молча падает назад в
    // PCFShadowMap, попутно помечая ВСЕ материалы на перекомпиляцию. Берём
    // сразу PCFShadowMap — без варнинга и без массового ре-компайла.
    this.renderer.shadowMap.type = THREE.PCFShadowMap;
    // Солнце в игре статично, поэтому теневую карту НЕ нужно перерисовывать
    // каждый кадр: без этого весь мир рендерится второй раз из позиции света
    // (главная фиксированная стоимость кадра на больших студийных картах).
    // Карта обновляется по требованию — см. refreshShadowMap().
    this.renderer.shadowMap.autoUpdate = false;
    this.renderer.shadowMap.needsUpdate = true;
    this.renderer.outputColorSpace = THREE.SRGBColorSpace;
    this.renderer.toneMapping = settings?.enableHDR === false ? THREE.NoToneMapping : THREE.ACESFilmicToneMapping;
    this.renderer.toneMappingExposure = settings?.exposure ?? 1.02;
    container.appendChild(this.renderer.domElement);
    if (settings?.skyboxUrl) {
      new THREE.TextureLoader().load(settings.skyboxUrl, (texture) => {
        if (this.disposed) {
          texture.dispose();
          return;
        }
        texture.mapping = THREE.EquirectangularReflectionMapping;
        texture.colorSpace = THREE.SRGBColorSpace;
        this.skyboxTexture = texture;
        this.scene.background = texture;
      }, undefined, (error) => {
        console.error(`Failed to load skybox image "${settings.skyboxUrl}".`, error);
      });
    }

    // Lighting — half-res shadow map on low-end machines (2048→1024 halves
    // the directional shadow render cost, the biggest fixed cost per frame).
    const shadowSize = this.lowEnd ? 1024 : 2048;
    // Поле ОБЯЗАНО совпадать с фактическим размером карты: updateSunFollow()
    // округляет позицию солнца до текселя `(radius * 2) / shadowMapSize`.
    // Если поле больше реального размера карты, сетка округления оказывается
    // вдвое мельче настоящей тексельной — карта теней каждый кадр сдвигается
    // на пол-текселя, и тень дрожит/«заедает» при ходьбе независимо от
    // настроек. На слабых ПК (lowEnd → карта 1024, а поле было 2048) это было
    // именно так.
    this.shadowMapSize = shadowSize;
    const sunIntensity = settings?.sunIntensity ?? 1.8;
    const sun = new THREE.DirectionalLight(settings?.sunColor ?? 0xffffff, sunIntensity);
    sun.castShadow = settings?.shadowsEnabled !== false;
    if (typeof settings?.timeOfDay === "number") {
      const latitude = THREE.MathUtils.degToRad(THREE.MathUtils.clamp(settings.latitude ?? 35, -90, 90));
      const hourAngle = THREE.MathUtils.degToRad((settings.timeOfDay - 12) * 15);
      const declination = THREE.MathUtils.degToRad(12);
      const sunY = Math.sin(latitude) * Math.sin(declination) +
        Math.cos(latitude) * Math.cos(declination) * Math.cos(hourAngle);
      const direction = new THREE.Vector3(
        Math.cos(declination) * Math.sin(hourAngle),
        sunY,
        Math.sin(latitude) * Math.cos(declination) * Math.cos(hourAngle) -
          Math.cos(latitude) * Math.sin(declination),
      ).normalize();
      sun.position.copy(direction.multiplyScalar(75));
      sun.intensity = sunIntensity * (0.025 + THREE.MathUtils.clamp(sunY, 0, 1) * 0.975);
    } else if (settings?.sunDirection) {
      const direction = new THREE.Vector3(settings.sunDirection.x, settings.sunDirection.y, settings.sunDirection.z);
      if (direction.lengthSq() > 0.0001) sun.position.copy(direction.normalize().multiplyScalar(75));
    }
    sun.shadow.mapSize.set(shadowSize, shadowSize);
    // Рамку и позицию солнца ставит configureShadowCamera(), а дальше их
    // двигает updateSunFollow() вслед за игроком. sun.target ОБЯЗАН лежать в
    // сцене: без этого three не пересчитает его мировую матрицу и свет будет
    // смотреть в (0,0,0), а теневая карта — мимо игрока.
    sun.shadow.bias = -0.0004;
    // normalBias гасит «акне» на блочной геометрии, грани которой совпадают с
    // плоскостями текселей теневой карты.
    sun.shadow.normalBias = 0.04;
    this.sun = sun;
    this.scene.add(sun);
    this.scene.add(sun.target);
    this.configureShadowCamera();
    const daylight = typeof settings?.timeOfDay === "number"
      ? THREE.MathUtils.clamp(sun.position.y / 75, 0, 1)
      : 1;
    this.scene.add(new THREE.HemisphereLight(
      settings?.ambientColor ?? 0xcfeeff,
      0x6a7d52,
      (settings?.ambientIntensity ?? 0.8) * (0.18 + daylight * 0.82),
    ));

    this.addClouds();

    // Build world
    this.world = customWorld ?? buildObby();
    this.parts = this.world.parts;
    this.rebuildAABBs();
    this.buildPartMeshes();
    this.flushStaticBatch();
    this.scene.add(this.partGroup);
    this.scene.add(this.batchGroup);
    this.scene.add(this.buildGroup);
    this.particleEffects = new ParticleEffects(this.scene, this.parts);
    this.createWorldWater();

    // Avatar
    this.avatar = new Avatar(colors);
    this.avatarColors = colors;
    this.scene.add(this.avatar.group);
    this.pos.copy(this.world.spawnPos);

    // Remote players (multiplayer)
    this.remotePlayers = new RemotePlayers(this.scene);

    // Build ghost
    const ghostGeo = new THREE.BoxGeometry(1, 1, 1);
    const ghostMat = new THREE.MeshStandardMaterial({ color: 0xffffff, transparent: true, opacity: 0.4, depthWrite: false });
    this.ghostMesh = new THREE.Mesh(ghostGeo, ghostMat);
    this.ghostMesh.visible = false;
    this.scene.add(this.ghostMesh);

    this.attach();
    this.start();
  }

  // --- AABB cache ---
  private rebuildAABBs() {
    this.waterParts = this.parts.filter((part) => part.material === "water");
    this.aabbs = this.parts.map(terrainBounds);
    this.spatialGrid.rebuild(this.aabbs);
  }

  // List of cloud meshes to animate (drift) in the game loop.
  private cloudMeshes: THREE.Mesh[] = [];

  private addClouds() {
    // Классические «объёмные» облака Roblox — скопления сплюснутых сфер.
    //
    // Раньше каждая сфера была ОТДЕЛЬНЫМ мешем: ~60 прозрачных объектов с
    // выключенной записью глубины, то есть овердроу почти на всё небо. Теперь
    // скопление сливается в ОДИН меш (mergeGeometries) — 8-12 draw calls вместо
    // 60 — и материал дешёвый (Lambert), а не PBR. Плюс анимация дрейфа
    // двигает один объект вместо группы.
    const cloudCount = this.lowEnd ? 5 : 10;
    const cloudColor = 0xffffff;

    const cloudMat = new THREE.MeshLambertMaterial({
      color: cloudColor,
      transparent: true,
      opacity: 0.82,
      depthWrite: false, // Prevents ugly transparency clipping borders
    });

    // 6×4 сегментов достаточно для мягкого силуэта облака — и вчетверо меньше
    // треугольников, чем у прежних 10×8 на каждую сферу.
    const sphereGeo = new THREE.SphereGeometry(1, 6, 4);
    const bubbleScale = new THREE.Vector3();
    const bubbleOffset = new THREE.Vector3();
    const identity = new THREE.Quaternion();
    const bubbleMatrix = new THREE.Matrix4();

    for (let i = 0; i < cloudCount; i++) {
      // Each cloud is a cluster of 4-6 overlapping squashed spheres
      const bubbleCount = 4 + Math.floor(Math.random() * 3);
      const geos: THREE.BufferGeometry[] = [];
      for (let b = 0; b < bubbleCount; b++) {
        bubbleOffset.set(
          (Math.random() - 0.5) * 8,
          (Math.random() - 0.5) * 1.5,
          (Math.random() - 0.5) * 6
        );
        // Squash the spheres vertically to make them flat-bottomed
        bubbleScale.set(
          4 + Math.random() * 6,
          2 + Math.random() * 2,
          4 + Math.random() * 6
        );
        bubbleMatrix.compose(bubbleOffset, identity, bubbleScale);
        const geo = sphereGeo.clone();
        geo.applyMatrix4(bubbleMatrix);
        geos.push(geo);
      }
      const merged = mergeGeometries(geos);
      for (const geo of geos) geo.dispose();
      if (!merged) continue;

      const cloud = new THREE.Mesh(merged, cloudMat);
      // Position the cloud cluster high in the sky
      cloud.position.set(
        (Math.random() - 0.5) * 400,
        52 + Math.random() * 8,
        (Math.random() - 0.5) * 400
      );
      // Облака не участвуют ни в тенях, ни в приёмке теней: они висят высоко
      // над солнцем/камерой и только добавляли работу теневому проходу.
      cloud.castShadow = false;
      cloud.receiveShadow = false;
      cloud.frustumCulled = true;

      this.scene.add(cloud);
      this.cloudMeshes.push(cloud);
    }

    sphereGeo.dispose();
    this.refreshCloudVisibility();
  }

  /** Показать/скрыть облака с учётом и тумблера, и уровня качества.
   *
   *  На уровнях 1–2 облаков нет вовсе, на 3–4 остаётся половина: прозрачная
   *  геометрия поверх всего неба — это чистая заливка пикселей, то есть именно
   *  то, что в первую очередь бьёт по слабым GPU. */
  private refreshCloudVisibility(): void {
    for (let i = 0; i < this.cloudMeshes.length; i++) {
      const tierOk = this.qualityLevel >= 5 ? true : this.qualityLevel >= 3 ? i % 2 === 0 : false;
      this.cloudMeshes[i].visible = this.cloudsVisible && tierOk;
    }
  }

  /**
   * Quantize a color to a coarse 4-bit-per-channel grid (step 0x40, ≤64
   * variants). Studio worlds commonly carry THOUSANDS of near-unique hex
   * colors; without quantization every unique color becomes its own merged
   * mesh = its own draw call (plus shadow passes) — a slideshow on weak
   * laptops / Edge even with texture batching. On blocky Roblox-style geometry
   * the ≤12.5% per-channel shift is visually negligible, but it collapses
   * 1000s of colors into a handful of material variants.
   */
  private static quantizeColor(color: number): number {
    const q = (c: number) => Math.min(255, Math.round(c / 0x40) * 0x40);
    return (q((color >> 16) & 0xff) << 16) | (q((color >> 8) & 0xff) << 8) | q(color & 0xff);
  }

  /** Load a Studio texture (data: URL or path) once per
   *  (url, tiling, offset) triple — shared by every part/material that uses it,
   *  exactly like the Studio renderer.
   *
   *  The old version forced SRGBColorSpace on *every* map, which silently broke
   *  lighting for normal/roughness/metalness/emissive maps. Data maps now stay
   *  in linear space. */
  private loadSurfaceTexture(request: TextureRequest): THREE.Texture | null {
    const { url, isData, tiling, offset } = request;
    if (!url) return null;

    const cache = isData ? this.dataTextureCache : this.colorTextureCache;
    const key = `${url}|${tiling.u}x${tiling.v}|${offset.u}x${offset.v}`;
    const cached = cache.get(key);
    if (cached) return cached;

    try {
      const texture = this.textureLoader.load(url);
      texture.colorSpace = isData ? LINEAR_COLOR_SPACE : THREE.SRGBColorSpace;
      texture.wrapS = THREE.RepeatWrapping;
      texture.wrapT = THREE.RepeatWrapping;
      texture.repeat.set(tiling.u, tiling.v);
      texture.offset.set(offset.u, offset.v);
      texture.anisotropy = this.anisotropy || this.renderer?.capabilities.getMaxAnisotropy() || 4;
      texture.needsUpdate = true;
      cache.set(key, texture);
      return texture;
    } catch {
      return null;
    }
  }

  /**
   * Нужен ли части PBR-материал вообще.
   *
   * `MeshStandardMaterial` считает в фрагментном шейдере полную физическую
   * модель (GGX + IBL + шероховатость/металличность), хотя у нас нет карты
   * окружения, а блочная Roblox-геометрия плоская. На студийных картах с
   * тысячами частей это была главная стоимость кадра — и слайдер качества её
   * не трогал, поэтому лаги не проходили даже на низких настройках.
   *
   * Standard оставляем ровно там, где PBR реально что-то даёт: металл/лёд
   * (заметный блик), вода и любой вид с картами Roughness/Metalness. Конвертер
   * студии выдаёт только "plastic"/"neon" — то есть ВСЯ студийная карта
   * попадает на дешёвый Lambert.
   */
  private needsStandardMaterial(part: Part): boolean {
    if (part.material === "water") return true;
    if (part.emissiveIntensity !== undefined) return true;
    const props = MATERIAL_PROPS[part.material];
    if (props.metalness > 0.05 || props.roughness < 0.3) return true;
    return (
      getMaterialMapUrl(part, "roughnessMapUrl") !== null ||
      getMaterialMapUrl(part, "metalnessMapUrl") !== null
    );
  }

  private materialFor(part: Part): THREE.Material {
    const props = MATERIAL_PROPS[part.material];
    const usesVertexColors = part.shape === "terrain";
    const color = usesVertexColors ? 0xffffff : RobloxEngine.quantizeColor(part.color);
    // materialAppearanceKey already carries the map URLs, tiling, offset, alpha
    // mode, tint and colour, so two parts that differ in ANY of those never
    // share a material — the old key only saw the two diffuse/normal URLs, so
    // parts with the same texture but different tiling were merged and rendered
    // with someone else's repeat.
    const useStandard = this.needsStandardMaterial(part);
    const key = `${useStandard ? "std" : "lam"}:${part.material}:${color.toString(16)}:${usesVertexColors}:${materialAppearanceKey(part)}`;
    const cached = this.materialCache.get(key);
    if (cached) return cached;
    // Neon (эмиссия) и любой плоский материал поддерживаются Lambert'ом —
    // меняется только стоимость шейдера, не внешний вид.
    const mat: AppearanceMaterial = part.material === "water"
      ? this.createWaterMaterial(color)
      : useStandard
        ? new THREE.MeshStandardMaterial({
          color,
          vertexColors: usesVertexColors,
          roughness: props.roughness,
          metalness: props.metalness,
          emissive: part.emissiveColor ?? (props.emissive > 0 ? color : 0x000000),
          emissiveIntensity: part.emissiveIntensity ?? props.emissive,
        })
        : new THREE.MeshLambertMaterial({
          color,
          vertexColors: usesVertexColors,
          emissive: part.emissiveColor ?? (props.emissive > 0 ? color : 0x000000),
          emissiveIntensity: part.emissiveIntensity ?? props.emissive,
        });

    // All maps (Color/Normal/Roughness/Metalness/Emissive) + tiling + offset +
    // alpha mode + tint, from the one shared rule module. It also sets mat.color
    // from the tint when a ColorMap is present.
    applyMaterialMaps(mat, part, (request) => this.loadSurfaceTexture(request));
    if (part.material === "water" && mat instanceof THREE.MeshPhysicalMaterial) {
      mat.transparent = true;
      mat.opacity = 0.84 * (1 - Math.max(0, Math.min(1, part.transparency ?? 0)));
      mat.depthWrite = false;
      mat.roughness = 0.38;
      mat.metalness = 0;
      mat.clearcoat = 0.12;
      mat.clearcoatRoughness = 0.4;
      mat.side = THREE.DoubleSide;
    }

    // A neon part with a ColorMap would otherwise wash the texture out with its
    // flat glow. Keep the emissive tint only where the texture does not provide
    // one of its own — an EmissiveMap must still be able to light the part up.
    if (
      getMaterialMapUrl(part, "textureUrl") &&
      !getMaterialMapUrl(part, "emissiveMapUrl") &&
      props.emissive > 0
    ) {
      mat.emissive.setHex(0x000000);
      mat.emissiveIntensity = 0;
    }

    this.materialCache.set(key, mat);
    return mat;
  }

  private createWaterMaterial(color: THREE.ColorRepresentation): THREE.MeshPhysicalMaterial {
    const timeUniform = { value: 0 };
    const material = new THREE.MeshPhysicalMaterial({
      color,
      transparent: true,
      opacity: 0.84,
      depthWrite: false,
      roughness: 0.38,
      metalness: 0,
      clearcoat: 0.12,
      clearcoatRoughness: 0.4,
      side: THREE.DoubleSide,
    });
    material.userData.waterTimeUniform = timeUniform;
    material.onBeforeCompile = (shader) => {
      shader.uniforms.uGreenBloxWaterTime = timeUniform;
      shader.vertexShader = shader.vertexShader
        .replace("#include <common>", "#include <common>\nvarying vec3 vGreenBloxWaterWorldPosition;")
        .replace(
          "#include <begin_vertex>",
          "#include <begin_vertex>\nvGreenBloxWaterWorldPosition = (modelMatrix * vec4(transformed, 1.0)).xyz;"
        );
      shader.fragmentShader = shader.fragmentShader
        .replace(
          "#include <common>",
          `#include <common>
uniform float uGreenBloxWaterTime;
varying vec3 vGreenBloxWaterWorldPosition;
float gbWaterPhaseA(vec3 p) {
  return p.x * 0.075 + uGreenBloxWaterTime * 0.22
    + sin(p.z * 0.055 - uGreenBloxWaterTime * 0.16);
}
float gbWaterPhaseB(vec3 p) {
  return p.z * 0.11 - p.x * 0.035 - uGreenBloxWaterTime * 0.18;
}`
        )
        .replace(
          "#include <color_fragment>",
          `#include <color_fragment>
float gbWaterWaveA = sin(gbWaterPhaseA(vGreenBloxWaterWorldPosition));
float gbWaterWaveB = sin(gbWaterPhaseB(vGreenBloxWaterWorldPosition));
float gbWaterVariation = gbWaterWaveA * 0.55 + gbWaterWaveB * 0.45;
diffuseColor.rgb *= 1.0 + gbWaterVariation * 0.035;`
        );
    };
    material.customProgramCacheKey = () => "greenblox-water-shimmer-v1";
    this.waterMaterials.add(material);
    return material;
  }

  private createWorldWater(): void {
    const waterLevel = this.settings.waterLevel ?? -100;
    const material = this.createWaterMaterial(this.settings.waterColor ?? "#0284c7");
    const geometry = new THREE.PlaneGeometry(1200, 1200);
    geometry.rotateX(-Math.PI / 2);
    this.waterMesh = new THREE.Mesh(geometry, material);
    this.waterMesh.position.y = waterLevel;
    this.waterMesh.visible = waterLevel > -50;
    this.waterMesh.renderOrder = 1;
    this.waterMesh.frustumCulled = false;
    this.waterMesh.receiveShadow = false;
    this.scene.add(this.waterMesh);
  }

  private buildPartMeshes() {
    this.meshRefs = new Array(this.parts.length).fill(null);
    for (let i = 0; i < this.parts.length; i++) {
      const part = this.parts[i];
      // A collision-only part is the invisible shape of a decomposed model.
      if (part.collisionOnly) continue;
      if (part.light && !part.modelUrl) {
        const mesh = new THREE.Mesh(shapeGeometry(part.shape, part.size, part.terrainData), this.materialFor(part));
        mesh.position.copy(part.pos);
        if (part.rotation) mesh.rotation.copy(part.rotation);
        mesh.castShadow = false;
        mesh.receiveShadow = false;
        this.attachPartLight(mesh, part.light);
        part.mesh = mesh;
        this.meshRefs[i] = mesh;
        this.partGroup.add(mesh);
        continue;
      }
      // Animated coins keep an individual mesh (spin + bob) and imported models
      // need their own object (own materials + own matrix); everything else is
      // static and gets merged into the batch below.
      if (part.kind === "coin") {
        const geo = shapeGeometry(part.shape, part.size, part.terrainData);
        const mat = this.materialFor(part);
        const mesh = new THREE.Mesh(geo, mat);
        mesh.position.copy(part.pos);
        // Same composition as Studio — no cylinder pre-rotation, so a
        // cylinder-shaped collectable stands exactly as it does in the editor.
        if (part.rotation) mesh.rotation.copy(part.rotation);
        mesh.castShadow = false;
        mesh.receiveShadow = true;
        part.mesh = mesh;
        this.meshRefs[i] = mesh;
        this.partGroup.add(mesh);
        this.coinMeshes.push(mesh);
        this.coinBaseYs.push((part.meta?.baseY as number) ?? part.pos.y);
        this.coinIds.push(part.id);
      } else if (part.material === "water") {
        const mesh = new THREE.Mesh(shapeGeometry(part.shape, part.size, part.terrainData), this.materialFor(part));
        mesh.position.copy(part.pos);
        if (part.rotation) mesh.rotation.copy(part.rotation);
        mesh.castShadow = false;
        mesh.receiveShadow = false;
        mesh.renderOrder = 1;
        part.mesh = mesh;
        this.meshRefs[i] = mesh;
        this.partGroup.add(mesh);
      } else if ((part.transparency ?? 0) > 0 && !part.modelUrl) {
        const mesh = new THREE.Mesh(shapeGeometry(part.shape, part.size, part.terrainData), this.materialFor(part));
        mesh.position.copy(part.pos);
        if (part.rotation) mesh.rotation.copy(part.rotation);
        mesh.castShadow = part.transparency! < 1;
        mesh.receiveShadow = true;
        part.mesh = mesh;
        this.meshRefs[i] = mesh;
        this.partGroup.add(mesh);
      } else if (part.modelUrl) {
        this.attachModel(part);
      }

    }
  }

  private attachPartLight(object: THREE.Object3D, config: NonNullable<Part["light"]>): void {
    let light: THREE.PointLight | THREE.SpotLight | THREE.DirectionalLight;
    if (config.lightType === "spot") {
      light = new THREE.SpotLight(config.color, config.intensity, config.range, Math.PI / 5, 0.35);
    } else if (config.lightType === "directional") {
      light = new THREE.DirectionalLight(config.color, config.intensity);
    } else {
      light = new THREE.PointLight(config.color, config.intensity, config.range);
    }
    light.castShadow = config.castShadow;
    if (config.castShadow) light.shadow.mapSize.set(512, 512);
    object.add(light);
    if (light instanceof THREE.SpotLight || light instanceof THREE.DirectionalLight) {
      light.target.position.set(0, 0, -1);
      object.add(light.target);
    }
  }

  /** Attach an imported model to a part, sized so its bounding box exactly
   *  fills the part box — the same box the AABB collision and Studio's
   *  selection use, so the model reads the same in both. The file is fetched
   *  once per URL and cloned for every part that references it. */
  private attachModel(part: Part): void {
    const url = part.modelUrl;
    if (!url) return;
    const holder = new THREE.Group();
    holder.position.copy(part.pos);
    if (part.rotation) holder.rotation.copy(part.rotation);
    if (part.light) this.attachPartLight(holder, part.light);
    this.modelHolders.push(holder);
    this.partGroup.add(holder);

    const cached = this.modelTemplates.get(url);
    if (cached) {
      this.addModelInstance(holder, part, cached);
      this.attachModelCollision(part, cached);
      return;
    }
    const entry = { holder, size: part.size.clone(), part };
    const queue = this.modelWaiting.get(url);
    if (queue) queue.push(entry);
    else this.modelWaiting.set(url, [entry]);
    // A URL that already failed — or is still downloading — must not be
    // requested again once per part; one request serves every waiting part.
    if (this.modelFailed.has(url) || this.modelLoading.has(url)) return;
    this.modelLoading.add(url);
    void this.fetchModelTemplate(url).then((template) => {
      this.modelLoading.delete(url);
      const waiting = this.modelWaiting.get(url) ?? [];
      this.modelWaiting.delete(url);
      if (this.disposed) return;
      if (!template) {
        this.modelFailed.add(url);
        // The file never arrived, so nothing was drawn AND nothing can be
        // decomposed: the part's own AABB is the only collider left, i.e. a
        // solid invisible block exactly the size of the model — the "giant
        // invisible cube" that makes a house impossible to walk into. Drop the
        // collider together with the visuals: a part you can pass through is
        // strictly better than a wall you cannot see.
        console.warn(`[models] ${url} failed to load — its collider is disabled`);
        for (const pending of waiting) {
          this.partGroup.remove(pending.holder);
          pending.part.collidable = false;
        }
        return;
      }
      this.modelTemplates.set(url, template);
      for (const pending of waiting) {
        this.addModelInstance(pending.holder, pending.part, template);
        this.attachModelCollision(pending.part, template);
      }
    });
  }

  /**
   * Put a model instance under its holder, with the author's per-mesh edits
   * applied on top.
   *
   * The edits are Studio's ("Выбранная часть" in the Inspector) and they arrive
   * on the part itself — a model is ONE part made of many meshes, so a repainted
   * wall can only be expressed per mesh. They are applied to the fresh clone,
   * never to `template.root`, so neither the cached file nor any other part
   * using it can be affected.
   */
  private addModelInstance(holder: THREE.Group, part: Part, template: ModelTemplate): void {
    const instance = this.instantiateModel(template, part.size);
    const tiling = normalizeTiling(part);
    const offset = normalizeOffset(part);
    applyPartOverrides(instance, part.partOverrides, (partTextureUrl) =>
      this.loadSurfaceTexture({ url: partTextureUrl, isData: false, tiling, offset }),
    );
    holder.add(instance);
  }

  /** Download and measure a model. Returns null when the file is unreachable or
   *  unparseable. */
  private async fetchModelTemplate(url: string): Promise<ModelTemplate | null> {
    try {
      let root: THREE.Object3D;
      if (/\.stl(\?|#|$)/i.test(url)) {
        root = new THREE.Mesh(await new STLLoader().loadAsync(url));
      } else if (/\.fbx(\?|#|$)/i.test(url)) {
        root = await new FBXLoader().loadAsync(url);
      } else if (/\.obj(\?|#|$)/i.test(url)) {
        root = await new OBJLoader().loadAsync(url);
      } else {
        const gltf = await new GLTFLoader().loadAsync(url);
        root = gltf.scene;
      }
      root.traverse((child) => {
        if ((child as THREE.Mesh).isMesh) {
          child.castShadow = true;
          child.receiveShadow = true;
        }
      });
      const box = new THREE.Box3().setFromObject(root);
      if (box.isEmpty()) return null;
      const size = new THREE.Vector3();
      const center = new THREE.Vector3();
      box.getSize(size);
      box.getCenter(center);
      // The model's REAL collision shape, in the model's own units: its surface
      // voxelised and merged into boxes, so a house is a hollow shell with
      // passable doorways instead of one solid block. This is the same
      // decomposition Studio draws as the hitbox, so what the author sees is
      // what the player collides with.
      const collision = buildModelCollision(root);
      return { root, size, center, collision };
    } catch {
      return null;
    }
  }

  /** Clone a template and scale/offset it so its bounding box maps onto a box
   *  of `size` centred on the part origin. The glTF keeps its own materials. */
  private instantiateModel(template: ModelTemplate, size: THREE.Vector3): THREE.Object3D {
    const wrap = new THREE.Group();
    const sx = size.x / Math.max(1e-4, template.size.x);
    const sy = size.y / Math.max(1e-4, template.size.y);
    const sz = size.z / Math.max(1e-4, template.size.z);
    wrap.scale.set(sx, sy, sz);
    wrap.position.set(
      -template.center.x * sx,
      -template.center.y * sy,
      -template.center.z * sz
    );
    wrap.add(template.root.clone(true));
    return wrap;
  }

  /** Give a model part its REAL collision shape.
   *
   *  The part's own AABB is one box around the whole file, which turned a house
   *  into an unenterable block: the player touched an invisible cube, not the
   *  model. Once the file is parsed we replace that collider with the boxes of
   *  `template.collision` — the model's surface voxelised and greedy-merged in
   *  the model's local space — mapped into the world by the SAME fit transform
   *  the visible instance uses, so the shape you see is the shape you hit.
   *
   *  The boxes are pushed as ordinary hidden parts, so the existing spatial
   *  grid, step-up, landing and camera-collision code needs no special case.
   *  A model that could not be decomposed (too heavy, no triangles) keeps its
   *  AABB collider — an ugly block still beats a hole in the floor. */
  private attachModelCollision(part: Part, template: ModelTemplate): void {
    if (template.collision.length === 0) return;
    // A re-loaded / re-attached URL must not stack a second set of boxes on
    // top of the first (the ids would differ but the volume would double).
    if (part.meta?.collisionBuilt) return;
    part.meta = { ...(part.meta ?? {}), collisionBuilt: true };

    const scale = new THREE.Vector3(
      part.size.x / Math.max(1e-4, template.size.x),
      part.size.y / Math.max(1e-4, template.size.y),
      part.size.z / Math.max(1e-4, template.size.z),
    );
    // Exactly the composition `instantiateModel` builds for the visual:
    // T(pos) · R · S(size / templateSize) · T(-centre). A rotated part inflates
    // each box to its world AABB, the most an axis-aligned system can do.
    const matrix = new THREE.Matrix4().makeTranslation(part.pos.x, part.pos.y, part.pos.z);
    if (part.rotation) matrix.multiply(new THREE.Matrix4().makeRotationFromEuler(part.rotation));
    matrix.multiply(new THREE.Matrix4().makeScale(scale.x, scale.y, scale.z));
    matrix.multiply(
      new THREE.Matrix4().makeTranslation(-template.center.x, -template.center.y, -template.center.z),
    );

    const boxes = transformCollisionBoxes(template.collision, matrix);
    if (boxes.length === 0) return;

    // The bounding box stops blocking: the boxes below ARE the model. Keeping
    // both would leave exactly the invisible wall the player complained about.
    part.collidable = false;

    for (const box of boxes) {
      const width = box.max.x - box.min.x;
      const height = box.max.y - box.min.y;
      const depth = box.max.z - box.min.z;
      // A degenerate sliver (a face exactly on a voxel plane) would only cost
      // grid work and could never block movement.
      if (width <= 0 || height <= 0 || depth <= 0) continue;

      const collider: Part = {
        id: -(++this.collisionPartSeq),
        pos: new THREE.Vector3(
          (box.min.x + box.max.x) / 2,
          (box.min.y + box.max.y) / 2,
          (box.min.z + box.max.z) / 2,
        ),
        size: new THREE.Vector3(width, height, depth),
        color: part.color,
        material: part.material,
        shape: "block",
        collidable: true,
        anchored: true,
        kind: "decor",
        collisionOnly: true,
        meta: { modelId: part.id },
      };

      this.parts.push(collider);
      const index = this.parts.length - 1;
      this.aabbs.push({
        minX: box.min.x, minY: box.min.y, minZ: box.min.z,
        maxX: box.max.x, maxY: box.max.y, maxZ: box.max.z,
      });
      this.spatialGrid.add(index, this.aabbs[this.aabbs.length - 1]);
      // Parallel to parts, so a later build placement stays aligned.
      this.meshRefs.push(null);
      this.collisionPartCount++;
    }
  }

  /** Размер пространственного региона для батчинга (мировые единицы). Части
   *  группируются в merged-меши ПО РЕГИОНАМ, а не по всему миру: merged-меш
   *  всего мира лишает three.js возможности фрустум-куллинга — GPU рисует
   *  ВСЕ части мира даже когда камера смотрит в одну сторону (главный лаг
   *  больших студийных миров). С регионами ~80 юнитов невидимые области
   *  мира отсекаются целиком, а draw calls остаются низкими. */
  private static readonly BATCH_REGION = 80;

  /**
   * Merge every static part into one mesh per (shape, material, color, region).
   * Before: N parts = N meshes = N draw calls. After: N parts = a handful of
   * merged meshes. This is the single biggest rendering win for Studio worlds
   * with thousands of parts (they were a slideshow on low-end machines even
   * with the SpatialGrid + material cache). Colors are quantized (see
   * quantizeColor) so Studio worlds with thousands of near-unique hex colors
   * collapse into ≤64 color variants instead of one draw call per color.
   */
  private flushStaticBatch() {
    // Clear old batches (keeps re-flush idempotent).
    for (const m of this.batchMeshes) {
      this.batchGroup.remove(m);
      m.geometry.dispose();
    }
    this.batchMeshes = [];

    const REGION = RobloxEngine.BATCH_REGION;
    const groups = new Map<string, { mat: THREE.Material; geos: THREE.BufferGeometry[] }>();
    for (let i = 0; i < this.parts.length; i++) {
      const part = this.parts[i];
      // Coins animate on their own; imported models carry their own materials
      // and their own transform, so none of them belong in the merged batch.
      // Collision-only parts are geometry the player feels but never sees —
      // merging them would render a solid copy of every model's hitbox.
      if (part.collisionOnly || part.kind === "coin" || part.material === "water" || part.light ||
          (part.transparency ?? 0) > 0 || !part.collidable || part.modelUrl) continue;
      // Region index computed from the part center → each merged mesh covers a
      // bounded ~80×80 world area, so THREE's frustum culler can skip whole
      // regions that are off-screen.
      const rx = Math.floor(part.pos.x / REGION);
      const rz = Math.floor(part.pos.z / REGION);
      const key = `${rx}:${rz}:${part.shape}:${part.material}:${RobloxEngine.quantizeColor(part.color).toString(16)}:${part.kind}:${materialAppearanceKey(part)}`;
      let g = groups.get(key);
      if (!g) {
        g = { mat: this.materialFor(part), geos: [] };
        groups.set(key, g);
      }
      // Exactly the composition Studio's Object3D performs: shapeGeometry()
      // already applied S over a unit primitive, so this adds R and then T,
      // yielding T · R · S. The old code rotated cylinders 90° about X BEFORE
      // R, and because rotations do not commute that made every rotated
      // cylinder differ from the editor — and made unrotated cylinders lie on
      // their side where Studio draws them standing.
      const geo = shapeGeometry(part.shape, part.size, part.terrainData);
      if (part.rotation) {
        const rotMat = new THREE.Matrix4().makeRotationFromEuler(part.rotation);
        geo.applyMatrix4(rotMat);
      }
      geo.translate(part.pos.x, part.pos.y, part.pos.z);
      g.geos.push(geo);
    }

    for (const g of groups.values()) {
      if (g.geos.length === 0) continue;
      const merged = mergeGeometries(g.geos);
      // Source geometries are consumed by mergeGeometries — dispose leftovers.
      for (const geo of g.geos) geo.dispose();
      if (!merged) continue;
      const mesh = new THREE.Mesh(merged, g.mat);
      mesh.castShadow = true;
      mesh.receiveShadow = true;
      // Статичные merged-меши не двигаются: отключаем пересчёт матрицы, чтобы
      // updateMatrixWorld не обходил их каждый кадр (сотни объектов на большой
      // карте — заметный CPU-налог).
      mesh.matrixAutoUpdate = false;
      mesh.updateMatrix();
      this.batchGroup.add(mesh);
      this.batchMeshes.push(mesh);
    }
    // Мир изменился — теневую карту нужно перерисовать один раз.
    this.markShadowDirty();
  }

  // =========== SHADOWS (following frustum, on-demand updates) ===========
  /** Пометить теневую карту как устаревшую: она будет перерисована на
   *  следующем кадре. Геометрия мира/свет/построенная часть меняются редко,
   *  поэтому это единственный путь, которым статичный мир трогает теневой
   *  проход. */
  private markShadowDirty(): void {
    this.shadowDirty = true;
  }

  /** Полуразмер ортографической теневой камеры по уровню качества.
   *  Камера едет за игроком, поэтому даже небольшой бокс накрывает всё, что
   *  игрок видит рядом, — и именно маленький бокс делает теневой проход
   *  настолько дешёвым, что его можно рисовать КАЖДЫЙ кадр (гладкая тень). */
  private shadowRadius(): number {
    if (this.qualityLevel <= 4) return 40;
    if (this.qualityLevel <= 7) return 60;
    return 80;
  }

  /** Перенастроить ортографическую рамку теневой камеры под текущий уровень
   *  качества (радиус области и глубина вдоль луча света). */
  private configureShadowCamera(): void {
    const sun = this.sun;
    if (!sun) return;
    const cam = sun.shadow.camera as THREE.OrthographicCamera;
    const r = this.shadowRadius();
    cam.left = -r;
    cam.right = r;
    cam.top = r;
    cam.bottom = -r;
    cam.near = 1;
    cam.far = RobloxEngine.SUN_DISTANCE * 2;
    cam.updateProjectionMatrix();
  }

  /**
   * Поставить солнце относительно игрока: теневая камера едет за аватаром, а
   * не висит над центром карты. Так маленькая карта теней закрывает именно то,
   * на что игрок смотрит, — и её хватает рисовать каждый кадр.
   *
   * Позиция цели округляется до текселя карты: без этого карта «плывёт» и тень
   * дрожит при каждом сдвиге на доли юнита.
   *
   * @returns true, если цель сдвинулась (значит, карту нужно перерисовать).
   */
  private updateSunFollow(): boolean {
    const sun = this.sun;
    if (!sun) return false;
    const radius = this.shadowRadius();
    const texel = (radius * 2) / Math.max(1, this.shadowMapSize);
    const tx = Math.round(this.pos.x / texel) * texel;
    const ty = Math.round(this.pos.y / texel) * texel;
    const tz = Math.round(this.pos.z / texel) * texel;
    if (tx === this.sunTarget.x && ty === this.sunTarget.y && tz === this.sunTarget.z) {
      return false;
    }
    this.sunTarget.set(tx, ty, tz);
    sun.target.position.set(tx, ty, tz);
    sun.target.updateMatrixWorld();
    sun.position.set(tx, ty, tz).addScaledVector(RobloxEngine.SUN_DIR, RobloxEngine.SUN_DISTANCE);
    return true;
  }

  /**
   * Теневая карта рисуется по требованию, а не каждый кадр.
   *
   * `renderer.shadowMap.autoUpdate = false` снимает главную ФИКСИРОВАННУЮ
   * стоимость кадра: без него весь мир рендерится второй раз из позиции
   * солнца. Обновляем карту ровно тогда, когда это ВИДНО:
   *   • игрок сдвинулся дальше текселя (ходьба, прыжок, телепорт, респавн) —
   *     КАЖДЫЙ такой кадр, без троттлинга. Именно 12-герцовый троттлинг и был
   *     причиной «заедающей» тени, которая дёргалась вслед за аватаром;
   *   • движется удалённый игрок;
   *   • мир изменился (загрузка/постройка части).
   * В покое и без изменений карта не перерисовывается вовсе — экономия
   * сохраняется, а плавность больше не страдает.
   */
  private refreshShadowMap(): void {
    if (!this.shadowsActive) return;
    // Свет ставим ДО решения о перерисовке: иначе карта окажется снятой из
    // старой позиции и на один кадр «отскочит».
    const moved = this.updateSunFollow();
    if (!moved && !this.shadowCastersMoved && !this.shadowDirty) return;
    this.renderer.shadowMap.needsUpdate = true;
    this.shadowDirty = false;
  }

  // =========== INPUT (Roblox-style) ===========
  // Camera rotates ONLY while right mouse is held (no pointer lock).
  // WASD always moves the character. Space always jumps.

  private onContextMenu = (e: MouseEvent) => e.preventDefault();

  private attach() {
    const el = this.renderer.domElement;
    el.addEventListener("mousedown", this.onMouseDown);
    el.addEventListener("contextmenu", this.onContextMenu);
    document.addEventListener("mouseup", this.onMouseUp);
    document.addEventListener("mousemove", this.onMouseMove);
    document.addEventListener("pointerlockchange", this.onPointerLockChange);
    document.addEventListener("keydown", this.onKeyDown);
    document.addEventListener("keyup", this.onKeyUp);
    document.addEventListener("blur", this.onBlur);
    el.addEventListener("wheel", this.onWheel, { passive: true });
    window.addEventListener("resize", this.onResize);
  }

  private onResize = () => {
    const w = this.container.clientWidth, h = this.container.clientHeight;
    this.renderer.setSize(w, h);
    this.camera.aspect = w / h;
    this.camera.updateProjectionMatrix();
  };

  private onKeyDown = (e: KeyboardEvent) => {
    // "Стрелки" scheme: WASD must not register at all (Настройки → Управление).
    if (this.controlScheme === "arrows" && RobloxEngine.WASD_KEYS.has(e.code)) return;
    this.keys.add(e.code);
    if (e.code === "KeyB") this.toggleBuild();
    if (e.code === "KeyR") this.respawn(false);
    // Jump input buffer: remember the press even when airborne so it fires the
    // instant the feet touch ground (modern Roblox obbies forgive this).
    if (e.code === "Space") {
      this.jumpBuffer = RobloxEngine.JUMP_BUFFER;
      e.preventDefault();
    }
  };
  private onKeyUp = (e: KeyboardEvent) => this.keys.delete(e.code);

  /** Window focus loss (Alt-Tab etc.) must not leave keys "stuck" — otherwise
   *  the character keeps walking in the background. Roblox clears input on
   *  blur too. */
  private onBlur = () => {
    this.keys.clear();
    this.touchMovement.set(0, 0);
    this.rightDown = false;
    this.releasePointerLock();
  };

  private onPointerLockChange = () => {
    if (document.pointerLockElement !== this.renderer.domElement && this.cameraMode !== "first") {
      this.rightDown = false;
    }
  };

  private requestPointerLock() {
    if (this.paused || document.pointerLockElement === this.renderer.domElement) return;
    try {
      void Promise.resolve(this.renderer.domElement.requestPointerLock()).catch((error: unknown) => {
        console.warn("Pointer lock unavailable; click the game view to capture the mouse.", error);
      });
    } catch (error) {
      console.warn("Pointer lock unavailable; click the game view to capture the mouse.", error);
    }
  }

  releasePointerLock() {
    if (document.pointerLockElement === this.renderer.domElement) {
      document.exitPointerLock();
    }
  }


  private onMouseDown = (e: MouseEvent) => {
    if (this.cameraMode === "first") this.requestPointerLock();
    if (e.button === 2) {
      this.rightDown = true;
    }
    // Left button: place a build part, or — in the "Мышь" scheme — walk there.
    if (e.button === 0) {
      if (this.build.active) this.placeBuildPart();
      else if (this.controlScheme === "mouse") this.setMoveTargetFromPointer();
    }
  };

  private onMouseUp = (e: MouseEvent) => {
    if (e.button === 2) {
      this.rightDown = false;
      if (this.cameraMode !== "first") this.releasePointerLock();
    }
  };

  // Smoothed camera yaw/pitch (raw input goes into target, actual values lerp toward them).
  camYawTarget = 0;
  camPitchTarget = RobloxEngine.PITCH_DEFAULT;
  /** Smoothed camera FOV (base 65, widens up to +8 while sprinting). */
  private camFov = 65;

  /** Ограничить наклон взгляда. Пределы ОДНИ на все режимы: отдельный диапазон
   *  для первого лица заставлял бы камеру дёрнуться, когда игрок на упоре
   *  входит в него или выходит обратно. */
  private clampPitch(value: number): number {
    return Math.max(RobloxEngine.PITCH_MIN, Math.min(RobloxEngine.PITCH_MAX, value));
  }

  private onMouseMove = (e: MouseEvent) => {
    // The "Мышь" control scheme steers by cursor position, so the NDC pointer
    // must be tracked on EVERY move — not only while the right button is held.
    const pointerLocked = document.pointerLockElement === this.renderer.domElement;
    if ((this.controlScheme === "mouse" || this.rightDown) && !pointerLocked) {
      const rect = this.renderer.domElement.getBoundingClientRect();
      if (rect.width > 0 && rect.height > 0) {
        this.pointerNdc.set(
          ((e.clientX - rect.left) / rect.width) * 2 - 1,
          -((e.clientY - rect.top) / rect.height) * 2 + 1
        );
      }
    }
    if (!this.rightDown && !(pointerLocked && this.cameraMode === "first")) return;
    if (this.paused) return;
    // Softer Roblox-like sensitivity. Lower = smoother long sweeps.
    const s = this.cameraSensitivity;
    this.camYawTarget -= e.movementX * s;
    // Мышь вверх (movementY < 0) увеличивает наклон → взгляд поднимается. Так
    // в ОБОИХ режимах: и в третьем лице, и в первом. Раньше третье лицо трак-
    // товало тот же наклон наоборот (камера выше → взгляд вниз), из-за чего
    // после входа в первое лицо мышь работала «наоборот».
    this.camPitchTarget = this.clampPitch(this.camPitchTarget - e.movementY * s);
  };

  /** Ray-cast the cursor into the world and remember the spot to walk to
   *  ("Мышь" control scheme). Clears the target when the ray hits nothing. */
  private setMoveTargetFromPointer() {
    this.raycaster.setFromCamera(this.pointerNdc, this.camera);
    const hit = this.raycastWorldAabb(this.raycaster.ray.origin, this.raycaster.ray.direction, 400);
    this.moveTarget = hit ? hit.point.clone() : null;
  }

  /** Колесо мыши: дистанция бума. Докрутив её до нуля, игрок оказывается в
   *  первом лице, обратное вращение возвращает третье — как в Roblox, где
   *  первого лица как отдельного режима нет.
   *
   *  Раньше колесо упиралось в 3 юнита, а режим переключался скачком; выйти из
   *  первого лица можно было только через «Настройки → Режим камеры». Теперь
   *  это ОДНА непрерывная величина: бум сам доезжает до глаза, поэтому вход и
   *  выход бесшовны, а не «переключаются». */
  private onWheel = (e: WheelEvent) => {
    // При открытом Esc-меню колесо не должно молча менять режим за панелью.
    if (this.paused) return;
    const step = Math.sign(e.deltaY); // +1 — отъехать, -1 — приблизиться
    if (step === 0) return;

    if (this.cameraMode === "first") {
      // Единственный способ выйти из первого лица колесом — крутануть назад.
      // Возвращаемся в прежний режим и сразу отъезжаем: камера выходит из
      // головы тем же движением колеса, без отдельного «щелчка».
      if (step > 0) {
        this.setCameraMode(this.previousCameraMode);
        this.zoomBoom(step);
      }
      return;
    }

    this.zoomBoom(step);
    // Бум докрутили до самого глаза — это и есть первое лицо.
    if (this.camDist <= RobloxEngine.FIRST_PERSON_DIST) this.setCameraMode("first");
  };

  /** Сдвинуть бум на `step` щелчков колеса. Дистанция живёт в [0, CAM_DIST_MAX];
   *  ноль — камера ровно в глазу игрока.
   *
   *  Шаг пропорционален текущей длине бума (Roblox-зум): вдали одно деление
   *  проходит несколько юнитов, у персонажа — доли юнита. Именно поэтому
   *  гашение у лица идёт мягко, а не одним прыжком. */
  private zoomBoom(step: number): void {
    const magnitude = Math.max(
      RobloxEngine.CAM_ZOOM_MIN_STEP,
      this.camDist * RobloxEngine.CAM_ZOOM_FRACTION,
    );
    const next = this.camDist + step * magnitude;
    this.camDist = Math.max(RobloxEngine.CAM_DIST_MIN, Math.min(RobloxEngine.CAM_DIST_MAX, next));
  }

  // =========== BUILD ===========
  toggleBuild() { this.build.active = !this.build.active; this.ghostMesh.visible = this.build.active; }
  setBuildColor(c: number) { this.build.color = c; }
  setBuildMaterial(m: PartMaterial) { this.build.material = m; }

  private updateGhost() {
    if (!this.build.active) return;
    this.raycaster.setFromCamera(this.cameraCenter, this.camera);
    const origin = this.raycaster.ray.origin;
    const dir = this.raycaster.ray.direction;
    const hit = this.raycastWorldAabb(origin, dir, 500);
    if (hit && hit.face) {
      const p = hit.point.clone().addScaledVector(hit.face.normal, 0.5);
      const snap = (v: number, g: number) => Math.round(v / g) * g;
      this.ghostMesh.position.set(snap(p.x, 1), snap(p.y, 0.5) + this.buildSize.y / 2, snap(p.z, 1));
      this.ghostMesh.scale.copy(this.buildSize);
      (this.ghostMesh.material as THREE.MeshStandardMaterial).color.set(this.build.color);
      this.ghostMesh.visible = true;
    } else {
      this.ghostMesh.visible = false;
    }
  }

  private placeBuildPart() {
    if (!this.ghostMesh.visible) return;
    const part: Part = {
      id: Date.now() + Math.floor(Math.random() * 1000),
      pos: this.ghostMesh.position.clone(),
      size: this.buildSize.clone(),
      color: this.build.color,
      material: this.build.material,
      shape: "block", collidable: this.build.material !== "water", anchored: true, kind: "user",
    };
    this.parts.push(part);
    if (part.material === "water") this.waterParts.push(part);
    const hx = part.size.x / 2, hy = part.size.y / 2, hz = part.size.z / 2;
    this.aabbs.push({
      minX: part.pos.x - hx, minY: part.pos.y - hy, minZ: part.pos.z - hz,
      maxX: part.pos.x + hx, maxY: part.pos.y + hy, maxZ: part.pos.z + hz,
    });
    this.spatialGrid.add(this.parts.length - 1, this.aabbs[this.aabbs.length - 1]);
    // Player-built parts render individually (they could be removed/re-coloured
    // at runtime; merging them would force a full batch rebuild each time).
    this.meshRefs.push(null);
    const geo = shapeGeometry(part.shape, part.size, part.terrainData);
    const mat = this.materialFor(part);
    const mesh = new THREE.Mesh(geo, mat);
    mesh.position.copy(part.pos);
    mesh.castShadow = part.material !== "water";
    mesh.receiveShadow = part.material !== "water";
    if (part.material === "water") mesh.renderOrder = 1;
    part.mesh = mesh;
    this.meshRefs[this.parts.length - 1] = mesh;
    this.buildGroup.add(mesh);
    this.markShadowDirty();
  }

  // =========== GAMEPLAY ===========
  respawn(death: boolean) {
    if (death) { this.deaths++; this.cb.onDeath(); this.sfx.death(); }
    const cp = this.world.checkpoints[this.stage] ?? this.world.spawnPos;
    this.pos.copy(cp);
    this.vel.set(0, 0, 0);
    this.grounded = false;
    // A death/respawn must not inherit a buffered jump or coyote window.
    this.coyoteTime = 0;
    this.jumpBuffer = 0;
  }

  fullReset() {
    this.stage = 0; this.coins = 0; this.collectedCoins.clear();
    this.deaths = 0; this.won = false;
    for (const mesh of this.coinMeshes) mesh.visible = true;
    this.pos.copy(this.world.spawnPos);
    this.vel.set(0, 0, 0);
    this.coyoteTime = 0;
    this.jumpBuffer = 0;
  }

  // =========== GAME LOOP ===========
  private _raf = 0;
  start() {
    this.lastFrameTime = performance.now();
    const tick = () => {
      this.update();
      this.renderer.render(this.scene, this.camera);
      this._raf = requestAnimationFrame(tick);
    };
    this._raf = requestAnimationFrame(tick);
  }

  dispose() {
    this.disposed = true;
    cancelAnimationFrame(this._raf);
    const el = this.renderer.domElement;
    el.removeEventListener("mousedown", this.onMouseDown);
    el.removeEventListener("contextmenu", this.onContextMenu);
    el.removeEventListener("wheel", this.onWheel);
    document.removeEventListener("mouseup", this.onMouseUp);
    document.removeEventListener("mousemove", this.onMouseMove);
    document.removeEventListener("pointerlockchange", this.onPointerLockChange);
    document.removeEventListener("keydown", this.onKeyDown);
    document.removeEventListener("keyup", this.onKeyUp);
    document.removeEventListener("blur", this.onBlur);
    window.removeEventListener("resize", this.onResize);

    // Полное освобождение GPU-ресурсов: меши мира, аватар, ghost, облака.
    // Геометрии и материалы защищены сетами — облака и face-текстуры шалятся
    // между множеством мешей, поэтому каждый ресурс диспозится ровно один раз.
    const freed = new Set<THREE.BufferGeometry>();
    const freedMats = new Set<THREE.Material>();
    const release = (obj: THREE.Object3D) => {
      obj.traverse((child) => {
        const mesh = child as THREE.Mesh;
        if (!mesh.geometry) return;
        if (!freed.has(mesh.geometry)) {
          freed.add(mesh.geometry);
          mesh.geometry.dispose();
        }
        const mats = Array.isArray(mesh.material) ? mesh.material : [mesh.material];
        for (const m of mats) {
          if (!(m instanceof THREE.Material) || freedMats.has(m)) continue;
          freedMats.add(m);
          m.dispose();
          // CanvasTexture on the avatar face must be released too.
          const map = (m as THREE.MeshStandardMaterial).map;
          if (map) map.dispose();
        }
      });
    };
    // Cancel a pending imported-model apply before releasing the avatar tree.
    this.avatarItemsApplyCancel?.();
    this.avatarItemsApplyCancel = null;

    release(this.partGroup);
    release(this.batchGroup);
    release(this.buildGroup);
    release(this.avatar.group);
    release(this.ghostMesh);
    if (this.waterMesh) release(this.waterMesh);
    if (this.particleEffects) {
      this.particleEffects.dispose();
      this.particleEffects = null;
    }
    for (const cloud of this.cloudMeshes) release(cloud);
    this.batchMeshes = [];
    this.coinMeshes = [];
    this.coinBaseYs = [];
    this.coinIds = [];
    // Imported-model bookkeeping — the geometry/materials themselves were
    // already released above through partGroup.
    this.modelHolders = [];
    this.modelTemplates.clear();
    this.modelWaiting.clear();
    this.modelLoading.clear();
    this.modelFailed.clear();

    // Release shared material/texture caches — these were deliberately never
    // disposed per-mesh in release() above (one part must not kill the texture
    // of every other part sharing the same URL). At full engine teardown we
    // own them all, so dispose them here.
    for (const mat of this.materialCache.values()) mat.dispose();
    this.materialCache.clear();
    this.waterMaterials.clear();
    for (const tex of this.colorTextureCache.values()) tex.dispose();
    this.colorTextureCache.clear();
    for (const tex of this.dataTextureCache.values()) tex.dispose();
    this.dataTextureCache.clear();

    this.remotePlayers.dispose();
    this.sfx.dispose();
    this.skyboxTexture?.dispose();
    this.skyboxTexture = null;
    this.atmosphereSkyTexture?.dispose();
    this.atmosphereSkyTexture = null;
    this.renderer.dispose();
    if (el.parentElement === this.container) this.container.removeChild(el);
  }

  private update() {
    const now = performance.now();
    // Настоящее время кадра — нужно и для физики (обрезанное ниже), и для
    // авто-подбора качества (где обрезать нельзя: на просевших кадрах окно
    // усреднения вышло бы короче реального, и FPS казался бы выше).
    // Потолок поднят с 33 мс до 50 мс: раньше на машине, не тянувшей 30 FPS,
    // мир «замедлялся» — игрок шёл медленнее, чем нажимал, что читалось как
    // лаг управления.
    const rawDt = Math.max(0, (now - this.lastFrameTime) / 1000);
    let dt = Math.min(0.05, rawDt);
    this.lastFrameTime = now;
    if (dt < 0) dt = 0;

    // Menu/overlay open → freeze gameplay, but keep rendering the dimmed world.
    if (this.paused) {
      // Keys pressed before the pause must not "stick" — after closing the
      // menu the character has to stand still until the player presses again.
      this.keys.clear();
      // A buffered jump press from before the pause must not fire the moment
      // the menu closes (the player wasn't holding Space, the world doesn't
      // move while paused — only a brand-new press after resume may jump).
      this.jumpBuffer = 0;
      this.coyoteTime = 0;
      return;
    }

    this.elapsed += dt;

    this.fpsAcc += rawDt; this.fpsFrames++;
    if (this.fpsAcc >= 0.5) { this.fpsValue = this.fpsFrames / this.fpsAcc; this.fpsAcc = 0; this.fpsFrames = 0; }

    // Авто-режим качества. Контроллер кормим РЕАЛЬНЫМ временем кадра (rawDt):
    // обрезанный dt на просевших кадрах занизил бы окно усреднения и FPS
    // показался бы выше настоящего, то есть авто поднимало бы качество там,
    // где игра и так еле идёт.
    this.updateAutoQuality(rawDt);

    this.physics(dt);
    this.checkZones();
    this.updateCamera(dt);
    if (this.build.active) this.updateGhost();
    this.animateParts(dt);
    this.particleEffects?.update(dt);

    // Run user-installed import updaters (Lua NPC, 1C ledger, etc.)
    const userUpd = (this as any).__userUpdaters as Array<(dt: number) => void> | undefined;
    if (userUpd) for (const fn of userUpd) fn(dt);

    // Remote players (multiplayer) — ДО расчёта теней: их ходьба тоже меняет
    // теневую карту, и признак «что-то движется» должен быть посчитан по
    // этому кадру, а не по прошлому.
    this.remotePlayers.step(dt);

    // Avatar visual
    const feetY = this.pos.y - this.playerHeight / 2;
    this.avatar.group.position.set(this.pos.x, feetY + 1.05, this.pos.z);
    this.avatar.group.rotation.y = this.facing;
    const speed = Math.hypot(this.vel.x, this.vel.z);
    this.avatar.animate(speed / 16, dt, this.grounded);

    // Двигались ли в этом кадре удалённые игроки/аватар? Их тень тоже нужно
    // перерисовать (см. refreshShadowMap). Позицию САМОГО игрока отдельно
    // отслеживать не надо: её ловит updateSunFollow, а вместе с ней — и
    // телепорт, и респавн, и обычная ходьба.
    this.shadowCastersMoved = speed > 0.05 || this.remotePlayers.moved;

    // Теневая карта: в покое статичный мир не платит за теневой проход вообще.
    this.refreshShadowMap();

    // Stats
    this.statsAcc += dt;
    if (this.statsAcc >= 0.12) {
      this.statsAcc = 0;
      this.cb.onStats({
        fps: Math.round(this.fpsValue),
        // Authored parts only: the synthetic colliders of decomposed models are
        // gameplay geometry, not something the player placed.
        parts: this.parts.length - this.collisionPartCount,
        stage: this.stage,
        totalStages: this.world.totalStages,
        coins: this.coins,
        totalCoins: this.world.totalCoins,
        deaths: this.deaths,
        time: this.elapsed,
        position: { x: this.pos.x, y: this.pos.y, z: this.pos.z },
        won: this.won,
      });
    }
  }

  // =========== PHYSICS (authentic Roblox Humanoid values) ===========
  // Source: Roblox API docs + DevForum.
  //   WalkSpeed   = 16  studs/sec  (instant on ground)
  //   JumpPower   = 50  studs/sec  (set as initial Y velocity)
  //   Gravity     = 196.2 studs/sec²
  //   JumpHeight  = JumpPower² / (2·Gravity) ≈ 6.37 studs
  //   On ground: velocity is OVERWRITTEN (not accelerated) — instant turning
  //   In air: very limited control (Roblox keeps your air velocity nearly fixed)

  private physics(dt: number) {
    // Proportional physical constants scaled down to match Three.js body heights (2.4 units tall).
    // Adjusted slightly to feel more floaty, elegant, and "soft" during obby jumps.
    // Base values, then apply optional multipliers set by imported modules (e.g. 1C shop perks).
    const wMul = (this as any).__walkSpeedMult ?? 1;
    const jMul = (this as any).__jumpMult ?? 1;
    const gMul = (this as any).__gravMult ?? 1;
    // Sprint: hold Shift for a Roblox-like speed boost (works on ground, ice
    // and air steering alike).
    const sprinting = this.keys.has("ShiftLeft") || this.keys.has("ShiftRight");
    const WALK_SPEED = 7.5 * wMul * (sprinting ? RobloxEngine.SPRINT_MULT : 1);
    const JUMP_POWER = 21.0 * jMul;
    const GRAVITY = 76.0 * gMul;

    // --- Input direction ---
    let ix = 0, iz = 0;
    if (this.keys.has("KeyW") || this.keys.has("ArrowUp"))    iz -= 1;
    if (this.keys.has("KeyS") || this.keys.has("ArrowDown"))  iz += 1;
    if (this.keys.has("KeyA") || this.keys.has("ArrowLeft"))  ix -= 1;
    if (this.keys.has("KeyD") || this.keys.has("ArrowRight")) ix += 1;
    ix += this.touchMovement.x;
    iz += this.touchMovement.y;
    const inputLength = Math.hypot(ix, iz);
    if (inputLength > 1) {
      ix /= inputLength;
      iz /= inputLength;
    }

    // "Мышь" scheme: no WASD — walk toward the last clicked spot instead of
    // reading movement keys. Any manual key press cancels the auto-walk so the
    // two input styles never fight over the same frame.
    if (this.controlScheme === "mouse" && this.moveTarget) {
      if (ix !== 0 || iz !== 0) {
        this.moveTarget = null;
      } else {
        const dx = this.moveTarget.x - this.pos.x;
        const dz = this.moveTarget.z - this.pos.z;
        const dist = Math.hypot(dx, dz);
        if (dist < 1.2) {
          this.moveTarget = null;
        } else {
          // The direction is already in WORLD space; invert the camera-relative
          // transform below so it survives being rotated by camYaw unchanged.
          const sinY = Math.sin(this.camYaw);
          const cosY = Math.cos(this.camYaw);
          const worldX = dx / dist;
          const worldZ = dz / dist;
          ix = -worldX * cosY + worldZ * sinY;
          iz = -worldX * sinY - worldZ * cosY;
        }
      }
    }

    const moving = ix !== 0 || iz !== 0;
    let wx = 0, wz = 0;

    if (moving) {
      const len = Math.hypot(ix, iz);
      ix /= len; iz /= len;

      // Camera-relative movement, в ТОЙ ЖЕ системе, куда смотрит камера:
      // camDir — направление взгляда, поэтому W (iz=-1) идёт вдоль него, а
      // D (ix=+1) — вдоль экранного «вправо» (f × up). Раньше базис был взят от
      // бума (то есть от -camDir), и в первом лице персонаж шёл назад.
      const sinY = Math.sin(this.camYaw);
      const cosY = Math.cos(this.camYaw);
      wx = -ix * cosY - iz * sinY;
      wz = ix * sinY - iz * cosY;
    }

    // Grounded surface feel: ice is frictionless — velocity keeps sliding.
    const onIce = this.grounded && this.groundPart?.material === "ice";

    if (this.grounded) {
      // Ice: slow acceleration toward the input direction + weak friction,
      // so the player slides (Roblox IceMaterial feel).
      if (onIce) {
        const iceAccel = 1 - Math.pow(0.0001, dt / 0.5);   // sluggish accel
        const iceFriction = 1 - Math.pow(0.0001, dt / 0.8); // little friction
        this.vel.x += (wx * WALK_SPEED - this.vel.x) * iceAccel;
        this.vel.z += (wz * WALK_SPEED - this.vel.z) * iceAccel;
        this.vel.x -= this.vel.x * iceFriction;
        this.vel.z -= this.vel.z * iceFriction;
      } else if (moving) {
        // Как в Roblox: на земле горизонтальная скорость ПЕРЕЗАПИСЫВАЕТСЯ, а не
        // разгоняется. Прежнее сглаживание с полураспадом 45 мс добавляло
        // заметную задержку между нажатием и началом движения — именно она
        // читалась как «персонаж ходит с опозданием». Аватар обязан отзываться
        // на клавишу в тот же кадр.
        this.vel.x = wx * WALK_SPEED;
        this.vel.z = wz * WALK_SPEED;
      } else {
        // Клавиши отпущены: тормозим быстро (полураспад 60 мс), но не рывком —
        // мгновенный ноль дёргал бы анимацию ходьбы в стоп-кадр.
        const stopT = 1 - Math.pow(0.0001, dt / 0.06);
        this.vel.x -= this.vel.x * stopT;
        this.vel.z -= this.vel.z * stopT;
        if (Math.abs(this.vel.x) < 0.01) this.vel.x = 0;
        if (Math.abs(this.vel.z) < 0.01) this.vel.z = 0;
      }
    } else if (moving) {
      // В воздухе управление мягче, чем на земле, но тоже отзывчивое:
      // полураспад 70 мс (было 120) — микро-доводки в прыжке больше не
      // «догоняют» игрока с задержкой.
      const targetX = wx * WALK_SPEED;
      const targetZ = wz * WALK_SPEED;
      const airT = 1 - Math.pow(0.0001, dt / 0.07);
      this.vel.x += (targetX - this.vel.x) * airT;
      this.vel.z += (targetZ - this.vel.z) * airT;
    } else {
      // Smooth deceleration mid-air if keys are released (helps land precisely on thin pillars).
      const airDecelT = 1 - Math.pow(0.0001, dt / 0.28);
      this.vel.x -= this.vel.x * airDecelT;
      this.vel.z -= this.vel.z * airDecelT;
    }

    // --- AutoRotate: в первом лице тело смотрит туда же, куда и камера.
    // В третьем лице сохраняем поворот по фактическому направлению движения.
    if (this.cameraMode === "first") {
      this.facing = alignYaw(this.facing, this.camYaw, dt, 12);
    } else if (moving) {
      const targetAngle = Math.atan2(wx, wz);
      this.facing = alignYaw(this.facing, targetAngle, dt, 9.5);
    }

    // --- Jump (coyote time + buffering) ---
    // Buffered press: Space pressed slightly BEFORE landing fires the jump the
    // instant the feet touch ground — the "1-frame-late" jump is forgiven
    // (standard in modern Roblox obbies).
    const bufferedJump = this.jumpBuffer > 0;
    // Coyote jump: after walking off a ledge the player can still jump for
    // COYOTE_TIME seconds. Like Roblox, we don't punish a 2-frame edge slip.
    const canJump = this.grounded || this.coyoteTime > 0;
    if (bufferedJump && canJump) {
      this.vel.y = JUMP_POWER;
      this.grounded = false;
      this.coyoteTime = 0;
      this.jumpBuffer = 0;
    } else if (this.keys.has("Space") && this.grounded) {
      // Held Space on the ground — instant jump (classic behaviour kept).
      this.vel.y = JUMP_POWER;
      this.grounded = false;
      this.coyoteTime = 0;
      this.jumpBuffer = 0;
    }

    // --- Gravity ---
    this.vel.y -= GRAVITY * dt;
    if (this.vel.y < -150) this.vel.y = -150;

    // --- Integrate with collision ---
    this.grounded = false;

    // Free the player if a previous frame left them embedded in a solid: a
    // spawn placed inside geometry, a model collider that arrived a frame late,
    // or a landing clipped into a step edge. Without this the player reads
    // EVERY direction as a wall and freezes inside the part for good.
    this.depenetrate();

    // Sub-step Y to prevent tunneling at high fall speeds.
    const yMove = this.vel.y * dt;
    const ySteps = Math.max(1, Math.ceil(Math.abs(yMove) / 0.35));
    const yStep = yMove / ySteps;

    this.moveAxis(0, this.vel.x * dt);
    this.moveAxis(2, this.vel.z * dt);
    for (let i = 0; i < ySteps; i++) {
      this.moveAxis(1, yStep);
      if (this.grounded) break;
    }

    const waterSurface = this.waterSurfaceAtPlayer();
    if (waterSurface !== null) {
      const feetY = this.pos.y - this.playerHeight / 2;
      const immersion = THREE.MathUtils.clamp(
        (waterSurface - feetY) / (this.playerHeight * 0.3),
        0,
        1,
      );
      this.vel.x *= Math.exp(-1.6 * dt);
      this.vel.z *= Math.exp(-1.6 * dt);
      this.vel.y += GRAVITY * immersion * dt;
      this.vel.y *= Math.exp(-2.2 * dt);
      this.vel.y = Math.max(this.vel.y, -2.5);
      if (this.keys.has("Space") && immersion > 0) {
        this.vel.y = Math.max(this.vel.y, JUMP_POWER * 0.45);
      }
    }

    // --- Coyote/buffer timers (after the collision pass so the values below
    // reflect this frame's landing state) ---
    if (this.grounded) {
      // Standing on something → full coyote window re-arms.
      this.coyoteTime = RobloxEngine.COYOTE_TIME;
    } else {
      // In the air → coyote window counts down; jump buffer remembers the last
      // Space press for JUMP_BUFFER seconds before expiring.
      this.coyoteTime = Math.max(0, this.coyoteTime - dt);
    }
    this.jumpBuffer = Math.max(0, this.jumpBuffer - dt);

    // Void death
    const voidLevel = this.settings.voidLevel ?? -30;
    if (this.pos.y < voidLevel) this.respawn(true);
  }

  /**
   * Height of a part's walkable surface at a world (x, z). For wedge parts the
   * surface follows the slope (low at -X, high at +X); everything else uses the
   * flat AABB top.
   */
  private surfaceHeightAt(part: Part, x: number, z: number): number {
    if (part.shape === "terrain") return terrainSurfaceHeightAt(part, x, z) ?? -Infinity;
    if (part.shape === "wedge") {
      const hw = part.size.x / 2;
      const t = Math.max(0, Math.min(1, (x - (part.pos.x - hw)) / part.size.x));
      return part.pos.y - part.size.y / 2 + t * part.size.y;
    }
    return part.pos.y + part.size.y / 2;
  }

  private waterSurfaceAtPlayer(): number | null {
    const halfHeight = this.playerHeight / 2;
    const feetY = this.pos.y - halfHeight;
    let surface: number | null = null;
    const worldWaterLevel = this.settings.waterLevel ?? -100;
    if (worldWaterLevel > -50 && feetY < worldWaterLevel) surface = worldWaterLevel;

    for (const part of this.waterParts) {
      const minX = part.pos.x - part.size.x / 2;
      const maxX = part.pos.x + part.size.x / 2;
      const minY = part.pos.y - part.size.y / 2;
      const maxY = part.pos.y + part.size.y / 2;
      const minZ = part.pos.z - part.size.z / 2;
      const maxZ = part.pos.z + part.size.z / 2;
      if (
        this.pos.x + this.playerRadius <= minX ||
        this.pos.x - this.playerRadius >= maxX ||
        this.pos.z + this.playerRadius <= minZ ||
        this.pos.z - this.playerRadius >= maxZ ||
        this.pos.y + halfHeight <= minY ||
        feetY >= maxY
      ) continue;
      surface = Math.max(surface ?? -Infinity, maxY);
    }
    return surface;
  }

  /**
   * Distance (in world units) by which the player's feet may dip into the top
   * surface of a part before it starts counting as a wall. Without this, the
   * floating-point rounding of `surface + height/2 - height/2` keeps the feet
   * ~1e-16 *under* the platform, the AABB overlap test fires every frame, and
   * horizontal movement is cancelled — the avatar "freezes" on flat ground.
   */
  private static readonly COLLISION_EPS = 0.001;

  /** Maximum ledge height (world units) a grounded player can climb onto
   *  automatically without jumping — Roblox Humanoid steps up ledges up to
   *  ~0.5 studs. Blocky obby stairs and low curbs rely on this; without it
   *  every 1-unit step is an impassable wall. */
  private static readonly STEP_UP_HEIGHT = 1.0;
  /** How far the player is pushed clear of a solid when depenetrating — a
   *  hair past the overlap, so the push never overshoots into the next part. */
  private static readonly DEPENETRATION_SKIN = 0.002;
  /** Depenetration is iterative: freeing one axis can expose another overlap
   *  (two boxes meeting at a corner). A handful of passes settles a corner. */
  private static readonly DEPENETRATION_PASSES = 4;
  /** A solid whose top sits within this distance of the feet counts as the
   *  ground the player is standing on, not a wall. Also the tolerance the
   *  "am I grounded?" probe uses to gate step-up. */
  private static readonly GROUND_SNAP_TOLERANCE = 0.35;

  /**
   * Push the player out of any solid it currently overlaps, along the shortest
   * separation axis (sideways, or up onto a top — never down).
   *
   * Without it, a player who ever ends up inside a part — a spawn placed in
   * geometry, a model whose decomposed collider arrived a frame late, a landing
   * clipped into a step edge — has EVERY horizontal direction read as a wall
   * and never escapes. Here the offending part is found and the player is slid
   * out the shortest way, so the next frame's motion starts clean.
   */
  private depenetrate() {
    const r = this.playerRadius;
    const hh = this.playerHeight / 2;
    const EPS = RobloxEngine.COLLISION_EPS;
    const SKIN = RobloxEngine.DEPENETRATION_SKIN;

    for (let pass = 0; pass < RobloxEngine.DEPENETRATION_PASSES; pass++) {
      const pMinX = this.pos.x - r, pMaxX = this.pos.x + r;
      const pMinY = this.pos.y - hh, pMaxY = this.pos.y + hh;
      const pMinZ = this.pos.z - r, pMaxZ = this.pos.z + r;

      const cand = this.queryBuf;
      const count = this.spatialGrid.query(pMinX, pMinY, pMinZ, pMaxX, pMaxY, pMaxZ, cand);

      let bestDepth = Infinity;
      let bestAxis = -1;
      for (let k = 0; k < count; k++) {
        const i = cand[k];
        const part = this.parts[i];
        if (!part.collidable) continue;
        const b = this.aabbs[i];
        if (part.shape === "terrain") {
          const penetration = terrainPenetrationDepth(part, this.pos.x, this.pos.z, pMinY);
          if (penetration === null || penetration <= EPS) continue;
          if (penetration < bestDepth) {
            bestDepth = penetration;
            bestAxis = 4;
          }
          continue;
        }
        // Ground at or a hair below the feet is SUPPORT, not something to push
        // out of — otherwise the floor itself would shove the player sideways.
        if (b.maxY <= pMinY + RobloxEngine.GROUND_SNAP_TOLERANCE) continue;

        const overlapX = Math.min(pMaxX, b.maxX) - Math.max(pMinX, b.minX);
        const overlapY = Math.min(pMaxY, b.maxY) - Math.max(pMinY, b.minY);
        const overlapZ = Math.min(pMaxZ, b.maxZ) - Math.max(pMinZ, b.minZ);
        if (overlapX <= EPS || overlapY <= EPS || overlapZ <= EPS) continue;

        // The five ways out, as distances: +x, -x, +z, -z and up onto the top.
        const options: [number, number][] = [
          [b.maxX - pMinX, 0],
          [pMaxX - b.minX, 1],
          [b.maxZ - pMinZ, 2],
          [pMaxZ - b.minZ, 3],
          [b.maxY - pMinY, 4],
        ];
        for (let c = 0; c < options.length; c++) {
          const depth = options[c][0];
          if (depth < bestDepth) {
            bestDepth = depth;
            bestAxis = options[c][1];
          }
        }
      }

      if (bestAxis < 0 || !Number.isFinite(bestDepth)) return;
      const push = bestDepth + SKIN;
      if (bestAxis === 0) this.pos.x += push;
      else if (bestAxis === 1) this.pos.x -= push;
      else if (bestAxis === 2) this.pos.z += push;
      else if (bestAxis === 3) this.pos.z -= push;
      else {
        // Lifted onto an obstacle's top: stop falling so the next vertical
        // pass lands on it instead of fighting the push.
        this.pos.y += push;
        this.vel.y = Math.max(0, this.vel.y);
      }
    }
  }

  /**
   * Is there solid ground directly under the player's feet right now?
   *
   * Gates the step-up (stairs) logic. A player climbing a real staircase is
   * still supported by the tread behind them and may climb the next riser; a
   * player who has just walked off an edge into a gap is NOT supported, so the
   * ledge ahead stays a wall and the gap stays a gap instead of being bridged.
   */
  private isStandingOnGround(): boolean {
    const r = this.playerRadius;
    const hh = this.playerHeight / 2;
    const EPS = RobloxEngine.COLLISION_EPS;
    const feet = this.pos.y - hh;
    const pMinX = this.pos.x - r, pMaxX = this.pos.x + r;
    const pMinZ = this.pos.z - r, pMaxZ = this.pos.z + r;

    const cand = this.queryBuf;
    const count = this.spatialGrid.query(
      pMinX, feet - RobloxEngine.GROUND_SNAP_TOLERANCE, pMinZ,
      pMaxX, this.pos.y + hh, pMaxZ, cand,
    );
    for (let k = 0; k < count; k++) {
      const i = cand[k];
      const part = this.parts[i];
      if (!part.collidable) continue;
      const b = this.aabbs[i];
      if (!(pMaxX > b.minX && pMinX < b.maxX && pMaxZ > b.minZ && pMinZ < b.maxZ)) continue;
      const surf = this.surfaceHeightAt(part, this.pos.x, this.pos.z);
      if (surf <= feet + EPS && surf >= feet - RobloxEngine.GROUND_SNAP_TOLERANCE) return true;
    }
    return false;
  }

  /** Would the player's box at (px, py, pz) intersect an obstacle — anything
   *  whose walkable surface rises above those feet? Guards a step-up so the
   *  head is never pushed into a ceiling. */
  private isBlockedAt(px: number, py: number, pz: number): boolean {
    const r = this.playerRadius;
    const hh = this.playerHeight / 2;
    const EPS = RobloxEngine.COLLISION_EPS;
    const pMinX = px - r, pMaxX = px + r;
    const pMinY = py - hh, pMaxY = py + hh;
    const pMinZ = pz - r, pMaxZ = pz + r;

    const cand = this.queryBuf;
    const count = this.spatialGrid.query(pMinX, pMinY, pMinZ, pMaxX, pMaxY, pMaxZ, cand);
    for (let k = 0; k < count; k++) {
      const i = cand[k];
      const part = this.parts[i];
      if (!part.collidable) continue;
      const b = this.aabbs[i];
      if (!(pMaxX > b.minX && pMinX < b.maxX &&
            pMaxY > b.minY && pMinY < b.maxY &&
            pMaxZ > b.minZ && pMinZ < b.maxZ)) continue;
      if (this.surfaceHeightAt(part, px, pz) > py - hh + EPS) return true;
    }
    return false;
  }

  // axis: 0=x, 1=y, 2=z
  private moveAxis(axis: number, amount: number) {
    if (Math.abs(amount) < 1e-8) return;

    // "Am I actually standing on something?" must be answered BEFORE the
    // candidate query below — the probe shares the query's reusable scratch
    // buffer — and gates step-up: only a supported player may climb a low
    // riser, so an unsupported player meeting a ledge is blocked, not lifted.
    const canStepUp = axis !== 1 && this.isStandingOnGround();

    const r = this.playerRadius;
    const hh = this.playerHeight / 2;
    const EPS = RobloxEngine.COLLISION_EPS;

    // Proposed position
    const px = axis === 0 ? this.pos.x + amount : this.pos.x;
    const py = axis === 1 ? this.pos.y + amount : this.pos.y;
    const pz = axis === 2 ? this.pos.z + amount : this.pos.z;

    // Player AABB after move
    const pMinX = px - r, pMaxX = px + r;
    const pMinY = py - hh, pMaxY = py + hh;
    const pMinZ = pz - r, pMaxZ = pz + r;

    // Candidate parts from the spatial grid (only cells overlapping the player's
    // volume — a handful per frame even in worlds with thousands of parts).
    const cand = this.queryBuf;
    const count = this.spatialGrid.query(pMinX, pMinY, pMinZ, pMaxX, pMaxY, pMaxZ, cand);

    const overlaps = (b: CachedAABB) =>
      pMaxX > b.minX && pMinX < b.maxX &&
      pMaxY > b.minY && pMinY < b.maxY &&
      pMaxZ > b.minZ && pMinZ < b.maxZ;

    // --- Vertical movement ---
    if (axis === 1) {
      if (amount < 0) {
        // Falling: land on the HIGHEST support surface that is actually under
        // the player's feet. Iterate ALL overlaps instead of `break`-ing on the
        // first one: a part whose AABB crosses the torso may be a ceiling or a
        // neighbouring wall, not a floor. Landing on the wrong one teleports
        // the avatar inside another part → it gets stuck.
        const currentFeet = this.pos.y - hh;
        let bestIndex = -1;
        let bestSurface = -Infinity;
        for (let k = 0; k < count; k++) {
          const i = cand[k];
          if (!this.parts[i].collidable || !overlaps(this.aabbs[i])) continue;
          const surf = this.surfaceHeightAt(this.parts[i], px, pz);
          // A real floor is below the feet; a ceiling/overhang is above them.
          const nextFeet = py - hh;
          if (surf <= currentFeet + EPS && surf >= nextFeet - EPS && surf > bestSurface) {
            bestSurface = surf;
            bestIndex = i;
          }
        }
        if (bestIndex >= 0) {
          this.grounded = true;
          // Remember what the feet are resting on (ice detection).
          this.groundPart = this.parts[bestIndex];
          this.pos.y = bestSurface + hh;
          this.vel.y = 0;
          return;
        }
        this.pos.y = py;
        return;
      }

      // Rising (jump): hit a ceiling → cancel upward velocity, don't move.
      for (let k = 0; k < count; k++) {
        const i = cand[k];
        const part = this.parts[i];
        if (!part.collidable || !overlaps(this.aabbs[i])) continue;
        if (part.shape === "terrain" &&
            !terrainBlocksUpwardMotion(part, px, pz, this.pos.y - hh, EPS)) continue;
        this.vel.y = 0;
        return;
      }
      this.pos.y = py;
      return;
    }

    // --- Horizontal movement ---
    const feet = this.pos.y - hh; // feet height before this frame's vertical pass
    // Step-up: Roblox Humanoids automatically climb onto low ledges (up to
    // STEP_UP_HEIGHT) instead of treating them as walls. Roblox stairs and
    // low curbs rely on this; without it each 1-unit step was impassable.
    // We allow it ONLY while grounded so an airborne player heading into a
    // tall wall doesn't get teleported onto its top by a side-step.
    let steppedUp = false;
    let steppedSurface = 0;
    for (let k = 0; k < count; k++) {
      const i = cand[k];
      if (!this.parts[i].collidable || !overlaps(this.aabbs[i])) continue;
      const part = this.parts[i];
      const surf = this.surfaceHeightAt(part, px, pz);

      if (part.shape === "terrain") {
        if (shouldFollowTerrainSurface(canStepUp, this.vel.y) &&
            terrainSlopeAllowsMovement(
              part, this.pos.x, this.pos.z, px, pz, MAX_WALKABLE_TERRAIN_GRADE)) {
          if (surf > feet + EPS && surf > steppedSurface) {
            steppedSurface = surf;
            steppedUp = true;
          }
          continue;
        }
        if (surf > feet + EPS) {
          if (axis === 0) this.vel.x = 0;
          else this.vel.z = 0;
          return;
        }
        continue;
      }

      // Floor/support: the part's surface is at or below the feet (within the
      // epsilon) — walking across it must NOT cancel horizontal velocity.
      if (surf <= feet + EPS) continue;

      // Wedge slope: walk up OR slide down the incline instead of stopping
      // (climbing up goes through here because surf > feet; going downhill the
      // surface drops below the feet and the part is treated as a support, so
      // the next vertical pass settles the avatar onto the slope). The incline
      // is continuous — the surface under the new position is the new height,
      // so ramps stay walkable at any frame rate.
      if (part.shape === "wedge") {
        this.pos.y = surf + hh;
        if (axis === 0) this.pos.x = px;
        else this.pos.z = pz;
        return;
      }

      // Block collision: a ledge is climbable only up to STEP_UP_HEIGHT. Any
      // higher surface is a real wall — cancel this axis (classic behaviour).
      if (surf > feet + RobloxEngine.STEP_UP_HEIGHT || !canStepUp) {
        if (axis === 0) this.vel.x = 0;
        else this.vel.z = 0;
        return;
      }

      // A low ledge: record the highest candidate surface we could step onto;
      // after the loop we lift the avatar only if NO high wall blocked us.
      if (surf > steppedSurface) {
        steppedSurface = surf;
        steppedUp = true;
      }
    }

    if (steppedUp && canStepUp) {
      // Climb the low step (stairs): lift the avatar onto the tread and commit
      // the horizontal move — but only when there is head room above it.
      if (!this.isBlockedAt(px, steppedSurface + hh, pz)) {
        this.pos.y = steppedSurface + hh;
        this.pos.x = px;
        this.pos.z = pz;
        this.grounded = true;
        return;
      }
      // A ceiling sits right above the riser — the ledge is a wall, not a step.
      if (axis === 0) this.vel.x = 0;
      else this.vel.z = 0;
      return;
    }

    // No collision: apply movement.
    if (axis === 0) this.pos.x = px;
    else this.pos.z = pz;
  }

  private checkZones() {
    const r = this.playerRadius;
    const hh = this.playerHeight / 2;
    const M = 0.3; // expansion for triggers
    // Coins use a separate distance check (< 2.5 from the center) and may sit
    // outside the tight trigger box, so query a region expanded by the pickup
    // radius too — keeps the original pickup behaviour bit-for-bit.
    const PICKUP = 2.5;
    const px0 = this.pos.x - r - M - PICKUP, px1 = this.pos.x + r + M + PICKUP;
    const py0 = this.pos.y - hh - M - PICKUP, py1 = this.pos.y + hh + M + PICKUP;
    const pz0 = this.pos.z - r - M - PICKUP, pz1 = this.pos.z + r + M + PICKUP;

    const cand = this.queryBuf;
    const count = this.spatialGrid.query(px0, py0, pz0, px1, py1, pz1, cand);

    for (let k = 0; k < count; k++) {
      const i = cand[k];
      const part = this.parts[i];
      if (part.kind === "coin") {
        const dx = this.pos.x - part.pos.x, dy = this.pos.y - part.pos.y, dz = this.pos.z - part.pos.z;
        if (dx * dx + dy * dy + dz * dz < 2.5 && !this.collectedCoins.has(part.id)) {
          this.collectedCoins.add(part.id);
          this.coins++;
          if (part.mesh) part.mesh.visible = false;
          this.sfx.coin();
          this.cb.onCoin(this.coins);
        }
        continue;
      }

      // Exact trigger test against the tight box (grid cells are coarser).
      const b = this.aabbs[i];
      if (!(px1 - PICKUP > b.minX && px0 + PICKUP < b.maxX &&
            py1 - PICKUP > b.minY && py0 + PICKUP < b.maxY &&
            pz1 - PICKUP > b.minZ && pz0 + PICKUP < b.maxZ)) continue;

      if (part.kind === "kill") { this.respawn(true); return; }
      if (part.kind === "checkpoint") {
        const stg = (part.meta?.stage as number) ?? this.stage;
        if (stg > this.stage) { this.stage = stg; this.sfx.checkpoint(); this.cb.onCheckpoint(stg); }
      }
      if (part.kind === "win" && !this.won) { this.won = true; this.sfx.win(); this.cb.onWin(); }
    }
  }

  private animateParts(dt: number) {
    // Animate ONLY the coin meshes. The old loop scanned every part every
    // frame — O(all world parts) even when only a handful of coins existed.
    // Studio worlds with thousands of static parts no longer pay for this.
    const t = this.elapsed;
    for (const material of this.waterMaterials) {
      const uniform = material.userData.waterTimeUniform as { value: number } | undefined;
      if (uniform) uniform.value = t;
    }
    if (this.waterMesh?.visible) {
      this.waterMesh.position.x = this.pos.x;
      this.waterMesh.position.z = this.pos.z;
    }
    for (let i = 0; i < this.coinMeshes.length; i++) {
      const mesh = this.coinMeshes[i];
      if (!mesh.visible) continue;
      // Spin around the part's own vertical axis — the classic coin turn. The
      // old code rotated around Z, which (combined with the cylinder
      // pre-rotation that is now gone) tipped the coin over instead of
      // turning it, so it never matched the editor either.
      mesh.rotation.y += dt * 2.5;
      mesh.position.y = this.coinBaseYs[i] + Math.sin(t * 2 + this.coinIds[i]) * 0.2;
    }

    // Volumetric cloud drift animation (Roblox style wind).
    // They slowly drift to the right (+X). If they exit the boundary, wrap around.
    const windSpeed = 1.6; // studs per second
    for (const cloud of this.cloudMeshes) {
      cloud.position.x += windSpeed * dt;
      if (cloud.position.x > 220) {
        cloud.position.x = -220;
      }
    }
  }

  // =========== CAMERA (Roblox-style — smooth but not laggy) ===========
  //
  // ОДНА камера на все режимы. `camDir` — единичный вектор ВЗГЛЯДА (куда
  // смотрит игрок), третье лицо ставит камеру позади него (target − dir·dist),
  // первое лицо — в самой точке глаз (dist = 0). Так устроена камера Roblox, и
  // именно поэтому переход 3-е ⇄ 1-е лицо бесшовен: меняется только дистанция,
  // а направление взгляда, чувствительность и отклик мыши остаются прежними.
  private camPosSmooth = new THREE.Vector3();
  private camTargetSmooth = new THREE.Vector3();
  private camInitialized = false;
  // Preallocated vectors for updateCamera (avoids ~4 Vector3 allocations/frame).
  private camTarget = new THREE.Vector3();
  private camDir = new THREE.Vector3();
  /** camDir, развёрнутый назад: направление, в котором от игрока уезжает бум
   *  (и вдоль которого проверяется коллизия камеры). */
  private camBack = new THREE.Vector3();
  private camDesired = new THREE.Vector3();
  /** Точка, в которую смотрит камера (scratch, см. updateCamera). */
  private camLookAt = new THREE.Vector3();
  private cameraCenter = new THREE.Vector2(0, 0);

  private updateCamera(dt: number) {
    // Мышиный обзор почти без сглаживания: полураспад 28 мс — это 1–2 кадра,
    // камера идёт практически один в один с курсором. Прежние 140 мс делали
    // обзор вязким и вдобавок добавляли ощущение задержки персонажу.
    const rotT = 1 - Math.pow(0.0001, dt / 0.028);
    this.camYaw += (this.camYawTarget - this.camYaw) * rotT;
    this.camPitch += (this.camPitchTarget - this.camPitch) * rotT;

    const firstPerson = this.camDist <= RobloxEngine.FIRST_PERSON_DIST;
    // Точка вращения — голова персонажа, а не «середина капсулы + 0.88».
    // Раньше камера первого лица висела ВЫШЕ макушки аватара и игрок смотрел
    // на мир «с потолка»; теперь глаз стоит ровно там, где у персонажа глаза, и
    // первый режим визуально продолжает третий.
    this.camTarget.set(this.pos.x, this.pos.y + RobloxEngine.CAM_EYE_OFFSET, this.pos.z);
    const cp = Math.cos(this.camPitch);
    const sp = Math.sin(this.camPitch);
    const sy = Math.sin(this.camYaw);
    const cy = Math.cos(this.camYaw);
    // camDir — направление ВЗГЛЯДА (единичный вектор): +pitch значит «вверх».
    this.camDir.set(sy * cp, sp, cy * cp);
    // Бум уезжает ровно назад, поэтому и коллизию камеры проверяем вдоль -camDir.
    this.camBack.set(-this.camDir.x, -this.camDir.y, -this.camDir.z);

    // Camera collision — shorten distance if a part is in the way. The spatial
    // grid limits the test to parts whose AABB actually crosses the ray
    // segment (a handful per frame), and we resolve against those AABBs
    // directly — no per-frame triangle raycast over the whole merged world.
    // Only the classic mode collides; the free camera sees through walls, and a
    // first-person eye has no boom to shorten.
    // Колесо задаёт ЦЕЛЕВУЮ длину, а камера едет к ней: одно деление — 1.2
    // юнита, и мгновенный перенос читался как телепорт камеры; вместе с ним
    // мгновенно менялся и фейд, поэтому тело гасло раньше, чем камера реально
    // подъезжала. Здесь бум догоняет цель так же, как её догоняет позиция.
    const boomT = 1 - Math.pow(0.0001, dt / RobloxEngine.CAM_ZOOM_HALF_LIFE);
    this.boomDist = this.camInitialized
      ? this.boomDist + (this.camDist - this.boomDist) * boomT
      : this.camDist;
    if (Math.abs(this.boomDist - this.camDist) < 1e-4) this.boomDist = this.camDist;

    const followMix = Math.min(1, this.boomDist / RobloxEngine.CAM_FOLLOW_BLEND_DIST);
    const posHalf = THREE.MathUtils.lerp(
      0.03,
      this.cameraMode === "free" ? 0.05 : 0.075,
      followMix,
    );
    const posT = 1 - Math.pow(0.0001, dt / posHalf);
    if (!this.camInitialized) this.camTargetSmooth.copy(this.camTarget);
    else smoothCameraPivot(this.camTargetSmooth, this.camTarget, posT);

    // 2) Предел, который накладывает МИР.
    //
    // Луч упирается в AABB-ы, а не в меш, и он ДИСКРЕТНЫЙ: скользя по кромке
    // блока, он каждый кадр «выбирает» то один блок, то соседний, и длина бума
    // меняется на сантиметры, а на углах — на десятые доли юнита. Позиция
    // камеры стояла РОВНО на этой длине, поэтому обзор постоянно мелко
    // подрагивал. Теперь дрожит только СГЛАЖЕННЫЙ предел:
    //   • мёртвая зона — микро-разницу считаем тем же лучом;
    //   • внутрь поджимаем быстро (стена не должна пускать камеру за себя);
    //   • наружу отпускаем медленно (бум выезжает плавно, а не прыжком на всю
    //     длину, как было при обрыве луча на кромке);
    //   • выезд вдобавок ограничен по СКОРОСТИ — на большом зазоре экспонента
    //     стартует слишком быстро.
    // Зум этим фильтром не затрагивается: колесо по-прежнему задаёт boomDist,
    // а ограничение скорости включается ТОЛЬКО на выезде из-за укрытия.
    if (!firstPerson && this.cameraMode === "classic") {
      // Мир поджимает бум только ВПЕРЁД (стена не пускает камеру дальше себя) и
      // никогда не выталкивает её обратно, если игрок сам докрутил колесо ближе.
      const hit = this.raycastWorldAabb(this.camTargetSmooth, this.camBack, this.boomDist);
      // Луч ничего не задел → стены нет, и предел равен КОМАНДНОЙ длине бума, а
      // НЕ CAM_DIST_MAX. Дальше boomDist камера всё равно не встаёт, поэтому
      // «предел 22» был недостижимым числом: collideDist уезжал в него (пока
      // стены нет), а первый же луч ронял предел обратно на всю эту разницу.
      // Замер: именно эти кадры давали рывок 3.3 юнита/кадр².
      const limit = hit
        ? Math.min(
            RobloxEngine.CAM_DIST_MAX,
            Math.max(RobloxEngine.CAM_COLLIDE_MIN, hit.distance - 0.2),
          )
        : this.boomDist;
      this.cameraHitHold[this.cameraHitCursor] = limit;
      this.cameraHitCursor = (this.cameraHitCursor + 1) % this.cameraHitHold.length;
      this.cameraHitCount = Math.min(
        this.cameraHitCount + 1,
        RobloxEngine.CAM_COLLIDE_HOLD_FRAMES,
      );
      const heldLimit = minimumRecentHit(
        this.cameraHitHold,
        this.cameraHitCursor,
        this.cameraHitCount,
      );

      // «Стена → простор»: с этого кадра начинается плавный выезд. Флаг важен
      // тем, что ограничение скорости НЕ действует, пока стена на месте (луч
      // что-то задел) или пока бум и так свободен — иначе в ограничение
      // упиралось бы колесо и зум из мгновенного стал бы вязким.
      if (hit) this.releasing = false;
      else if (this.wasBlocked) { this.releasing = true; this.releaseTarget = this.boomDist; }
      this.wasBlocked = hit !== null;
      if (this.releasing && this.collideDist >= this.releaseTarget - 1e-3) this.releasing = false;

      if (Math.abs(heldLimit - this.collideDist) >= RobloxEngine.CAM_COLLIDE_EPS) {
        if (heldLimit < this.collideDist) {
          // A collision limit is a hard safety boundary, not a cinematic
          // smoothing target: never leave the camera behind a wall for a frame.
          this.collideDist = heldLimit;
        } else {
          const half = RobloxEngine.CAM_COLLIDE_OUT_HALF_LIFE;
          let step = (heldLimit - this.collideDist) * (1 - Math.pow(0.0001, dt / half));
          if (this.releasing) {
            const outCap = RobloxEngine.CAM_COLLIDE_OUT_SPEED * dt;
            if (step > outCap) step = outCap;
          }
          this.collideDist += step;
        }
      }
    } else {
      this.cameraHitCount = 0;
      this.cameraHitCursor = 0;
      if (this.collideDist !== RobloxEngine.CAM_DIST_MAX) {
        // Свободная камера видит сквозь стены, а у глаза бума нет вовсе: предел
        // отпускаем, чтобы возврат в классическую не начинался с чужого поджатия.
        this.collideDist +=
          (RobloxEngine.CAM_DIST_MAX - this.collideDist) *
          (1 - Math.pow(0.0001, dt / RobloxEngine.CAM_COLLIDE_OUT_HALF_LIFE));
        if (RobloxEngine.CAM_DIST_MAX - this.collideDist < 1e-3) {
          this.collideDist = RobloxEngine.CAM_DIST_MAX;
        }
      }
    }

    const dist = Math.min(this.boomDist, this.collideDist);

    this.camDesired.copy(this.camTargetSmooth).addScaledVector(this.camBack, dist);

    // Roblox-style fade: чем ближе бум, тем прозрачнее и темнее аватар, чтобы
    // персонаж не закрывал собой то, на что игрок смотрит. Кривая живёт в
    // avatarFade.ts и начинается ТОЛЬКО у самой головы (≈3 юнита), а не «сразу
    // как тронул колесо». Считается она по ФАКТИЧЕСКОЙ длине бума (dist) — то
    // есть по той дистанции, на которой камера стоит в этом кадре, поэтому
    // гашение всегда идёт вровень с подъездом камеры. Альфа дополнительно
    // сглаживается (полураспад 60 мс), поэтому щелчки колеса не дёргают
    // плотность рывками.
    const fadeTarget = avatarFadeAlpha(dist);
    this.avatarFadeAlpha += (fadeTarget - this.avatarFadeAlpha) * (1 - Math.pow(0.0001, dt / 0.06));
    if (this.avatarFadeAlpha > 0.999) this.avatarFadeAlpha = 1;
    this.avatarFade.apply(this.avatar.group, this.avatarFadeAlpha);
    // Пока аватар полупрозрачный, повторяем запись: надетые предметы (особенно
    // импортированные модели) появляются асинхронно уже после фейда.
    if (this.avatarFadeAlpha < 0.999) this.avatarFade.refresh(this.avatar.group);
    // Тело скрываем ТОЛЬКО когда оно уже полностью прозрачно: так пропажа
    // мешей невидима глазу, но экономит отрисовку (и тень). Это заменяет
    // прежний жёсткий `visible = false` по режиму, который «щёлкал» аватаром
    // независимо от того, успел ли он погаснуть.
    this.avatar.group.visible = this.avatarFadeAlpha > 0.005;

    if (!this.camInitialized) {
      this.camPosSmooth.copy(this.camDesired);
      this.camInitialized = true;
    } else {
      this.camPosSmooth.copy(this.camDesired);
    }

    // Sprint FOV kick — subtle speed feel: FOV widens slightly above base walk
    // speed and eases back when slowing down (half-life ~180ms).
    const baseSpeed = 7.5 * ((this as any).__walkSpeedMult ?? 1);
    const hSpeed = Math.hypot(this.vel.x, this.vel.z);
    const targetFov = 65 + Math.max(0, Math.min(8, (hSpeed - baseSpeed) * 1.2));
    this.camFov += (targetFov - this.camFov) * (1 - Math.pow(0.0001, dt / 0.18));
    if (Math.abs(this.camera.fov - this.camFov) > 0.01) {
      this.camera.fov = this.camFov;
      this.camera.updateProjectionMatrix();
    }

    this.camera.position.copy(this.camPosSmooth);
    // Смотрим ВСЕГДА вдоль camDir — одна формула на оба режима: в третьем лице
    // камера стоит позади взгляда, в первом совпадает с точкой глаз, поэтому
    // переход не разворачивает и не дёргает обзор.
    this.camLookAt.copy(this.camPosSmooth).add(this.camDir);
    this.camera.lookAt(this.camLookAt);
  }

  /**
   * Raycast against the parts' AABBs using the spatial grid as a prefilter.
   * Replaces the old ray-against-merged-mesh pass: batches contain geometry
   * for thousands of parts, so raycasting them every frame swept the whole
   * world (the old code actually hit-tested ALL collidable meshes regardless
   * of the grid prefilter). AABB resolution is exact for the blocky gameplay
   * geometry and yields the entry point + face normal the camera and build
   * ghost need, at O(region) cost instead of O(world). Returns a shared hit
   * object (zero allocations per frame) — valid only until the next call.
   */
  private raycastWorldAabb(origin: THREE.Vector3, dir: THREE.Vector3, maxDist: number): RayHitResult | null {
    this.rayEnd.set(origin.x + dir.x * maxDist, origin.y + dir.y * maxDist, origin.z + dir.z * maxDist);
    const minX = Math.min(origin.x, this.rayEnd.x), maxX = Math.max(origin.x, this.rayEnd.x);
    const minY = Math.min(origin.y, this.rayEnd.y), maxY = Math.max(origin.y, this.rayEnd.y);
    const minZ = Math.min(origin.z, this.rayEnd.z), maxZ = Math.max(origin.z, this.rayEnd.z);

    const cand = this.queryBuf;
    const count = this.spatialGrid.query(minX, minY, minZ, maxX, maxY, maxZ, cand);

    // Slab-test the ray against each candidate part's AABB and track the
    // closest entry surface (position + axis + sign of the face normal).
    const ox = origin.x, oy = origin.y, oz = origin.z;
    const dx = dir.x, dy = dir.y, dz = dir.z;
    let bestT = Infinity;
    let bestIdx = -1;
    let bestAxis = 0;
    let bestSign = 1;

    for (let k = 0; k < count; k++) {
      const i = cand[k];
      const part = this.parts[i];
      if (!part.collidable) continue;
      if (part.shape === "terrain") {
        const distance = terrainRaycastDistance(part, origin, dir, Math.min(maxDist, bestT));
        if (distance !== null && distance < bestT) {
          bestT = distance;
          bestIdx = i;
          bestAxis = -1;
        }
        continue;
      }
      const b = this.aabbs[i];

      let tMin = -Infinity, tMax = Infinity;
      let axis = 0;

      // X slab
      if (Math.abs(dx) < 1e-12) {
        if (ox < b.minX || ox > b.maxX) continue;
      } else {
        const inv = 1 / dx;
        let t1 = (b.minX - ox) * inv;
        let t2 = (b.maxX - ox) * inv;
        if (t1 > t2) { const tmp = t1; t1 = t2; t2 = tmp; }
        if (t1 > tMin) { tMin = t1; axis = 0; }
        if (t2 < tMax) tMax = t2;
      }
      // Y slab
      if (Math.abs(dy) < 1e-12) {
        if (oy < b.minY || oy > b.maxY) continue;
      } else {
        const inv = 1 / dy;
        let t1 = (b.minY - oy) * inv;
        let t2 = (b.maxY - oy) * inv;
        if (t1 > t2) { const tmp = t1; t1 = t2; t2 = tmp; }
        if (t1 > tMin) { tMin = t1; axis = 1; }
        if (t2 < tMax) tMax = t2;
      }
      // Z slab
      if (Math.abs(dz) < 1e-12) {
        if (oz < b.minZ || oz > b.maxZ) continue;
      } else {
        const inv = 1 / dz;
        let t1 = (b.minZ - oz) * inv;
        let t2 = (b.maxZ - oz) * inv;
        if (t1 > t2) { const tmp = t1; t1 = t2; t2 = tmp; }
        if (t1 > tMin) { tMin = t1; axis = 2; }
        if (t2 < tMax) tMax = t2;
      }

      // Entry clamped to >= 0: when the origin is inside the box (camera fully
      // inside a part), the visible surface is the exit face at t >= 0.
      const tEntry = Math.max(0, tMin);
      if (tMax <= tEntry || tEntry > maxDist) continue;
      if (tEntry < bestT) {
        bestT = tEntry;
        bestIdx = i;
        bestAxis = axis;
        // The entering face is on the negative or positive side of the center
        // of the box along the slab axis that produced the max t1.
        const bmin = bestAxis === 0 ? b.minX : bestAxis === 1 ? b.minY : b.minZ;
        const bmax = bestAxis === 0 ? b.maxX : bestAxis === 1 ? b.maxY : b.maxZ;
        const center = (bmin + bmax) / 2;
        const entryPos = (bestAxis === 0 ? ox + dx * tEntry : bestAxis === 1 ? oy + dy * tEntry : oz + dz * tEntry);
        bestSign = entryPos >= center ? 1 : -1;
      }
    }

    if (bestIdx < 0) return null;
    const px = ox + dx * bestT;
    const py = oy + dy * bestT;
    const pz = oz + dz * bestT;
    this.rayHitPoint.set(px, py, pz);
    if (bestAxis === -1) {
      const terrain = this.parts[bestIdx];
      const sampleStep = Math.min(terrain.size.x, terrain.size.z) /
        (terrain.terrainData!.resolution - 1) * 0.25;
      const left = terrainSurfaceHeightAt(terrain, px - sampleStep, pz);
      const right = terrainSurfaceHeightAt(terrain, px + sampleStep, pz);
      const back = terrainSurfaceHeightAt(terrain, px, pz - sampleStep);
      const front = terrainSurfaceHeightAt(terrain, px, pz + sampleStep);
      const center = terrainSurfaceHeightAt(terrain, px, pz) ?? py;
      const slopeX = left !== null && right !== null ? (right - left) / (2 * sampleStep) : 0;
      const slopeZ = back !== null && front !== null ? (front - back) / (2 * sampleStep) : 0;
      this.rayHitNormal.set(-slopeX, 1, -slopeZ).normalize();
      if (!Number.isFinite(center)) this.rayHitNormal.set(0, 1, 0);
    } else if (bestAxis === 0) this.rayHitNormal.set(bestSign, 0, 0);
    else if (bestAxis === 1) this.rayHitNormal.set(0, bestSign, 0);
    else this.rayHitNormal.set(0, 0, bestSign);
    this.rayHitFace.a = 0; this.rayHitFace.b = 0; this.rayHitFace.c = 0;
    return {
      distance: bestT,
      point: this.rayHitPoint,
      face: this.rayHitFace,
      object: this.rayHitTarget,
    };
  }

  setAvatarColors(colors: AvatarColors) {
    this.avatarColors = colors;
    this.avatar.setColors(colors);
    // Worn items must be reapplied after a color change: they reset their
    // shirt/leg materials to the base palette first, so a previously-applied
    // pattern would otherwise be tinted by the OLD base color.
    if (this.currentAvatarItems.length) this.setAvatarItems(this.currentAvatarItems);
    // Новые цвета — новая «норма» для фейда: забываем старые снимки, иначе
    // следующий кадр вернул бы только что выбранный цвет к прежнему.
    this.avatarFade.reset(this.avatar.group);
  }

  /** Apply the worn catalog items (shirt/pants/hat/face/accessory/gear) to the
   *  in-game avatar. Mirrors the launcher wardrobe preview and the studio item
   *  creator exactly, so the same item looks identical everywhere. */
  setAvatarItems(items: CatalogItem[]) {
    this.currentAvatarItems = items;
    // Cancel a pending imported-model load from a previous apply.
    this.avatarItemsApplyCancel?.();
    // Remove + dispose the previously-applied item meshes.
    for (const mesh of this.avatarItemMeshes) {
      mesh.parent?.remove(mesh);
      disposeTree(mesh);
    }
    this.avatarItemMeshes = [];
    this.avatarItemsApplyCancel = null;

    const result = applyAvatarItems(this.avatar, items, this.avatarColors);
    this.avatarItemMeshes = result.meshes;
    this.avatarItemsApplyCancel = result.cancel;
    // Предметы принесли свои материалы — тоже новая «норма» для фейда.
    this.avatarFade.reset(this.avatar.group);
  }

  /** Toggle game sound effects (coin/checkpoint/death/win). */
  setSoundFxEnabled(enabled: boolean) {
    this.sfx.enabled = enabled;
  }

  /** Master volume for game sound effects. 0..1 */
  setSoundVolume(volume: number) {
    this.sfx.volume = Math.max(0, Math.min(1, volume));
  }

  /**
   * Apply a graphics quality level at runtime. The in-game menu exposes a
   * 1..10 slider (Настройки → Качество графики), mapped onto the four levers
   * that actually cost frame time:
   *   1..2  — 0.5× render scale, half shadow map, no anisotropy or particles
   *   3..4  — 1× render scale, 1024² shadow map
   *   5..7  — 1.5× render scale, 2048² shadow map (default = 6)
   *   8..10 — 2× render scale, 4096² shadow map, max anisotropy
   * Shadows themselves stay under the separate "Тени" toggle; quality only
   * controls their resolution, so both menu controls behave independently.
   *
   * В режиме «Авто» уровнем владеет движок, поэтому запрос меню здесь лишь
   * запоминается (pendingQuality) и применится, когда авто выключат. Иначе два
   * владельца одного слайдера дрались бы друг с другом.
   */
  setGraphicsQuality(level: number) {
    if (this.autoQuality) {
      this.pendingQuality = Math.max(1, Math.min(RobloxEngine.MAX_QUALITY, Math.round(level)));
      return;
    }
    this.applyQualityLevel(level);
  }

  /**
   * Единственное место, где уровень реально применяется к GPU-ресурсам
   * (pixelRatio / размер канвы / карта теней / анизотропия / рамка теневой
   * камеры / тени / облака).
   */
  private applyQualityLevel(level: number) {
    const clamped = Math.max(1, Math.min(RobloxEngine.MAX_QUALITY, Math.round(level)));
    const previous = this.qualityLevel;
    this.qualityLevel = clamped;

    // Идемпотентно: меню вызывает это на КАЖДОЕ изменение настроек, поэтому
    // повторная установка того же уровня не должна трогать GPU-ресурсы
    // (pixelRatio, размер канвы, карта теней) — иначе любое движение слайдера
    // громкости или чувствительности пересоздавало бы карту теней.
    if (previous !== clamped) {
      // Заливка (fill rate): низкое качество заметно снижает GPU-нагрузку.
      this.pixelRatioCap = clamped <= 2 ? 0.5 : clamped <= 4 ? 1 : clamped <= 7 ? 1.5 : 2;
      this.renderer.setPixelRatio(Math.min(window.devicePixelRatio, this.pixelRatioCap));
      this.renderer.setSize(this.container.clientWidth, this.container.clientHeight);

      const nextShadowSize = clamped <= 2 ? 512 : clamped <= 4 ? 1024 : clamped <= 7 ? 2048 : 4096;
      if (this.shadowMapSize !== nextShadowSize && this.sun) {
        this.shadowMapSize = nextShadowSize;
        this.sun.shadow.mapSize.set(nextShadowSize, nextShadowSize);
        // The shadow map is only re-allocated when its old texture is dropped —
        // without this, raising the quality keeps rendering at the old size.
        this.sun.shadow.map?.dispose();
        this.sun.shadow.map = null;
      }

      // Радиус ортографической теневой камеры зависит от уровня качества —
      // рамку обязательно пересчитать вместе с размером карты, иначе новая
      // карта снимается в старой области.
      this.configureShadowCamera();

      // Анизотропная фильтрация — заметная стоимость выборки текстуры на
      // слабых GPU, поэтому на низких уровнях она минимальна.
      const anisotropy = clamped <= 4 ? 1 : clamped <= 7 ? 4 : 16;
      if (this.anisotropy !== anisotropy) {
        this.anisotropy = anisotropy;
        for (const texture of this.colorTextureCache.values()) {
          texture.anisotropy = anisotropy;
          texture.needsUpdate = true;
        }
        for (const texture of this.dataTextureCache.values()) {
          texture.anisotropy = anisotropy;
          texture.needsUpdate = true;
        }
        for (const material of this.materialCache.values()) material.needsUpdate = true;
      }
    }

    // Тени и облака зависят от уровня качества — применяем всегда; обе функции
    // сами ничего не делают, если состояние не изменилось.
    // Ниже SHADOW_MIN_QUALITY теневой проход выключается ЦЕЛИКОМ: именно это,
    // а не размер карты теней, отличает «минимальные» настройки от средних.
    this.applyShadows();
    this.refreshCloudVisibility();
    this.particleEffects?.setEnabled(clamped > 2);
  }

  /**
   * Режим «Авто» (Настройки → Режим графики → Авто): движок сам подбирает
   * уровень под это железо и продолжает подстраивать его по фактическому FPS —
   * именно это делает настройки «идеальными для ПК, на котором играют».
   */
  setAutoQualityEnabled(enabled: boolean): void {
    if (enabled === (this.autoQuality !== null)) return; // идемпотентно
    if (enabled) {
      const profile = probeDevice(this.renderer);
      const start = recommendedQuality(profile);
      this.autoQuality = new AutoQualityController(start, {
        minLevel: 1,
        maxLevel: RobloxEngine.MAX_QUALITY,
      });
      this.applyQualityLevel(start);
      this.cb.onAutoQuality?.(start);
      return;
    }
    this.autoQuality = null;
    // Возвращаем ровно тот уровень, который последним просило меню, а не тот,
    // что контроллер успел подобрать.
    const requested = this.pendingQuality ?? this.qualityLevel;
    this.pendingQuality = null;
    this.applyQualityLevel(requested);
  }

  /** Включён ли сейчас авто-режим (для меню/отладки). */
  get autoQualityEnabled(): boolean {
    return this.autoQuality !== null;
  }

  /**
   * Один шаг авто-подбора качества. `rawDt` — РЕАЛЬНОЕ время кадра, не
   * обрезанный клампом dt: на просевших кадрах окно усреднения вышло бы
   * короче реального, FPS казался бы выше, и авто поднимало бы качество там,
   * где игра и так еле идёт.
   */
  private updateAutoQuality(rawDt: number): void {
    const controller = this.autoQuality;
    if (!controller) return;
    const next = controller.update(rawDt);
    if (next === null) return;
    this.applyQualityLevel(next);
    this.cb.onAutoQuality?.(next);
  }

  /** Toggle the directional shadow pass (Настройки → Тени). */
  setShadowsEnabled(enabled: boolean) {
    this.shadowsEnabled = enabled;
    this.applyShadows();
  }

  /** Push the effective shadow state into the renderer + sun.
   *
   *  `shadowMap.enabled = false` снимает теневой проход ЦЕЛИКОМ (весь мир не
   *  рендерится второй раз из позиции солнца) — то, что даёт «минимальное»
   *  качество. Toggling shadowMap.enabled changes the shader program every
   *  material compiles to, so cached materials must be flagged for a rebuild —
   *  otherwise the world keeps rendering with (or without) shadows until the
   *  next reload. */
  private applyShadows() {
    const on = this.shadowsActive;
    // Ничего не изменилось — не трогаем GPU-ресурсы и не перекомпилируем
    // материалы (каждый needsUpdate = пересборка шейдерной программы).
    if (this.shadowsApplied === on) return;
    this.shadowsApplied = on;

    this.renderer.shadowMap.enabled = on;
    if (this.sun) {
      this.sun.castShadow = on;
      // Карта теней должна быть создана заново: при выключенном проходе она
      // освобождена, а при включении шейдеры уже перекомпилированы.
      this.sun.shadow.map?.dispose();
      this.sun.shadow.map = null;
    }
    for (const material of this.materialCache.values()) material.needsUpdate = true;
    this.markShadowDirty();
  }

  /** Camera behaviour from the menu (Настройки → Режим камеры).
   *
   *  Режим — это ТОЛЬКО дистанция бума: «первое лицо» = бум, стянутый в ноль.
   *  Наклон взгляда, чувствительность и отклик мыши одинаковы во всех режимах,
   *  поэтому переход ничего не разворачивает и не снапит — камера доезжает (или
   *  отъезжает) обычным сглаживанием координат. */
  setCameraMode(mode: CameraMode) {
    // Меню переустанавливает ВСЕ настройки на каждое изменение, поэтому
    // повторный вызов с тем же режимом обязан быть пустым: иначе он сбрасывал
    // бы бум и дёргал камеру на каждом движении любого слайдера.
    if (mode === this.cameraMode) return;

    if (mode === "first") {
      // Запоминаем, откуда пришли: колесо обязано вернуть ИМЕННО этот режим
      // («классическую» или «свободную»), а не всегда «классическую».
      this.previousCameraMode = this.cameraMode;
      // Первое лицо — это бум, стянутый в точку глаз.
      this.camDist = 0;
    } else if (this.cameraMode === "first") {
      // Выход из первого лица: бум обязан отъехать от головы, иначе камера
      // осталась бы внутри неё.
      this.camDist = Math.max(this.camDist, RobloxEngine.FIRST_PERSON_EXIT_DIST);
    }

    this.cameraMode = mode;
    if (mode !== "first") this.releasePointerLock();
    // Видимость аватара здесь НЕ трогаем: тело скрывает фейд в updateCamera,
    // уже после того как оно стало полностью прозрачным. Иначе игрок видел бы
    // резкий «щелчок» телом до того, как оно погаснет.
    this.cb.onCameraModeChange?.(mode);
  }

  /** Movement scheme from the menu (Настройки → Управление). */
  setControlScheme(scheme: ControlScheme) {
    this.controlScheme = scheme;
    // Leaving the mouse scheme must not leave a stale walk target behind.
    if (scheme !== "mouse") this.moveTarget = null;
    this.keys.clear();
  }

  /** Toggle the volumetric clouds in the sky. */
  setCloudsVisible(visible: boolean) {
    this.cloudsVisible = visible;
    this.refreshCloudVisibility();
  }
}
