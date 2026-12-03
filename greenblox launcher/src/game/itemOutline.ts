// Edge-following selection outline for the launcher's 3D item previews.
//
// `THREE.BoxHelper` draws a WORLD-axis-aligned bounding box: it ignores the
// object's own rotation and never follows an imported model's shape, so a
// turned hat sat inside an un-turned cube and a GLB item was framed by a box
// instead of its own silhouette. This module mirrors what the studio scene
// renderer already does — one `LineSegments` per source mesh, whose transform
// is copied from that mesh's live world matrix — so the outline rotates with
// the item and traces the model's real edges.

import * as THREE from "three";

/** Edge threshold in degrees handed to `EdgesGeometry`. 22° keeps a rounded
 *  model's silhouette readable while still outlining flat low-poly parts —
 *  the same value the studio scene renderer uses. */
const EDGE_THRESHOLD_DEG = 22;

/** Upper bound on cached edge sets. A preview only ever sees a handful of
 *  distinct geometries, and the cap stops a long editing session (every shape
 *  swap builds a new geometry) from growing the cache forever. */
const MAX_EDGE_CACHE = 128;

/** `EdgesGeometry` copies the positions it outlines, so a cached set stays
 *  valid for as long as any outline still references it. Keyed by source
 *  geometry uuid, exactly like the studio renderer's cache. */
const edgeCache = new Map<string, THREE.EdgesGeometry>();

function edgesFor(geometry: THREE.BufferGeometry): THREE.EdgesGeometry {
  const cached = edgeCache.get(geometry.uuid);
  if (cached) return cached;
  if (edgeCache.size >= MAX_EDGE_CACHE) {
    for (const edges of edgeCache.values()) edges.dispose();
    edgeCache.clear();
  }
  const edges = new THREE.EdgesGeometry(geometry, EDGE_THRESHOLD_DEG);
  edgeCache.set(geometry.uuid, edges);
  return edges;
}

/** Every mesh the outline has to cover: the root itself when it is a mesh,
 *  plus every mesh below it (an imported model is a group of meshes). */
function outlineMeshes(root: THREE.Object3D): THREE.Mesh[] {
  const meshes: THREE.Mesh[] = [];
  if (root instanceof THREE.Mesh) meshes.push(root);
  root.traverse((child) => {
    if (child !== root && child instanceof THREE.Mesh) meshes.push(child);
  });
  return meshes;
}

/** A key that changes whenever the outline's line list must be rebuilt. Both
 *  the root object and the set of source geometries are part of it, so a model
 *  that swaps in for a procedural shape rebuilds, while an unchanged selection
 *  only re-syncs matrices. */
export function itemOutlineKey(root: THREE.Object3D): string {
  const meshes = outlineMeshes(root);
  return `${root.uuid}|${meshes.map((mesh) => mesh.geometry.uuid).join("|")}`;
}

/** Build an outline group covering `root`. The caller adds it to the scene. */
export function createItemOutline(root: THREE.Object3D, color: number): THREE.Group {
  const material = new THREE.LineBasicMaterial({
    color,
    depthTest: false,
    depthWrite: false,
    transparent: true,
    opacity: 0.95,
  });

  const outline = new THREE.Group();
  outline.name = "gb-item-outline";
  outline.renderOrder = 999;
  outline.frustumCulled = false;
  outline.userData.outlineMaterial = material;
  outline.userData.sourceRoot = root;

  for (const mesh of outlineMeshes(root)) {
    const line = new THREE.LineSegments(edgesFor(mesh.geometry), material);
    line.renderOrder = 999;
    line.frustumCulled = false;
    line.userData.sourceMesh = mesh;
    outline.add(line);
  }

  syncItemOutline(outline);
  return outline;
}

/** Copy each source mesh's live world transform onto its line. Called every
 *  frame because an item is dragged and rotated outside any scene-graph pass. */
export function syncItemOutline(outline: THREE.Group): void {
  for (const child of outline.children) {
    const line = child as THREE.LineSegments;
    const source = line.userData.sourceMesh as THREE.Mesh | undefined;
    if (!source || !source.parent) continue;
    // Refresh the ancestor chain first: the item may have been moved by a
    // pointer drag that did not trigger a renderer matrix pass yet.
    source.updateWorldMatrix(true, false);
    source.matrixWorld.decompose(line.position, line.quaternion, line.scale);
  }
}

/** Free the outline's own material. The edge geometries live in the module
 *  cache and are deliberately left alone — other outlines share them. */
export function disposeItemOutline(outline: THREE.Group): void {
  const material = outline.userData.outlineMaterial as THREE.Material | undefined;
  material?.dispose();
  outline.clear();
}
