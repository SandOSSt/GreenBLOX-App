// Collision shape of an imported 3D model.
//
// A model used to collide as ONE axis-aligned box the size of its bounding
// box — a house became a solid block you could not walk into, and the
// translucent placeholder box was the only thing the player ever touched.
// This module derives the real shape: the model's surface is rasterised into
// a voxel grid, then the occupied cells are greedy-merged into a handful of
// axis-aligned boxes. Walls stay solid, rooms stay hollow, doorways stay
// passable — exactly the silhouette the editor draws.
//
// The same file exists in `greenblox-studio` (src/engine/models/modelCollision.ts)
// and MUST stay byte-identical: the editor draws the boxes this module builds
// and the launcher collides against them, so a divergence would make the
// Studio preview lie about the game.
//
// The voxel rasteriser uses the separating-axis triangle/box test from
// Akenine-Möller's "Fast 3D Triangle-Box Overlap Testing", so a thin wall
// becomes a one-voxel-thick sheet instead of a solid slab and a large floor
// triangle leaves no holes.

import * as THREE from "three";

/** An axis-aligned box in the coordinate space the caller asked for. */
export interface CollisionBox {
  min: { x: number; y: number; z: number };
  max: { x: number; y: number; z: number };
}

export interface ModelCollisionOptions {
  /** Target ceiling on the number of boxes. The grid is coarsened until the
   *  merged count fits, so a busy model degrades to fewer, fatter boxes. */
  maxBoxes?: number;
  /** Ceiling on the voxel grid volume (cells). Protects against an enormous
   *  or heavily non-uniform model allocating a huge buffer. */
  maxCells?: number;
  /** Models above this triangle count are not rasterised at all (the caller
   *  keeps its bounding-box collider). Keeps a pathological export from
   *  freezing the load. */
  maxTriangles?: number;
  /** Where the voxel grid starts, as a fraction of the model's largest extent.
   *  1/128 keeps a door-width gap open on a house-sized model. */
  resolution?: number;
}

const DEFAULT_MAX_BOXES = 900;
const DEFAULT_MAX_CELLS = 4_000_000;
const DEFAULT_MAX_TRIANGLES = 300_000;
const DEFAULT_RESOLUTION = 128;
/** How much the voxel grows on every retry — ~1.8× keeps the retries coarse
 *  enough to actually reduce the box count while staying recognisable. */
const COARSEN_FACTOR = 1.8;
const MAX_ATTEMPTS = 6;
/** Hard ceiling on triangle/box tests per attempt. A model that would exceed
 *  it is coarsened and retried, so a heavy mesh degrades instead of vanishing. */
const MAX_TRIANGLE_TESTS = 40_000_000;
/** Above this many voxels the tighten pass is skipped: the six Float32Arrays
 *  it needs would cost more memory than the extra fidelity is worth. */
const TIGHTEN_CELL_LIMIT = 1_000_000;
/** Floor on a collision box's thickness, as a fraction of the voxel. A wall
 *  modelled as a single sheet of triangles has zero thickness along its
 *  normal, and a zero-thickness collider is both unphysical and easy to tunnel
 *  through, so every box is padded out to at least this much — then clamped to
 *  the model's own bounds, so the hitbox can never grow past the model. */
const MIN_THICKNESS_RATIO = 0.35;

/** A triangle soup in the root's local space, packed xyz per vertex. */
interface TriangleSoup {
  data: Float32Array;
  count: number;
  /** Number of meshes the triangles came from (0 means nothing drawable). */
  meshes: number;
}

interface Bounds {
  min: { x: number; y: number; z: number };
  max: { x: number; y: number; z: number };
}

interface Grid {
  occupied: Uint8Array;
  nx: number;
  ny: number;
  nz: number;
}

/**
 * Build the collision boxes of a model, in the root's LOCAL space (the same
 * space the file was authored in — the caller applies its own fit transform).
 *
 * Every returned box hugs the geometry it stands for and stays inside the
 * model's own bounds. The only empty result is a model with no triangles at
 * all — an un-rasterisable mesh now degrades to its own bounding box instead
 * of handing the caller a solid invisible cube.
 */
export function buildModelCollision(root: THREE.Object3D, options: ModelCollisionOptions = {}): CollisionBox[] {
  const maxBoxes = options.maxBoxes ?? DEFAULT_MAX_BOXES;
  const maxCells = options.maxCells ?? DEFAULT_MAX_CELLS;
  const maxTriangles = options.maxTriangles ?? DEFAULT_MAX_TRIANGLES;
  const resolution = Math.max(16, options.resolution ?? DEFAULT_RESOLUTION);

  const soup = collectTriangles(root, maxTriangles);
  if (!soup || soup.count === 0) return [];

  const bounds = soupBounds(soup);
  const extent = Math.max(bounds.max.x - bounds.min.x, bounds.max.y - bounds.min.y, bounds.max.z - bounds.min.z);
  if (!Number.isFinite(extent) || extent <= 0) return [];

  let voxel = extent / resolution;
  let best: CollisionBox[] = [];

  for (let attempt = 0; attempt < MAX_ATTEMPTS; attempt++) {
    // A grid finer than `maxCells` is not a failure — grow the voxel just
    // enough to fit it. Bailing out here used to hand the caller an EMPTY
    // decomposition, which put the invisible bounding-box collider back: the
    // exact "huge invisible cube" bug this module exists to remove.
    voxel = fitVoxelToCells(bounds, voxel, maxCells);
    const grid = rasteriseSurface(soup, bounds, voxel, maxCells);
    if (grid) {
      const merged = mergeBoxes(grid, bounds, voxel);
      if (merged.length > 0) {
        best = tightenBoxes(soup, grid, merged, bounds, voxel);
        if (best.length > 0 && best.length <= maxBoxes) return clampBoxesToBounds(best, bounds);
      }
    }
    voxel *= COARSEN_FACTOR;
  }

  // Every attempt overflowed the budget (or ran out of triangle tests): return
  // the coarsest shape so the caller still collides against the silhouette
  // rather than one solid block.
  if (best.length > 0) return clampBoxesToBounds(best, bounds);
  // Nothing could be rasterised at all. Collide against the model's own box —
  // exactly the size of the visible model, never an oversized placeholder.
  return [{ min: { ...bounds.min }, max: { ...bounds.max } }];
}

/** Map boxes from one space into another (world axis-aligned boxes of the
 *  transformed corners). A rotated box inflates to its new AABB, which is the
 *  best an axis-aligned collision system can do. */
export function transformCollisionBoxes(boxes: CollisionBox[], matrix: THREE.Matrix4): CollisionBox[] {
  const out: CollisionBox[] = [];
  const corner = new THREE.Vector3();
  for (const box of boxes) {
    let minX = Infinity;
    let minY = Infinity;
    let minZ = Infinity;
    let maxX = -Infinity;
    let maxY = -Infinity;
    let maxZ = -Infinity;
    for (let i = 0; i < 8; i++) {
      corner
        .set(
          i & 1 ? box.max.x : box.min.x,
          i & 2 ? box.max.y : box.min.y,
          i & 4 ? box.max.z : box.min.z,
        )
        .applyMatrix4(matrix);
      if (corner.x < minX) minX = corner.x;
      if (corner.y < minY) minY = corner.y;
      if (corner.z < minZ) minZ = corner.z;
      if (corner.x > maxX) maxX = corner.x;
      if (corner.y > maxY) maxY = corner.y;
      if (corner.z > maxZ) maxZ = corner.z;
    }
    out.push({ min: { x: minX, y: minY, z: minZ }, max: { x: maxX, y: maxY, z: maxZ } });
  }
  return out;
}

/** The world-space AABB of a set of boxes already expressed in world space. */
export function collisionBounds(boxes: CollisionBox[]): { min: THREE.Vector3; max: THREE.Vector3 } | null {
  if (boxes.length === 0) return null;
  const min = new THREE.Vector3(Infinity, Infinity, Infinity);
  const max = new THREE.Vector3(-Infinity, -Infinity, -Infinity);
  for (const box of boxes) {
    min.x = Math.min(min.x, box.min.x);
    min.y = Math.min(min.y, box.min.y);
    min.z = Math.min(min.z, box.min.z);
    max.x = Math.max(max.x, box.max.x);
    max.y = Math.max(max.y, box.max.y);
    max.z = Math.max(max.z, box.max.z);
  }
  return { min, max };
}

/** Flatten every mesh of a model into one triangle soup in the root's local
 *  space. Returns null when the model is over the triangle budget. */
function collectTriangles(root: THREE.Object3D, maxTriangles: number): TriangleSoup | null {
  root.updateMatrixWorld(true);
  const toRoot = new THREE.Matrix4().copy(root.matrixWorld).invert();
  const matrix = new THREE.Matrix4();
  const vertex = new THREE.Vector3();
  const chunks: Float32Array[] = [];
  let total = 0;
  let meshes = 0;

  root.traverse((child) => {
    const mesh = child as THREE.Mesh;
    if (!mesh.isMesh || !mesh.geometry) return;
    const geometry = mesh.geometry as THREE.BufferGeometry;
    const attribute = geometry.getAttribute("position") as THREE.BufferAttribute | undefined;
    if (!attribute) return;

    const index = geometry.getIndex();
    const vertexCount = index ? index.count : attribute.count;
    const triangleCount = Math.floor(vertexCount / 3);
    if (triangleCount === 0) return;

    total += triangleCount;
    if (total > maxTriangles) return;
    meshes += 1;

    const data = new Float32Array(triangleCount * 9);
    matrix.multiplyMatrices(toRoot, mesh.matrixWorld);
    let cursor = 0;
    for (let i = 0; i < triangleCount * 3; i++) {
      const vertexIndex = index ? index.getX(i) : i;
      vertex.fromBufferAttribute(attribute, vertexIndex).applyMatrix4(matrix);
      data[cursor++] = vertex.x;
      data[cursor++] = vertex.y;
      data[cursor++] = vertex.z;
    }
    chunks.push(data);
  });

  if (total > maxTriangles) return null;
  if (chunks.length === 0) return null;

  const data = new Float32Array(total * 9);
  let offset = 0;
  for (const chunk of chunks) {
    data.set(chunk, offset);
    offset += chunk.length;
  }
  return { data, count: total, meshes };
}

function soupBounds(soup: TriangleSoup): Bounds {
  const bounds: Bounds = {
    min: { x: Infinity, y: Infinity, z: Infinity },
    max: { x: -Infinity, y: -Infinity, z: -Infinity },
  };
  for (let i = 0; i < soup.data.length; i += 3) {
    const x = soup.data[i];
    const y = soup.data[i + 1];
    const z = soup.data[i + 2];
    if (x < bounds.min.x) bounds.min.x = x;
    if (y < bounds.min.y) bounds.min.y = y;
    if (z < bounds.min.z) bounds.min.z = z;
    if (x > bounds.max.x) bounds.max.x = x;
    if (y > bounds.max.y) bounds.max.y = y;
    if (z > bounds.max.z) bounds.max.z = z;
  }
  return bounds;
}

/** Mark every voxel the model's surface passes through. Returns null when the
 *  grid would exceed the per-call limits (caller falls back to the AABB). */
function rasteriseSurface(soup: TriangleSoup, bounds: Bounds, voxel: number, maxCells: number): Grid | null {
  const nx = Math.max(1, Math.ceil((bounds.max.x - bounds.min.x) / voxel));
  const ny = Math.max(1, Math.ceil((bounds.max.y - bounds.min.y) / voxel));
  const nz = Math.max(1, Math.ceil((bounds.max.z - bounds.min.z) / voxel));
  if (nx * ny * nz > maxCells) return null;

  const occupied = new Uint8Array(nx * ny * nz);
  const half = voxel / 2;
  let tests = 0;
  const data = soup.data;

  for (let tri = 0; tri < soup.count; tri++) {
    const base = tri * 9;
    const ax = data[base], ay = data[base + 1], az = data[base + 2];
    const bx = data[base + 3], by = data[base + 4], bz = data[base + 5];
    const cx = data[base + 6], cy = data[base + 7], cz = data[base + 8];

    // Voxel window of the triangle's AABB. A whole triangle inside one cell
    // (the common case on a dense mesh) marks it without any SAT work.
    const minI = Math.max(0, Math.floor((Math.min(ax, bx, cx) - bounds.min.x) / voxel));
    const maxI = Math.min(nx - 1, Math.floor((Math.max(ax, bx, cx) - bounds.min.x) / voxel));
    const minJ = Math.max(0, Math.floor((Math.min(ay, by, cy) - bounds.min.y) / voxel));
    const maxJ = Math.min(ny - 1, Math.floor((Math.max(ay, by, cy) - bounds.min.y) / voxel));
    const minK = Math.max(0, Math.floor((Math.min(az, bz, cz) - bounds.min.z) / voxel));
    const maxK = Math.min(nz - 1, Math.floor((Math.max(az, bz, cz) - bounds.min.z) / voxel));

    const spanI = maxI - minI + 1;
    const spanJ = maxJ - minJ + 1;
    const spanK = maxK - minK + 1;
    tests += spanI * spanJ * spanK;
    if (tests > MAX_TRIANGLE_TESTS) return null;

    if (spanI === 1 && spanJ === 1 && spanK === 1) {
      occupied[minI + nx * (minJ + ny * minK)] = 1;
      continue;
    }

    for (let k = minK; k <= maxK; k++) {
      const centerZ = bounds.min.z + k * voxel + half;
      for (let j = minJ; j <= maxJ; j++) {
        const centerY = bounds.min.y + j * voxel + half;
        const rowBase = nx * (j + ny * k);
        for (let i = minI; i <= maxI; i++) {
          const cell = rowBase + i;
          if (occupied[cell]) continue;
          const centerX = bounds.min.x + i * voxel + half;
          if (
            triangleIntersectsBox(
              centerX, centerY, centerZ,
              half, half, half,
              ax, ay, az, bx, by, bz, cx, cy, cz,
            )
          ) {
            occupied[cell] = 1;
          }
        }
      }
    }
  }

  return { occupied, nx, ny, nz };
}

/** A merged voxel box plus the cell range it came from, so the tighten pass
 *  knows exactly which geometry the box stands for. */
interface MergedBox extends CollisionBox {
  i: number;
  j: number;
  k: number;
  width: number;
  height: number;
  depth: number;
}

/** Greedy merge of the occupied voxels into as few boxes as possible: grow a
 *  run along X, then stack identical rows along Y, then stack identical slabs
 *  along Z. */
function mergeBoxes(grid: Grid, bounds: Bounds, voxel: number): MergedBox[] {
  const { nx, ny, nz } = grid;
  // Consume a COPY of the occupancy. The merge clears the cells it has taken
  // so a later scan cannot reuse them — but the caller's `tightenBoxes` runs
  // afterwards and needs the ORIGINAL grid to know which cells hold geometry.
  // Zeroing the caller's array (the previous behaviour) made every cell of
  // every merged box look empty, so `tightenBoxes` silently discarded the
  // whole tight pass and returned the raw voxel-aligned boxes instead: the
  // hitbox overhung the model by a grid tail on every axis and never hugged
  // the geometry it stands for.
  const occupied = grid.occupied.slice();
  const boxes: MergedBox[] = [];

  for (let k = 0; k < nz; k++) {
    for (let j = 0; j < ny; j++) {
      for (let i = 0; i < nx; i++) {
        const cell = i + nx * (j + ny * k);
        if (!occupied[cell]) continue;

        let width = 1;
        while (i + width < nx && occupied[cell + width]) width += 1;

        let height = 1;
        heightLoop: while (j + height < ny) {
          const rowBase = cell + height * nx;
          for (let x = 0; x < width; x++) {
            if (!occupied[rowBase + x]) break heightLoop;
          }
          height += 1;
        }

        let depth = 1;
        depthLoop: while (k + depth < nz) {
          const slabBase = cell + depth * nx * ny;
          for (let y = 0; y < height; y++) {
            const rowBase = slabBase + y * nx;
            for (let x = 0; x < width; x++) {
              if (!occupied[rowBase + x]) break depthLoop;
            }
          }
          depth += 1;
        }

        for (let d = 0; d < depth; d++) {
          const slabBase = cell + d * nx * ny;
          for (let y = 0; y < height; y++) {
            const rowBase = slabBase + y * nx;
            for (let x = 0; x < width; x++) occupied[rowBase + x] = 0;
          }
        }

        boxes.push({
          min: {
            x: bounds.min.x + i * voxel,
            y: bounds.min.y + j * voxel,
            z: bounds.min.z + k * voxel,
          },
          max: {
            x: bounds.min.x + (i + width) * voxel,
            y: bounds.min.y + (j + height) * voxel,
            z: bounds.min.z + (k + depth) * voxel,
          },
          i,
          j,
          k,
          width,
          height,
          depth,
        });
      }
    }
  }

  return boxes;
}

/** Grow `voxel` until the grid it implies fits inside `maxCells`. A too-fine
 *  request is a preference, not an error: the caller wants the finest shape
 *  that both fits memory and stays inside the box budget, never an empty
 *  result. */
function fitVoxelToCells(bounds: Bounds, voxel: number, maxCells: number): number {
  const spanX = bounds.max.x - bounds.min.x;
  const spanY = bounds.max.y - bounds.min.y;
  const spanZ = bounds.max.z - bounds.min.z;
  let size = voxel;
  for (let guard = 0; guard < 64; guard++) {
    const nx = Math.max(1, Math.ceil(spanX / size));
    const ny = Math.max(1, Math.ceil(spanY / size));
    const nz = Math.max(1, Math.ceil(spanZ / size));
    if (nx * ny * nz <= maxCells) return size;
    size *= 1.25;
  }
  return size;
}

/** Push an axis range out to at least `thickness` around its centre, staying
 *  inside [lo, hi]: the padding must never push the hitbox past the model. */
function padAxis(min: number, max: number, lo: number, hi: number, thickness: number): [number, number] {
  // Clamp in BOTH branches: the padding exists to stop a thin wall from being
  // tunneled through, never to grow the hitbox past the model it describes.
  const clamp = (value: number) => Math.max(lo, Math.min(hi, value));
  if (max - min >= thickness) return [clamp(min), clamp(max)];
  const centre = (min + max) / 2;
  let low = centre - thickness / 2;
  let high = centre + thickness / 2;
  if (low < lo) {
    high += lo - low;
    low = lo;
  }
  if (high > hi) {
    low -= high - hi;
    high = hi;
  }
  return [clamp(low), clamp(high)];
}

/** Last line of defence: no box may stick out of the model's own bounds, no
 *  matter which branch of the pipeline produced it. A box the clamp collapsed
 *  to nothing is dropped — it collides with nothing anyway. */
function clampBoxesToBounds(boxes: CollisionBox[], bounds: Bounds): CollisionBox[] {
  const out: CollisionBox[] = [];
  for (const box of boxes) {
    const min = {
      x: Math.max(bounds.min.x, box.min.x),
      y: Math.max(bounds.min.y, box.min.y),
      z: Math.max(bounds.min.z, box.min.z),
    };
    const max = {
      x: Math.min(bounds.max.x, box.max.x),
      y: Math.min(bounds.max.y, box.max.y),
      z: Math.min(bounds.max.z, box.max.z),
    };
    if (max.x <= min.x || max.y <= min.y || max.z <= min.z) continue;
    out.push({ min, max });
  }
  return out;
}

/**
 * Snap every merged voxel box to the geometry it actually contains.
 *
 * The greedy merge aligns boxes to voxel cell boundaries, so a wall modelled
 * as one sheet of triangles comes out a whole voxel thick and the outermost
 * boxes overhang the model by up to a cell — the "hitbox is bigger than the
 * model" complaint, in a nutshell. Here every box is replaced by the tight AABB
 * of the triangles touching its cells, padded out to a minimum thickness so a
 * sheet-like wall still blocks, and clamped to the soup bounds so the hitbox
 * can never exceed the model.
 *
 * The union still contains every triangle (each triangle's vertices are folded
 * into every cell it intersects), so the extent of the whole set equals the
 * model's own bounding box — exactly what the Inspector reports.
 */
function tightenBoxes(
  soup: TriangleSoup,
  grid: Grid,
  merged: MergedBox[],
  bounds: Bounds,
  voxel: number,
): CollisionBox[] {
  const { occupied, nx, ny, nz } = grid;
  const cells = nx * ny * nz;
  const minThickness = voxel * MIN_THICKNESS_RATIO;

  // A grid this big is already fine relative to the model; six Float32Arrays
  // over it would cost more memory than the extra fidelity is worth.
  if (cells > TIGHTEN_CELL_LIMIT) {
    return merged.map((box) => ({
      min: {
        x: Math.max(bounds.min.x, box.min.x),
        y: Math.max(bounds.min.y, box.min.y),
        z: Math.max(bounds.min.z, box.min.z),
      },
      max: {
        x: Math.min(bounds.max.x, box.max.x),
        y: Math.min(bounds.max.y, box.max.y),
        z: Math.min(bounds.max.z, box.max.z),
      },
    }));
  }

  // Per-cell tight bounds of the triangles that intersect that cell.
  const cellMinX = new Float32Array(cells).fill(Infinity);
  const cellMinY = new Float32Array(cells).fill(Infinity);
  const cellMinZ = new Float32Array(cells).fill(Infinity);
  const cellMaxX = new Float32Array(cells).fill(-Infinity);
  const cellMaxY = new Float32Array(cells).fill(-Infinity);
  const cellMaxZ = new Float32Array(cells).fill(-Infinity);

  const half = voxel / 2;
  const data = soup.data;
  for (let tri = 0; tri < soup.count; tri++) {
    const base = tri * 9;
    const ax = data[base], ay = data[base + 1], az = data[base + 2];
    const bx = data[base + 3], by = data[base + 4], bz = data[base + 5];
    const cx = data[base + 6], cy = data[base + 7], cz = data[base + 8];

    const minI = Math.max(0, Math.floor((Math.min(ax, bx, cx) - bounds.min.x) / voxel));
    const maxI = Math.min(nx - 1, Math.floor((Math.max(ax, bx, cx) - bounds.min.x) / voxel));
    const minJ = Math.max(0, Math.floor((Math.min(ay, by, cy) - bounds.min.y) / voxel));
    const maxJ = Math.min(ny - 1, Math.floor((Math.max(ay, by, cy) - bounds.min.y) / voxel));
    const minK = Math.max(0, Math.floor((Math.min(az, bz, cz) - bounds.min.z) / voxel));
    const maxK = Math.min(nz - 1, Math.floor((Math.max(az, bz, cz) - bounds.min.z) / voxel));

    for (let k = minK; k <= maxK; k++) {
      const centerZ = bounds.min.z + k * voxel + half;
      for (let j = minJ; j <= maxJ; j++) {
        const centerY = bounds.min.y + j * voxel + half;
        const rowBase = nx * (j + ny * k);
        for (let i = minI; i <= maxI; i++) {
          const cell = rowBase + i;
          if (!occupied[cell]) continue;
          const centerX = bounds.min.x + i * voxel + half;
          if (
            !triangleIntersectsBox(
              centerX, centerY, centerZ,
              half, half, half,
              ax, ay, az, bx, by, bz, cx, cy, cz,
            )
          ) {
            continue;
          }
          for (let v = 0; v < 3; v++) {
            const vx = data[base + v * 3];
            const vy = data[base + v * 3 + 1];
            const vz = data[base + v * 3 + 2];
            if (vx < cellMinX[cell]) cellMinX[cell] = vx;
            if (vy < cellMinY[cell]) cellMinY[cell] = vy;
            if (vz < cellMinZ[cell]) cellMinZ[cell] = vz;
            if (vx > cellMaxX[cell]) cellMaxX[cell] = vx;
            if (vy > cellMaxY[cell]) cellMaxY[cell] = vy;
            if (vz > cellMaxZ[cell]) cellMaxZ[cell] = vz;
          }
        }
      }
    }
  }

  const out: CollisionBox[] = [];
  for (const box of merged) {
    let x0 = Infinity, y0 = Infinity, z0 = Infinity;
    let x1 = -Infinity, y1 = -Infinity, z1 = -Infinity;
    for (let k = box.k; k < box.k + box.depth; k++) {
      for (let j = box.j; j < box.j + box.height; j++) {
        const rowBase = nx * (j + ny * k);
        for (let i = box.i; i < box.i + box.width; i++) {
          const cell = rowBase + i;
          if (cellMinX[cell] < x0) x0 = cellMinX[cell];
          if (cellMinY[cell] < y0) y0 = cellMinY[cell];
          if (cellMinZ[cell] < z0) z0 = cellMinZ[cell];
          if (cellMaxX[cell] > x1) x1 = cellMaxX[cell];
          if (cellMaxY[cell] > y1) y1 = cellMaxY[cell];
          if (cellMaxZ[cell] > z1) z1 = cellMaxZ[cell];
        }
      }
    }
    // Fold the tight AABB back inside the cells this box owns. A single floor
    // triangle spans the whole model, so keeping its full extent would fatten
    // every box that touches it until the rooms closed up and the model read
    // as a solid block again. Only the part of the geometry that lies INSIDE
    // these cells belongs to this box — which also makes the tightened set a
    // subset of the merged voxel shape, so a doorway the coarse shape left
    // open can only get wider, never pinched shut.
    if (Number.isFinite(x0)) {
      x0 = Math.max(x0, box.min.x);
      y0 = Math.max(y0, box.min.y);
      z0 = Math.max(z0, box.min.z);
      x1 = Math.min(x1, box.max.x);
      y1 = Math.min(y1, box.max.y);
      z1 = Math.min(z1, box.max.z);
    }
    // Every merged box owns at least one occupied cell, so its smelted range
    // is finite and non-empty; the raw voxel box is only a safety net.
    if (!(x1 > x0) || !(y1 > y0) || !(z1 > z0)) {
      x0 = box.min.x; x1 = box.max.x;
      y0 = box.min.y; y1 = box.max.y;
      z0 = box.min.z; z1 = box.max.z;
    }

    // Padding is clamped to the box's own cells as well: a collider may be
    // thickened, but never past the shape the greedy merge already proved is
    // hollow and walkable.
    const [px0, px1] = padAxis(x0, x1, Math.max(bounds.min.x, box.min.x), Math.min(bounds.max.x, box.max.x), minThickness);
    const [py0, py1] = padAxis(y0, y1, Math.max(bounds.min.y, box.min.y), Math.min(bounds.max.y, box.max.y), minThickness);
    const [pz0, pz1] = padAxis(z0, z1, Math.max(bounds.min.z, box.min.z), Math.min(bounds.max.z, box.max.z), minThickness);
    if (px1 <= px0 || py1 <= py0 || pz1 <= pz0) continue;

    out.push({
      min: { x: px0, y: py0, z: pz0 },
      max: { x: px1, y: py1, z: pz1 },
    });
  }
  return out;
}

/**
 * Separating-axis test between a triangle and an axis-aligned box, the
 * Akenine-Möller formulation: 9 edge cross-products, 3 box axes and the
 * triangle's plane.
 */
function triangleIntersectsBox(
  centerX: number, centerY: number, centerZ: number,
  halfX: number, halfY: number, halfZ: number,
  ax: number, ay: number, az: number,
  bx: number, by: number, bz: number,
  cx: number, cy: number, cz: number,
): boolean {
  const v0x = ax - centerX, v0y = ay - centerY, v0z = az - centerZ;
  const v1x = bx - centerX, v1y = by - centerY, v1z = bz - centerZ;
  const v2x = cx - centerX, v2y = cy - centerY, v2z = cz - centerZ;

  const e0x = v1x - v0x, e0y = v1y - v0y, e0z = v1z - v0z;
  const e1x = v2x - v1x, e1y = v2y - v1y, e1z = v2z - v1z;
  const e2x = v0x - v2x, e2y = v0y - v2y, e2z = v0z - v2z;

  // Edge 0
  if (!axisTestX01(e0z, e0y, Math.abs(e0z), Math.abs(e0y), v0y, v0z, v2y, v2z, halfY, halfZ)) return false;
  if (!axisTestY02(e0z, e0x, Math.abs(e0z), Math.abs(e0x), v0x, v0z, v2x, v2z, halfX, halfZ)) return false;
  if (!axisTestZ12(e0y, e0x, Math.abs(e0y), Math.abs(e0x), v1x, v1y, v2x, v2y, halfX, halfY)) return false;

  // Edge 1
  if (!axisTestX01(e1z, e1y, Math.abs(e1z), Math.abs(e1y), v0y, v0z, v2y, v2z, halfY, halfZ)) return false;
  if (!axisTestY02(e1z, e1x, Math.abs(e1z), Math.abs(e1x), v0x, v0z, v2x, v2z, halfX, halfZ)) return false;
  if (!axisTestZ12(e1y, e1x, Math.abs(e1y), Math.abs(e1x), v1x, v1y, v2x, v2y, halfX, halfY)) return false;

  // Edge 2
  if (!axisTestX2(e2z, e2y, Math.abs(e2z), Math.abs(e2y), v0y, v0z, v1y, v1z, halfY, halfZ)) return false;
  if (!axisTestY1(e2z, e2x, Math.abs(e2z), Math.abs(e2x), v0x, v0z, v1x, v1z, halfX, halfZ)) return false;
  if (!axisTestZ0(e2y, e2x, Math.abs(e2y), Math.abs(e2x), v0x, v0y, v1x, v1y, halfX, halfY)) return false;

  // Box axes: reject when the triangle's own AABB misses the cell.
  if (Math.min(v0x, v1x, v2x) > halfX || Math.max(v0x, v1x, v2x) < -halfX) return false;
  if (Math.min(v0y, v1y, v2y) > halfY || Math.max(v0y, v1y, v2y) < -halfY) return false;
  if (Math.min(v0z, v1z, v2z) > halfZ || Math.max(v0z, v1z, v2z) < -halfZ) return false;

  // Triangle plane vs box.
  const normalX = e0y * e1z - e0z * e1y;
  const normalY = e0z * e1x - e0x * e1z;
  const normalZ = e0x * e1y - e0y * e1x;
  return planeIntersectsBox(normalX, normalY, normalZ, v0x, v0y, v0z, halfX, halfY, halfZ);
}

function axisTestX01(
  a: number, b: number, fa: number, fb: number,
  minY0: number, minZ0: number, minY2: number, minZ2: number,
  halfY: number, halfZ: number,
): boolean {
  const p0 = a * minY0 - b * minZ0;
  const p2 = a * minY2 - b * minZ2;
  const min = Math.min(p0, p2);
  const max = Math.max(p0, p2);
  const rad = fa * halfY + fb * halfZ;
  return !(min > rad || max < -rad);
}

function axisTestX2(
  a: number, b: number, fa: number, fb: number,
  v0y: number, v0z: number, v1y: number, v1z: number,
  halfY: number, halfZ: number,
): boolean {
  const p0 = a * v0y - b * v0z;
  const p1 = a * v1y - b * v1z;
  const min = Math.min(p0, p1);
  const max = Math.max(p0, p1);
  const rad = fa * halfY + fb * halfZ;
  return !(min > rad || max < -rad);
}

function axisTestY02(
  a: number, b: number, fa: number, fb: number,
  v0x: number, v0z: number, v2x: number, v2z: number,
  halfX: number, halfZ: number,
): boolean {
  const p0 = -a * v0x + b * v0z;
  const p2 = -a * v2x + b * v2z;
  const min = Math.min(p0, p2);
  const max = Math.max(p0, p2);
  const rad = fa * halfX + fb * halfZ;
  return !(min > rad || max < -rad);
}

function axisTestY1(
  a: number, b: number, fa: number, fb: number,
  v0x: number, v0z: number, v1x: number, v1z: number,
  halfX: number, halfZ: number,
): boolean {
  const p0 = -a * v0x + b * v0z;
  const p1 = -a * v1x + b * v1z;
  const min = Math.min(p0, p1);
  const max = Math.max(p0, p1);
  const rad = fa * halfX + fb * halfZ;
  return !(min > rad || max < -rad);
}

function axisTestZ12(
  a: number, b: number, fa: number, fb: number,
  v1x: number, v1y: number, v2x: number, v2y: number,
  halfX: number, halfY: number,
): boolean {
  const p1 = a * v1x - b * v1y;
  const p2 = a * v2x - b * v2y;
  const min = Math.min(p1, p2);
  const max = Math.max(p1, p2);
  const rad = fa * halfX + fb * halfY;
  return !(min > rad || max < -rad);
}

function axisTestZ0(
  a: number, b: number, fa: number, fb: number,
  v0x: number, v0y: number, v1x: number, v1y: number,
  halfX: number, halfY: number,
): boolean {
  const p0 = a * v0x - b * v0y;
  const p1 = a * v1x - b * v1y;
  const min = Math.min(p0, p1);
  const max = Math.max(p0, p1);
  const rad = fa * halfX + fb * halfY;
  return !(min > rad || max < -rad);
}

/** Triangle plane vs box — the "bullet 2" step of the Akenine-Möller test. */
function planeIntersectsBox(
  normalX: number, normalY: number, normalZ: number,
  vertX: number, vertY: number, vertZ: number,
  halfX: number, halfY: number, halfZ: number,
): boolean {
  const vminX = normalX > 0 ? -halfX - vertX : halfX - vertX;
  const vmaxX = normalX > 0 ? halfX - vertX : -halfX - vertX;
  const vminY = normalY > 0 ? -halfY - vertY : halfY - vertY;
  const vmaxY = normalY > 0 ? halfY - vertY : -halfY - vertY;
  const vminZ = normalZ > 0 ? -halfZ - vertZ : halfZ - vertZ;
  const vmaxZ = normalZ > 0 ? halfZ - vertZ : -halfZ - vertZ;

  if (normalX * vminX + normalY * vminY + normalZ * vminZ > 0) return false;
  return normalX * vmaxX + normalY * vmaxY + normalZ * vmaxZ >= 0;
}
