// Rig an imported model onto the avatar's body parts.
//
//   detectRigPlan()     — guess which mesh is which body part, and whether the
//                         model is a character at all.
//   buildRigGroups()    — split the model into one group per body part. A mesh
//                         that spans several body zones is cut triangle by
//                         triangle, so a single-mesh character rigs too.
//   attachRigToAvatar() — parent those groups to the live avatar's limbs
//
// The mapping is deliberately exact: every part group carries the SAME
// model→avatar transform, so the seams between parts stay together and a rigged
// model looks identical to the same model placed as a whole.
//
// This file is mirrored byte-for-byte into the launcher
// (`greenblox launcher/src/game/avatarRig.ts`) so the studio preview, the
// generated thumbnail, the wardrobe preview, remote players and the in-game
// avatar all pose an imported model the same way.

import * as THREE from "three";

/** Body parts an imported mesh can be bound to. */
export type BodyPartId = "head" | "torso" | "leftArm" | "rightArm" | "leftLeg" | "rightLeg";

export const BODY_PART_IDS: readonly BodyPartId[] = [
  "head",
  "torso",
  "leftArm",
  "rightArm",
  "leftLeg",
  "rightLeg",
];

export function isBodyPartId(value: unknown): value is BodyPartId {
  return typeof value === "string" && (BODY_PART_IDS as readonly string[]).includes(value);
}

export interface Vec3 {
  x: number;
  y: number;
  z: number;
}

/**
 * Author tuning of ONE rigged body part.
 *
 * The auto-rig puts every cut piece exactly where the whole model would have
 * been, and each piece then rides its own limb. That is right for a clean R6
 * export, but a downloaded character often has its shoulder / hip a little off,
 * so the seams open the moment the avatar moves. These numbers let the author
 * pull one piece back into place without touching the rest of the model.
 */
export interface RigPartTransform {
  /** Nudge in avatar units (torso centre = origin, 1 ≈ 2.9 R6 studs). */
  pos?: Vec3;
  /** Turn in DEGREES, around the part's own joint (its pivot). */
  rot?: Vec3;
  /** Per-axis size multiplier (1 = leave as is). */
  scale?: Vec3;
  /** Where the part TURNS, as an offset from its R6 pivot, in avatar units.
   *
   *  The R6 pivot sits in the middle of a hanging arm / at the top of a leg,
   *  which is exactly where a clean R6 export folds. A downloaded character is
   *  usually in a T-pose instead: its arm points straight out, so the R6 pivot
   *  lands in the MIDDLE of the arm and `rot` spins the arm around its own
   *  centre, flinging it off the shoulder. Pointing `joint` at the model's real
   *  shoulder — the centre of the face where the arm meets the torso — makes
   *  the same `rot` fold the arm down around the shoulder it really has, so a
   *  T-pose model lands on the body instead of beside it. */
  joint?: Vec3;
}

/** Per-part tuning, keyed by body part. Missing parts are left untouched. */
export type RigPartTransforms = Partial<Record<BodyPartId, RigPartTransform>>;

/** Author reassignment of the zones a cut mesh falls into:
 *  mesh index (string) → original zone → the part it should ride instead. */
export type RigZoneOverrides = Record<string, Partial<Record<BodyPartId, BodyPartId>>>;

/** R6 scale shared by the launcher `Avatar` and the studio `StudioAvatar`. */
export const RIG_AVATAR_SCALE = 0.34;
const S = RIG_AVATAR_SCALE;

/** Rest position of each body-part pivot in avatar space (torso centre = origin).
 *  The avatar's limb groups in BOTH engines sit exactly here, so a rig group
 *  added to a limb needs no extra offset for the limb itself. */
export const BODY_PART_PIVOTS: Record<BodyPartId, Vec3> = {
  head: { x: 0, y: 1.62 * S, z: 0 },
  torso: { x: 0, y: 0, z: 0 },
  leftArm: { x: -1.5 * S, y: 1 * S, z: 0 },
  rightArm: { x: 1.5 * S, y: 1 * S, z: 0 },
  leftLeg: { x: -0.5 * S, y: -1 * S, z: 0 },
  rightLeg: { x: 0.5 * S, y: -1 * S, z: 0 },
};

/** Bounding box of the whole R6 avatar in avatar space. */
export const AVATAR_BOX = {
  min: { x: -2 * S, y: -3 * S, z: -0.625 * S },
  max: { x: 2 * S, y: 2.245 * S, z: 0.625 * S },
};

const AVATAR_SIZE_Y = AVATAR_BOX.max.y - AVATAR_BOX.min.y;
const AVATAR_CENTER_Y = (AVATAR_BOX.max.y + AVATAR_BOX.min.y) / 2;

// ---------------------------------------------------------------------------
// Zone cuts — used when a one-piece model has to be sliced into body parts.
//
// The cuts are the R6 avatar's OWN joint planes, in avatar units (torso centre
// = origin), not fractions of the model's own box.
//
// Cutting on fractions was the reason a rigged character came apart: a fraction
// only lands on the joint when the model already has R6 proportions, so a
// downloaded T-posed character (arms straight out, twice as wide as R6) was cut
// through the middle of its arms. The upper arm stayed on the torso, the lower
// arm rode the arm, and the two halves pulled apart the moment the avatar
// jumped. Cutting on the real joint planes puts every seam exactly where the
// limb folds, whatever the model's proportions — which is what keeps the pieces
// welded together.
// ---------------------------------------------------------------------------

/** Torso half-width (the R6 torso is 2 studs wide): |x| beyond this is an arm. */
export const RIG_TORSO_HALF_X = 1 * S;
/** Half-width of the R6 head box — the head is a 1.25-stud cube, so 0.625 studs.
 *  A raised arm above the neck line sits at |x| ≥ 1 stud and is therefore caught
 *  by the arm test before this one, so the head test need not be narrow. */
export const RIG_HEAD_HALF_X = 0.625 * S;
/** Bottom of the R6 head box: above it (and within the head's width) is the head. */
export const RIG_HEAD_BOTTOM_Y = AVATAR_BOX.max.y - 1.25 * S;
/** Hip line — the bottom of the R6 torso: below it is a leg. */
export const RIG_HIP_Y = -1 * S;
/** Radius of an R6 joint, in avatar units.
 *
 *  Every R6 limb is exactly one stud thick, so the ball a limb turns around is
 *  half a stud across. Roblox caps the limb with a hemisphere of this radius
 *  centred ON the joint, which is why an R6 shoulder never shows a gap: a sphere
 *  centred on the pivot does not move when the limb turns about it. The rig's
 *  joint balls are sized against this radius. */
export const RIG_JOINT_RADIUS = 0.5 * S;
/** Radius of the ball that hides a limb's joint, in avatar units.
 *
 *  A ball centred exactly ON the joint cannot move when the limb turns about
 *  that joint, so it covers the seam at EVERY angle a walk cycle or a jump can
 *  reach — the one thing the weld (a fixed push across the seam plane) cannot
 *  do, because it only ever covers the handful of degrees it was sized for.
 *  It is the R6 joint radius, i.e. half a limb's thickness: the ball fits the
 *  arm / leg it caps instead of bulging out of it. */
export const RIG_JOINT_COVER_RADIUS = RIG_JOINT_RADIUS;
/** Author range of the cover radius multiplier (1 = exactly the R6 joint). */
export const RIG_JOINT_COVER_MIN_SCALE = 0;
export const RIG_JOINT_COVER_MAX_SCALE = 2;
/** A mesh drawn across at least this share of the model's height is a one-piece
 *  body and gets cut into zones instead of bound whole. A single R6 part never
 *  reaches it (the biggest R6 part is ~0.38 of the whole). */
export const SLICE_MIN_HEIGHT = 0.5;
/** A character standing in a T/A-pose is wide relative to its height
 *  (R6: ≈0.76). A sword, a ponytail or a tail is long and thin and must NOT be
 *  cut into legs and a head. Aspect = width / height, depth is depth / height. */
export const HUMANOID_MIN_ASPECT = 0.35;
export const HUMANOID_MIN_DEPTH = 0.12;
/** A limb whose box is wider than tall by this factor is T-posed: an arm
 *  sticking straight out. Only such an arm is turned down into the R6 stance;
 *  a hanging arm (already R6 / A-pose) is left exactly as exported, so a model
 *  that was already correct is never broken by its own fix. */
export const T_POSE_ARM_ASPECT = 1.15;
/** Largest vertical hole still read as the SAME limb when the cut works out how
 *  far an arm reaches down (see `armReachPlanes`). An arm's own surface tiles
 *  continuously, so a real arm never opens a hole this big; the drop between a
 *  hanging hand and a splayed foot is many times wider. */
export const RIG_ARM_REACH_GAP = 0.15 * RIG_TORSO_HALF_X;

/** An avatar look-alike the rig can be attached to. Both `Avatar` (launcher)
 *  and `StudioAvatar` satisfy it structurally. */
export interface RigAvatar {
  head: THREE.Object3D;
  torso: THREE.Object3D;
  leftArm: THREE.Object3D;
  rightArm: THREE.Object3D;
  leftLeg: THREE.Object3D;
  rightLeg: THREE.Object3D;
}

// ---------------------------------------------------------------------------
// Detection
// ---------------------------------------------------------------------------

export interface RigMeshInfo {
  /** Position of the mesh in the model's pre-order (`traverse`) mesh order —
   *  the same index the Inspector, the part outline and `partOverrides` use. */
  index: number;
  /** Mesh name from the file, or "" when it has none. */
  name: string;
  /** Auto-detected body part. */
  part: BodyPartId;
  /** 0..1 — how sure the guess is (name matches and clear zones score high). */
  confidence: number;
  /** 0 = bottom of the model, 1 = top. */
  height: number;
  /** -0.5 = far left, +0.5 = far right. */
  side: number;
  /** True when this mesh stretches across several body zones and auto-rig will
   *  cut it into them instead of binding it whole. */
  slice: boolean;
  /** Which zones a cut of this mesh produces, in BODY_PART_IDS order — what the
   *  studio panel lists under the mesh so the author can re-assign a chunk.
   *  Empty unless `detectRigPlan` was asked to report zones. */
  zones: BodyPartId[];
}

/** Where the item currently sits, so a zone report matches the real cut.
 *  Everything defaults to "as tall as the avatar, no turn, no nudge". */
export interface RigDetectOptions {
  fit?: number;
  scale?: Vec3;
  rotation?: Vec3;
  offset?: Vec3;
  /** Also work out which zones every one-piece mesh will be cut into. That
   *  costs a triangle pass per such mesh, so only the studio panel asks. */
  reportZones?: boolean;
}

export interface RigPlan {
  meshes: RigMeshInfo[];
  /** Distinct body parts found, in BODY_PART_IDS order. */
  detectedParts: BodyPartId[];
  /** True when the model can be rigged — three or more distinct parts, or a
   *  single piece the rig is allowed to cut up. */
  humanoid: boolean;
  /** True when at least one mesh spans several zones AND the model's
   *  proportions look like a character, so cutting it up is worth offering. */
  sliceable: boolean;
}

type PartKind = "head" | "torso" | "arm" | "leg";

interface NameHint {
  kind: PartKind;
  /** null = the name did not say which side; geometry decides. */
  side: "left" | "right" | null;
}

const HEAD_WORDS = new Set(["head", "skull", "face", "hair", "neck", "ear", "eye"]);
const TORSO_WORDS = new Set([
  "torso",
  "chest",
  "trunk",
  "spine",
  "body",
  "hip",
  "hips",
  "pelvis",
  "waist",
]);
const ARM_WORDS = new Set(["arm", "shoulder", "hand", "wrist", "elbow", "sleeve", "clavicle"]);
const LEG_WORDS = new Set(["leg", "thigh", "shin", "foot", "feet", "knee", "ankle", "boot", "toe"]);
const LEFT_WORDS = new Set(["left", "l"]);
const RIGHT_WORDS = new Set(["right", "r"]);

/**
 * Split a model name into lower-case words.
 *
 * Real exports write the body part either as a separate word ("Left Arm") or
 * welded onto the model name ("CatHead_Sergentti1Mtl", "LArm_Sergentti1Mtl").
 * A plain word-boundary regex misses every welded one, which is exactly why a
 * downloaded character used to be classified by position alone. Splitting at
 * camel-case humps and at every non-alphanumeric character finds the word
 * either way.
 */
function wordsOf(name: string): string[] {
  return name
    .replace(/([a-z0-9])([A-Z])/g, "$1 $2")
    .split(/[^A-Za-z0-9]+/)
    .filter(Boolean)
    .map((word) => word.toLowerCase());
}

/** "Left Arm.001" / "LArm_Mtl" / "CatHead" → a kind and (maybe) a side. */
function classifyName(name: string): NameHint | null {
  const words = wordsOf(name);
  if (words.length === 0) return null;
  let kind: PartKind | null = null;
  let side: "left" | "right" | null = null;
  for (const word of words) {
    if (!kind) {
      if (HEAD_WORDS.has(word)) kind = "head";
      else if (TORSO_WORDS.has(word)) kind = "torso";
      else if (ARM_WORDS.has(word)) kind = "arm";
      else if (LEG_WORDS.has(word)) kind = "leg";
    }
    if (!side) {
      if (LEFT_WORDS.has(word)) side = "left";
      else if (RIGHT_WORDS.has(word)) side = "right";
    }
  }
  if (!kind) return null;
  return { kind, side };
}

/** Fall back to where the mesh sits in the model's box. Thresholds are tuned
 *  for a blocky R6: head on top, torso in the middle, arms out to the sides at
 *  torso height, legs on the bottom half. */
function classifyZone(height: number, side: number): BodyPartId {
  if (height >= 0.74) return "head";
  // Clearly below the hip (the R6 hip is ≈0.38 of the height) a mesh is a LEG,
  // whatever its side: a splayed foot is as wide as an arm, so checking the side
  // first would bin it as an arm and tear the leg apart.
  if (height <= 0.33) return side < 0 ? "leftLeg" : "rightLeg";
  // A hanging arm reaches down to the hip, so its lower (but still above-hip)
  // triangles are at once LOW and far to the SIDE. The side test runs before the
  // remaining height bands, or the hand is binned as a leg and the arm tears.
  if (Math.abs(side) >= 0.27) return side < 0 ? "leftArm" : "rightArm";
  if (height <= 0.45) return side < 0 ? "leftLeg" : "rightLeg";
  return "torso";
}

/** A cell of the body the cut can own: the body part, plus the axis-aligned
 *  half-planes that bound the cell. Each cell is CONVEX, which is what lets a
 *  triangle be clipped against it exactly instead of binned by its centroid —
 *  so the two sides of a seam share one straight edge and neither a gap nor an
 *  overlap can appear at rest. */
interface SliceCell {
  part: BodyPartId;
  /** Keep the side of each plane where `(coord - plane) * dir` is positive.
   *  `strict` keeps only the OPEN side, so a face lying exactly ON a shared
   *  plane belongs to exactly ONE of the two cells that meet there instead of
   *  being emitted twice. */
  bounds: ReadonlyArray<readonly [axis: 0 | 1, plane: number, dir: 1 | -1, strict: boolean]>;
}

/** The four cut planes a one-piece body is sliced on, in AVATAR space.
 *
 *  They belong to the BODY, not to the avatar. A model placed bigger or smaller
 *  than the avatar is still cut at its own shoulders and hips — which is what
 *  stops a scaled-up import from having its "arms" swallow the whole torso. */
export interface RigSlicePlanes {
  /** Half-width of the torso: beyond this in |x| is an arm. */
  armHalfX: number;
  /** Half-width of the neck column: the head owns only |x| below this. */
  headHalfX: number;
  /** The neck line: above it, inside `headHalfX`, is the head. */
  headBottomY: number;
  /** The hip line: below it is a leg (unless an arm still reaches there). */
  hipY: number;
  /** Lowest y the LEFT arm still reaches — usually the hip, but a hand that
   *  hangs past the waist pushes it lower so the whole forearm stays on the
   *  arm. Everything lateral below it is a leg. */
  armBottomLeftY: number;
  /** Lowest y the RIGHT arm still reaches (mirror of `armBottomLeftY`). */
  armBottomRightY: number;
}

/** The R6 body's joints as fractions of its own box. A model that fills
 *  AVATAR_BOX lands on exactly the numbers the fixed cut used to hard-code. */
const R6_ARM_HALF_X = 0.5;
const R6_HEAD_HALF_X = 0.625;
const R6_HEAD_BOTTOM = 0.7616;
const R6_HIP = 0.3813;

/** The cut planes of a body that fills AVATAR_BOX — the built-in R6 character. */
export const RIG_SLICE_PLANES: RigSlicePlanes = {
  armHalfX: RIG_TORSO_HALF_X,
  headHalfX: RIG_HEAD_HALF_X,
  headBottomY: RIG_HEAD_BOTTOM_Y,
  hipY: RIG_HIP_Y,
  armBottomLeftY: RIG_HIP_Y,
  armBottomRightY: RIG_HIP_Y,
};

/** Cut planes for an arbitrary avatar-space body box: the R6 proportions
 *  stretched onto that box, so the cut follows the MODEL instead of the avatar.
 *  The arm plane never passes half-way into the body, so it can never eat the
 *  torso even when a model is only as wide as it is tall. */
export function slicePlanesForBox(box: THREE.Box3): RigSlicePlanes {
  if (box.isEmpty()) return RIG_SLICE_PLANES;
  const height = Math.max(box.max.y - box.min.y, 1e-4);
  const halfWidth = Math.max(box.max.x - box.min.x, 1e-4) / 2;
  const armHalfX = Math.min(
    RIG_TORSO_HALF_X * (height / AVATAR_SIZE_Y),
    R6_ARM_HALF_X * halfWidth,
  );
  const hipY = box.min.y + R6_HIP * height;
  return {
    armHalfX,
    headHalfX: R6_HEAD_HALF_X * armHalfX,
    headBottomY: box.min.y + R6_HEAD_BOTTOM * height,
    hipY,
    // Default to the hip; `armReachPlanes` lowers these per side from the very
    // mesh being cut, which is the only thing that can tell a long arm from a
    // splayed foot.
    armBottomLeftY: hipY,
    armBottomRightY: hipY,
  };
}

/** The avatar-space box of a model box pushed through the rig's own transform. */
function avatarBoxOf(box: THREE.Box3, toAvatar: THREE.Matrix4): THREE.Box3 {
  const out = new THREE.Box3();
  const corner = new THREE.Vector3();
  for (let index = 0; index < 8; index++) {
    corner
      .set(
        index & 1 ? box.max.x : box.min.x,
        index & 2 ? box.max.y : box.min.y,
        index & 4 ? box.max.z : box.min.z,
      )
      .applyMatrix4(toAvatar);
    out.expandByPoint(corner);
  }
  return out;
}

/** The zone a single point falls in, given in AVATAR space (torso centre =
 *  origin) — measured against the BODY's own cut planes rather than a fixed R6
 *  ruler, so a scaled model is still cut at its own shoulders and hips.
 *
 *  Order matters. The ARM test runs first, but it only owns the side columns
 *  ABOVE the hip: below the hip EVERY x is a leg, because a foot or a splayed
 *  shin reaches as far out as an arm. Running an unbounded side test first was
 *  what sliced a foot off and rode it on the hand. The head test then runs after
 *  the arm test, because the R6 shoulder top sits just above the neck line — an
 *  arm raised over the head must not be swallowed by the head. */
export function sliceZoneAvatar(avatar: Vec3, planes: RigSlicePlanes = RIG_SLICE_PLANES): BodyPartId {
  // An ARM owns the side column down to ITS OWN reach — the hip for a clean R6
  // import, but lower when the mesh's hand hangs past the waist. Everything
  // lateral BELOW that reach is a leg, because a splayed foot reaches as far out
  // as an arm and running an unbounded side test first is what sliced a foot off
  // and rode it on the hand. A single fixed hip bound cannot do both; the arm's
  // own reach (measured off the mesh) can.
  if (Math.abs(avatar.x) >= planes.armHalfX) {
    const bottom = avatar.x < 0 ? planes.armBottomLeftY : planes.armBottomRightY;
    if (avatar.y >= bottom) return avatar.x < 0 ? "leftArm" : "rightArm";
  }
  if (avatar.y >= planes.headBottomY && Math.abs(avatar.x) <= planes.headHalfX) return "head";
  if (avatar.y < planes.hipY) return avatar.x < 0 ? "leftLeg" : "rightLeg";
  return "torso";
}

function partOfKind(kind: PartKind, side: "left" | "right"): BodyPartId {
  if (kind === "head") return "head";
  if (kind === "torso") return "torso";
  if (kind === "arm") return side === "left" ? "leftArm" : "rightArm";
  return side === "left" ? "leftLeg" : "rightLeg";
}

function meshList(root: THREE.Object3D): THREE.Mesh[] {
  const meshes: THREE.Mesh[] = [];
  root.traverse((child) => {
    if ((child as THREE.Mesh).isMesh && (child as THREE.Mesh).geometry) {
      meshes.push(child as THREE.Mesh);
    }
  });
  return meshes;
}

/** Height of a mesh's own box, as a fraction of the given model height. */
function meshHeightFraction(mesh: THREE.Object3D, spanY: number): number {
  const box = new THREE.Box3().setFromObject(mesh);
  if (box.isEmpty()) return 0;
  return (box.max.y - box.min.y) / Math.max(spanY, 1e-4);
}

/**
 * Which body zones a cut of this mesh would produce, in BODY_PART_IDS order.
 *
 * Triangle centroids are taken into avatar space through the very same matrix
 * the rig places pieces through, so what the panel lists is exactly what the
 * cut will make — not an estimate off the mesh's bounding box.
 */
function meshZones(
  mesh: THREE.Mesh,
  matrix: THREE.Matrix4,
  toAvatar: THREE.Matrix4,
  planes: RigSlicePlanes,
): BodyPartId[] {
  const source = mesh.geometry as THREE.BufferGeometry;
  const indexed = source.getIndex();
  const geometry = indexed ? source.toNonIndexed() : source;
  const position = geometry.getAttribute("position") as THREE.BufferAttribute | undefined;
  if (!position) {
    if (indexed) geometry.dispose();
    return [];
  }

  const point = new THREE.Vector3();
  const found = new Set<BodyPartId>();
  const triangleCount = Math.floor(position.count / 3);
  for (let triangle = 0; triangle < triangleCount; triangle++) {
    let cx = 0;
    let cy = 0;
    let cz = 0;
    for (let corner = 0; corner < 3; corner++) {
      point
        .fromBufferAttribute(position, triangle * 3 + corner)
        .applyMatrix4(matrix)
        .applyMatrix4(toAvatar);
      cx += point.x;
      cy += point.y;
      cz += point.z;
    }
    found.add(sliceZoneAvatar({ x: cx / 3, y: cy / 3, z: cz / 3 }, planes));
  }
  if (indexed) geometry.dispose();
  return BODY_PART_IDS.filter((id) => found.has(id));
}

/**
 * Guess the body part of every mesh of a model, and work out whether the model
 * is a character at all.
 *
 * Names win for the KIND of a part ("head", "arm"); the SIDE always comes from
 * where the mesh actually sits, because the rig places a part on the avatar's
 * limb on that same side — trusting a mirrored name would tear the model at the
 * shoulder the moment the avatar moves. When nothing is readable, the mesh's
 * place in the model's box decides. The result is only a suggestion: the item
 * creator shows it and the author can override every single mesh.
 */
export function detectRigPlan(root: THREE.Object3D, options?: RigDetectOptions): RigPlan {
  const meshes = meshList(root);
  if (meshes.length === 0) {
    return { meshes: [], detectedParts: [], humanoid: false, sliceable: false };
  }

  root.updateMatrixWorld(true);
  const box = new THREE.Box3().setFromObject(root);
  const min = box.min;
  const spanY = Math.max(box.max.y - box.min.y, 1e-4);
  const spanX = Math.max(box.max.x - box.min.x, 1e-4);
  const spanZ = Math.max(box.max.z - box.min.z, 1e-4);
  const centreX = (box.max.x + box.min.x) / 2;

  // Zone reporting is opt-in: it costs a triangle pass per one-piece mesh, and
  // only the item creator has a use for it.
  const reportZones = options?.reportZones === true;
  const rootInverse = new THREE.Matrix4().copy(root.matrixWorld).invert();
  const fitOption = options?.fit;
  const fit =
    typeof fitOption === "number" && Number.isFinite(fitOption) && fitOption > 0 ? fitOption : 1;
  const { toAvatar } = avatarSpaceTransform(
    box.getCenter(new THREE.Vector3()),
    box.getSize(new THREE.Vector3()),
    fit,
    options?.scale ?? { x: 1, y: 1, z: 1 },
    options?.rotation ?? { x: 0, y: 0, z: 0 },
    options?.offset ?? { x: 0, y: 0, z: 0 },
  );
  // The zone report has to use the SAME cut lines the build will, so they are
  // read off the box the model occupies in avatar space with these options —
  // including how far each arm's own hand reaches down.
  const planes = armReachPlanes(
    slicePlanesForBox(avatarBoxOf(box, toAvatar)),
    meshes,
    rootInverse,
    toAvatar,
  );

  const infos: RigMeshInfo[] = [];
  const detected = new Set<BodyPartId>();

  meshes.forEach((mesh, index) => {
    const centre = new THREE.Box3().setFromObject(mesh).getCenter(new THREE.Vector3());
    const height = (centre.y - min.y) / spanY;
    const side = (centre.x - centreX) / spanX;

    const hint = classifyName(mesh.name || "");
    let part: BodyPartId;
    let confidence: number;

    if (hint) {
      // The side follows the geometry, not the name: a mesh sitting on the
      // avatar's right must ride the avatar's right limb or the seams break.
      const resolvedSide: "left" | "right" =
        Math.abs(side) >= 0.05 ? (side < 0 ? "left" : "right") : hint.side ?? (side < 0 ? "left" : "right");
      part = partOfKind(hint.kind, resolvedSide);
      confidence = hint.side ? 0.95 : 0.8;
    } else {
      part = classifyZone(height, side);
      confidence = 0.5;
    }

    const slice = meshHeightFraction(mesh, spanY) >= SLICE_MIN_HEIGHT;
    let zones: BodyPartId[] = [];
    if (reportZones && slice) {
      const matrix = new THREE.Matrix4().multiplyMatrices(rootInverse, mesh.matrixWorld);
      zones = meshZones(mesh, matrix, toAvatar, planes);
    }

    detected.add(part);
    infos.push({
      index,
      name: mesh.name || "",
      part,
      confidence,
      height,
      side,
      slice,
      zones,
    });
  });

  // A welded one-piece body can only be rigged by cutting it up, and cutting is
  // only worth doing — or safe — when the model is shaped like a character.
  const aspect = spanX / spanY;
  const depthRatio = spanZ / spanY;
  const sliceable =
    infos.some((info) => info.slice) &&
    aspect >= HUMANOID_MIN_ASPECT &&
    depthRatio >= HUMANOID_MIN_DEPTH;

  return {
    meshes: infos,
    detectedParts: BODY_PART_IDS.filter((id) => detected.has(id)),
    humanoid: detected.size >= 3 || sliceable,
    sliceable,
  };
}

/** Which body part each mesh should bind to: the author's override when there is
 *  one, otherwise the detector's guess. */
export function resolveBindings(
  plan: RigPlan,
  overrides?: Record<string, BodyPartId> | null,
): BodyPartId[] {
  return plan.meshes.map((mesh) => {
    const override = overrides?.[String(mesh.index)];
    return isBodyPartId(override) ? override : mesh.part;
  });
}

/** Largest nudge an author may dial into one part, in avatar units. */
export const RIG_PART_MAX_POS = 2;
/** Largest turn, in degrees, around one part's own joint. */
export const RIG_PART_MAX_TURN = 180;
/** How far the joint a part turns on may be moved off its R6 pivot, in avatar
 *  units. Two studs is a whole limb: far more than any real export needs, and
 *  small enough that a corrupt payload cannot fling a part across the world. */
export const RIG_PART_MAX_JOINT = 2;
/** Bounds of a per-part size multiplier — tuning, not a re-scale. */
export const RIG_PART_MIN_SCALE = 0.25;
export const RIG_PART_MAX_SCALE = 3;

function clampTo(value: number, min: number, max: number): number {
  if (value < min) return min;
  if (value > max) return max;
  return value;
}

/** Read a three-axis vector, clamped. `undefined` when every axis is zero. */
function readVec3(value: unknown, min: number, max: number): Vec3 | undefined {
  if (!value || typeof value !== "object") return undefined;
  const raw = value as Record<string, unknown>;
  const x = Number(raw.x);
  const y = Number(raw.y);
  const z = Number(raw.z);
  const out: Vec3 = {
    x: Number.isFinite(x) ? clampTo(x, min, max) : 0,
    y: Number.isFinite(y) ? clampTo(y, min, max) : 0,
    z: Number.isFinite(z) ? clampTo(z, min, max) : 0,
  };
  return out.x === 0 && out.y === 0 && out.z === 0 ? undefined : out;
}

/** Read a three-axis size multiplier, clamped to a sane range. */
function readScaleVec3(value: unknown): Vec3 | undefined {
  if (!value || typeof value !== "object") return undefined;
  const raw = value as Record<string, unknown>;
  const axis = (n: unknown): number => {
    const v = Number(n);
    return Number.isFinite(v) ? clampTo(v, RIG_PART_MIN_SCALE, RIG_PART_MAX_SCALE) : 1;
  };
  const out: Vec3 = { x: axis(raw.x), y: axis(raw.y), z: axis(raw.z) };
  return out.x === 1 && out.y === 1 && out.z === 1 ? undefined : out;
}

/**
 * Normalise the author's per-part tuning out of an item's stored data.
 *
 * The payload is free-form jsonb, so every number is treated as hostile:
 * unknown parts are dropped, every value is clamped, and a part left at rest is
 * omitted so it costs nothing to re-save. `undefined` means "no tuning at all",
 * which the rig reads as "place every piece where the whole model would sit".
 */
export function readRigPartTransforms(
  data: Record<string, unknown> | null | undefined,
): RigPartTransforms | undefined {
  const raw = data?.rigPartTransforms;
  if (!raw || typeof raw !== "object") return undefined;
  const source = raw as Record<string, unknown>;
  const out: RigPartTransforms = {};
  for (const part of BODY_PART_IDS) {
    const entry = source[part];
    if (!entry || typeof entry !== "object") continue;
    const record = entry as Record<string, unknown>;
    const pos = readVec3(record.pos, -RIG_PART_MAX_POS, RIG_PART_MAX_POS);
    const rot = readVec3(record.rot, -RIG_PART_MAX_TURN, RIG_PART_MAX_TURN);
    const scale = readScaleVec3(record.scale);
    const joint = readVec3(record.joint, -RIG_PART_MAX_JOINT, RIG_PART_MAX_JOINT);
    if (!pos && !rot && !scale && !joint) continue;
    const transform: RigPartTransform = {};
    if (pos) transform.pos = pos;
    if (rot) transform.rot = rot;
    if (scale) transform.scale = scale;
    if (joint) transform.joint = joint;
    out[part] = transform;
  }
  return Object.keys(out).length ? out : undefined;
}

/**
 * Normalise the author's zone re-assignment out of an item's stored data.
 *
 * A welded model is cut by triangle, so "this chunk is really the torso" can
 * only be said per mesh index. Bad indices and unknown parts are dropped, and a
 * zone remapped onto itself is not a remap, so it is dropped too.
 */
export function readRigZoneOverrides(
  data: Record<string, unknown> | null | undefined,
): RigZoneOverrides | undefined {
  const raw = data?.rigZoneOverrides;
  if (!raw || typeof raw !== "object") return undefined;
  const out: RigZoneOverrides = {};
  for (const [key, value] of Object.entries(raw as Record<string, unknown>)) {
    const index = Number(key);
    if (!Number.isInteger(index) || index < 0) continue;
    if (!value || typeof value !== "object") continue;
    const zones: Partial<Record<BodyPartId, BodyPartId>> = {};
    for (const [from, to] of Object.entries(value as Record<string, unknown>)) {
      if (!isBodyPartId(from) || !isBodyPartId(to) || from === to) continue;
      zones[from] = to;
    }
    if (Object.keys(zones).length) out[String(index)] = zones;
  }
  return Object.keys(out).length ? out : undefined;
}

/** Default size multiplier of the joint balls — 1 is the R6 joint radius. */
export const RIG_JOINT_COVER_DEFAULT_SCALE = 1;

/**
 * Read the author's joint-ball size out of an item's stored data.
 *
 * One number, not a flag plus a size: `0` turns the balls off for that item,
 * `1` is the default (half a limb thick, the R6 joint radius) and `2` doubles
 * them. Defaulting to `1` is deliberate — a ball on the joint is what stops a
 * cut or T-posed model flying apart when the avatar jumps, so it must be on
 * unless the author explicitly asks for square shoulders.
 *
 * The studio writes the on/off choice as the boolean `rigJointCover` and the
 * size as `rigJointCoverScale`. Both are honoured here, because a `false` that
 * the renderer ignored would leave an author unable to turn the balls off: the
 * flag wins over the size, and only then does the size decide the radius.
 */
export function readRigJointCover(
  data: Record<string, unknown> | null | undefined,
): number {
  if (data?.rigJointCover === false) return 0;
  const raw = Number(data?.rigJointCoverScale);
  if (!Number.isFinite(raw)) return RIG_JOINT_COVER_DEFAULT_SCALE;
  return clampTo(raw, RIG_JOINT_COVER_MIN_SCALE, RIG_JOINT_COVER_MAX_SCALE);
}
// ---------------------------------------------------------------------------
// Building
// ---------------------------------------------------------------------------

export interface RigBuildOptions {
  /** One body part per mesh, in `plan.meshes` order. */
  bindings: BodyPartId[];
  /** Cut every mesh that spans several body zones into those zones instead of
   *  binding it whole — this is what makes a one-piece character riggable.
   *  Default false: each mesh goes to its part in one piece. */
  slice?: boolean;
  /** Extra fit multiplier — 1 makes the model exactly as tall as the avatar. */
  fit?: number;
  /** Item scale, on top of the fit (default 1,1,1). */
  scale?: Vec3;
  /** Item rotation in VOLUME-DEGREES, applied around the avatar's torso centre. */
  rotation?: Vec3;
  /** Item offset in avatar units. */
  offset?: Vec3;
  /** Author tuning of individual body parts: nudge / turn / scale a piece so a
   *  downloaded model can be made to sit exactly on the body. */
  partTransforms?: RigPartTransforms;
  /** Author reassignment of a cut mesh's zones, keyed by mesh index (string). */
  zoneOverrides?: RigZoneOverrides;
}

export interface RigBuildResult {
  groups: Map<BodyPartId, THREE.Group>;
  /** True when the model really was split across two or more body parts. */
  rigged: boolean;
  meshCount: number;
}

const DEG_TO_RAD = Math.PI / 180;

/** The point a part turns on: its R6 pivot, moved by the author's joint offset.
 *  With no offset this is exactly the R6 pivot, so every model that never
 *  touches the joint tuning keeps turning where it always did. */
export function partJointPoint(part: BodyPartId, transform?: RigPartTransform): Vec3 {
  const pivot = BODY_PART_PIVOTS[part];
  return {
    x: pivot.x + (transform?.joint?.x ?? 0),
    y: pivot.y + (transform?.joint?.y ?? 0),
    z: pivot.z + (transform?.joint?.z ?? 0),
  };
}

/**
 * Fold an author's per-part tuning into a part group.
 *
 * `group.position` holds the piece's offset from its own JOINT, so a turn about
 * that joint means rotating the offset too — otherwise the piece would swing
 * around the avatar's centre instead of around the shoulder / hip. The nudge is
 * applied after that turn, so it always reads as "move the part", never as "move
 * it along some rotated axis".
 *
 * The joint is the R6 pivot unless the author moved it (`transform.joint`), which
 * is the whole T-pose fix: a model whose arm sticks straight out turns about the
 * shoulder it really has, not about a pivot in the middle of its arm. Either way
 * the piece still lands in the place the untuned whole model would occupy when
 * the turn is zero, so turning a part can never shift the rest of the model.
 */
function applyPartTransform(
  group: THREE.Group,
  transform: RigPartTransform | undefined,
  turn: THREE.Quaternion,
  groupScale: THREE.Vector3,
  base: THREE.Vector3,
  pivot: Vec3,
): void {
  if (!transform) return;
  const spin = new THREE.Quaternion().setFromEuler(
    new THREE.Euler(
      (transform.rot?.x ?? 0) * DEG_TO_RAD,
      (transform.rot?.y ?? 0) * DEG_TO_RAD,
      (transform.rot?.z ?? 0) * DEG_TO_RAD,
    ),
  );
  const joint = {
    x: pivot.x + (transform.joint?.x ?? 0),
    y: pivot.y + (transform.joint?.y ?? 0),
    z: pivot.z + (transform.joint?.z ?? 0),
  };
  // The piece's offset is measured from its JOINT, then turned about it; the
  // joint's own offset from the limb pivot is added back afterwards, so the
  // piece lands in the same avatar-space place the untuned model would, whatever
  // joint it was told to turn on. With joint === pivot this is bit-for-bit the
  // plain "rotate the offset by the spin" this used to be.
  group.position.set(base.x - joint.x, base.y - joint.y, base.z - joint.z);
  group.position.applyQuaternion(spin);
  group.position.x += joint.x - pivot.x + (transform.pos?.x ?? 0);
  group.position.y += joint.y - pivot.y + (transform.pos?.y ?? 0);
  group.position.z += joint.z - pivot.z + (transform.pos?.z ?? 0);
  group.quaternion.copy(spin).multiply(turn);
  group.scale.set(
    groupScale.x * (transform.scale?.x ?? 1),
    groupScale.y * (transform.scale?.y ?? 1),
    groupScale.z * (transform.scale?.z ?? 1),
  );
}

/** Triangles collected for one body zone while a welded mesh is being cut. */
interface ZoneGeometry {
  positions: number[];
  normals: number[];
  uvs: number[];
  colors: number[];
  hasNormals: boolean;
  hasUvs: boolean;
  hasColors: boolean;
}

/** Weights of one point over the three corners of a source triangle. Carrying a
 *  cut point as weights lets the same point be replayed against ANY attribute
 *  of the triangle, exactly. */
type Bary = readonly [number, number, number];

/** The three corners of a triangle that has not been cut yet. */
const TRIANGLE_BARY: readonly Bary[] = [
  [1, 0, 0],
  [0, 1, 0],
  [0, 0, 1],
];

/**
 * The body's cut planes as eight CONVEX cells.
 *
 * Convexity is what lets a triangle be clipped against a cell exactly, instead
 * of being thrown whole into whichever zone its centroid happens to land in.
 * Every shared plane is CLOSED in exactly one of the two cells that meet there
 * and OPEN in the other, so the cells tile the body with no gap, no overlap and
 * one straight edge down the middle of every seam.
 *
 * The cells are exactly the regions `sliceZoneAvatar` hands out, written as
 * half-planes in a fixed order, so the panel's zone report and the cut agree.
 */
function sliceCells(planes: RigSlicePlanes): SliceCell[] {
  const arm = planes.armHalfX;
  const neck = planes.headHalfX;
  const neckY = planes.headBottomY;
  const hip = planes.hipY;
  // How far each arm reaches down. Never above the hip: a column the arm does
  // not come down to is the leg's, which is what keeps a splayed foot with its
  // leg instead of welding it to the hand.
  const armBottomLeft = Math.min(planes.armBottomLeftY, hip);
  const armBottomRight = Math.min(planes.armBottomRightY, hip);
  const cells: SliceCell[] = [
    // The arms are the side columns down to the arm's OWN reach (the hand).
    // For a clean R6 import that reach is the hip, exactly as before; for a
    // model whose hands hang past the waist it is lower, so the whole forearm
    // stays on the arm instead of being torn off onto the leg.
    { part: "leftArm", bounds: [[0, -arm, -1, false], [1, armBottomLeft, 1, false]] },
    { part: "rightArm", bounds: [[0, arm, 1, false], [1, armBottomRight, 1, false]] },
    // Above the neck line and inside the neck column.
    {
      part: "head",
      bounds: [
        [0, -neck, 1, false],
        [0, neck, -1, false],
        [1, neckY, 1, false],
      ],
    },
    // The shoulders: above the neck line but outside the neck column. The arm
    // side is open (the arm cell owns it) and the neck side is open too (the
    // head cell owns it), so no face is ever emitted twice.
    {
      part: "torso",
      bounds: [
        [0, -arm, 1, true],
        [0, -neck, -1, true],
        [1, neckY, 1, false],
      ],
    },
    {
      part: "torso",
      bounds: [
        [0, neck, 1, true],
        [0, arm, -1, true],
        [1, neckY, 1, false],
      ],
    },
    // The body's middle: between hip and neck, inside the arms. The hip side is
    // CLOSED (matching the closed arm cells) so the y = hip plane belongs here
    // and to the arms — never to a leg, and never to nothing.
    {
      part: "torso",
      bounds: [
        [0, -arm, 1, true],
        [0, arm, -1, true],
        [1, hip, 1, false],
        [1, neckY, -1, true],
      ],
    },
    // CENTRAL leg column: between the body's centre line and the arm plane,
    // strictly below the hip. The outer edge is OPEN — the arm cell owns the
    // plane x = ±arm wherever the arm reaches, and the OUTER leg cell owns it
    // below that reach — so every face lands on exactly one cell.
    {
      part: "leftLeg",
      bounds: [
        [0, -arm, 1, true],
        [0, 0, -1, true],
        [1, hip, -1, true],
      ],
    },
    {
      part: "rightLeg",
      bounds: [
        [0, arm, -1, true],
        [0, 0, 1, false],
        [1, hip, -1, true],
      ],
    },
    // OUTER leg column: the lateral strip BELOW the arm's reach. This is what
    // carries a splayed foot or a wide shin when the arm stops at the hip
    // (armBottom === hip), and what is left empty when a long arm reaches the
    // whole way down. It closes x = ±arm — the arm cell is bounded above it,
    // the central leg cell is open there — so the seam face is owned once.
    {
      part: "leftLeg",
      bounds: [
        [0, -arm, -1, false],
        [1, armBottomLeft, -1, true],
      ],
    },
    {
      part: "rightLeg",
      bounds: [
        [0, arm, 1, false],
        [1, armBottomRight, -1, true],
      ],
    },
  ];
  return cells;
}

/** One axis of a polygon point, in avatar space, at the given weights. */
function baryOnAxis(bary: Bary, axis: 0 | 1, avatar: readonly THREE.Vector3[]): number {
  return (
    bary[0] * avatar[0].getComponent(axis) +
    bary[1] * avatar[1].getComponent(axis) +
    bary[2] * avatar[2].getComponent(axis)
  );
}

/**
 * Clip a convex polygon, given as weights over one source triangle, against one
 * half-plane of a cell (Sutherland-Hodgman).
 *
 * The crossing is found as `da / (da - db)` — a ratio unchanged when both
 * distances are scaled by the plane's direction — so both sides of a seam
 * compute the identical point on the identical plane and the two pieces meet
 * along ONE edge: no gap to hide, no overlap to trim.
 */
function clipBary(
  poly: readonly Bary[],
  axis: 0 | 1,
  plane: number,
  dir: 1 | -1,
  strict: boolean,
  avatar: readonly THREE.Vector3[],
): Bary[] {
  if (poly.length === 0) return [];
  const distance = (bary: Bary): number => (baryOnAxis(bary, axis, avatar) - plane) * dir;
  const keep = (value: number): boolean => (strict ? value > 0 : value >= 0);

  const out: Bary[] = [];
  for (let index = 0; index < poly.length; index++) {
    const current = poly[index];
    const next = poly[(index + 1) % poly.length];
    const dc = distance(current);
    const dn = distance(next);
    const currentIn = keep(dc);
    if (currentIn) out.push(current);
    if (currentIn !== keep(dn)) {
      const t = dc / (dc - dn);
      out.push([
        current[0] + (next[0] - current[0]) * t,
        current[1] + (next[1] - current[1]) * t,
        current[2] + (next[2] - current[2]) * t,
      ]);
    }
  }
  return out;
}

/**
 * Cut one mesh into body zones, triangle by triangle.
 *
 * A downloaded Roblox character is very often ONE welded (and skinned) mesh:
 * there is no mesh boundary to bind to, so the only way to rig it is to send
 * every triangle to the body part it actually sits on. Each triangle is CLIPPED
 * against the body's own convex cells, whose four planes are read off the
 * MODEL's box (`slicePlanesForBox`) rather than the avatar's fixed ruler — so a
 * model placed at any size is still cut at its own shoulders and hips, and a
 * triangle straddling a seam is split instead of thrown whole to one side. The
 * two pieces then share one straight edge, which is what makes the join read as
 * a solid body instead of a torn one.
 *
 * Clipping carries a point as weights over the ORIGINAL triangle, so the
 * surviving corners are replayed against position, normal, uv and colour alike,
 * and positions are emitted back in model space with the same matrix the
 * whole-mesh path freezes, so the pieces reassemble exactly where the model sat.
 */
function sliceMeshIntoZones(
  mesh: THREE.Mesh,
  matrix: THREE.Matrix4,
  normalMatrix: THREE.Matrix3,
  toAvatar: THREE.Matrix4,
  planes: RigSlicePlanes,
): Map<BodyPartId, THREE.BufferGeometry> {
  const source = mesh.geometry as THREE.BufferGeometry;
  const indexed = source.getIndex();
  const geometry = indexed ? source.toNonIndexed() : source;

  const position = geometry.getAttribute("position") as THREE.BufferAttribute | undefined;
  const normal = geometry.getAttribute("normal") as THREE.BufferAttribute | undefined;
  const uv = geometry.getAttribute("uv") as THREE.BufferAttribute | undefined;
  const color = geometry.getAttribute("color") as THREE.BufferAttribute | undefined;

  const pieces = new Map<BodyPartId, THREE.BufferGeometry>();
  if (!position) {
    if (indexed) geometry.dispose();
    return pieces;
  }

  const cells = sliceCells(planes);
  const hasNormals = !!normal;
  const hasUvs = !!uv;
  const hasColors = !!color;

  // The triangle being cut, corner by corner, in each space it is needed:
  // `root` is where a piece is emitted, `avatar` is where the cut is measured.
  const root: THREE.Vector3[] = [new THREE.Vector3(), new THREE.Vector3(), new THREE.Vector3()];
  const avatar: THREE.Vector3[] = [new THREE.Vector3(), new THREE.Vector3(), new THREE.Vector3()];
  const normalAt: THREE.Vector3[] = [new THREE.Vector3(), new THREE.Vector3(), new THREE.Vector3()];
  const uvAt: [number, number][] = [[0, 0], [0, 0], [0, 0]];
  const colorAt: [number, number, number][] = [[0, 0, 0], [0, 0, 0], [0, 0, 0]];
  const triangleCount = Math.floor(position.count / 3);

  const bins = new Map<BodyPartId, ZoneGeometry>();
  const binOf = (part: BodyPartId): ZoneGeometry => {
    let bin = bins.get(part);
    if (!bin) {
      bin = { positions: [], normals: [], uvs: [], colors: [], hasNormals, hasUvs, hasColors };
      bins.set(part, bin);
    }
    return bin;
  };

  /** Add one corner of a clipped polygon to a part's bin. Every attribute of the
   *  source triangle is read through the same weights the clip carried, so the
   *  split halves keep position, normal, uv and colour in step. */
  const emitCorner = (bin: ZoneGeometry, bary: Bary): void => {
    const w0 = bary[0];
    const w1 = bary[1];
    const w2 = bary[2];
    bin.positions.push(
      w0 * root[0].x + w1 * root[1].x + w2 * root[2].x,
      w0 * root[0].y + w1 * root[1].y + w2 * root[2].y,
      w0 * root[0].z + w1 * root[1].z + w2 * root[2].z,
    );
    if (bin.hasNormals) {
      const nx = w0 * normalAt[0].x + w1 * normalAt[1].x + w2 * normalAt[2].x;
      const ny = w0 * normalAt[0].y + w1 * normalAt[1].y + w2 * normalAt[2].y;
      const nz = w0 * normalAt[0].z + w1 * normalAt[1].z + w2 * normalAt[2].z;
      const length = Math.hypot(nx, ny, nz) || 1;
      bin.normals.push(nx / length, ny / length, nz / length);
    }
    if (bin.hasUvs) {
      bin.uvs.push(
        w0 * uvAt[0][0] + w1 * uvAt[1][0] + w2 * uvAt[2][0],
        w0 * uvAt[0][1] + w1 * uvAt[1][1] + w2 * uvAt[2][1],
      );
    }
    if (bin.hasColors) {
      bin.colors.push(
        w0 * colorAt[0][0] + w1 * colorAt[1][0] + w2 * colorAt[2][0],
        w0 * colorAt[0][1] + w1 * colorAt[1][1] + w2 * colorAt[2][1],
        w0 * colorAt[0][2] + w1 * colorAt[1][2] + w2 * colorAt[2][2],
      );
    }
  };

  // --- Cut: every triangle against every cell; straddlers are split ----------
  for (let triangle = 0; triangle < triangleCount; triangle++) {
    for (let corner = 0; corner < 3; corner++) {
      const vertex = triangle * 3 + corner;
      // `root` holds model-space points, so the mesh's own matrix goes on here,
      // once. Emitting from raw geometry space laid every glb skin on its back.
      root[corner].fromBufferAttribute(position, vertex).applyMatrix4(matrix);
      avatar[corner].copy(root[corner]).applyMatrix4(toAvatar);
      if (normal) normalAt[corner].fromBufferAttribute(normal, vertex).applyMatrix3(normalMatrix);
      if (uv) uvAt[corner] = [uv.getX(vertex), uv.getY(vertex)];
      if (color) {
        colorAt[corner] = [color.getX(vertex), color.getY(vertex), color.getZ(vertex)];
      }
    }

    for (const cell of cells) {
      let poly: readonly Bary[] = TRIANGLE_BARY;
      for (const [axis, plane, dir, strict] of cell.bounds) {
        poly = clipBary(poly, axis, plane, dir, strict, avatar);
        if (poly.length === 0) break;
      }
      if (poly.length < 3) continue;
      const bin = binOf(cell.part);
      for (let corner = 1; corner + 1 < poly.length; corner++) {
        emitCorner(bin, poly[0]);
        emitCorner(bin, poly[corner]);
        emitCorner(bin, poly[corner + 1]);
      }
    }
  }

  if (indexed) geometry.dispose();

  for (const [part, bin] of bins) {
    if (bin.positions.length === 0) continue;
    const geometryOut = new THREE.BufferGeometry();
    geometryOut.setAttribute("position", new THREE.Float32BufferAttribute(bin.positions, 3));
    if (bin.hasNormals && bin.normals.length === bin.positions.length) {
      geometryOut.setAttribute("normal", new THREE.Float32BufferAttribute(bin.normals, 3));
    } else {
      geometryOut.computeVertexNormals();
    }
    if (bin.hasUvs && bin.uvs.length === (bin.positions.length / 3) * 2) {
      geometryOut.setAttribute("uv", new THREE.Float32BufferAttribute(bin.uvs, 2));
    }
    if (bin.hasColors && bin.colors.length === bin.positions.length) {
      geometryOut.setAttribute("color", new THREE.Float32BufferAttribute(bin.colors, 3));
    }
    geometryOut.computeBoundingSphere();
    pieces.set(part, geometryOut);
  }
  return pieces;
}

/**
 * The one model-space → avatar-space transform a whole rig shares.
 *
 * Placement and cutting must agree on it exactly: it decides where a piece sits
 * AND which body zone a triangle lands in. Deriving both from a single matrix is
 * what keeps every cut seam on the real joint — the failure that used to split a
 * character in half was cutting on the model's own proportions while placing it
 * on the avatar's.
 */
function avatarSpaceTransform(
  centre: THREE.Vector3,
  size: THREE.Vector3,
  fit: number,
  scale: Vec3,
  rotation: Vec3,
  offset: Vec3,
): { toAvatar: THREE.Matrix4; turn: THREE.Quaternion; groupScale: THREE.Vector3 } {
  const modelHeight = Math.max(size.y, 1e-4);
  const uniform = (AVATAR_SIZE_Y / modelHeight) * fit;
  const groupScale = new THREE.Vector3(
    scale.x * uniform,
    scale.y * uniform,
    scale.z * uniform,
  );
  const turn = new THREE.Quaternion().setFromEuler(
    new THREE.Euler(rotation.x * DEG_TO_RAD, rotation.y * DEG_TO_RAD, rotation.z * DEG_TO_RAD),
  );
  const toAvatar = new THREE.Matrix4()
    .makeTranslation(offset.x, AVATAR_CENTER_Y + offset.y, offset.z)
    .multiply(new THREE.Matrix4().makeRotationFromQuaternion(turn))
    .multiply(new THREE.Matrix4().makeScale(groupScale.x, groupScale.y, groupScale.z))
    .multiply(new THREE.Matrix4().makeTranslation(-centre.x, -centre.y, -centre.z));
  return { toAvatar, turn, groupScale };
}

/** One lateral triangle's vertical span in avatar units: [bottom, top]. */
type ReachSpan = readonly [minY: number, maxY: number];

/**
 * Lowest y the arm on ONE side still reaches, read off the mesh itself.
 *
 * The lateral triangles of one side are sorted and merged into vertical RUNS,
 * joining two runs whenever the hole between them is narrower than
 * `RIG_ARM_REACH_GAP`. The arm is the run whose TOP is highest — the shoulder is
 * the top of the body — and its bottom is the arm's reach. A splayed foot or a
 * wide shin is a separate run far below, so it never extends the arm; a hand
 * that hangs past the waist is part of the shoulder run, so it does.
 *
 * The result is never raised above `fallback` (the hip): when the arm already
 * stops at or above the hip the caller keeps the plain flat cut it always had.
 */
function armReachBottom(spans: readonly ReachSpan[], fallback: number): number {
  if (spans.length === 0) return fallback;
  const sorted = [...spans].sort((a, b) => a[0] - b[0]);
  const runs: [number, number][] = [];
  for (const [lo, hi] of sorted) {
    const last = runs[runs.length - 1];
    if (last && lo - last[1] <= RIG_ARM_REACH_GAP) {
      if (hi > last[1]) last[1] = hi;
    } else {
      runs.push([lo, hi]);
    }
  }
  let top = runs[0];
  for (const run of runs) if (run[1] > top[1]) top = run;
  return Math.min(top[0], fallback);
}

/**
 * The cut planes of a model, with each arm's reach lowered to where that arm's
 * OWN geometry ends.
 *
 * A fixed hip bound cannot tell the two lateral-below-hip shapes apart: an arm
 * whose hand hangs past the waist, and a foot splayed as wide as an arm. The
 * flat bound picks one and tears the other. Measuring each arm's reach off the
 * mesh is what lets both work — see `armReachBottom`.
 *
 * Triangles are taken into AVATAR space through the very matrix the rig places
 * pieces through, so the reach is measured in the same frame the cut is, and a
 * face lying exactly ON the torso's side (`|x| === armHalfX`) is left to the
 * torso rather than counted as lateral.
 */
function armReachPlanes(
  planes: RigSlicePlanes,
  meshes: readonly THREE.Mesh[],
  rootInverse: THREE.Matrix4,
  toAvatar: THREE.Matrix4,
): RigSlicePlanes {
  const left: ReachSpan[] = [];
  const right: ReachSpan[] = [];
  const matrix = new THREE.Matrix4();
  const meshMatrix = new THREE.Matrix4();
  const point = new THREE.Vector3();
  for (const mesh of meshes) {
    const geometry = mesh.geometry as THREE.BufferGeometry;
    const position = geometry.getAttribute("position") as THREE.BufferAttribute | undefined;
    if (!position) continue;
    meshMatrix.multiplyMatrices(rootInverse, mesh.matrixWorld);
    matrix.multiplyMatrices(toAvatar, meshMatrix);
    const index = geometry.getIndex();
    const total = index ? index.count : position.count;
    for (let corner = 0; corner + 2 < total; corner += 3) {
      let cx = 0;
      let minY = Infinity;
      let maxY = -Infinity;
      for (let k = 0; k < 3; k++) {
        const vertex = index ? index.getX(corner + k) : corner + k;
        point.fromBufferAttribute(position, vertex).applyMatrix4(matrix);
        cx += point.x;
        if (point.y < minY) minY = point.y;
        if (point.y > maxY) maxY = point.y;
      }
      // Strictly past the arm plane, by a hair: a face lying ON the torso's
      // side belongs to the torso / leg, and counting it would bridge the arm's
      // run to a splayed leg far below and drag the reach to the floor.
      if (Math.abs(cx) > planes.armHalfX * 3 * 1.002) {
        (cx < 0 ? left : right).push([minY, maxY]);
      }
    }
  }
  return {
    ...planes,
    armBottomLeftY: armReachBottom(left, planes.armBottomLeftY),
    armBottomRightY: armReachBottom(right, planes.armBottomRightY),
  };
}

/**
 * Split a model into one group per body part.
 *
 * Each group is placed so that the model, reassembled inside them, sits on the
 * avatar's body exactly where the plain whole-model placement would have put it
 * — only now each piece can follow its own limb. Nothing about the model's own
 * geometry is rewritten: a plain mesh keeps its model-space matrix, and a mesh
 * that has to be cut (`slice`) gets its triangles baked into that same space.
 * Sheared or scaled exports therefore stay intact.
 */
export function buildRigGroups(
  root: THREE.Object3D,
  options: RigBuildOptions,
): RigBuildResult {
  const meshes = meshList(root);
  const bindings = options.bindings;
  const scale = options.scale ?? { x: 1, y: 1, z: 1 };
  const rotation = options.rotation ?? { x: 0, y: 0, z: 0 };
  const offset = options.offset ?? { x: 0, y: 0, z: 0 };
  const fit = Number.isFinite(options.fit) && (options.fit as number) > 0 ? (options.fit as number) : 1;
  const slice = options.slice === true;
  const partTransforms = options.partTransforms;
  const zoneOverrides = options.zoneOverrides;

  root.updateMatrixWorld(true);
  const rootInverse = new THREE.Matrix4().copy(root.matrixWorld).invert();
  const box = new THREE.Box3().setFromObject(root);
  const size = new THREE.Vector3();
  box.getSize(size);
  const centre = new THREE.Vector3();
  box.getCenter(centre);

  // One transform for the whole rig: the pieces are placed through it and the
  // cut seams are chosen through it, so the two can never disagree.
  const { toAvatar, turn, groupScale } = avatarSpaceTransform(
    centre,
    size,
    fit,
    scale,
    rotation,
    offset,
  );
  // Where the model's own origin lands in avatar space — the one translation
  // every part group shares, so the pieces cannot drift apart.
  const base = new THREE.Vector3().applyMatrix4(toAvatar);

  const groups = new Map<BodyPartId, THREE.Group>();
  const ensureGroup = (part: BodyPartId): THREE.Group => {
    let group = groups.get(part);
    if (!group) {
      const pivot = BODY_PART_PIVOTS[part];
      group = new THREE.Group();
      group.name = `rig:${part}`;
      group.userData.rigBodyPart = part;
      // Where the piece sits with no author tuning: the whole model reassembled
      // in avatar space, expressed in this limb's own frame.
      group.position.set(base.x - pivot.x, base.y - pivot.y, base.z - pivot.z);
      group.quaternion.copy(turn);
      group.scale.copy(groupScale);
      applyPartTransform(group, partTransforms?.[part], turn, groupScale, base, pivot);
      group.matrixAutoUpdate = true;
      groups.set(part, group);
    }
    return group;
  };

  const spanY = Math.max(size.y, 1e-4);
  const normalMatrix = new THREE.Matrix3();
  const seen = new Set<BodyPartId>();
  // The cut follows the MODEL's own box, so a scaled-up import is still split at
  // its own shoulders and hips instead of the avatar's fixed ruler. The panels
  // read their zone report off this very box, so the two cannot disagree.
  const slicePlanes = armReachPlanes(
    slicePlanesForBox(avatarBoxOf(box, toAvatar)),
    meshes,
    rootInverse,
    toAvatar,
  );

  meshes.forEach((mesh, index) => {
    const matrix = new THREE.Matrix4().multiplyMatrices(rootInverse, mesh.matrixWorld);

    if (slice && meshHeightFraction(mesh, spanY) >= SLICE_MIN_HEIGHT) {
      normalMatrix.getNormalMatrix(matrix);
      const pieces = sliceMeshIntoZones(mesh, matrix, normalMatrix, toAvatar, slicePlanes);
      if (pieces.size > 0) {
        const zoneMap = zoneOverrides?.[String(index)];
        for (const [piecePart, geometry] of pieces) {
          // The author may weld a zone onto another body part (mesh 0's left arm
          // is really the torso, say). Anything else rides its own zone.
          const override = zoneMap?.[piecePart];
          const targetPart = isBodyPartId(override) ? override : piecePart;
          seen.add(targetPart);
          const piece = new THREE.Mesh(geometry, mesh.material);
          piece.castShadow = true;
          piece.receiveShadow = true;
          piece.userData.rigZone = piecePart;
          ensureGroup(targetPart).add(piece);
        }
        return;
      }
    }

    const part = bindings[index] ?? "torso";
    seen.add(part);
    // Skinned meshes need their skeleton, which does not survive the split;
    // a plain mesh frozen at the bind-pose matrix renders the model as exported
    // instead of collapsing to a point.
    const target: THREE.Mesh = (mesh as THREE.SkinnedMesh).isSkinnedMesh
      ? new THREE.Mesh(mesh.geometry, mesh.material)
      : mesh;
    target.matrixAutoUpdate = false;
    target.matrix.copy(matrix);
    target.castShadow = true;
    target.receiveShadow = true;
    ensureGroup(part).add(target);
  });

  return { groups, rigged: seen.size > 1, meshCount: meshes.length };
}

/** Parent every rig group to the matching limb of a live avatar. Returns the
 *  groups that were added so the caller can detach and dispose them later. */
export function attachRigToAvatar(
  groups: Map<BodyPartId, THREE.Group>,
  avatar: RigAvatar,
): THREE.Group[] {
  const added: THREE.Group[] = [];
  for (const [part, group] of groups) {
    const anchor = avatar[part] ?? avatar.torso;
    anchor.add(group);
    added.push(group);
  }
  return added;
}

/**
 * An invisible avatar used to place a rigged model in avatar space without a
 * body: the thumbnail renderer and the numeric tests attach the rig to this so
 * they produce the very same pose the live preview does.
 */
export function createRigStandIn(): { root: THREE.Group; avatar: RigAvatar } {
  const root = new THREE.Group();
  const make = (part: BodyPartId): THREE.Group => {
    const pivot = BODY_PART_PIVOTS[part];
    const node = new THREE.Group();
    node.position.set(pivot.x, pivot.y, pivot.z);
    root.add(node);
    return node;
  };
  return {
    root,
    avatar: {
      head: make("head"),
      torso: make("torso"),
      leftArm: make("leftArm"),
      rightArm: make("rightArm"),
      leftLeg: make("leftLeg"),
      rightLeg: make("rightLeg"),
    },
  };
}

/**
 * Give every mesh without normals real vertex normals.
 *
 * An OBJ exported without `vn` records has no normal attribute at all, and
 * three.js then shades the surface with whatever the last shader wrote — which
 * is what makes a downloaded model look like flat card. Computing smooth
 * normals is what turns it back into a lit solid. Returns how many geometries
 * were fixed (useful for tests and diagnostics).
 */
export function ensureMeshNormals(root: THREE.Object3D): number {
  let fixed = 0;
  root.traverse((child) => {
    const mesh = child as THREE.Mesh;
    if (!mesh.isMesh || !mesh.geometry) return;
    const geometry = mesh.geometry as THREE.BufferGeometry;
    if (geometry.getAttribute("normal")) return;
    geometry.computeVertexNormals();
    fixed += 1;
  });
  return fixed;
}
// ---------------------------------------------------------------------------
// Joint hiding — the "never shows a gap" half of the rig
//
// The weld only ever pushes geometry a fixed distance across a seam, which
// covers the handful of degrees it was sized for and nothing more. A walk cycle
// reaches ~34° and the jump pose ~46°, and past the weld's reach a wedge of
// daylight opens between the torso and the limb — the "parts come apart when you
// jump" the rig kept being reported for.
//
// A ball centred exactly ON the joint cannot move when the limb turns about that
// joint, so it closes that wedge at ANY angle, which is why Roblox caps an R15
// limb with a sphere centred on its pivot. These covers are that sphere: placed
// through the part group's own avatar-space matrix, so they land on the pivot
// whether the piece was nudged, turned or scaled, and coloured from the piece's
// own material so they read as part of the limb rather than a ball stuck on it.
// ---------------------------------------------------------------------------

/** The parts whose joints are worth capping: exactly the ones the avatar
 *  animates. The head and the torso never turn, so a ball on their pivot would
 *  be invisible *and* pointless. */
export const RIG_JOINT_COVER_PARTS: readonly BodyPartId[] = [
  "leftArm",
  "rightArm",
  "leftLeg",
  "rightLeg",
];

export interface RigJointCoverOptions {
  /** Radius multiplier: a number for all parts, or one per part. 1 = the R6
   *  joint radius (half a limb's thickness); 0 leaves that part uncapped. */
  radiusScale?: number | Partial<Record<BodyPartId, number>>;
  /** Force one colour instead of reading each piece's own material. */
  color?: THREE.Color | null;
}

/**
 * The first `MeshStandardMaterial` under a subtree, or `null`.
 *
 * Kept as its own function on purpose: a `let` that is assigned inside a
 * `traverse` callback is narrowed to its initial `null` by TypeScript (the
 * callback's assignment is not tracked in control flow), so every later read
 * collapses to `never`. A separate function with an explicit return type fixes
 * that without weakening any type.
 */
function firstStandardMaterial(root: THREE.Object3D): THREE.MeshStandardMaterial | null {
  let found: THREE.MeshStandardMaterial | null = null;
  root.traverse((child) => {
    if (found) return;
    const mesh = child as THREE.Mesh;
    if (!mesh.isMesh) return;
    const material = mesh.material as THREE.Material | THREE.Material[] | undefined;
    const first = Array.isArray(material) ? material[0] : material;
    if (first && (first as THREE.MeshStandardMaterial).isMeshStandardMaterial) {
      found = first as THREE.MeshStandardMaterial;
    }
  });
  return found;
}

/** A material for a joint ball: the piece's own look, so the cap blends in. */
function coverMaterial(group: THREE.Object3D, forced?: THREE.Color | null): THREE.MeshStandardMaterial {
  const source = firstStandardMaterial(group);
  const material = new THREE.MeshStandardMaterial({
    color: forced ? forced.clone() : source ? source.color.clone() : new THREE.Color(0xb4b4b4),
    roughness: source?.roughness ?? 0.55,
    metalness: source?.metalness ?? 0,
  });
  // Carry the item's own texture across when there is one: a painted limb keeps
  // its paint at the joint instead of turning into a flat coloured ball.
  if (!forced && source?.map) material.map = source.map;
  return material;
}

/**
 * Radius of the joint ball for one limb, taken from the limb's OWN thickness.
 *
 * The R6 ball radius is half an R6 limb, so a fixed ball hides the shoulder
 * wedge only while the model's arm is exactly that thick. An imported character
 * is usually chunkier, and there the fixed ball ends up narrower than the seam
 * it has to cover — the jump gap the rig kept being reported for. A limb is
 * elongated along its own axis, so its avatar-space box is (thickness, length,
 * depth) in some order and the axis is the LONGEST side; the ball then wants
 * half of the larger of the two cross-section sides, so it stays flush with the
 * limb whichever way that limb turns and reads as part of it rather than a ball
 * stuck on. Falls back to the R6 radius when the piece has no geometry.
 */
function limbJointRadius(group: THREE.Object3D, pivot: Vec3): number {
  const box = partAvatarBox(group, pivot);
  if (box.isEmpty()) return RIG_JOINT_COVER_RADIUS;
  const size = box.getSize(new THREE.Vector3());
  const dims = [size.x, size.y, size.z].sort((a, b) => a - b);
  const cross = dims[1];
  if (!(cross > 0)) return RIG_JOINT_COVER_RADIUS;
  return 0.5 * cross;
}

/**
 * Cap every animated joint with a ball centred exactly on its pivot.
 *
 * Returns the meshes that were added, so a caller can remove them again (the
 * studio preview rebuilds the rig on every tuning change). Pass the groups the
 * rig was built into — the state after `buildRigGroups`, before or after
 * `attachRigToAvatar`; the balls are placed from each group's own local matrix,
 * which the limb's animation does not touch.
 */
export function coverRigJoints(
  groups: Map<BodyPartId, THREE.Group>,
  options: RigJointCoverOptions = {},
): THREE.Mesh[] {
  const added: THREE.Mesh[] = [];
  for (const part of RIG_JOINT_COVER_PARTS) {
    const group = groups.get(part);
    if (!group) continue;
    const scale =
      typeof options.radiusScale === "number"
        ? options.radiusScale
        : options.radiusScale?.[part] ?? 1;
    if (!(scale > 0)) continue;

    const pivot = BODY_PART_PIVOTS[part];
    // Sized from the limb itself, so a chunkier-than-R6 arm still gets a ball
    // wide enough to close its shoulder; the slider multiplies that.
    const radius = limbJointRadius(group, pivot) * clampTo(scale, 0, RIG_JOINT_COVER_MAX_SCALE);

    // The limb group's own matrix is expressed in the limb's frame, whose origin
    // is the pivot; prepending that pivot gives the piece's avatar-space matrix,
    // the same one the whole rig is placed through.
    group.updateMatrix();
    const toAvatar = new THREE.Matrix4()
      .makeTranslation(pivot.x, pivot.y, pivot.z)
      .multiply(group.matrix);

    const cover = new THREE.Mesh(
      new THREE.SphereGeometry(1, 20, 14),
      coverMaterial(group, options.color),
    );
    cover.name = `rigJoint:${part}`;
    cover.userData.rigJointCover = part;
    cover.castShadow = false;
    cover.receiveShadow = false;
    // Local matrix = (avatar matrix)⁻¹ · translate(pivot) · scale(radius), so the
    // ball's WORLD centre is the pivot and its world radius is `radius`, whatever
    // the piece's own nudge / turn / scale is. Because it is centred on the point
    // the limb turns about, the limb's rotation leaves it exactly where it is.
    cover.matrixAutoUpdate = false;
    cover.matrix
      .copy(toAvatar)
      .invert()
      .multiply(new THREE.Matrix4().makeTranslation(pivot.x, pivot.y, pivot.z))
      .multiply(new THREE.Matrix4().makeScale(radius, radius, radius));
    group.add(cover);
    added.push(cover);
  }
  return added;
}

// ---------------------------------------------------------------------------
// Fitting a T-posed model onto the R6 body
//
// A downloaded character is usually exported in a T-pose: the arms point
// straight out. The R6 pivot then sits in the MIDDLE of each arm, so animating
// the arm spins it about its own centre and it reads as a piece flying off the
// body. What the model needs is not a nudge but a RIG: turn each arm down about
// the shoulder it actually has, and slide it back so it sits where an R6 arm
// sits. Both numbers follow from the piece's own geometry, so the studio can
// work them out instead of asking the author to eyeball six sliders.
// ---------------------------------------------------------------------------

/** Avatar-space bounds of one part group, as placed by `buildRigGroups`.
 *
 *  The pivot is prepended to the group's OWN matrix, the same way
 *  `coverRigJoints` does it, instead of reading `setFromObject`'s world box. A
 *  group that has not been through `attachRigToAvatar` yet is a root node, so
 *  its world box is the AVATAR box shifted by `-pivot`; reading that as avatar
 *  space makes the solver place every shoulder a whole pivot off, which is why
 *  a T-posed arm came out folded beside the torso instead of onto it. Going
 *  through the pivot makes the answer identical whether or not the rig has been
 *  attached. */
function partAvatarBox(group: THREE.Object3D, pivot: Vec3): THREE.Box3 {
  group.updateMatrix();
  const toAvatar = new THREE.Matrix4()
    .makeTranslation(pivot.x, pivot.y, pivot.z)
    .multiply(group.matrix);
  const box = new THREE.Box3();
  const corner = new THREE.Vector3();
  group.traverse((child) => {
    const mesh = child as THREE.Mesh;
    if (!mesh.isMesh || !mesh.geometry) return;
    const geometry = mesh.geometry as THREE.BufferGeometry;
    if (!geometry.boundingBox) geometry.computeBoundingBox();
    const local = geometry.boundingBox;
    if (!local) return;
    mesh.updateMatrix();
    const matrix = new THREE.Matrix4().multiplyMatrices(toAvatar, mesh.matrix);
    // The eight corners of the geometry's own box, pushed to avatar space — the
    // same measure `Box3.setFromObject` takes, minus the wrong frame.
    for (let cornerIndex = 0; cornerIndex < 8; cornerIndex++) {
      corner
        .set(
          cornerIndex & 1 ? local.max.x : local.min.x,
          cornerIndex & 2 ? local.max.y : local.min.y,
          cornerIndex & 4 ? local.max.z : local.min.z,
        )
        .applyMatrix4(matrix);
      box.expandByPoint(corner);
    }
  });
  return box;
}

/**
 * Work out the tuning that turns a T-posed piece into an R6 one.
 *
 * For each arm: the joint goes to the shoulder — the arm turns 90° about it so
 * it hangs down, and it slides back by (pivot − joint) so its shoulder lands
 * exactly on the R6 pivot, which is where the avatar animates it. The joint's
 * height is solved so the arm's INNER face lands ON the torso's own side face —
 * the R6 seam, gap 0 and overlap 0 — rather than at the arm's mid-height, which
 * left a hole as wide as the arm is thick on a thin-skinned import. For each
 * leg: the joint goes to the top of the leg and the leg slides so that top sits
 * on the hip line. Every piece keeps its own geometry; only where it hangs from
 * changes.
 *
 * Returns `undefined` when there is nothing to solve (no limb groups at all).
 */
export function solveRigPose(groups: Map<BodyPartId, THREE.Group>): RigPartTransforms | undefined {
  if (groups.size === 0) return undefined;
  const out: RigPartTransforms = {};
  // The torso's side faces, measured once and RAW (before any of this stance is
  // applied): a shoulder has to sit exactly on one of them. The torso is not one
  // of the parts this solver writes to, so reading it here always sees the
  // author's own placement. A rig with no torso group falls back to the R6
  // half-width, which is that same face for an R6-proportioned body.
  const torso = groups.get("torso");
  const torsoBox = torso ? partAvatarBox(torso, BODY_PART_PIVOTS.torso) : undefined;
  const torsoFace = torsoBox && !torsoBox.isEmpty() ? torsoBox : undefined;
  const torsoLeftFace = torsoFace ? torsoFace.min.x : -RIG_TORSO_HALF_X;
  const torsoRightFace = torsoFace ? torsoFace.max.x : RIG_TORSO_HALF_X;

  for (const part of RIG_JOINT_COVER_PARTS) {
    const group = groups.get(part);
    if (!group) continue;
    const pivot = BODY_PART_PIVOTS[part];
    // The box is read in AVATAR space (the pivot is baked in), which is the only
    // frame the pivots this solver compares against are expressed in.
    const box = partAvatarBox(group, pivot);
    if (box.isEmpty()) continue;
    const centre = box.getCenter(new THREE.Vector3());

    let joint: Vec3;
    let rot: Vec3 | undefined;
    if (part === "leftArm" || part === "rightArm") {
      // The shoulder is the centre of the arm's INNER face: the face pressed
      // against the torso. Left arms put it at the box's +x side, right arms at
      // its −x side — the same side the torso is on.
      const innerX = part === "leftArm" ? box.max.x : box.min.x;
      // Turning the arm down about its shoulder sweeps its INNER face along X
      // with the arm's HEIGHT — for a left arm x' = pivot.x − (p.y − joint.y) —
      // so the seam is closed by where joint.y sits, not by how wide the arm is.
      // Solving that for x' = the torso's own side face lands the inner face
      // exactly on the torso, and putting the SAME face on both sides of the
      // equation is what makes the contact survive any arm thickness. The old
      // `joint.y = centre.y` ignored the arm's height and left the hole.
      const face = part === "leftArm" ? torsoLeftFace : torsoRightFace;
      const jointY =
        part === "leftArm" ? face - pivot.x + box.min.y : pivot.x + box.min.y - face;
      joint = { x: innerX, y: jointY, z: centre.z };
      // Turn the arm down about that shoulder (+90° sends a left arm's −x
      // direction to −y; a right arm needs the mirror).
      rot = { x: 0, y: 0, z: part === "leftArm" ? 90 : -90 };
    } else {
      // A leg is already vertical in every pose worth supporting: only its hip
      // end has to be found, and that is the top of the piece.
      joint = { x: centre.x, y: box.max.y, z: centre.z };
    }

    // Sliding by (pivot − joint) puts the piece's own joint exactly where the
    // avatar turns it, so the pose is right AND the limb folds where it is
    // animated — which is what stops the parts coming apart in flight.
    const transform: RigPartTransform = {
      joint: { x: joint.x - pivot.x, y: joint.y - pivot.y, z: joint.z - pivot.z },
      pos: { x: pivot.x - joint.x, y: pivot.y - joint.y, z: pivot.z - joint.z },
    };
    if (rot) transform.rot = rot;
    out[part] = transform;
  }

  return Object.keys(out).length ? out : undefined;
}

/**
 * Drop a T-posed model's arms into the R6 stance, IN PLACE, on groups that
 * `buildRigGroups` has already produced.
 *
 * This is the difference between a downloaded character standing on the avatar
 * and one lying across it. A T-posed export points its arms straight out, so the
 * R6 arm pivot (±1.5S) lands in the MIDDLE of the arm: the avatar then turns the
 * arm around its own centre, which reads as a piece flying off the shoulder the
 * moment the model walks or jumps. The fold turns each such arm 90° down about
 * the shoulder its own geometry implies and slides it so its inner face lands on
 * the torso's side face — the exact R6 seam, gap 0.
 *
 * It is deliberately narrow, so it can never break a model that was already
 * right:
 *
 *  * Only the TWO ARMS are ever touched. The head, torso and legs are left
 *    exactly as exported — every real item measured so far already stands them
 *    correctly.
 *  * Only an arm that is WIDER than it is tall is folded. A hanging R6 / A-pose
 *    arm is the other way round and is skipped, so an already-correct model is
 *    untouched.
 *  * An arm the author has tuned by hand (`partTransforms[part]`) is never
 *    second-guessed.
 *  * The fold is IDEMPOTENT: after it, the arm hangs and is therefore taller
 *    than it is wide, so a second call finds nothing to do and returns `[]`.
 *
 * Returns the parts it actually folded, so the studio can report it and the
 * tests can assert it.
 */
export function foldTposedArms(
  groups: Map<BodyPartId, THREE.Group>,
  partTransforms?: RigPartTransforms,
): BodyPartId[] {
  const folded: BodyPartId[] = [];
  // The stance the limbs' OWN geometry implies — the same numbers the studio's
  // "R6 stance" button writes as author tuning, applied here instead of stored.
  const solved = solveRigPose(groups);
  if (!solved) return folded;

  for (const part of ["leftArm", "rightArm"] as const) {
    const group = groups.get(part);
    if (!group) continue;
    // The author tuned this arm — leave their placement alone.
    if (partTransforms?.[part]) continue;
    const pivot = BODY_PART_PIVOTS[part];
    const box = partAvatarBox(group, pivot);
    if (box.isEmpty()) continue;
    const size = box.getSize(new THREE.Vector3());
    // Hanging arm (already R6 / A-pose) — the one shape that must NOT be folded.
    if (!(size.x > size.y * T_POSE_ARM_ASPECT)) continue;
    const transform = solved[part];
    if (!transform) continue;
    // The group is still "clean" (position = base − pivot), so the piece's own
    // origin is recovered from it and the stance is applied through the very
    // `applyPartTransform` the authored tuning uses — one code path, no drift.
    const base = new THREE.Vector3(
      group.position.x + pivot.x,
      group.position.y + pivot.y,
      group.position.z + pivot.z,
    );
    applyPartTransform(
      group,
      transform,
      group.quaternion.clone(),
      group.scale.clone(),
      base,
      pivot,
    );
    folded.push(part);
  }
  return folded;
}

/** Just the joints a model's own geometry implies, with no pose change: the
 *  hinge of each limb, for an author who wants to do the turning themselves. */
export function suggestRigJoints(
  groups: Map<BodyPartId, THREE.Group>,
): Partial<Record<BodyPartId, Vec3>> | undefined {
  const solved = solveRigPose(groups);
  if (!solved) return undefined;
  const out: Partial<Record<BodyPartId, Vec3>> = {};
  for (const [part, transform] of Object.entries(solved)) {
    if (transform?.joint) out[part as BodyPartId] = transform.joint;
  }
  return Object.keys(out).length ? out : undefined;
}

/**
 * Avatar-space bounds of one part group, or `undefined` when that part carries
 * no geometry.
 *
 * `solveRigPose` always turns both arms 90° down, which is right for the
 * downloaded T-posed character it was written for and wrong for an R6 model
 * that already hangs its arms down — applying it there would break a model that
 * was already correct. The only way a caller can tell the two apart is the
 * arm's own shape, and this is that shape in the frame the solver measures in:
 * a T-posed arm is far wider than it is tall, a hanging one the other way
 * round. Exported so the studio's "build the R6 stance" button can take that
 * decision without re-deriving the avatar-space box a second time (a second
 * derivation is how the two frames drifted apart the last time).
 */
export function partAvatarBounds(
  groups: Map<BodyPartId, THREE.Group>,
  part: BodyPartId,
): THREE.Box3 | undefined {
  const group = groups.get(part);
  if (!group) return undefined;
  const box = partAvatarBox(group, BODY_PART_PIVOTS[part]);
  return box.isEmpty() ? undefined : box;
}
