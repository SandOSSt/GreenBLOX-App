// LunaScript-style shared types for the Roblox-like sandbox.
// Mirrors std::vec, std::color, std::physics concepts.

import * as THREE from "three";

export type Vec3Like = { x: number; y: number; z: number };

/**
 * Edits of ONE mesh of an imported model, made in Studio and carried to the
 * game on the part. A model is a single part made of many meshes, so "this wall
 * is red" cannot be said about the part — the edit belongs to one mesh of one
 * placed model.
 *
 * The key of `Part.partOverrides` is the mesh's position in a pre-order walk of
 * the model root — the same numbering Studio lists and picks parts by. An
 * absent field means "as in the file"; nothing is written as a default, because
 * "no entry" is the only thing that still means "unchanged" after a save.
 */
export interface PartOverride {
  visible?: boolean;
  /** Flat surface colour, "#rrggbb" — same form Studio stores. */
  color?: string;
  roughness?: number;
  metalness?: number;
  emissive?: string;
  /** Colour map URL for this one mesh. */
  textureUrl?: string;
  /** Offset from the mesh's own position in the file, in model units. */
  position?: Vec3Like;
  /** Extra turn around the file's own orientation, in DEGREES. */
  rotation?: Vec3Like;
  /** Multiplier on the mesh's own size: { x: 1, y: 1, z: 1 } is unchanged. */
  scale?: Vec3Like;
}

// A "Part" is the fundamental building block in Roblox.
export interface Part {
  id: number;
  pos: THREE.Vector3;      // center position
  size: THREE.Vector3;     // dimensions
  color: number;           // hex color
  material: PartMaterial;
  shape: PartShape;
  collidable: boolean;
  anchored: boolean;       // immovable
  kind: PartKind;          // gameplay role
  light?: LightData;
  emissiveColor?: string;
  emissiveIntensity?: number;
  /** Diffuse texture URL (data: or path) set in Studio — rendered by materialFor. */
  textureUrl?: string;
  /** Normal map URL set in Studio — rendered by materialFor. */
  normalMapUrl?: string;
  /** Roughness map URL (data map, linear color space). */
  roughnessMapUrl?: string;
  /** Metalness map URL (data map, linear color space). */
  metalnessMapUrl?: string;
  /** Emissive map URL (data map, linear color space). */
  emissiveMapUrl?: string;
  /** Texture repeat count. Absent = 1×1 (stretched across the face). */
  textureTiling?: { u: number; v: number };
  /** UV shift in texture units. Absent = 0,0. */
  textureOffset?: { u: number; v: number };
  /** Transparency mode of the ColorMap. Ignored without one. */
  alphaMode?: "Opaque" | "Blend" | "Mask";
  /** Alpha-test threshold for alphaMode "Mask" (0..1). */
  alphaCutoff?: number;
  /** 0 = opaque, 1 = fully transparent. */
  transparency?: number;
  /** Colour multiplied into the ColorMap; defaults to the part colour. */
  textureTint?: string;
  /** Euler rotation in radians (x, y, z) — applied to visual mesh. */
  rotation?: THREE.Euler;
  /** Imported 3D model (glTF/GLB/OBJ/STL/FBX) served by Studio at /api/models/{id}, already
   *  absolute. A part carrying one is drawn as its own object, fitted to `size`
   *  by its bounding box, and COLLIDES through the decomposed boxes of
   *  `modelCollision.ts` (pushed as `collisionOnly` parts) instead of through
   *  that bounding box — so a house is a hollow shell with a passable door. */
  modelUrl?: string;
  /** Per-mesh edits of an imported model, keyed by the mesh's index in the
   *  model's pre-order walk (see `PartOverride`). Absent = every mesh as it is
   *  in the file. JSON keys are strings, hence the record shape. */
  partOverrides?: Record<string, PartOverride>;
  /** Persisted heightfield data for Studio terrain parts. */
  terrainData?: TerrainData;
  particleEmitter?: ParticleEmitterData;
  /** True for a synthetic part that exists only as one box of a decomposed
   *  model's collision shape. Never rendered, never counted as authored. */
  collisionOnly?: boolean;
  meta?: Record<string, unknown>;
  mesh?: THREE.Mesh;
}

export interface ParticleEmitterData {
  rate: number;
  speed: number;
  lifetime: number;
  startColor: string;
  endColor: string;
  size: number;
  shape: "sphere" | "cone" | "box";
  active: boolean;
  gravity?: number;
}

export interface LightData {
  lightType: "point" | "spot" | "directional";
  color: string;
  intensity: number;
  range: number;
  castShadow: boolean;
}

export interface TerrainData {
  resolution: number;
  heights: number[];
  /** Linear RGB triplets, one per height sample. */
  colors: number[];
  revision: number;
}

export type PartShape =
  | "block"
  | "sphere"
  | "cylinder"
  | "wedge"
  | "capsule"
  | "cone"
  | "plane"      // zero-thickness ground quad (Studio's "plane")
  | "terrain";
export type PartMaterial = "plastic" | "neon" | "metal" | "grass" | "wood" | "brick" | "ice" | "lava" | "water";

export type PartKind =
  | "baseplate"
  | "platform"
  | "spawn"
  | "checkpoint"
  | "coin"
  | "kill"        // lava / killbrick
  | "win"         // finish pad
  | "decor"
  | "model"       // imported 3D model
  | "user";       // player-placed

export interface GameStats {
  fps: number;
  parts: number;
  stage: number;
  totalStages: number;
  coins: number;
  totalCoins: number;
  deaths: number;
  time: number;
  position: Vec3Like;
  won: boolean;
}

export const MATERIAL_PROPS: Record<PartMaterial, { roughness: number; metalness: number; emissive: number }> = {
  plastic: { roughness: 0.6, metalness: 0.0, emissive: 0 },
  neon:    { roughness: 0.3, metalness: 0.0, emissive: 1 },
  metal:   { roughness: 0.25, metalness: 0.85, emissive: 0 },
  grass:   { roughness: 0.95, metalness: 0.0, emissive: 0 },
  wood:    { roughness: 0.8, metalness: 0.0, emissive: 0 },
  brick:   { roughness: 0.9, metalness: 0.0, emissive: 0 },
  ice:     { roughness: 0.1, metalness: 0.1, emissive: 0 },
  lava:    { roughness: 0.5, metalness: 0.0, emissive: 0.6 },
  water:   { roughness: 0.14, metalness: 0.08, emissive: 0 },
};

// Roblox-classic palette.
export const PALETTE: { name: string; hex: number }[] = [
  { name: "Bright red", hex: 0xc4281c },
  { name: "Bright blue", hex: 0x0a52a0 },
  { name: "Bright yellow", hex: 0xf5cd30 },
  { name: "Bright green", hex: 0x4b974b },
  { name: "Bright orange", hex: 0xd87c3b },
  { name: "Bright violet", hex: 0x6b327c },
  { name: "Lime green", hex: 0xa1c823 },
  { name: "Cyan", hex: 0x12a89d },
  { name: "Pink", hex: 0xe8a1c4 },
  { name: "White", hex: 0xf2f3f3 },
  { name: "Medium stone grey", hex: 0xa3a2a5 },
  { name: "Really black", hex: 0x1b2a35 },
];

export const BUILD_MATERIALS: PartMaterial[] = ["plastic", "neon", "metal", "wood", "brick", "ice", "water"];
