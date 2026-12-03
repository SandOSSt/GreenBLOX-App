// Texture painting for catalog items in the launcher.
//
// Mirror of greenblox-studio/src/engine/runtime/itemTexture.ts, so an item that
// carries `textureUrl` in its data looks IDENTICAL in the studio item creator,
// the generated thumbnail, the wardrobe preview and the in-game avatar.
//
// The only real difference: the launcher runs on a different origin (:5173) than
// the studio (:3001), so every textures URL is turned absolute through
// studioAssetUrl() before the loader sees it. Without that the request would hit
// the launcher origin, 404 and the item would silently fall back to flat colour.

import * as THREE from "three";
import { studioAssetUrl } from "./studioOrigin";

/** Item data contract written by the Studio item creator:
 *    textureUrl?: string     — "/api/textures/{id}" (studio-relative)
 *    textureTiling?: number  — repeated on both axes (1..12)
 *  The texture REPLACES the surface colour (materials are whitened), so the
 *  picked colour never tints the image. Colour/pattern stay as the fallback. */

export const DEFAULT_TEXTURE_TILING = 1;
export const MIN_TEXTURE_TILING = 1;
export const MAX_TEXTURE_TILING = 12;

/** Сила карты нормалей: 1 — как в файле, 0 — плоско, >1 — рельефнее. */
export const DEFAULT_NORMAL_SCALE = 1;
export const MIN_NORMAL_SCALE = 0;
export const MAX_NORMAL_SCALE = 3;

/** True when the item has a texture assigned. */
export function hasItemTexture(data: Record<string, unknown> | undefined | null): boolean {
  return readItemTextureUrl(data).length > 0;
}

/** Read the normal map URL (empty string means "no map"). */
export function readItemNormalMapUrl(data: Record<string, unknown> | undefined | null): string {
  const raw = data?.normalMapUrl;
  return typeof raw === "string" ? raw.trim() : "";
}

/** Read the normal relief strength (0 flat, 1 as authored, up to 3). */
export function readItemNormalScale(data: Record<string, unknown> | undefined | null): number {
  const raw = data?.normalScale;
  if (typeof raw !== "number" || !Number.isFinite(raw)) return DEFAULT_NORMAL_SCALE;
  const rounded = Math.round(raw * 100) / 100;
  return Math.min(Math.max(rounded, MIN_NORMAL_SCALE), MAX_NORMAL_SCALE);
}

/** Read the roughness map URL. */
export function readItemRoughnessMapUrl(data: Record<string, unknown> | undefined | null): string {
  const raw = data?.roughnessMapUrl;
  return typeof raw === "string" ? raw.trim() : "";
}

/** Read the metalness map URL. */
export function readItemMetalnessMapUrl(data: Record<string, unknown> | undefined | null): string {
  const raw = data?.metalnessMapUrl;
  return typeof raw === "string" ? raw.trim() : "";
}

/** Read the emissive map URL. */
export function readItemEmissiveMapUrl(data: Record<string, unknown> | undefined | null): string {
  const raw = data?.emissiveMapUrl;
  return typeof raw === "string" ? raw.trim() : "";
}

/** True when the item carries at least one PBR map besides colour. */
export function hasItemSurfaceMaps(data: Record<string, unknown> | undefined | null): boolean {
  return (
    readItemNormalMapUrl(data).length > 0 ||
    readItemRoughnessMapUrl(data).length > 0 ||
    readItemMetalnessMapUrl(data).length > 0 ||
    readItemEmissiveMapUrl(data).length > 0
  );
}

/** What kind of map this is: colour reads as sRGB, normal/roughness linearly. */
export type ItemMapSpace = "srgb" | "linear";

export interface ItemMapOptions {
  /** Repeat on both axes. */
  tiling?: number;
  /** Colour space. Defaults to sRGB (a colour map). */
  space?: ItemMapSpace;
}

/** Cache keyed by `url|tiling|space`: the repeat lives on the texture itself, and
 *  the same image can be used at different tiling per item, so the object must not
 *  be shared across different repeats. The colour space is part of the key too —
 *  a colour map reads as sRGB while a normal map MUST read linearly, or the
 *  relief comes out inverted. */
const textureCache = new Map<string, THREE.Texture>();
const textureRequests = new Map<string, Promise<THREE.Texture>>();

const WHITE = new THREE.Color("#ffffff");

/** Read the item's texture URL; empty string means "no texture". */
export function readItemTextureUrl(data: Record<string, unknown> | undefined | null): string {
  const raw = data?.textureUrl;
  return typeof raw === "string" ? raw.trim() : "";
}

/** Read the tiling, clamped to the supported range. */
export function readItemTextureTiling(data: Record<string, unknown> | undefined | null): number {
  const raw = data?.textureTiling;
  if (typeof raw !== "number" || !Number.isFinite(raw)) return DEFAULT_TEXTURE_TILING;
  return clampTiling(raw);
}

export function clampTiling(value: number): number {
  if (!Number.isFinite(value)) return DEFAULT_TEXTURE_TILING;
  const rounded = Math.round(value * 100) / 100;
  return Math.min(Math.max(rounded, MIN_TEXTURE_TILING), MAX_TEXTURE_TILING);
}

/** Textures live in a shared cache — disposing one with the item meshes would
 *  hand a destroyed GPU object to the next item using the same image. */
export function isSharedItemTexture(texture: THREE.Texture | null | undefined): boolean {
  if (!texture) return false;
  const userData = (texture as { userData?: Record<string, unknown> }).userData;
  return userData?.gbSharedItemTexture === true;
}

/**
 * Load a texture (cached, concurrent requests deduplicated).
 * `url` may be studio-relative — it is made absolute here.
 */
export function loadItemTexture(
  url: string,
  tilingOrOptions: number | ItemMapOptions = DEFAULT_TEXTURE_TILING
): Promise<THREE.Texture> {
  const absolute = studioAssetUrl(url);
  const options: ItemMapOptions =
    typeof tilingOrOptions === "number" ? { tiling: tilingOrOptions } : tilingOrOptions;
  const repeat = clampTiling(options.tiling ?? DEFAULT_TEXTURE_TILING);
  const space: ItemMapSpace = options.space === "linear" ? "linear" : "srgb";
  const key = `${absolute}|${repeat}|${space}`;

  const cached = textureCache.get(key);
  if (cached) return Promise.resolve(cached);

  const pending = textureRequests.get(key);
  if (pending) return pending;

  const request = new Promise<THREE.Texture>((resolve, reject) => {
    const loader = new THREE.TextureLoader();
    loader.setCrossOrigin("anonymous");
    loader.load(
      absolute,
      (texture) => {
        // A normal map read as sRGB flips the relief: light lands on the wrong
        // side. Colour maps — the opposite, sRGB.
        texture.colorSpace = space === "srgb" ? THREE.SRGBColorSpace : THREE.LinearSRGBColorSpace;
        texture.wrapS = THREE.RepeatWrapping;
        texture.wrapT = THREE.RepeatWrapping;
        texture.anisotropy = 4;
        texture.repeat.set(repeat, repeat);
        (texture.userData as Record<string, unknown>).gbSharedItemTexture = true;
        texture.needsUpdate = true;
        textureCache.set(key, texture);
        textureRequests.delete(key);
        resolve(texture);
      },
      undefined,
      () => {
        textureRequests.delete(key);
        reject(new Error(`Не удалось загрузить текстуру: ${absolute}`));
      }
    );
  });

  textureRequests.set(key, request);
  return request;
}

export interface ApplyItemTextureOptions {
  /** Repeat on both axes. */
  tiling?: number;
  /** Whiten base colour so it does not tint the image. Default true. */
  whiten?: boolean;
}

/**
 * Paint the texture onto every mesh of `root`. Resolves once the map is actually
 * assigned. Returns false when the item has no texture or the image failed —
 * callers then keep the procedural colour/pattern.
 */
export async function applyItemTexture(
  root: THREE.Object3D,
  url: string,
  options: ApplyItemTextureOptions = {}
): Promise<boolean> {
  const trimmed = url.trim();
  if (!trimmed) return false;

  let texture: THREE.Texture;
  try {
    texture = await loadItemTexture(trimmed, clampTiling(options.tiling ?? DEFAULT_TEXTURE_TILING));
  } catch {
    return false;
  }

  applyTextureToObject(root, texture, options.whiten !== false);
  return true;
}

export interface ApplyItemMapsOptions {
  /** Repeat on both axes. */
  tiling?: number;
}

/**
 * Paint the normal map onto every mesh of `root`.
 *
 * This is the answer to "the model looks like cardboard": a surface without a
 * normal map is lit flat. The map is read LINEARLY (otherwise the relief flips)
 * and does not touch the material colour.
 */
export async function applyItemNormalMap(
  root: THREE.Object3D,
  url: string,
  options: ApplyItemMapsOptions & { scale?: number } = {}
): Promise<boolean> {
  const trimmed = url.trim();
  if (!trimmed) return false;

  let texture: THREE.Texture;
  try {
    texture = await loadItemTexture(trimmed, {
      tiling: clampTiling(options.tiling ?? DEFAULT_TEXTURE_TILING),
      space: "linear",
    });
  } catch {
    return false;
  }

  const scale =
    typeof options.scale === "number" && Number.isFinite(options.scale)
      ? options.scale
      : DEFAULT_NORMAL_SCALE;
  applyNormalMapToObject(root, texture, scale);
  return true;
}

/** Assign the texture as `normalMap` and set the relief strength. */
function applyNormalMapToObject(root: THREE.Object3D, texture: THREE.Texture, scale: number): void {
  root.traverse((object) => {
    if (!(object instanceof THREE.Mesh)) return;
    const materials = Array.isArray(object.material) ? object.material : [object.material];
    for (const material of materials) {
      if (!(material instanceof THREE.MeshStandardMaterial)) continue;
      material.normalMap = texture;
      material.normalScale.set(scale, scale);
      material.needsUpdate = true;
    }
  });
}

/**
 * Apply ALL of the item's maps (normal/roughness/metalness/emissive) onto the
 * finished meshes. Returns the number of maps assigned.
 *
 * Metalness and roughness go together: when a map is set the material factors
 * are raised to 1, otherwise the map would multiply the old value and its effect
 * would be almost invisible.
 */
export async function applyItemSurfaceMaps(
  root: THREE.Object3D,
  data: Record<string, unknown> | undefined | null,
  options: ApplyItemMapsOptions = {}
): Promise<number> {
  const tiling = clampTiling(options.tiling ?? readItemTextureTiling(data));
  let applied = 0;

  const normalUrl = readItemNormalMapUrl(data);
  if (normalUrl) {
    const ok = await applyItemNormalMap(root, normalUrl, { tiling, scale: readItemNormalScale(data) });
    if (ok) applied += 1;
  }

  const layers: Array<{ url: string; slot: "roughnessMap" | "metalnessMap" | "emissiveMap" }> = [
    { url: readItemRoughnessMapUrl(data), slot: "roughnessMap" },
    { url: readItemMetalnessMapUrl(data), slot: "metalnessMap" },
    { url: readItemEmissiveMapUrl(data), slot: "emissiveMap" },
  ];

  for (const layer of layers) {
    if (!layer.url) continue;
    let texture: THREE.Texture;
    try {
      texture = await loadItemTexture(layer.url, { tiling, space: "linear" });
    } catch {
      continue;
    }
    applyChannelMapToObject(root, texture, layer.slot);
    applied += 1;
  }

  return applied;
}

/** Assign a map to a concrete material slot and raise the factor to 1. */
function applyChannelMapToObject(
  root: THREE.Object3D,
  texture: THREE.Texture,
  slot: "roughnessMap" | "metalnessMap" | "emissiveMap"
): void {
  root.traverse((object) => {
    if (!(object instanceof THREE.Mesh)) return;
    const materials = Array.isArray(object.material) ? object.material : [object.material];
    for (const material of materials) {
      if (!(material instanceof THREE.MeshStandardMaterial)) continue;
      if (slot === "roughnessMap") {
        material.roughnessMap = texture;
        material.roughness = 1;
      } else if (slot === "metalnessMap") {
        material.metalnessMap = texture;
        material.metalness = 1;
      } else {
        material.emissiveMap = texture;
        if (material.emissive.getHex() === 0x000000) material.emissive.set("#ffffff");
      }
      material.needsUpdate = true;
    }
  });
}

/** Every map slot an imported model can bring along from its own file. */
const MATERIAL_MAP_SLOTS = [
  "map",
  "normalMap",
  "roughnessMap",
  "metalnessMap",
  "emissiveMap",
  "aoMap",
] as const;

type MaterialWithMaps = THREE.Material & {
  color?: THREE.Color;
  normalScale?: THREE.Vector2;
  aoMapIntensity?: number;
};

/**
 * Готова ли карта к сэмплированию.
 *
 * У `<img>`, который ещё грузится (или уже упал с 404), `complete === false`
 * либо `naturalWidth === 0` — такую карту three.js отдать в WebGL не может.
 * Для canvas/ImageBitmap/DataTexture этих полей нет — смотрим на размеры.
 */
function hasPixels(texture: THREE.Texture | null | undefined): boolean {
  if (!texture) return false;
  const image = texture.image as
    | (HTMLImageElement & { width?: number; height?: number })
    | undefined;
  if (!image) return false;
  if (typeof image.complete === "boolean") {
    return image.complete && (image.naturalWidth ?? 0) > 0;
  }
  return Boolean(image.width || image.height);
}

/**
 * Drop the maps an imported model carries but which never loaded.
 *
 * An FBX/GLB names its own side-car files ("…_basecolor.png", "…_normal.png").
 * Those files are not shipped with the item, so in the game they 404 — and
 * three.js keeps the slot filled with an image-less texture. WebGL then samples
 * the empty texture, which for a NORMAL map means garbage normals and a mesh
 * that renders BLACK no matter what colour or color map it has. Clearing the
 * dead slots is what makes an imported item visible at all.
 *
 * Shared item textures (our own cache) always have pixels, so they survive.
 */
export function stripDeadModelMaps(root: THREE.Object3D): number {
  let cleared = 0;
  root.traverse((object) => {
    if (!(object instanceof THREE.Mesh)) return;
    const materials = Array.isArray(object.material) ? object.material : [object.material];
    for (const material of materials) {
      if (!material) continue;
      const target = material as MaterialWithMaps & Record<string, unknown>;
      let touched = false;
      for (const slot of MATERIAL_MAP_SLOTS) {
        const map = target[slot] as THREE.Texture | null | undefined;
        // Карта из общего кэша предметов — наша, её не трогаем даже пока
        // картинка догружается: перезапишется в applyTextureToObject.
        if (map && !isSharedItemTexture(map) && !hasPixels(map)) {
          target[slot] = null;
          touched = true;
          cleared += 1;
        }
      }
      if (touched) {
        if (target.normalScale instanceof THREE.Vector2) target.normalScale.set(1, 1);
        material.needsUpdate = true;
      }
    }
  });
  return cleared;
}

function applyTextureToObject(root: THREE.Object3D, texture: THREE.Texture, whiten: boolean): void {
  // Сам файл модели мог притащить битые карты (их PNG рядом с ней нет).
  // Обнуляем их ДО наложения — иначе карта нормалей без картинки красит меш
  // в чёрный, и никакая текстура предмета этого не перебивает.
  stripDeadModelMaps(root);
  root.traverse((object) => {
    if (!(object instanceof THREE.Mesh)) return;
    const materials = Array.isArray(object.material) ? object.material : [object.material];
    for (const material of materials) {
      if (!material || !("map" in material)) continue;
      const target = material as THREE.Material & { map?: THREE.Texture | null; color?: THREE.Color };
      if (target.map === texture && (!whiten || !target.color || target.color.equals(WHITE))) continue;
      target.map = texture;
      if (whiten && target.color instanceof THREE.Color) target.color.set("#ffffff");
      material.needsUpdate = true;
    }
  });
}

/** Drop every cached texture (called when the game/world tears down). */
export function releaseItemTextures(): void {
  for (const texture of textureCache.values()) texture.dispose();
  textureCache.clear();
  textureRequests.clear();
}
