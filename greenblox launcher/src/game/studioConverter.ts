// Converts a GreenBlox Studio project (ECS entity graph) into the launcher
// engine's Part-based world so published Studio experiences can be played
// directly from the launcher.

import * as THREE from "three";
import { BuiltWorld } from "./WorldBuilder";
import { LightData, Part, PartKind, PartMaterial, PartOverride, PartShape, ParticleEmitterData } from "./types";
import { SceneSettings } from "./RobloxEngine";
import { studioAssetUrl } from "./studioOrigin";
import { isTerrainData } from "./terrain";
import type { CatalogItemType } from "../social/api";

// ---- Minimal projection of the Studio project types (kept local on purpose) ----
export interface StudioVector3 {
  x: number;
  y: number;
  z: number;
}

/**
 * One mesh's edits, exactly as Studio's Inspector writes them (see the
 * `ModelPartOverride` interface in the Studio engine). Colours are "#rrggbb"
 * strings and rotations are in DEGREES, which is what the engine's applier
 * expects, so this stays a structural pass-through rather than a translation.
 */
export interface StudioPartOverride {
  visible?: boolean;
  color?: string;
  roughness?: number;
  metalness?: number;
  emissive?: string;
  textureUrl?: string;
  position?: StudioVector3;
  rotation?: StudioVector3;
  scale?: StudioVector3;
}

export interface StudioMesh {
  type: string;
  geometry?: string;
  material?: string;
  color?: string;
  emissive?: string;
  emissiveIntensity?: number;
  /** Set for geometry === "custom": project-relative "/api/models/{id}". */
  modelUrl?: string;
  /** Original file name, for labels/debugging only. */
  modelName?: string;
  /** Edits of individual meshes of an imported model, keyed by the mesh's index
   *  in the model's pre-order walk. Absent = every mesh as in the file. */
  partOverrides?: Record<string, StudioPartOverride>;
  /** PBR maps assigned in Studio, project-relative ("/api/textures/{id}"). */
  textureUrl?: string;
  normalMapUrl?: string;
  roughnessMapUrl?: string;
  metalnessMapUrl?: string;
  emissiveMapUrl?: string;
  /** Texture repeat count. Absent = 1×1 (stretched across the face). */
  textureTiling?: { u: number; v: number };
  /** UV shift in texture units. Absent = 0,0. */
  textureOffset?: { u: number; v: number };
  /** Transparency mode of the ColorMap ("Opaque" | "Blend" | "Mask"). */
  alphaMode?: string;
  /** Alpha-test threshold for alphaMode "Mask" (0..1). */
  alphaCutoff?: number;
  transparency?: number;
  /** Colour multiplied into the ColorMap. */
  textureTint?: string;
  enabled?: boolean;
  [key: string]: unknown;
}

export interface StudioTransform {
  type: string;
  position?: StudioVector3;
  scale?: StudioVector3;
  rotation?: StudioVector3;
  enabled?: boolean;
  [key: string]: unknown;
}

export interface StudioRigidBody {
  type: string;
  mass?: number;
  enabled?: boolean;
  [key: string]: unknown;
}

export interface StudioComponent {
  type: string;
  enabled?: boolean;
  [key: string]: unknown;
}

interface StudioLight extends StudioComponent {
  lightType?: LightData["lightType"];
  color?: string;
  intensity?: number;
  range?: number;
  castShadow?: boolean;
}

function convertLight(entity: StudioEntity): LightData | undefined {
  const component = findComponent<StudioLight>(entity, "Light");
  if (!component) return undefined;
  const lightType = component.lightType === "spot" || component.lightType === "directional"
    ? component.lightType
    : "point";
  const finiteRange = (value: unknown, fallback: number, min: number, max: number) =>
    typeof value === "number" && Number.isFinite(value) ? Math.max(min, Math.min(max, value)) : fallback;
  return {
    lightType,
    color: typeof component.color === "string" ? component.color : "#ffffff",
    intensity: finiteRange(component.intensity, 3, 0, 10),
    range: finiteRange(component.range, 18, 1, 100),
    castShadow: component.castShadow === true,
  };
}

export interface StudioEntity {
  id: string;
  name: string;
  className: string;
  service?: "Workspace" | "ReplicatedStorage" | "ServerStorage";
  components: StudioComponent[];
  children?: string[];
}

export interface StudioEnvironment {
  skybox?: string;
  skyboxUrl?: string;
  autoAtmosphere?: boolean;
  skyColor?: string;
  latitude?: number;
  atmosphereDensity?: number;
  atmosphereOffset?: number;
  atmosphereColor?: string;
  atmosphereDecay?: string;
  atmosphereGlare?: number;
  atmosphereHaze?: number;
  timeOfDay?: number;
  ambientColor?: string;
  ambientIntensity?: number;
  sunColor?: string;
  sunIntensity?: number;
  sunDirection?: StudioVector3;
  shadowsEnabled?: boolean;
  exposure?: number;
  enableHDR?: boolean;
  fogColor?: string;
  fogDensity?: number;
  fogEnabled?: boolean;
  waterLevel?: number;
  waterColor?: string;
  playerColors?: Record<string, string>;
  playerEquipment?: {
    version: 1;
    items: Array<{
      id: number;
      type: CatalogItemType;
      data: Record<string, unknown>;
    }>;
  };
}

export interface StudioPhysics {
  gravity?: StudioVector3;
}

export interface StudioSceneData {
  rootEntities?: StudioEntity[];
  environment?: StudioEnvironment;
  physics?: StudioPhysics;
}

export interface StudioProject {
  id?: number;
  title: string;
  description?: string;
  author?: string;
  thumbnail?: string;
  genre?: string;
  version?: string;
  updatedAt?: string;
  placeRevision?: string;
  sceneData: StudioSceneData;
  luaScripts?: unknown[];
  uiCanvases?: unknown[];
  animationsData?: unknown[];
  multiplayerConfig?: {
    tickRate?: number;
    dedicatedServer?: boolean;
    p2pFallback?: boolean;
    maxPlayers?: number;
    voiceEnabled?: boolean;
  };
}

function hexColor(color: string | undefined, fallback: number): number {
  if (!color) return fallback;
  const trimmed = color.trim();
  if (/^#[0-9a-fA-F]{6}$/.test(trimmed)) return parseInt(trimmed.slice(1), 16);
  if (/^#[0-9a-fA-F]{3}$/.test(trimmed)) {
    const r = trimmed[1], g = trimmed[2], b = trimmed[3];
    return parseInt(`${r}${r}${g}${g}${b}${b}`, 16);
  }
  // Very small named-color fallback for the most common Studio palette.
  const named: Record<string, number> = {
    red: 0xef4444, green: 0x22c55e, blue: 0x3b82f6, yellow: 0xf5cd30, orange: 0xf97316,
    purple: 0xa855f7, cyan: 0x06b6d4, pink: 0xec4899, white: 0xf2f3f3, black: 0x0a0a0a,
  };
  return named[trimmed.toLowerCase()] ?? fallback;
}

function findComponent<T extends StudioComponent>(entity: StudioEntity, type: string): T | undefined {
  return entity.components.find((c) => c.type === type && c.enabled !== false) as T | undefined;
}

function convertParticleEmitter(entity: StudioEntity): ParticleEmitterData | undefined {
  const component = findComponent<StudioComponent>(entity, "ParticleEmitter");
  if (!component) return undefined;
  const numberInRange = (key: string, fallback: number, min: number, max: number) => {
    const value = component[key];
    return typeof value === "number" && Number.isFinite(value)
      ? Math.max(min, Math.min(max, value))
      : fallback;
  };
  const shape = component.shape === "sphere" || component.shape === "box" ? component.shape : "cone";
  return {
    rate: numberInRange("rate", 24, 0, 300),
    speed: numberInRange("speed", 2, 0, 50),
    lifetime: numberInRange("lifetime", 1.5, 0.1, 20),
    startColor: typeof component.startColor === "string" ? component.startColor : "#ffffff",
    endColor: typeof component.endColor === "string" ? component.endColor : "#ffffff",
    size: numberInRange("size", 0.35, 0.02, 3),
    shape,
    active: component.active !== false,
    gravity: numberInRange("gravity", 0, -50, 50),
  };
}

function classifyEntity(entity: StudioEntity): {
  kind: PartKind;
  collidable: boolean;
} {
  const name = entity.name.toLowerCase();
  const className = entity.className.toLowerCase();

  if (name.includes("coin") || name.includes("gem") || name.includes("orb") || name.includes("монет")) {
    return { kind: "coin", collidable: false };
  }
  if (name.includes("win") || name.includes("finish") || name.includes("goal") || name.includes("triumph") || name.includes("финиш")) {
    return { kind: "win", collidable: true };
  }
  if (name.includes("lava") || name.includes("kill") || name.includes("danger") || name.includes("death")) {
    return { kind: "kill", collidable: true };
  }
  // "Player"/"Start"/"SpawnLocation" with a plain Part class MUST classify as a
  // checkpoint so the spawn-detection branch below actually runs. Otherwise the
  // entity falls through to "platform" and the spawn point is silently lost.
  if (className.includes("spawn") || name === "spawn" || name === "start" || name.includes("spawn") || name === "player") {
    return { kind: "checkpoint", collidable: true };
  }
  if (name.includes("checkpoint") || name.includes("stage") || name.includes("этап")) {
    return { kind: "checkpoint", collidable: true };
  }
  return { kind: "platform", collidable: true };
}

/** Thickness given to a Studio "plane" so its zero-thickness quad becomes a
 *  walkable slab. The visible top face lands ~0.1 above the part origin, which
 *  matches the editor's plane closely enough while staying collidable. */
const PLANE_THICKNESS = 0.2;

const SKYBOX_COLORS: Record<string, string> = {
  Morning: "#87ceeb",
  Sunset: "#fdba74",
  SciFi: "#1e293b",
  Cloudy: "#94a3b8",
  Midnight: "#0f172a",
};

/**
 * Studio's per-part edits → the engine's.
 *
 * Almost a structural copy: the applier in `modelPartOverrides.ts` reads the
 * same field names, the same "#rrggbb" colours and the same DEGREE rotations.
 * The one thing that must change is the part's own texture URL — Studio stores
 * it project-relative ("/api/textures/12"), which would 404 from the launcher's
 * origin, exactly as the part-level maps do.
 *
 * Entries with no usable fields, and keys that are not a part index, are
 * dropped: an empty object must not travel, or the engine would treat a part as
 * edited when nothing about it changed.
 */
function convertPartOverrides(
  raw: Record<string, StudioPartOverride> | undefined,
): Record<string, PartOverride> | undefined {
  if (!raw) return undefined;
  const converted: Record<string, PartOverride> = {};

  for (const [key, override] of Object.entries(raw)) {
    if (!override || Object.keys(override).length === 0) continue;
    const index = Number(key);
    if (!Number.isInteger(index) || index < 0) continue;

    const next: PartOverride = {};
    if (typeof override.visible === "boolean") next.visible = override.visible;
    if (typeof override.color === "string") next.color = override.color;
    if (typeof override.roughness === "number") next.roughness = override.roughness;
    if (typeof override.metalness === "number") next.metalness = override.metalness;
    if (typeof override.emissive === "string") next.emissive = override.emissive;
    if (typeof override.textureUrl === "string") {
      next.textureUrl = override.textureUrl ? studioAssetUrl(override.textureUrl) : "";
    }
    if (override.position) next.position = override.position;
    if (override.rotation) next.rotation = override.rotation;
    if (override.scale) next.scale = override.scale;

    if (Object.keys(next).length > 0) converted[key] = next;
  }

  return Object.keys(converted).length > 0 ? converted : undefined;
}

export function studioProjectToWorld(project: StudioProject): {
  world: BuiltWorld;
  settings: SceneSettings;
} {
  const entities = project.sceneData.rootEntities ?? [];
  const env = project.sceneData.environment ?? {};

  let nextId = 1;
  const parts: Part[] = [];
  const spawnParts: THREE.Vector3[] = [];
  const checkpointLocs: THREE.Vector3[] = [];
  let coinCount = 0;
  let checkpointStage = 0;

  for (const entity of entities) {
    if (entity.service && entity.service !== "Workspace") continue;
    const transform = findComponent<StudioTransform>(entity, "Transform");
    if (!transform) continue;
    const mesh = findComponent<StudioMesh>(entity, "Mesh");
    if (!mesh) continue;

    const pos = transform.position ?? { x: 0, y: 0, z: 0 };
    const scale = transform.scale ?? { x: 2, y: 2, z: 2 };
    // Keep scale sane: Studio entities often encode world size in Transform scale.
    const size = new THREE.Vector3(Math.max(0.2, scale.x), Math.max(0.2, scale.y), Math.max(0.2, scale.z));

    let shape: PartShape = "block";
    const geometryName = (typeof mesh.geometry === "string" ? mesh.geometry : "cube")
      .trim()
      .toLowerCase();
    const geometrySuffix = geometryName.slice(geometryName.lastIndexOf(".") + 1);
    const geometry = geometrySuffix === "ball" ? "sphere" : geometrySuffix;
    const terrainData = geometry === "terrain" ? mesh.terrainData : undefined;
    if (geometry === "terrain" && !isTerrainData(terrainData)) {
      throw new Error(`Studio terrain "${entity.name}" has missing or invalid heightfield data.`);
    }
    // Imported 3D model (geometry "custom"): drawn as its own object with its
    // own materials, sized to the part box — the same box Studio uses.
    const isModel = geometry === "custom" && typeof mesh.modelUrl === "string" && mesh.modelUrl.length > 0;
    if (geometry === "sphere") shape = "sphere";
    else if (geometry === "cylinder") shape = "cylinder";
    else if (geometry === "wedge") shape = "wedge";
    else if (geometry === "capsule") shape = "capsule";
    else if (geometry === "cone") shape = "cone";
    else if (geometry === "terrain") shape = "terrain";
    // "plane" (Studio ground) has no engine equivalent — a thin slab keeps the
    // same footprint and stays walkable. Studio's own Y scale for a plane is
    // meaningless (the quad is drawn at y = 0), so it is replaced outright
    // instead of being clamped.
    else if (geometry === "plane") {
      size.y = PLANE_THICKNESS;
      shape = "block";
    }

    // Convert Studio rotation (radians) to engine Euler.
    const rot = transform.rotation ?? { x: 0, y: 0, z: 0 };
    const hasRotation = rot.x !== 0 || rot.y !== 0 || rot.z !== 0;

    const { kind, collidable } = classifyEntity(entity);
    const hasWaterZone = entity.components.some((component) => component.type === "WaterZone" && component.enabled !== false);
    const isWater = entity.className.toLowerCase() === "water" ||
      entity.name.trim().toLowerCase() === "water" ||
      (typeof mesh.material === "string" && mesh.material.toLowerCase() === "water") ||
      hasWaterZone;
    const body = findComponent<StudioRigidBody>(entity, "RigidBody");
    const isStatic = !body || body.mass === 0 || body.mass === undefined;

    // An imported model carries no shape keyword in its name, so classifyEntity
    // always reports "platform". Tag it explicitly so the engine routes it to
    // the model renderer instead of the static batch.
    const resolvedKind: PartKind = isModel ? "model" : kind;
    // Models are solid: their collider is the AABB of the part box.
    const isCollidable = !isWater && resolvedKind !== "coin" && (isModel || collidable);

    // Emissive Studio materials map to the engine's "neon" material.
    const emissive = mesh.emissive && (mesh.emissiveIntensity ?? 0) > 0.3;
    const material: PartMaterial = isWater ? "water" : emissive ? "neon" : "plastic";
    const color = hexColor(mesh.color, isWater ? 0x0284c7 : shape === "terrain" ? 0x6b8e4e : kind === "win" ? 0xffd23f : kind === "kill" ? 0xd83a17 : kind === "checkpoint" ? 0x35c1ff : 0x9ca3af);

    const part: Part = {
      id: nextId++,
      pos: new THREE.Vector3(pos.x, pos.y, pos.z),
      size,
      color,
      material,
      shape,
      collidable: isCollidable,
      anchored: isStatic,
      kind: resolvedKind,
      // Every PBR map assigned in Studio travels to the game world — the
      // engine's materialFor applies them via the shared surfaceAppearance
      // rules, so a textured part looks the same in the launcher game.
      //
      // The URLs MUST go through studioAssetUrl: Studio stores them as
      // project-relative paths ("/api/textures/12") and the game runs on a
      // different origin, so an un-prefixed path would 404 (blank/broken map).
      // studioAssetUrl leaves data:/blob:/http(s): URLs untouched.
      textureUrl: mesh.textureUrl ? studioAssetUrl(String(mesh.textureUrl)) : undefined,
      normalMapUrl: mesh.normalMapUrl ? studioAssetUrl(String(mesh.normalMapUrl)) : undefined,
      roughnessMapUrl: mesh.roughnessMapUrl ? studioAssetUrl(String(mesh.roughnessMapUrl)) : undefined,
      metalnessMapUrl: mesh.metalnessMapUrl ? studioAssetUrl(String(mesh.metalnessMapUrl)) : undefined,
      emissiveMapUrl: mesh.emissiveMapUrl ? studioAssetUrl(String(mesh.emissiveMapUrl)) : undefined,
      textureTiling: mesh.textureTiling as { u: number; v: number } | undefined,
      textureOffset: mesh.textureOffset as { u: number; v: number } | undefined,
      alphaMode: mesh.alphaMode as "Opaque" | "Blend" | "Mask" | undefined,
      alphaCutoff: typeof mesh.alphaCutoff === "number" ? mesh.alphaCutoff : undefined,
      transparency: typeof mesh.transparency === "number" ? Math.max(0, Math.min(1, mesh.transparency)) : undefined,
      textureTint: typeof mesh.textureTint === "string" ? mesh.textureTint : undefined,
      // Model parts need an ABSOLUTE URL: the launcher runs on a different
      // origin, so a project-relative "/api/models/12" would 404 in the game.
      modelUrl: isModel ? studioAssetUrl(mesh.modelUrl as string) : undefined,
      // Edits of individual meshes travel with the model, so a wall repainted
      // in Studio's Inspector is that colour in the game too.
      partOverrides: isModel ? convertPartOverrides(mesh.partOverrides) : undefined,
      terrainData: isTerrainData(terrainData) ? {
        resolution: terrainData.resolution,
        heights: [...terrainData.heights],
        colors: [...terrainData.colors],
        revision: terrainData.revision,
      } : undefined,
      particleEmitter: convertParticleEmitter(entity),
      light: convertLight(entity),
      emissiveColor: typeof mesh.emissive === "string" ? mesh.emissive : undefined,
      emissiveIntensity: typeof mesh.emissiveIntensity === "number"
        ? Math.max(0, Math.min(5, mesh.emissiveIntensity))
        : undefined,
      meta: {},
    };

    if (hasRotation) {
      part.rotation = new THREE.Euler(rot.x, rot.y, rot.z, "XYZ");
    }

    if (kind === "coin") {
      part.meta = { ...part.meta, baseY: pos.y, spin: true };
      coinCount++;
    }
    if (kind === "checkpoint") {
      // First checkpoint-like object (usually a SpawnLocation or "Player") is the spawn.
      // The className may be just "Part" — detect by NAME too: "Spawn", "Start",
      // "SpawnLocation", any name containing "spawn". Otherwise the start point
      // silently lands into checkpointLocs and the player spawns on stage 1.
      const nameLower = entity.name.toLowerCase();
      const classNameLower = entity.className.toLowerCase();
      const isSpawnLike =
        classNameLower.includes("spawn") ||
        nameLower === "spawn" ||
        nameLower === "start" ||
        nameLower.includes("spawn") ||
        nameLower === "player";
      const loc = new THREE.Vector3(pos.x, pos.y + Math.max(1, size.y / 2) + 1, pos.z);
      if (isSpawnLike) spawnParts.push(loc);
      else {
        // Stage number drives the engine's checkpoint progression. Without it
        // the engine sees stg = this.stage and the level never advances.
        checkpointStage++;
        checkpointLocs.push(loc);
        part.meta = { ...part.meta, stage: checkpointStage };
      }
    }

    parts.push(part);
  }

  const fallbackSpawn = new THREE.Vector3(0, 5, 0);
  const spawnPos = spawnParts[0] ?? checkpointLocs[0] ?? fallbackSpawn;
  const checkpoints = [spawnPos, ...checkpointLocs];
  const totalStages = Math.max(1, checkpoints.length - 1);

  const waterLevel = env.waterLevel ?? -100;
  const fogDensity = typeof env.fogDensity === "number" ? Math.max(0, env.fogDensity) : 0.01;
  const fogFar = fogDensity > 0 ? Math.max(40, Math.min(1000, 3.2 / fogDensity)) : 1000;
  const settings: SceneSettings = {
    skyColor: env.skyColor ?? SKYBOX_COLORS[env.skybox ?? "Morning"] ?? "#87ceeb",
    skyboxUrl: typeof env.skyboxUrl === "string" && env.skyboxUrl ? studioAssetUrl(env.skyboxUrl) : undefined,
    autoAtmosphere: env.autoAtmosphere,
    timeOfDay: typeof env.timeOfDay === "number" ? Math.max(0, Math.min(24, env.timeOfDay)) : undefined,
    latitude: typeof env.latitude === "number" ? Math.max(-90, Math.min(90, env.latitude)) : undefined,
    atmosphereDensity: typeof env.atmosphereDensity === "number" ? Math.max(0, Math.min(1, env.atmosphereDensity)) : undefined,
    atmosphereOffset: typeof env.atmosphereOffset === "number" ? Math.max(-1, Math.min(1, env.atmosphereOffset)) : undefined,
    atmosphereColor: env.atmosphereColor,
    atmosphereDecay: env.atmosphereDecay,
    atmosphereGlare: typeof env.atmosphereGlare === "number" ? Math.max(0, Math.min(10, env.atmosphereGlare)) : undefined,
    atmosphereHaze: typeof env.atmosphereHaze === "number" ? Math.max(0, Math.min(10, env.atmosphereHaze)) : undefined,
    fogColor: env.fogColor ?? "#87ceeb",
    fogNear: fogFar * 0.1875,
    fogFar,
    fogEnabled: env.fogEnabled !== false,
    ambientColor: env.ambientColor,
    ambientIntensity: typeof env.ambientIntensity === "number" ? env.ambientIntensity : undefined,
    sunColor: env.sunColor,
    sunIntensity: typeof env.sunIntensity === "number" ? env.sunIntensity : undefined,
    sunDirection: env.sunDirection,
    shadowsEnabled: env.shadowsEnabled,
    exposure: env.exposure,
    enableHDR: env.enableHDR,
    voidLevel: waterLevel > -50 ? waterLevel - 12 : -40,
    waterLevel,
    waterColor: env.waterColor ?? "#0284c7",
  };

  // A finish pad is OPTIONAL: the author decides whether their experience has
  // a goal. Worlds without one simply never set `won`, so they play as a
  // sandbox (the win screen is only shown when the player touches a part of
  // kind "win" that the AUTHOR placed — everything here is authored content).
  const hasFinish = parts.some((p) => p.kind === "win");

  return {
    world: {
      parts,
      spawnPos,
      checkpoints,
      totalStages,
      totalCoins: coinCount,
      hasFinish,
    },
    settings,
  };
}
