// Shared catalog item rendering for the launcher.
// Mirrors greenblox-studio/src/engine/runtime/StudioAvatarPreview.tsx so the
// SAME item (hat, accessory, gear, imported model) looks identical in the
// studio preview, the avatar editor wardrobe, and the shop.
//
// Item data contract (written by ItemCreatorWorkspace):
//   color?: string          — "#rrggbb"
//   attach?: AttachPoint    — "head" | "hat" | "torso" | "leftArm" | ...
//   offset?: Vec3           — {x,y,z} translation from the attach pivot
//   rotation?: Vec3         — {x,y,z} rotation in radians
//   scale?: Vec3 | number   — {x,y,z} (or legacy single number)
//   shape?: "hat" | "crown" | "noob" | "tophat" | "cone"   (hat/accessory)
//   modelFormat/modelData/modelName — imported 3D model (base64)

import * as THREE from "three";
import { GLTFLoader } from "three/examples/jsm/loaders/GLTFLoader.js";
import { OBJLoader } from "three/examples/jsm/loaders/OBJLoader.js";
import { FBXLoader } from "three/examples/jsm/loaders/FBXLoader.js";
import { STLLoader } from "three/examples/jsm/loaders/STLLoader.js";
import type { Avatar, AvatarColors } from "./Avatar";
import type { CatalogItemType } from "../social/api";
import {
  applyItemSurfaceMaps,
  applyItemTexture,
  isSharedItemTexture,
  readItemTextureTiling,
  readItemTextureUrl,
  stripDeadModelMaps,
} from "./catalogTexture";
import {
  attachRigToAvatar,
  buildRigGroups,
  detectRigPlan,
  ensureMeshNormals,
  foldTposedArms,
  readRigPartTransforms,
  readRigZoneOverrides,
  resolveBindings,
  type BodyPartId,
} from "./avatarRig";

export type AttachPoint = "head" | "hat" | "torso" | "leftArm" | "rightArm" | "leftLeg" | "rightLeg";
export type Vec3 = { x: number; y: number; z: number };
export type VisualData = Record<string, unknown>;
/** Per-wearer transform (offset/rotation/scale) for a movable item. */
export type ItemTransform = { offset: Vec3; rotation: Vec3; scale: Vec3 };
/** Minimal shape an avatar-item applier needs: a type + its visual data.
 *  Remote players receive exactly this (stripped of heavy model payloads), so
 *  a full CatalogItem and a synced remote item both satisfy it. */
export type AvatarItemInput = { type: CatalogItemType; data?: VisualData };

export const AVATAR_SCALE = 0.34;

/** Радианы → градусы: каталог хранит rotation в радианах, а риг ждёт градусы. */
const RAD_TO_DEG = 180 / Math.PI;

/** Дополнительный множитель вписывания риг-модели (0.5..2, по умолчанию 1). */
function readRigFit(data: VisualData): number {
  const raw = data.rigFit;
  if (typeof raw !== "number" || !Number.isFinite(raw) || raw <= 0) return 1;
  return Math.min(Math.max(raw, 0.5), 2);
}

/** Скрыть/показать собственную поверхность аватара (голова/торс/рубашка/руки/
 *  ноги). Полноростовой костюм на риге заменяет тело. Прячем МАТЕРИАЛ, а не
 *  объект: к голове/торсу прикреплены риг-группы костюма, и `visible = false`
 *  скрыл бы и их. */
function setBodySurfaceVisible(avatar: Avatar, visible: boolean): void {
  const surfaces: THREE.Mesh[] = [
    avatar.head,
    avatar.torso,
    avatar.shirt,
    avatar.leftArm.children[0] as THREE.Mesh,
    avatar.rightArm.children[0] as THREE.Mesh,
    avatar.leftLeg.children[0] as THREE.Mesh,
    avatar.rightLeg.children[0] as THREE.Mesh,
  ];
  for (const mesh of surfaces) {
    if (!mesh) continue;
    const materials = Array.isArray(mesh.material) ? mesh.material : [mesh.material];
    for (const material of materials) {
      if (material) material.visible = visible;
    }
  }
  for (const child of avatar.head.children) {
    if (child instanceof THREE.Mesh && child.geometry instanceof THREE.PlaneGeometry) {
      child.visible = visible;
    }
  }
}

export function colorOf(value: unknown, fallback = "#1ed760"): string {
  return typeof value === "string" && /^#[0-9a-fA-F]{6}$/.test(value) ? value : fallback;
}

export function numOf(value: unknown, fallback = 1): number {
  return typeof value === "number" && Number.isFinite(value) ? value : fallback;
}

/** Read a 3-vector from data (scale/offset/rotation), defaulting per axis. */
export function vec3(data: VisualData, key: string, fallback: Partial<Vec3> = {}): Vec3 {
  const raw = data[key];
  const v = raw && typeof raw === "object" ? (raw as Record<string, unknown>) : {};
  return {
    x: numOf(v.x, fallback.x ?? 0),
    y: numOf(v.y, fallback.y ?? 0),
    z: numOf(v.z, fallback.z ?? 0),
  };
}

/** Parent the item under the matching body part so it follows the limb. */
export function resolveAttach(attach: AttachPoint, avatar: Avatar): THREE.Object3D {
  switch (attach) {
    case "torso":
      return avatar.torso;
    case "leftArm":
      return avatar.leftArm;
    case "rightArm":
      return avatar.rightArm;
    case "leftLeg":
      return avatar.leftLeg;
    case "rightLeg":
      return avatar.rightLeg;
    case "head":
    case "hat":
    default:
      return avatar.head;
  }
}

export function base64ToBuffer(b64: string): ArrayBuffer {
  const bin = atob(b64);
  const bytes = new Uint8Array(bin.length);
  for (let i = 0; i < bin.length; i++) bytes[i] = bin.charCodeAt(i);
  return bytes.buffer;
}

/** Load an imported 3D model (base64 payload) into a THREE.Object3D. */
export function loadModelFromData(format: string, data: string): Promise<THREE.Object3D> {
  const buffer = base64ToBuffer(data);
  const text = () =>
    new TextDecoder().decode(buffer instanceof Uint8Array ? buffer : new Uint8Array(buffer));
  return new Promise((resolve, reject) => {
    if (format === "glb") {
      new GLTFLoader().parse(buffer, "", (gltf) => resolve(gltf.scene), reject);
    } else if (format === "gltf") {
      try {
        new GLTFLoader().parse(text(), "", (gltf) => resolve(gltf.scene), reject);
      } catch (e) {
        reject(e);
      }
    } else if (format === "obj") {
      try {
        resolve(new OBJLoader().parse(text()));
      } catch (e) {
        reject(e);
      }
    } else if (format === "fbx") {
      try {
        resolve(new FBXLoader().parse(buffer, ""));
      } catch (e) {
        reject(e);
      }
    } else if (format === "stl") {
      try {
        const geo = new STLLoader().parse(buffer);
        const mesh = new THREE.Mesh(
          geo,
          new THREE.MeshStandardMaterial({ color: "#a3a2a5", roughness: 0.6, metalness: 0.2 })
        );
        resolve(mesh);
      } catch (e) {
        reject(e);
      }
    } else {
      reject(new Error("Неподдерживаемый формат модели"));
    }
  });
}

/** Normalize any loaded model so its bounding box is centered at the parent
 *  pivot and scaled to a sensible unit height — otherwise imported models
 *  appear huge/tiny and float far from the attach point. */
export function normalizeModel(obj: THREE.Object3D, targetHeight = 1): THREE.Group {
  const box = new THREE.Box3().setFromObject(obj);
  const size = new THREE.Vector3();
  box.getSize(size);
  const center = new THREE.Vector3();
  box.getCenter(center);
  const maxDim = Math.max(size.x, size.y, size.z) || 1;
  const s = targetHeight / maxDim;
  const wrapper = new THREE.Group();
  obj.position.sub(center);
  wrapper.add(obj);
  wrapper.scale.setScalar(s);
  return wrapper;
}

/** Build a procedural item mesh from visual data. Returns a THREE.Object3D
 *  already transformed (offset/rotation/scale) ready to parent to an attach
 *  point. Falls back to a simple colored box when data is incomplete. */
export function buildItemMesh(type: string, data: VisualData, SCALE = AVATAR_SCALE): THREE.Object3D {
  const color = colorOf(data.color, "#1ed760");
  const offset = vec3(data, "offset");
  const rotation = vec3(data, "rotation");
  const rawScale = vec3(data, "scale", { x: 1, y: 1, z: 1 });
  // Legacy single-number scale support.
  if (data.scale && typeof data.scale === "number") {
    const s = data.scale;
    rawScale.x = rawScale.x === 1 ? s : rawScale.x;
    rawScale.y = rawScale.y === 1 ? s : rawScale.y;
    rawScale.z = rawScale.z === 1 ? s : rawScale.z;
  }

  const group = new THREE.Group();
  const mat = new THREE.MeshStandardMaterial({ color, roughness: 0.5, metalness: 0.15 });

  if (type === "hat" || type === "accessory") {
    const shape = typeof data.shape === "string" ? data.shape : "hat";
    // Geometry is built at base SCALE — per-axis scale is applied ONLY via
    // group.scale at the bottom. Previously the shape was baked at SCALE * s
    // where s picked a single axis, then scaled AGAIN via group.scale — that
    // double-applied scale and made the per-axis sliders behave unpredictably.
    const s = 1;
    if (shape === "crown") {
      const m = new THREE.Mesh(new THREE.CylinderGeometry(0.42 * SCALE * s, 0.46 * SCALE * s, 0.5 * SCALE * s, 6), mat);
      m.position.y = 0.2 * SCALE * s;
      group.add(m);
    } else if (shape === "noob") {
      const m = new THREE.Mesh(new THREE.BoxGeometry(0.9 * SCALE * s, 0.5 * SCALE * s, 0.9 * SCALE * s), mat);
      m.position.y = 0.2 * SCALE * s;
      group.add(m);
    } else if (shape === "tophat") {
      const top = new THREE.Mesh(new THREE.CylinderGeometry(0.32 * SCALE * s, 0.32 * SCALE * s, 0.85 * SCALE * s, 16), mat);
      const brim = new THREE.Mesh(new THREE.CylinderGeometry(0.6 * SCALE * s, 0.6 * SCALE * s, 0.06 * SCALE * s, 16), mat);
      top.position.y = 0.32 * SCALE * s;
      brim.position.y = -0.1 * SCALE * s;
      group.add(top, brim);
    } else if (shape === "cone") {
      const m = new THREE.Mesh(new THREE.ConeGeometry(0.4 * SCALE * s, 0.7 * SCALE * s, 16), mat);
      m.position.y = 0.2 * SCALE * s;
      group.add(m);
    } else {
      const dome = new THREE.Mesh(new THREE.SphereGeometry(0.5 * SCALE * s, 16, 12, 0, Math.PI * 2, 0, Math.PI / 2), mat);
      const brim = new THREE.Mesh(new THREE.CylinderGeometry(0.55 * SCALE * s, 0.55 * SCALE * s, 0.05 * SCALE * s, 16), mat);
      dome.position.y = 0.2 * SCALE * s;
      brim.position.y = 0;
      group.add(dome, brim);
    }
  } else if (type === "gear") {
    const gearType = typeof data.gearType === "string" ? data.gearType : "tool";
    if (gearType === "sword") {
      const blade = new THREE.Mesh(new THREE.BoxGeometry(0.14 * SCALE, 1.1 * SCALE, 0.14 * SCALE), mat);
      blade.position.y = 0.65 * SCALE;
      const handle = new THREE.Mesh(new THREE.BoxGeometry(0.3 * SCALE, 0.12 * SCALE, 0.12 * SCALE), mat);
      handle.position.y = 0.05 * SCALE;
      group.add(blade, handle);
    } else if (gearType === "staff") {
      const rod = new THREE.Mesh(new THREE.CylinderGeometry(0.06 * SCALE, 0.06 * SCALE, 1.6 * SCALE), mat);
      const orb = new THREE.Mesh(
        new THREE.SphereGeometry(0.22 * SCALE),
        new THREE.MeshStandardMaterial({ color: "#ff5c5c", emissive: "#ff5c5c", emissiveIntensity: 0.5 })
      );
      orb.position.y = 0.85 * SCALE;
      group.add(rod, orb);
    } else if (gearType === "gun") {
      const body = new THREE.Mesh(new THREE.BoxGeometry(0.18 * SCALE, 0.5 * SCALE, 0.6 * SCALE), mat);
      const barrel = new THREE.Mesh(new THREE.BoxGeometry(0.12 * SCALE, 0.12 * SCALE, 0.5 * SCALE), mat);
      barrel.position.z = -0.45 * SCALE;
      body.position.y = 0.3 * SCALE;
      group.add(body, barrel);
    } else {
      const handle = new THREE.Mesh(new THREE.CylinderGeometry(0.1 * SCALE, 0.1 * SCALE, 0.9 * SCALE), mat);
      group.add(handle);
    }
  } else {
    // Fallback for face/shirt/pants/unknown: simple box so nothing is invisible.
    const m = new THREE.Mesh(new THREE.BoxGeometry(0.5 * SCALE, 0.5 * SCALE, 0.5 * SCALE), mat);
    group.add(m);
  }

  group.scale.set(rawScale.x, rawScale.y, rawScale.z);
  group.rotation.set(rotation.x, rotation.y, rotation.z);
  group.position.set(offset.x, offset.y, offset.z);
  // Store the user-facing transform so the edit-mode drag reads/writes the
  // exact values the catalog stores (imported models bake normalization into
  // mesh.scale, so reading mesh.scale directly would double-apply it).
  group.userData.gbTransform = {
    offset: { x: offset.x, y: offset.y, z: offset.z },
    rotation: { x: rotation.x, y: rotation.y, z: rotation.z },
    scale: { x: rawScale.x, y: rawScale.y, z: rawScale.z },
  };
  return group;
}

/** Apply a solid/striped/checker/dotted pattern to the shirt material. */
export function applyShirtPattern(mesh: THREE.Mesh, baseColor: string, pattern: string) {
  const canvas = document.createElement("canvas");
  canvas.width = 64;
  canvas.height = 64;
  const ctx = canvas.getContext("2d");
  if (!ctx) return;

  ctx.fillStyle = baseColor;
  ctx.fillRect(0, 0, 64, 64);
  ctx.fillStyle = shadeColor(baseColor, -30);

  if (pattern === "stripes") {
    for (let i = 0; i < 64; i += 16) ctx.fillRect(i, 0, 6, 64);
  } else if (pattern === "checker") {
    for (let x = 0; x < 64; x += 16) {
      for (let y = 0; y < 64; y += 16) {
        if ((x / 16 + y / 16) % 2 === 0) ctx.fillRect(x, y, 16, 16);
      }
    }
  } else if (pattern === "dots") {
    for (let x = 8; x < 64; x += 16) {
      for (let y = 8; y < 64; y += 16) {
        ctx.beginPath();
        ctx.arc(x, y, 3, 0, Math.PI * 2);
        ctx.fill();
      }
    }
  }

  const tex = new THREE.CanvasTexture(canvas);
  tex.wrapS = THREE.RepeatWrapping;
  tex.wrapT = THREE.RepeatWrapping;
  tex.repeat.set(2, 2);
  const mat = new THREE.MeshStandardMaterial({ map: tex, roughness: 0.6 });
  mesh.material = mat;
  tex.needsUpdate = true;
}

export function shadeColor(hex: string, percent: number): string {
  const num = parseInt(hex.replace("#", ""), 16);
  const amt = Math.round(2.55 * percent);
  const r = Math.max(0, Math.min(255, (num >> 16) + amt));
  const g = Math.max(0, Math.min(255, ((num >> 8) & 0xff) + amt));
  const b = Math.max(0, Math.min(255, (num & 0xff) + amt));
  return `#${((1 << 24) + (r << 16) + (g << 8) + b).toString(16).slice(1)}`;
}

/** Dispose geometry + materials of an Object3D tree (item meshes on repeat). */
export function disposeTree(root: THREE.Object3D) {
  root.traverse((obj) => {
    if (obj instanceof THREE.Mesh) {
      obj.geometry?.dispose();
      const mats = Array.isArray(obj.material) ? obj.material : [obj.material];
      mats.forEach((m) => {
        if (m instanceof THREE.Material) {
          const map = (m as THREE.MeshStandardMaterial).map;
          // Карта из общего кэша предметов (catalogTexture) одна на все
          // предметы с этой текстурой — освобождать её здесь нельзя.
          if (map && !isSharedItemTexture(map)) map.dispose();
          m.dispose();
        }
      });
    }
  });
}

/** Build a face canvas texture (drawn style) for face items. */
export function buildFaceTexture(style: string, color: string): THREE.CanvasTexture {
  const canvas = document.createElement("canvas");
  canvas.width = 128;
  canvas.height = 128;
  const ctx = canvas.getContext("2d");
  if (ctx) {
    ctx.clearRect(0, 0, 128, 128);
    ctx.fillStyle = color;
    ctx.strokeStyle = color;
    ctx.lineWidth = 7;
    ctx.lineCap = "round";
    const drawEyes = (a: [number, number], b: [number, number]) => {
      ctx.beginPath();
      ctx.ellipse(a[0], a[1], 9, 13, 0, 0, Math.PI * 2);
      ctx.fill();
      ctx.beginPath();
      ctx.ellipse(b[0], b[1], 9, 13, 0, 0, Math.PI * 2);
      ctx.fill();
    };
    switch (style) {
      case "happy":
        drawEyes([44, 52], [84, 52]);
        ctx.beginPath();
        ctx.arc(64, 60, 26, 0.2 * Math.PI, 0.8 * Math.PI);
        ctx.stroke();
        break;
      case "cool":
        drawEyes([44, 52], [84, 52]);
        ctx.beginPath();
        ctx.moveTo(30, 62);
        ctx.lineTo(24, 44);
        ctx.stroke();
        ctx.beginPath();
        ctx.moveTo(98, 62);
        ctx.lineTo(104, 44);
        ctx.stroke();
        break;
      case "angry":
        ctx.beginPath();
        ctx.moveTo(30, 40);
        ctx.lineTo(56, 46);
        ctx.stroke();
        ctx.beginPath();
        ctx.moveTo(98, 40);
        ctx.lineTo(72, 46);
        ctx.stroke();
        drawEyes([44, 56], [84, 56]);
        ctx.beginPath();
        ctx.moveTo(48, 84);
        ctx.lineTo(80, 84);
        ctx.stroke();
        break;
      case "sad":
        drawEyes([44, 52], [84, 52]);
        ctx.beginPath();
        ctx.arc(64, 92, 26, 0.2 * Math.PI, 0.8 * Math.PI, true);
        ctx.stroke();
        break;
      default: // smile
        drawEyes([44, 52], [84, 52]);
        ctx.beginPath();
        ctx.arc(64, 70, 22, 0.15 * Math.PI, 0.85 * Math.PI);
        ctx.stroke();
        break;
    }
  }
  const tex = new THREE.CanvasTexture(canvas);
  tex.needsUpdate = true;
  return tex;
}

/**
 * Apply a full set of worn catalog items to an R6 avatar (shirt pattern, pants
 * color, face plane swap, hat/accessory/gear meshes, imported models). This is
 * the SINGLE source of truth used by the launcher wardrobe preview, the in-game
 * engine avatar and (via StudioAvatarPreview) the studio item creator — so an
 * item looks identical everywhere.
 *
 * It first resets the body to the base palette, THEN re-applies items. Shirt and
 * leg materials are rebuilt fresh on every call — `setColors` keeps the same
 * material object, so a previously-applied CanvasTexture pattern would otherwise
 * survive a reset and tint the base color (a "ghost" pattern after unequip).
 * The default smiley face is reinstated when no face item is worn.
 *
 * Imported models load asynchronously. `cancel()` must be called before a
 * subsequent apply (or on unmount) so a late-resolving model never attaches to a
 * superseded item list. Returned `meshes` is only valid until `cancel()` (after
 * which the caller should stop reading it); dispose it with disposeTree().
 */
export function applyAvatarItems(
  avatar: Avatar,
  items: AvatarItemInput[],
  baseColors: AvatarColors,
  SCALE = AVATAR_SCALE
): {
  meshes: THREE.Object3D[];
  itemMeshes: { type: CatalogItemType; mesh: THREE.Object3D }[];
  cancel: () => void;
} {
  const created: THREE.Object3D[] = [];
  const itemMeshes: { type: CatalogItemType; mesh: THREE.Object3D }[] = [];
  let disposed = false;

  // 1) Reset the body to the base palette (head/torso/arms/legs/shirt colors).
  avatar.setColors(baseColors);

  // 2) Rebuild shirt + leg materials fresh so no old pattern/color lingers.
  const shirtMat = new THREE.MeshStandardMaterial({ color: baseColors.shirt, roughness: 0.55, metalness: 0 });
  avatar.shirt.material = shirtMat;
  const leftLeg = avatar.leftLeg.children[0] as THREE.Mesh;
  const rightLeg = avatar.rightLeg.children[0] as THREE.Mesh;
  leftLeg.material = new THREE.MeshStandardMaterial({ color: baseColors.leftLeg, roughness: 0.55, metalness: 0 });
  rightLeg.material = new THREE.MeshStandardMaterial({ color: baseColors.rightLeg, roughness: 0.55, metalness: 0 });
  // Костюм прошлого предмета мог скрывать тело (replaceBody) — возвращаем его.
  setBodySurfaceVisible(avatar, true);

  // 3) Face: drop any existing plane on the head, then add the worn face or the
  //    default smiley. Restoring the default lets a removed face item revert to
  //    the classic look instead of leaving a blank head.
  const head = avatar.head;
  const existingFace = head.children.find(
    (child) => child instanceof THREE.Mesh && (child as THREE.Mesh).geometry instanceof THREE.PlaneGeometry
  ) as THREE.Mesh | undefined;
  if (existingFace) {
    head.remove(existingFace);
    existingFace.geometry.dispose();
    (existingFace.material as THREE.Material).dispose();
  }
  const faceItem = items.find((i) => i.type === "face");
  if (faceItem) {
    const d = faceItem.data ?? {};
    const style = typeof d.style === "string" ? d.style : "smile";
    const color = colorOf(d.color, "#1b2a35");
    const tex = buildFaceTexture(style, color);
    const faceMat = new THREE.MeshStandardMaterial({ map: tex, transparent: true });
    const face = new THREE.Mesh(new THREE.PlaneGeometry(1.25 * SCALE, 1.25 * SCALE), faceMat);
    face.position.z = 0.63 * SCALE + 0.01;
    head.add(face);
    created.push(face);
  } else {
    const tex = buildFaceTexture("smile", "#1b2a35");
    const faceMat = new THREE.MeshStandardMaterial({ map: tex, transparent: true });
    const face = new THREE.Mesh(new THREE.PlaneGeometry(1.25 * SCALE, 1.25 * SCALE), faceMat);
    face.position.z = 0.63 * SCALE;
    head.add(face);
  }

  // 4) Apply worn items on top of the reset body.
  for (const item of items) {
    const data = item.data ?? {};
    // Текстура предмета из библиотеки студии (если создатель её назначил).
    // Заменяет плоский цвет: карта натягивается поверх меша, а материал
    // обесцвечивается, чтобы выбранный цвет не тонировал картинку.
    const textureUrl = readItemTextureUrl(data);
    const textureTiling = readItemTextureTiling(data);

    if (item.type === "shirt") {
      const color = colorOf(data.color, "#ffffff");
      const pattern = typeof data.pattern === "string" ? data.pattern : "solid";
      // Текстура важнее процедурного узора (полоски/клетка/горошек).
      if (textureUrl) void applyItemTexture(avatar.shirt, textureUrl, { tiling: textureTiling });
      else applyShirtPattern(avatar.shirt, color, pattern);
    } else if (item.type === "pants") {
      const color = colorOf(data.color, "#ffffff");
      const mat = new THREE.MeshStandardMaterial({ color, roughness: 0.6 });
      leftLeg.material = mat;
      rightLeg.material = mat;
      if (textureUrl) {
        void applyItemTexture(leftLeg, textureUrl, { tiling: textureTiling });
        void applyItemTexture(rightLeg, textureUrl, { tiling: textureTiling });
      }
    } else if (item.type === "hat" || item.type === "accessory" || item.type === "gear") {
      const attach = (typeof data.attach === "string" ? data.attach : "head") as AttachPoint;
      const parent = resolveAttach(attach, avatar);

      const modelFormat = typeof data.modelFormat === "string" ? data.modelFormat : "";
      const modelData = typeof data.modelData === "string" ? data.modelData : "";

      if (modelFormat && modelData) {
        // Async model load — skip if a newer apply (or unmount) happened.
        loadModelFromData(modelFormat, modelData)
          .then((model) => {
            if (disposed) return;
            // Риг тела: «Авто-риг»/«Вручную» разбивают модель по частям тела —
            // каждый меш движется со своей рукой/ногой/головой.
            const rigMode = typeof data.rigMode === "string" ? data.rigMode : "attach";
            if (rigMode === "auto" || rigMode === "manual") {
              ensureMeshNormals(model);
              stripDeadModelMaps(model);
              // Авторская посадка считается ДО плана: плоскости реза выводятся
              // из бокса модели в avatar-пространстве, а он зависит от
              // fit/scale/rotation/offset. Раньше план считался на голом боксе —
              // и зоны, обещанные панелью, не совпадали с реальным резом.
              const sc = vec3(data, "scale", { x: 1, y: 1, z: 1 });
              const rot = vec3(data, "rotation");
              // Каталог хранит rotation в РАДИАНАХ, а риг ждёт ГРАДУСЫ.
              const rigRotation = {
                x: rot.x * RAD_TO_DEG,
                y: rot.y * RAD_TO_DEG,
                z: rot.z * RAD_TO_DEG,
              };
              const rigOffset = vec3(data, "offset");
              const rigFit = readRigFit(data);
              const plan = detectRigPlan(model, {
                fit: rigFit,
                scale: sc,
                rotation: rigRotation,
                offset: rigOffset,
              });
              // Авто-резка цельного гуманоида (`plan.sliceable`): одномешевый
              // скин иначе уходит одной группой в torso, а торс анимация не
              // крутит — модель стоит жёстко. Тумблер автора `rigSlice`
              // форсирует рез независимо от плана.
              const forceSlice = data.rigSlice === true;
              const slice = forceSlice || plan.sliceable;
              if ((plan.humanoid || slice) && plan.meshes.length > 0) {
                const bindings = resolveBindings(
                  plan,
                  rigMode === "manual"
                    ? (data.rig as Record<string, BodyPartId> | undefined)
                    : undefined
                );
                // Тонкая настройка частей и переназначение зон из студии. Без
                // этих строк автор правил позу в студии, а в игре модель вставала
                // в T-позу и разваливалась на части при движении.
                const partTransforms = readRigPartTransforms(data);
                const built = buildRigGroups(model, {
                  bindings,
                  slice,
                  // Те же опции, что ушли в `detectRigPlan`: панель и рез
                  // обязаны читать один и тот же бокс модели.
                  fit: rigFit,
                  offset: rigOffset,
                  rotation: rigRotation,
                  scale: sc,
                  partTransforms,
                  zoneOverrides: readRigZoneOverrides(data),
                });
                // Разворот T-позы: у скачанного персонажа руки выставлены в
                // стороны, поэтому пивот R6 попадает в СЕРЕДИНУ руки и при ходьбе
                // рука крутится вокруг своей длинной оси и «отлетает» вбок.
                // Авто-разворот ставит пивот на настоящее плечо — рука висит и
                // МАШЕТ. Уже висящая рука (R6/A-поза) и часть с авторским
                // тюнингом не трогаются.
                foldTposedArms(built.groups, partTransforms);
                const groups = attachRigToAvatar(built.groups, avatar);
                if (data.replaceBody === true) setBodySurfaceVisible(avatar, false);
                for (const group of groups) {
                  group.userData.gbType = item.type;
                  group.userData.gbProcedural = false;
                  created.push(group);
                  itemMeshes.push({ type: item.type, mesh: group });
                  if (textureUrl) void applyItemTexture(group, textureUrl, { tiling: textureTiling });
                  void applyItemSurfaceMaps(group, data, { tiling: textureTiling });
                }
                return;
              }
              // План не человекообразный — падаем в обычное крепление ниже.
            }
            const normalized = normalizeModel(model, 0.9 * SCALE);
            const offset = vec3(data, "offset");
            const rotation = vec3(data, "rotation");
            const rawScale = vec3(data, "scale", { x: 1, y: 1, z: 1 });
            // Legacy single-number scale support.
            if (data.scale && typeof data.scale === "number") {
              const s = data.scale;
              rawScale.x = rawScale.x === 1 ? s : rawScale.x;
              rawScale.y = rawScale.y === 1 ? s : rawScale.y;
              rawScale.z = rawScale.z === 1 ? s : rawScale.z;
            }
            normalized.position.set(offset.x, offset.y, offset.z);
            normalized.rotation.set(rotation.x, rotation.y, rotation.z);
            // Apply user scale PER AXIS on top of the normalization bake
            // (normalizeModel already scaled the wrapper to unit height, so we
            // multiply — setting directly would erase the normalization). The
            // old code multiplied every axis by rawScale.x only, so Y/Z sliders
            // had no effect on imported models.
            normalized.scale.x *= rawScale.x;
            normalized.scale.y *= rawScale.y;
            normalized.scale.z *= rawScale.z;
            normalized.userData.gbType = item.type;
            normalized.userData.gbProcedural = false;
            normalized.userData.gbTransform = {
              offset: { x: offset.x, y: offset.y, z: offset.z },
              rotation: { x: rotation.x, y: rotation.y, z: rotation.z },
              scale: { x: rawScale.x, y: rawScale.y, z: rawScale.z },
            };
            // Модель приносит свои карты (basecolor/normal PNG рядом с файлом).
            // В игре их нет — слоты остаются с текстурой без картинки, и WebGL
            // рисует меш ЧЁРНЫМ. Чистим их всегда, даже когда своя текстура не
            // задана: иначе импортированный предмет вообще не видно.
            stripDeadModelMaps(normalized);
            parent.add(normalized);
            created.push(normalized);
            itemMeshes.push({ type: item.type, mesh: normalized });
            if (textureUrl) void applyItemTexture(normalized, textureUrl, { tiling: textureTiling });
            // Карты нормалей/PBR студии — против «картонной» модели в игре.
            void applyItemSurfaceMaps(normalized, data, { tiling: textureTiling });
          })
          .catch(() => {
            if (disposed) return;
            const group = buildItemMesh(item.type, data, SCALE);
            group.userData.gbType = item.type;
            group.userData.gbProcedural = true;
            parent.add(group);
            created.push(group);
            itemMeshes.push({ type: item.type, mesh: group });
            if (textureUrl) void applyItemTexture(group, textureUrl, { tiling: textureTiling });
          });
      } else {
        const group = buildItemMesh(item.type, data, SCALE);
        group.userData.gbType = item.type;
        group.userData.gbProcedural = true;
        parent.add(group);
        created.push(group);
        itemMeshes.push({ type: item.type, mesh: group });
        if (textureUrl) void applyItemTexture(group, textureUrl, { tiling: textureTiling });
      }
    }
  }

  return {
    meshes: created,
    itemMeshes,
    cancel: () => {
      disposed = true;
    },
  };
}
