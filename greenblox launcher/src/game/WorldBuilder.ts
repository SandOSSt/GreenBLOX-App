// Builds the Roblox-style obby (obstacle course) level out of Parts.
// Each "stage" is a section ending with a checkpoint. Reach the finish to win.

import * as THREE from "three";
import { Part, PartKind, PartMaterial, PartShape, TerrainData } from "./types";

let nextId = 1;

function makePart(
  pos: [number, number, number],
  size: [number, number, number],
  color: number,
  kind: PartKind,
  opts: Partial<Pick<Part, "material" | "shape" | "collidable" | "anchored" | "meta">> = {}
): Part {
  return {
    id: nextId++,
    pos: new THREE.Vector3(pos[0], pos[1], pos[2]),
    size: new THREE.Vector3(size[0], size[1], size[2]),
    color,
    material: opts.material ?? "plastic",
    shape: opts.shape ?? "block",
    collidable: opts.collidable ?? true,
    anchored: opts.anchored ?? true,
    kind,
    meta: opts.meta,
  };
}

export interface BuiltWorld {
  parts: Part[];
  spawnPos: THREE.Vector3;
  checkpoints: THREE.Vector3[]; // index 0 = spawn
  totalStages: number;
  totalCoins: number;
  /** A finish part exists in the world. The author decides whether their
   *  experience has a goal — without one the game plays as a sandbox and the
   *  win screen is never shown. */
  hasFinish: boolean;
}

// Stage colors cycle through a cheerful palette.
const STAGE_COLORS = [0x4b974b, 0x0a52a0, 0xf5cd30, 0xd87c3b, 0x6b327c, 0x12a89d, 0xc4281c, 0xa1c823];

export function buildObby(): BuiltWorld {
  nextId = 1;
  const parts: Part[] = [];
  const checkpoints: THREE.Vector3[] = [];
  let coinCount = 0;

  const addCoin = (x: number, y: number, z: number) => {
    parts.push(
      makePart([x, y, z], [0.9, 0.9, 0.25], 0xf5cd30, "coin", {
        material: "neon",
        // A thin BLOCK reads as a classic spinning coin: it is visibly
        // asymmetric, so the Y-axis spin in RobloxEngine.animateParts actually
        // shows. A Y-axis cylinder is rotationally symmetric and would look
        // frozen while spinning.
        shape: "block",
        collidable: false,
        meta: { spin: true, baseY: y },
      })
    );
    coinCount++;
  };

  // --- Spawn island ---
  const spawnZ = 0;
  parts.push(makePart([0, 0, spawnZ], [16, 1, 16], 0x6aa84f, "spawn", { material: "grass" }));
  parts.push(makePart([0, 1.3, spawnZ], [4, 0.6, 4], 0x35c1ff, "decor", { material: "neon" }));
  const spawnPos = new THREE.Vector3(0, 3.5, spawnZ); // Spawn well above spawn platform (3.5 units up)
  checkpoints.push(new THREE.Vector3(0, 3.5, spawnZ));

  let z = 12; // running z offset for the path

  const stages: ((cx: number) => void)[] = [];

  // Stage 1: simple jumps across gaps.
  stages.push(() => {
    const col = STAGE_COLORS[0];
    for (let i = 0; i < 4; i++) {
      const px = (i % 2 === 0 ? -2 : 2);
      parts.push(makePart([px, 0.5 + i * 0.6, z], [3, 1, 3], col, "platform", { material: "plastic" }));
      if (i === 1) addCoin(px, 2.4 + i * 0.6, z);
      z += 5;
    }
  });

  // Stage 2: moving-ish narrow beams (we render static narrow beams) over lava.
  stages.push(() => {
    const col = STAGE_COLORS[1];
    // Lava pit underneath.
    parts.push(makePart([0, -2, z + 8], [10, 1, 22], 0xd83a17, "kill", { material: "lava" }));
    for (let i = 0; i < 4; i++) {
      parts.push(makePart([0, 1, z], [2, 0.6, 4], col, "platform", { material: "metal" }));
      if (i === 2) addCoin(0, 3, z);
      z += 5;
    }
  });

  // Stage 3: zig-zag thin platforms.
  stages.push(() => {
    const col = STAGE_COLORS[2];
    const xs = [-4, 4, -4, 4, 0];
    for (let i = 0; i < xs.length; i++) {
      parts.push(makePart([xs[i], 1.5 + i * 0.4, z], [2.5, 0.6, 2.5], col, "platform", { material: "plastic" }));
      if (i === 2) addCoin(xs[i], 3.5 + i * 0.4, z);
      z += 4.5;
    }
  });

  // Stage 4: ice slide (slippery) ramp.
  stages.push(() => {
    const col = 0xbfe9ff;
    for (let i = 0; i < 5; i++) {
      parts.push(makePart([0, 2 + i * 0.5, z], [5, 0.6, 4], col, "platform", { material: "ice", meta: { ice: true } }));
      z += 4;
    }
    addCoin(0, 5.5, z - 8);
  });

  // Stage 5: pillars you must hop across, lava below.
  stages.push(() => {
    const col = STAGE_COLORS[4];
    parts.push(makePart([0, -2, z + 10], [14, 1, 26], 0xd83a17, "kill", { material: "lava" }));
    const offs = [-3, 3, -3, 3, 0, 0];
    for (let i = 0; i < offs.length; i++) {
      parts.push(makePart([offs[i], 1 + (i % 2) * 1.2, z], [2, 0.6, 2], col, "platform", { material: "neon" }));
      if (i === 3) addCoin(offs[i], 3 + (i % 2) * 1.2, z);
      z += 4.2;
    }
  });

  // Stage 6: final stretch to the finish pad.
  stages.push(() => {
    const col = STAGE_COLORS[5];
    for (let i = 0; i < 3; i++) {
      parts.push(makePart([0, 2, z], [4, 0.6, 4], col, "platform", { material: "plastic" }));
      z += 5;
    }
    addCoin(0, 4, z - 10);
  });

  // Build each stage, drop a checkpoint after it.
  for (let s = 0; s < stages.length; s++) {
    stages[s](0);
    // Checkpoint platform.
    const cpY = parts.length ? 2 : 2;
    parts.push(makePart([0, 1.0, z], [5, 1, 3], 0x35c1ff, "checkpoint", { material: "neon", meta: { stage: s + 1 } }));
    // Flag pole on checkpoint.
    parts.push(makePart([1.8, 2.6, z], [0.2, 2.4, 0.2], 0xcccccc, "decor", { material: "metal" }));
    parts.push(makePart([1.2, 3.4, z], [1.4, 0.9, 0.1], 0x35c1ff, "decor", { material: "neon" }));
    checkpoints.push(new THREE.Vector3(0, cpY + 1.5, z));
    z += 7;
  }

  // --- Finish island ---
  parts.push(makePart([0, 0, z + 2], [12, 1, 12], 0xffd23f, "win", { material: "neon", meta: { finish: true } }));
  parts.push(makePart([0, 2.5, z + 2], [0.4, 4, 0.4], 0xcccccc, "decor", { material: "metal" }));
  parts.push(makePart([0, 4.6, z + 2], [3, 0.3, 3], 0xc4281c, "decor", { material: "plastic" }));

  return {
    parts,
    spawnPos,
    checkpoints,
    totalStages: stages.length,
    totalCoins: coinCount,
    hasFinish: true, // the built-in obby always ends on a finish pad
  };
}

export function materialColorAdjust(_m: PartMaterial, color: number): number {
  return color;
}

/** Scale a UNIT primitive into world size.
 *
 *  Studio's `GreenBloxRenderer.createGeometry` returns unit-sized primitives
 *  and lets `Object3D.scale` do the sizing (`mesh.scale.set(transform.scale)`),
 *  so the final matrix there is `T · R · S`. Baking the world size into the
 *  constructor and then rotating produced `T · R · (S · unit)` instead — the
 *  same thing only when the source primitive happens to be a unit box. Any
 *  primitive whose natural extent is not 1 (sphere/capsule/cone) or that was
 *  pre-rotated (cylinder) silently diverged from the editor. Everything below
 *  builds the exact unit primitive Studio builds and scales it, so a part looks
 *  identical in the game and in the editor. */
function scaleUnit(geo: THREE.BufferGeometry, size: THREE.Vector3): THREE.BufferGeometry {
  geo.scale(
    Math.max(0.001, size.x),
    Math.max(0.001, size.y),
    Math.max(0.001, size.z)
  );
  return geo;
}

/** Studio's capsule primitive is `CapsuleGeometry(0.5, 1)` — radius 0.5 with a
 *  straight body of 1, i.e. a total height of 2. Squashing it vertically by ½
 *  makes its bounding box a true 1×1×1 unit, so one unit of `Transform.scale`
 *  equals one world unit on every axis — which is what the AABB collision and
 *  the selection box both already assume. */
function unitCapsule(): THREE.BufferGeometry {
  const g = new THREE.CapsuleGeometry(0.5, 1, 5, 12);
  g.scale(1, 0.5, 1);
  return g;
}

/** Build a part's geometry exactly the way Studio builds it: a unit primitive
 *  multiplied by the part size. Kept deliberately LOW-poly (Roblox-style blocky
 *  look) — Studio worlds contain thousands of parts and a 32-segment sphere per
 *  part is millions of triangles on weak laptops / Edge. */
export function shapeGeometry(shape: PartShape, size: THREE.Vector3, terrainData?: TerrainData): THREE.BufferGeometry {
  switch (shape) {
    case "terrain": {
      if (!terrainData) throw new Error("Terrain geometry requires heightfield data.");
      const { resolution, heights, colors } = terrainData;
      const positions = new Float32Array(resolution * resolution * 3);
      const vertexColors = new Float32Array(resolution * resolution * 3);
      for (let z = 0; z < resolution; z++) {
        for (let x = 0; x < resolution; x++) {
          const index = z * resolution + x;
          positions[index * 3] = x / (resolution - 1) - 0.5;
          positions[index * 3 + 1] = heights[index];
          positions[index * 3 + 2] = z / (resolution - 1) - 0.5;
          vertexColors[index * 3] = THREE.MathUtils.clamp(colors[index * 3], 0, 1);
          vertexColors[index * 3 + 1] = THREE.MathUtils.clamp(colors[index * 3 + 1], 0, 1);
          vertexColors[index * 3 + 2] = THREE.MathUtils.clamp(colors[index * 3 + 2], 0, 1);
        }
      }

      const indices: number[] = [];
      for (let z = 0; z < resolution - 1; z++) {
        for (let x = 0; x < resolution - 1; x++) {
          const topLeft = z * resolution + x;
          const topRight = topLeft + 1;
          const bottomLeft = topLeft + resolution;
          const bottomRight = bottomLeft + 1;
          indices.push(topLeft, bottomLeft, topRight, topRight, bottomLeft, bottomRight);
        }
      }

      const geometry = new THREE.BufferGeometry();
      geometry.setAttribute("position", new THREE.BufferAttribute(positions, 3));
      geometry.setAttribute("color", new THREE.BufferAttribute(vertexColors, 3));
      geometry.setIndex(indices);
      geometry.computeVertexNormals();
      return scaleUnit(geometry, size);
    }
    case "sphere":
      return scaleUnit(new THREE.SphereGeometry(0.5, 14, 10), size);
    case "cylinder":
      return scaleUnit(new THREE.CylinderGeometry(0.5, 0.5, 1, 14), size);
    case "capsule":
      return scaleUnit(unitCapsule(), size);
    case "cone":
      return scaleUnit(new THREE.ConeGeometry(0.55, 1, 14), size);

    case "plane": {
      // Unit ground plane laid horizontally in the XZ plane — identical to
      // Studio's createGeometry("plane"). Zero thickness, so it is only ever
      // used for visuals; the converter gives planes a thin box to collide on.
      const g = new THREE.PlaneGeometry(1, 1);
      g.rotateX(-Math.PI / 2);
      return scaleUnit(g, size);
    }

    case "wedge": {
      // Unit wedge (spans ±0.5 on every axis) — identical to Studio's
      // createGeometry("wedge"). Slotless: the slope rises from -X (low) to +X
      // (high) and the flat bottom sits at y = -0.5.
      const positions = new Float32Array([
        // Sloped top (quad 1)
        -0.5, -0.5, -0.5,   0.5, 0.5, -0.5,   0.5, 0.5, 0.5,
        -0.5, -0.5, -0.5,   0.5, 0.5, 0.5,   -0.5, -0.5, 0.5,
        // Bottom
        -0.5, -0.5, -0.5,  -0.5, -0.5, 0.5,   0.5, -0.5, 0.5,
        -0.5, -0.5, -0.5,   0.5, -0.5, 0.5,   0.5, -0.5, -0.5,
        // Left face (low triangle)
        -0.5, -0.5, -0.5,  -0.5, -0.5, 0.5,  -0.5, 0.5, -0.5,
        -0.5, -0.5, 0.5,   -0.5, 0.5, 0.5,   -0.5, 0.5, -0.5,
        // Right face (high triangle)
        0.5, -0.5, -0.5,    0.5, 0.5, -0.5,   0.5, -0.5, 0.5,
        0.5, -0.5, 0.5,     0.5, 0.5, -0.5,   0.5, 0.5, 0.5,
        // Back face (tall triangle)
        0.5, 0.5, -0.5,    -0.5, 0.5, -0.5,  -0.5, -0.5, -0.5,
        0.5, 0.5, -0.5,    -0.5, -0.5, -0.5,  0.5, -0.5, -0.5,
        // Front face (tall triangle)
        -0.5, -0.5, 0.5,   -0.5, 0.5, 0.5,    0.5, 0.5, 0.5,
        -0.5, -0.5, 0.5,    0.5, 0.5, 0.5,    0.5, -0.5, 0.5,
      ]);
      const g = new THREE.BufferGeometry();
      g.setAttribute("position", new THREE.BufferAttribute(positions, 3));
      // Planar UV — three.js silently skips `material.map` when a geometry has
      // no "uv" attribute, which would make Studio textures invisible here.
      const uv = new Float32Array((positions.length / 3) * 2);
      for (let i = 0; i < positions.length; i += 3) {
        uv[(i / 3) * 2] = 0.5 + positions[i];
        uv[(i / 3) * 2 + 1] = 0.5 + positions[i + 1];
      }
      g.setAttribute("uv", new THREE.BufferAttribute(uv, 2));
      g.computeVertexNormals();
      return scaleUnit(g, size);
    }

    default:
      return scaleUnit(new THREE.BoxGeometry(1, 1, 1), size);
  }
}
