// Per-part edits of an imported model, applied to the in-game instance.
//
// The Studio wrote these edits (see the Inspector's "Выбранная часть" card) and
// they travel to the game on the part itself. A model is ONE part made of many
// meshes, so "this wall is red" cannot be expressed on the part: the edit
// belongs to a single mesh of a single placed model.
//
// Indexing rule, and the whole reason this module exists: an override key is
// the position of the mesh in a PRE-ORDER walk of the model root — the very
// order `modelAnalysis.ts` numbers the parts in, the Studio's viewport pick
// uses, and `outlineMeshes` in `itemOutline.ts` already walks. If the game used
// any other order, editing part 3 in the editor would repaint part 11 in game.
//
// Two invariants:
//  - `instantiateModel` clones the object graph but NOT the materials: every
//    clone (and the cached template itself, shared by every part using this
//    file) points at the same material objects. Editing a part must therefore
//    clone its material first, or one recoloured wall repaints every copy of
//    the model in the world.
//  - Edits are applied to a freshly instantiated clone, never accumulated, so
//    re-attaching a part cannot double an offset.

import * as THREE from "three";
import type { PartOverride } from "./types";

/** How the engine loads a texture for a part's own ColorMap. The caller owns
 *  the cache, so this module never creates or disposes textures. */
export type PartTextureResolver = (url: string) => THREE.Texture | null;

/** Materials cloned for individual parts. The CALLER owns them: they belong to
 *  no cache, so whoever created them must dispose them with the instance. */
export interface PartOverrideResult {
  clonedMaterials: THREE.MeshStandardMaterial[];
  /** How many meshes were changed — used by tests and diagnostics. */
  changedParts: number;
}

const DEG_TO_RAD = Math.PI / 180;

function isOwn(value: object, key: string): boolean {
  return Object.prototype.hasOwnProperty.call(value, key);
}

/**
 * Every mesh of a model, in the order a part index refers to.
 *
 * `traverse` visits the root first, so a mesh that IS the root would be part 0 —
 * exactly how `analyzeModelRoot` numbers parts in Studio. Both sides must walk
 * identically or an edit lands on the wrong mesh.
 */
export function modelMeshes(root: THREE.Object3D): THREE.Mesh[] {
  const meshes: THREE.Mesh[] = [];
  root.traverse((child) => {
    const mesh = child as THREE.Mesh;
    if (mesh.isMesh && mesh.geometry) meshes.push(mesh);
  });
  return meshes;
}

/** The effective override entries, in part-index order, with empty and
 *  malformed keys dropped. */
export function listPartOverrides(
  overrides: Record<string, PartOverride> | undefined,
): Array<{ index: number; override: PartOverride }> {
  if (!overrides) return [];
  const entries: Array<{ index: number; override: PartOverride }> = [];
  for (const [key, override] of Object.entries(overrides)) {
    if (!override || Object.keys(override).length === 0) continue;
    const index = Number(key);
    if (!Number.isInteger(index) || index < 0) continue;
    entries.push({ index, override });
  }
  entries.sort((a, b) => a.index - b.index);
  return entries;
}

/** True when the part carries at least one effective edit. */
export function hasPartOverrides(overrides: Record<string, PartOverride> | undefined): boolean {
  return listPartOverrides(overrides).length > 0;
}

function needsMaterialClone(override: PartOverride): boolean {
  return (
    isOwn(override, "color") ||
    isOwn(override, "roughness") ||
    isOwn(override, "metalness") ||
    isOwn(override, "emissive") ||
    isOwn(override, "textureUrl")
  );
}

function applyMaterial(
  mesh: THREE.Mesh,
  override: PartOverride,
  resolveTexture: PartTextureResolver,
): THREE.MeshStandardMaterial | null {
  const source = Array.isArray(mesh.material) ? mesh.material[0] : mesh.material;
  if (!(source instanceof THREE.MeshStandardMaterial)) return null;

  const material = source.clone();
  if (override.color) {
    try {
      material.color.set(override.color);
    } catch {
      /* An unparseable colour leaves the material's own colour in place. */
    }
  }
  if (typeof override.roughness === "number" && Number.isFinite(override.roughness)) {
    material.roughness = override.roughness;
  }
  if (typeof override.metalness === "number" && Number.isFinite(override.metalness)) {
    material.metalness = override.metalness;
  }
  if (isOwn(override, "emissive")) {
    if (override.emissive) {
      material.emissive.set(override.emissive);
      if (material.emissiveIntensity <= 0) material.emissiveIntensity = 1;
    } else {
      material.emissive.set(0x000000);
    }
  }
  if (isOwn(override, "textureUrl")) {
    const url = typeof override.textureUrl === "string" ? override.textureUrl.trim() : "";
    material.map = url ? resolveTexture(url) : null;
  }
  material.needsUpdate = true;
  mesh.material = material;
  return material;
}

function applyTransform(mesh: THREE.Mesh, override: PartOverride): void {
  // Offsets are relative to the file's own transform of this mesh, which is
  // still intact on a fresh clone, so applying twice cannot compound.
  if (override.position) {
    const base = mesh.position.clone();
    mesh.position.set(
      base.x + override.position.x,
      base.y + override.position.y,
      base.z + override.position.z,
    );
  }
  if (override.rotation) {
    const base = mesh.quaternion.clone();
    const turn = new THREE.Quaternion().setFromEuler(
      new THREE.Euler(
        override.rotation.x * DEG_TO_RAD,
        override.rotation.y * DEG_TO_RAD,
        override.rotation.z * DEG_TO_RAD,
      ),
    );
    mesh.quaternion.copy(base).multiply(turn);
  }
  if (override.scale) {
    const base = mesh.scale.clone();
    mesh.scale.set(base.x * override.scale.x, base.y * override.scale.y, base.z * override.scale.z);
  }
}

/**
 * Apply one part's edits to its model instance.
 *
 * `root` is the freshly instantiated model (the object returned by
 * `instantiateModel`), so its meshes are a private copy of the template and the
 * edits cannot leak into the cached file or into any other part.
 */
export function applyPartOverrides(
  root: THREE.Object3D,
  overrides: Record<string, PartOverride> | undefined,
  resolveTexture: PartTextureResolver,
): PartOverrideResult {
  const result: PartOverrideResult = { clonedMaterials: [], changedParts: 0 };
  const entries = listPartOverrides(overrides);
  if (entries.length === 0) return result;

  const meshes = modelMeshes(root);
  for (const { index, override } of entries) {
    const mesh = meshes[index];
    if (!mesh) continue;
    if (isOwn(override, "visible")) mesh.visible = override.visible !== false;
    if (needsMaterialClone(override)) {
      const cloned = applyMaterial(mesh, override, resolveTexture);
      if (cloned) result.clonedMaterials.push(cloned);
    }
    applyTransform(mesh, override);
    result.changedParts += 1;
  }
  return result;
}
