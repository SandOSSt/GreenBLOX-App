// Зеркало студийного `src/engine/materials/surfaceAppearance.ts` для игрового
// движка лаунчера.
//
// Логика идентична студийной — отличается только тип: в студии это
// `MeshComponent` (цвет строкой "#rrggbb", roughness/metalness на компоненте),
// в игре — `Part` (цвет числом, roughness/metalness берутся из MATERIAL_PROPS
// по `part.material`). Поэтому из ключа внешнего вида убраны roughness и
// metalness: за них отвечает материал части, который уже входит в ключ кэша
// материала в RobloxEngine.

import * as THREE from "three";
import type { Part } from "./types";

export type MaterialMapKind = "color" | "normal" | "roughness" | "metalness" | "emissive";

/**
 * Материалы, к которым применимы эти правила внешнего вида.
 *
 * MeshLambertMaterial взят для плоских (не-PBR) видов: он считает диффузное
 * освещение и полностью пропускает физически-корректный путь (IBL/GGX,
 * шероховатость, металличность). На студийных картах с тысячами частей
 * фрагментный шейдер Standard был главной стоимостью кадра, а слайдер качества
 * графики его не трогал — поэтому лаги «не проходили» даже на низких настройках.
 * Карты Roughness/Metalness существуют только у MeshStandardMaterial, поэтому
 * часть видов обязана остаться на Standard (см. RobloxEngine.materialFor).
 */
export type AppearanceMaterial = THREE.MeshStandardMaterial | THREE.MeshLambertMaterial;

/** Поля Part, в которых лежат URL карт. */
export type MaterialMapField =
  | "textureUrl"
  | "normalMapUrl"
  | "roughnessMapUrl"
  | "metalnessMapUrl"
  | "emissiveMapUrl";

export interface MaterialMapDescriptor {
  kind: MaterialMapKind;
  field: MaterialMapField;
  label: string;
  /** true — карта данных: кодируется в линейном пространстве, не в sRGB. */
  isData: boolean;
  hint: string;
}

export const MATERIAL_MAPS: readonly MaterialMapDescriptor[] = [
  {
    kind: "color",
    field: "textureUrl",
    label: "ColorMap",
    isData: false,
    hint: "Основной цвет поверхности. Заменяет плоский цвет и задаёт прозрачность.",
  },
  {
    kind: "normal",
    field: "normalMapUrl",
    label: "NormalMap",
    isData: true,
    hint: "Рельеф без добавления геометрии.",
  },
  {
    kind: "roughness",
    field: "roughnessMapUrl",
    label: "RoughnessMap",
    isData: true,
    hint: "Умножается на шероховатость материала.",
  },
  {
    kind: "metalness",
    field: "metalnessMapUrl",
    label: "MetalnessMap",
    isData: true,
    hint: "Умножается на металличность материала.",
  },
  {
    kind: "emissive",
    field: "emissiveMapUrl",
    label: "EmissiveMap",
    isData: true,
    hint: "Светится цветом свечения материала.",
  },
] as const;

const MAP_BY_KIND = new Map<MaterialMapKind, MaterialMapDescriptor>(
  MATERIAL_MAPS.map((descriptor) => [descriptor.kind, descriptor]),
);

export function materialMapDescriptor(kind: MaterialMapKind): MaterialMapDescriptor {
  const descriptor = MAP_BY_KIND.get(kind);
  if (!descriptor) throw new Error(`Неизвестная карта материала: ${kind}`);
  return descriptor;
}

// ============================================================================
// Чтение значений с части
// ============================================================================

/** URL одной карты или null. Пустая/пробельная строка = «карта не задана». */
export function getMaterialMapUrl(part: Part, field: MaterialMapField): string | null {
  const value = (part as unknown as Record<string, unknown>)[field];
  if (typeof value !== "string") return null;
  const trimmed = value.trim();
  return trimmed.length > 0 ? trimmed : null;
}

export interface AssignedMaterialMap {
  descriptor: MaterialMapDescriptor;
  url: string;
}

/** Все назначенные карты — в порядке MATERIAL_MAPS. */
export function listMaterialMaps(part: Part): AssignedMaterialMap[] {
  const assigned: AssignedMaterialMap[] = [];
  for (const descriptor of MATERIAL_MAPS) {
    const url = getMaterialMapUrl(part, descriptor.field);
    if (url) assigned.push({ descriptor, url });
  }
  return assigned;
}

export function hasMaterialMaps(part: Part): boolean {
  return listMaterialMaps(part).length > 0;
}

export function materialMapCount(part: Part): number {
  return listMaterialMaps(part).length;
}

// ============================================================================
// Нормализация значений
// ============================================================================

const TILING_DEFAULT = 1;
const TILING_MIN = 0.01;
const TILING_MAX = 64;
const DEFAULT_ALPHA_CUTOFF = 0.5;

function clamp(value: number, min: number, max: number): number {
  if (!Number.isFinite(value)) return min;
  return Math.min(max, Math.max(min, value));
}

function finiteOr(value: unknown, fallback: number): number {
  return typeof value === "number" && Number.isFinite(value) ? value : fallback;
}

export interface TextureTiling {
  u: number;
  v: number;
}

/** Тайлинг карт. Отсутствие поля = 1×1 (растянуть на грань). */
export function normalizeTiling(part: Part): TextureTiling {
  return {
    u: clamp(finiteOr(part.textureTiling?.u, TILING_DEFAULT), TILING_MIN, TILING_MAX),
    v: clamp(finiteOr(part.textureTiling?.v, TILING_DEFAULT), TILING_MIN, TILING_MAX),
  };
}

/** Сдвиг UV в долях текстуры. */
export function normalizeOffset(part: Part): TextureTiling {
  return {
    u: finiteOr(part.textureOffset?.u, 0),
    v: finiteOr(part.textureOffset?.v, 0),
  };
}

export type AlphaMode = "Opaque" | "Blend" | "Mask";

export function normalizeAlphaMode(part: Part): AlphaMode {
  const mode = part.alphaMode;
  return mode === "Blend" || mode === "Mask" ? mode : "Opaque";
}

export function normalizeAlphaCutoff(part: Part): number {
  return clamp(finiteOr(part.alphaCutoff, DEFAULT_ALPHA_CUTOFF), 0, 1);
}

/** Цвет части строкой "#rrggbb" — для ключа внешнего вида. */
export function partColorHex(part: Part): string {
  const value = Number.isFinite(part.color) ? part.color : 0xd0d3d7;
  return `#${(value >>> 0).toString(16).padStart(6, "0")}`;
}

/** Тинт поверх ColorMap: явный textureTint (строка) либо цвет части (число). */
export function resolveTextureTint(part: Part): string | number {
  const explicit = typeof part.textureTint === "string" ? part.textureTint.trim() : "";
  if (explicit.length > 0) return explicit;
  return Number.isFinite(part.color) ? part.color : 0xd0d3d7;
}

// ============================================================================
// Ключ внешнего вида
// ============================================================================

/**
 * Полное описание внешнего вида материала одной строкой. Служит ключом кэша
 * материалов: изменилась строка — материал надо пересобрать.
 */
export function materialAppearanceKey(part: Part): string {
  const tiling = normalizeTiling(part);
  const offset = normalizeOffset(part);
  const maps = MATERIAL_MAPS.map(
    (descriptor) => `${descriptor.kind}=${getMaterialMapUrl(part, descriptor.field) ?? ""}`,
  ).join("|");

  return [
    `c:${partColorHex(part)}`,
    `tint:${part.textureTint || ""}`,
    `t:${tiling.u}x${tiling.v}`,
    `o:${offset.u}x${offset.v}`,
    `a:${normalizeAlphaMode(part)}:${normalizeAlphaCutoff(part)}`,
    `opacity:${Math.max(0, Math.min(1, Number.isFinite(part.transparency) ? part.transparency! : 0))}`,
    `emissive:${part.emissiveColor ?? ""}:${part.emissiveIntensity ?? ""}`,
    `maps:${maps}`,
  ].join(";");
}

// ============================================================================
// Применение к материалу
// ============================================================================

export interface TextureRequest {
  url: string;
  /** Линейное пространство (карта данных) или sRGB (карта цвета). */
  isData: boolean;
  tiling: TextureTiling;
  offset: TextureTiling;
}

/** Как получить текстуру по описанию. Реализуется движком (кэш на его стороне). */
export type TextureResolver = (request: TextureRequest) => THREE.Texture | null;

function assignMap(
  material: AppearanceMaterial,
  kind: MaterialMapKind,
  texture: THREE.Texture,
): void {
  switch (kind) {
    case "color":
      material.map = texture;
      break;
    case "normal":
      material.normalMap = texture;
      material.normalScale = new THREE.Vector2(1, 1);
      break;
    // Roughness/Metalness есть только у Standard-материала. Вызывающий код
    // обязан такие виды держать на Standard; проверка ниже — страховка.
    case "roughness":
      if (material instanceof THREE.MeshStandardMaterial) material.roughnessMap = texture;
      break;
    case "metalness":
      if (material instanceof THREE.MeshStandardMaterial) material.metalnessMap = texture;
      break;
    case "emissive":
      material.emissiveMap = texture;
      break;
  }
}

/** Режим прозрачности имеет смысл только вместе с ColorMap. */
function applyAlphaMode(material: AppearanceMaterial, part: Part): void {
  const hasColorMap = getMaterialMapUrl(part, "textureUrl") !== null;
  const mode = hasColorMap ? normalizeAlphaMode(part) : "Opaque";

  material.transparent = false;
  material.alphaTest = 0;
  material.opacity = 1;
  material.depthWrite = true;

  if (mode === "Blend") {
    material.transparent = true;
    material.depthWrite = false;
  } else if (mode === "Mask") {
    material.alphaTest = normalizeAlphaCutoff(part);
  }
}

/** Тинт цвета умножается на ColorMap. Плоский цвет части — дефолтный тинт. */
function applyTint(material: AppearanceMaterial, part: Part): void {
  if (getMaterialMapUrl(part, "textureUrl") === null) return;
  try {
    material.color.set(resolveTextureTint(part) as THREE.ColorRepresentation);
  } catch {
    material.color.set(part.color);
  }
}

/**
 * Наложить все карты, режим прозрачности и тинт на материал.
 * Единственное место, где формируется внешний вид части.
 */
export function applyMaterialMaps(
  material: AppearanceMaterial,
  part: Part,
  resolveTexture: TextureResolver,
): void {
  const tiling = normalizeTiling(part);
  const offset = normalizeOffset(part);

  for (const { descriptor, url } of listMaterialMaps(part)) {
    const texture = resolveTexture({ url, isData: descriptor.isData, tiling, offset });
    if (texture) assignMap(material, descriptor.kind, texture);
  }

  applyTint(material, part);
  applyAlphaMode(material, part);
  const transparency = Math.max(0, Math.min(1, Number.isFinite(part.transparency) ? part.transparency! : 0));
  if (transparency > 0) {
    material.transparent = true;
    material.opacity = 1 - transparency;
    material.depthWrite = false;
  }
}

/** Снять с материала все карты (для переиспользования кэшированного материала). */
export function clearMaterialMaps(material: AppearanceMaterial): void {
  material.map = null;
  material.normalMap = null;
  if (material instanceof THREE.MeshStandardMaterial) {
    material.roughnessMap = null;
    material.metalnessMap = null;
  }
  material.emissiveMap = null;
  material.normalScale = new THREE.Vector2(1, 1);
}
