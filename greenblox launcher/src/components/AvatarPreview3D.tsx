import { useCallback, useEffect, useRef } from "react";
import * as THREE from "three";
import { OrbitControls } from "three/examples/jsm/controls/OrbitControls.js";
import { Avatar, DEFAULT_AVATAR, type AvatarColors } from "../game/Avatar";
import { AVATAR_SCALE, applyAvatarItems, disposeTree, type ItemTransform } from "../game/catalogRender";
import { createItemOutline, disposeItemOutline, syncItemOutline } from "../game/itemOutline";
import type { CatalogItem, CatalogItemType } from "../social/api";

type Props = {
  /** Базовые цвета аватара (R6 — 7 частей). Если не заданы — классический вид. */
  colors?: AvatarColors;
  /** Надетые предметы каталога (рендерятся на аватаре). */
  items?: CatalogItem[];
  className?: string;
  /** Режим редактирования положения предмета: ЛКМ двигает hat/accessory/gear,
   *  ПКМ вращает камеру. Отключает автоповорот головы, чтобы предмет был стабилен. */
  editMode?: boolean;
  /** Тип подвижного предмета, который сейчас выбран — подсвечивается рамкой. */
  selectedType?: CatalogItemType | null;
  /** Клик по подвижному предмету (hat/accessory/gear) в 3D-превью → родитель
   *  выбирает его и открывает редактор положения. Позволяет двигать предмет
   *  напрямую, без предварительного клика по кнопке «Положение». */
  onItemSelect?: (type: CatalogItemType) => void;
  /** Вызывается при перетаскивании подвижного предмета (hat/accessory/gear) —
   *  родитель обновляет draft-transform и ползунки. */
  onItemTransformChange?: (type: CatalogItemType, transform: ItemTransform) => void;
  /** Приближение камеры. 1 — стандартная рамка, >1 — аватар крупнее (в
   *  редакторе аватара превью маленькое, поэтому там передаётся ~1.35). */
  zoom?: number;
};

type DragState = {
  mesh: THREE.Object3D;
  parent: THREE.Object3D;
  type: CatalogItemType;
  initialWorld: THREE.Vector3;
  initialPlanePoint: THREE.Vector3;
  plane: THREE.Plane;
};

const MOVABLE_TYPES: CatalogItemType[] = ["hat", "accessory", "gear"];

/** Базовая рамка камеры: точка взгляда и позиция при `zoom === 1`. */
const CAMERA_TARGET = { x: 0, y: 0.4, z: 0 };
const CAMERA_POSITION = { x: 0, y: 1.2, z: 4.5 };
/** Ближайшая и самая дальняя дистанция орбиты при `zoom === 1`. */
const CAMERA_MIN_DISTANCE = 2.5;
const CAMERA_MAX_DISTANCE = 8;

/**
 * 3D wardrobe preview: blocky R6 avatar wearing the equipped catalog items.
 * Drag to rotate, wheel to zoom. Rebuilds the item meshes when `items` change,
 * disposes GPU resources on unmount.
 *
 * Items are parented to the matching body part via their `attach` field, then
 * offset/rotation/scale applied — so creators can finely position an accessory
 * and it follows the limb (not floating in the air). Imported GLB/GLTF/OBJ/FBX/
 * STL models are loaded from the stored base64 payload.
 *
 * В режиме `editMode` ЛКМ по подвижному предмету перетаскивает его по плоскости,
 * параллельной камере (offset обновляется в локальном пространстве точки
 * крепления), ПКМ вращает камеру, колесо — зум. Перетаскивание сообщает
 * родителю новый transform через `onItemTransformChange`.
 *
 * Прямое перетаскивание: ЛКМ по любому подвижному предмету (hat/accessory/gear)
 * сразу начинает его двигать — даже без открытой панели «Положение». Клик мимо
 * предмета отдаётся OrbitControls (вращение камеры). Выбранный предмет
 * подсвечивается рамкой (`selectedType`).
 */
export function AvatarPreview3D({
  colors,
  items = [],
  className,
  editMode = false,
  selectedType = null,
  onItemSelect,
  onItemTransformChange,
  zoom = 1,
}: Props) {
  const mountRef = useRef<HTMLDivElement>(null);
  const sceneRef = useRef<THREE.Scene | null>(null);
  const cameraRef = useRef<THREE.PerspectiveCamera | null>(null);
  const rendererRef = useRef<THREE.WebGLRenderer | null>(null);
  const controlsRef = useRef<OrbitControls | null>(null);
  const avatarRef = useRef<Avatar | null>(null);
  const itemMeshesRef = useRef<THREE.Object3D[]>([]);
  /** Типизированные меши подвижных предметов — для raycast при drag. */
  const itemTypeMeshesRef = useRef<{ type: CatalogItemType; mesh: THREE.Object3D }[]>([]);
  /** Cancel the previous apply so a late-resolving imported model is dropped. */
  const itemApplyCancelRef = useRef<(() => void) | null>(null);
  const colorItemsRef = useRef<CatalogItem[]>([]);
  const rafRef = useRef(0);
  const raycasterRef = useRef(new THREE.Raycaster());
  const editModeRef = useRef(editMode);
  const draggingRef = useRef(false);
  const dragRef = useRef<DragState | null>(null);
  const onItemTransformChangeRef = useRef(onItemTransformChange);
  onItemTransformChangeRef.current = onItemTransformChange;
  const onItemSelectRef = useRef(onItemSelect);
  onItemSelectRef.current = onItemSelect;
  const selectedTypeRef = useRef<CatalogItemType | null>(selectedType);
  selectedTypeRef.current = selectedType;
  /** Контур подсветки выбранного предмета — по рёбрам его мешей, поэтому он
   *  поворачивается вместе с предметом и повторяет форму модели. Прежний
   *  `THREE.BoxHelper` рисовал осе-выровненный куб: развёрнутый предмет стоял
   *  внутри НЕразвёрнутого куба, а импортированная модель — внутри бокса,
   *  который к её силуэту отношения не имел. */
  const selectionOutlineRef = useRef<THREE.Group | null>(null);
  /** Пересобрать контур под выбранный предмет (или убрать его, если ничего не
   *  выбрано). Пересборка идёт только когда сменился сам объект предмета:
   *  импортированная модель появляется асинхронно и подменяет процедурный меш
   *  НОВЫМ объектом, поэтому сравнение по ссылке ловит и этот случай. */
  const syncSelectionOutline = useCallback(() => {
    const scene = sceneRef.current;
    if (!scene) return;

    const type = selectedTypeRef.current;
    const entry = type ? itemTypeMeshesRef.current.find((m) => m.type === type) : undefined;
    const root = entry?.mesh ?? null;

    const current = selectionOutlineRef.current;
    if (!root) {
      if (current) {
        scene.remove(current);
        disposeItemOutline(current);
        selectionOutlineRef.current = null;
      }
      return;
    }

    if (current && current.userData.sourceRoot === root) {
      syncItemOutline(current);
      return;
    }

    if (current) {
      scene.remove(current);
      disposeItemOutline(current);
    }
    const outline = createItemOutline(root, 0x1ed760);
    scene.add(outline);
    selectionOutlineRef.current = outline;
  }, []);
  colorItemsRef.current = items;
  editModeRef.current = editMode;

  // Init scene once on mount.
  useEffect(() => {
    const mount = mountRef.current;
    if (!mount) return;

    const scene = new THREE.Scene();
    sceneRef.current = scene;
    scene.background = new THREE.Color("#0e1826");

    const camera = new THREE.PerspectiveCamera(45, mount.clientWidth / mount.clientHeight, 0.1, 100);
    // `zoom` приближает камеру к аватару, сохраняя направление взгляда.
    const cameraTarget = new THREE.Vector3(CAMERA_TARGET.x, CAMERA_TARGET.y, CAMERA_TARGET.z);
    const cameraOffset = new THREE.Vector3(
      CAMERA_POSITION.x - CAMERA_TARGET.x,
      CAMERA_POSITION.y - CAMERA_TARGET.y,
      CAMERA_POSITION.z - CAMERA_TARGET.z
    ).multiplyScalar(1 / Math.max(zoom, 0.1));
    camera.position.copy(cameraTarget).add(cameraOffset);
    cameraRef.current = camera;

    const renderer = new THREE.WebGLRenderer({ antialias: true, alpha: true });
    renderer.setSize(mount.clientWidth, mount.clientHeight);
    renderer.setPixelRatio(window.devicePixelRatio);
    renderer.shadowMap.enabled = true;
    renderer.shadowMap.type = THREE.PCFSoftShadowMap;
    mount.appendChild(renderer.domElement);
    rendererRef.current = renderer;

    // Lights.
    scene.add(new THREE.AmbientLight("#ffffff", 0.8));
    const key = new THREE.DirectionalLight("#ffffff", 1.6);
    key.position.set(3, 5, 4);
    key.castShadow = true;
    scene.add(key);
    const rim = new THREE.DirectionalLight("#6e8eff", 0.5);
    rim.position.set(-3, 2, -3);
    scene.add(rim);

    // Floor.
    const floor = new THREE.Mesh(
      new THREE.CircleGeometry(2.4, 48),
      new THREE.MeshStandardMaterial({ color: "#10171f", roughness: 0.9, metalness: 0 })
    );
    floor.rotation.x = -Math.PI / 2;
    floor.position.y = -1.4;
    floor.receiveShadow = true;
    scene.add(floor);

    // Avatar.
    const avatar = new Avatar(colors ?? DEFAULT_AVATAR);
    avatar.group.position.y = 0.55;
    scene.add(avatar.group);
    avatarRef.current = avatar;

    // Orbit controls.
    const controls = new OrbitControls(camera, renderer.domElement);
    controls.enableDamping = true;
    controls.dampingFactor = 0.1;
    controls.target.copy(cameraTarget);
    controls.minDistance = CAMERA_MIN_DISTANCE / Math.max(zoom, 0.1);
    controls.maxDistance = CAMERA_MAX_DISTANCE;
    controls.maxPolarAngle = Math.PI / 2 + 0.15;
    controlsRef.current = controls;

    // --- Drag: ЛКМ по подвижному предмету двигает его напрямую ---
    const ndcFromEvent = (e: PointerEvent) => {
      const rect = renderer.domElement.getBoundingClientRect();
      return new THREE.Vector2(
        ((e.clientX - rect.left) / rect.width) * 2 - 1,
        -((e.clientY - rect.top) / rect.height) * 2 + 1
      );
    };

    const onPointerDown = (e: PointerEvent) => {
      // ЛКМ по подвижному предмету двигает его напрямую — даже когда панель
      // «Положение» ещё не открыта. Клик мимо предмета отдаём OrbitControls
      // (вращение камеры), поэтому stopImmediatePropagation вызываем только
      // при попадании в предмет.
      if (e.button !== 0) return;
      if (dragRef.current) return;
      raycasterRef.current.setFromCamera(ndcFromEvent(e), camera);
      // itemTypeMeshesRef уже содержит только подвижные типы (hat/accessory/gear).
      const roots = itemTypeMeshesRef.current.map((m) => m.mesh);
      if (!roots.length) return;
      const hits = raycasterRef.current.intersectObjects(roots, true);
      if (!hits.length) return;
      // Найти корневой объект с gbType (если попали в дочерний меш модели).
      let obj: THREE.Object3D | null = hits[0].object;
      let root: THREE.Object3D | null = obj;
      while (root && !root.userData.gbType) root = root.parent as THREE.Object3D | null;
      if (!root) return;
      const type = root.userData.gbType as CatalogItemType;
      if (!MOVABLE_TYPES.includes(type)) return;
      // Сообщаем родителю, какой предмет выбран — он откроет редактор положения.
      onItemSelectRef.current?.(type);
      const parent = root.parent;
      if (!parent) return;
      // Плоскость перетаскивания: через точку клика, нормаль = направление камеры.
      const normal = new THREE.Vector3();
      camera.getWorldDirection(normal);
      const plane = new THREE.Plane().setFromNormalAndCoplanarPoint(normal, hits[0].point);
      dragRef.current = {
        mesh: root,
        parent,
        type,
        initialWorld: root.getWorldPosition(new THREE.Vector3()),
        initialPlanePoint: hits[0].point.clone(),
        plane,
      };
      draggingRef.current = true;
      // Заблокировать OrbitControls, пока тащим предмет. Capture-фаза до
      // OrbitControls (bubble) — stopImmediatePropagation не даёт ему перехватить
      // ЛКМ как вращение камеры.
      controls.enabled = false;
      e.stopImmediatePropagation();
      e.preventDefault();
    };

    const onPointerMove = (e: PointerEvent) => {
      const drag = dragRef.current;
      if (!drag) return;
      raycasterRef.current.setFromCamera(ndcFromEvent(e), camera);
      const hit = new THREE.Vector3();
      if (!raycasterRef.current.ray.intersectPlane(drag.plane, hit)) return;
      const delta = hit.sub(drag.initialPlanePoint);
      const newWorld = drag.initialWorld.clone().add(delta);
      // Переводим мировую точку в локальное пространство точки крепления,
      // чтобы offset остался в системе координат родителя (heads/torso/...).
      const newLocal = drag.parent.worldToLocal(newWorld);
      drag.mesh.position.copy(newLocal);
      // Читаем сохранённый пользовательский transform (у импортированных моделей
      // mesh.scale содержит нормализацию — его нельзя читать напрямую).
      const gb = (drag.mesh.userData as { gbTransform?: ItemTransform }).gbTransform;
      let transform: ItemTransform;
      if (gb) {
        transform = {
          offset: { x: newLocal.x, y: newLocal.y, z: newLocal.z },
          rotation: { x: gb.rotation.x, y: gb.rotation.y, z: gb.rotation.z },
          scale: { x: gb.scale.x, y: gb.scale.y, z: gb.scale.z },
        };
        gb.offset = transform.offset;
      } else {
        const rot = drag.mesh.rotation;
        const scl = drag.mesh.scale;
        transform = {
          offset: { x: newLocal.x, y: newLocal.y, z: newLocal.z },
          rotation: { x: rot.x, y: rot.y, z: rot.z },
          scale: { x: scl.x, y: scl.y, z: scl.z },
        };
      }
      onItemTransformChangeRef.current?.(drag.type, transform);
    };

    const onPointerUp = () => {
      if (!dragRef.current) return;
      dragRef.current = null;
      draggingRef.current = false;
      controls.enabled = true;
    };

    // Capture-фаза: наш handler срабатывает ДО OrbitControls, чтобы клик по
    // предмету не превращался во вращение камеры (OrbitControls регистрируется
    // на renderer.domElement и слушает bubble-фазу).
    mount.addEventListener("pointerdown", onPointerDown, { capture: true });
    window.addEventListener("pointermove", onPointerMove);
    window.addEventListener("pointerup", onPointerUp);

    const animate = () => {
      rafRef.current = requestAnimationFrame(animate);
      controls.update();
      // Keep the selection outline tracking the selected item: it moves during
      // a drag, and an imported model attaches asynchronously long after the
      // item list changed, so the outline has to be re-resolved every frame.
      syncSelectionOutline();
      // Gentle idle head bob for a "live" preview — отключается в editMode,
      // чтобы предмет не «плавал» под курсором во время перетаскивания.
      const t = performance.now() / 1000;
      avatar.group.rotation.y = editModeRef.current ? 0 : Math.sin(t * 0.4) * 0.25;
      renderer.render(scene, camera);
    };
    animate();

    const onResize = () => {
      if (!mount || !camera || !renderer) return;
      const w = mount.clientWidth;
      const h = mount.clientHeight;
      camera.aspect = w / h;
      camera.updateProjectionMatrix();
      renderer.setSize(w, h);
    };
    window.addEventListener("resize", onResize);

    return () => {
      cancelAnimationFrame(rafRef.current);
      window.removeEventListener("resize", onResize);
      mount.removeEventListener("pointerdown", onPointerDown, { capture: true });
      window.removeEventListener("pointermove", onPointerMove);
      window.removeEventListener("pointerup", onPointerUp);
      controls.dispose();
      itemApplyCancelRef.current?.();
      if (selectionOutlineRef.current) {
        scene.remove(selectionOutlineRef.current);
        disposeItemOutline(selectionOutlineRef.current);
        selectionOutlineRef.current = null;
      }
      renderer.dispose();
      if (renderer.domElement.parentElement === mount) {
        mount.removeChild(renderer.domElement);
      }
    };
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, []);

  // Apply base colors AND worn items in one effect, ordered so item colors
  // (shirt/pants) are applied AFTER the base body colors — otherwise a later
  // `colors` prop change resets the shirt/leg materials and the clothing
  // color silently disappears.
  useEffect(() => {
    const avatar = avatarRef.current;
    if (!avatar) return;

    // Пока идёт перетаскивание предмета, не пересобираем меши — иначе drag
    // сбросится (меш уже двигается напрямую, а родитель передаёт новый items).
    if (draggingRef.current) return;

    // Cancel any in-flight imported-model apply from the previous run.
    itemApplyCancelRef.current?.();
    itemApplyCancelRef.current = null;

    // Remove previous item meshes (and any swapped-in face plane).
    for (const mesh of itemMeshesRef.current) {
      mesh.parent?.remove(mesh);
      disposeTree(mesh);
    }
    itemMeshesRef.current = [];
    itemTypeMeshesRef.current = [];

    // Single source of truth: reset body + apply worn items. This keeps the
    // launcher preview identical to the in-game engine avatar.
    const result = applyAvatarItems(avatar, colorItemsRef.current, colors ?? DEFAULT_AVATAR, AVATAR_SCALE);
    itemMeshesRef.current = result.meshes;
    itemTypeMeshesRef.current = result.itemMeshes;
    itemApplyCancelRef.current = result.cancel;
    syncSelectionOutline();
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [colors, items, syncSelectionOutline]);

  // При смене выбранного типа пересобираем рамку-подсветку (без пересборки
  // мешей предметов — они уже построены apply-эффектом выше).
  useEffect(() => {
    syncSelectionOutline();
  }, [selectedType, syncSelectionOutline]);

  // В editMode ЛКМ зарезервирована под перетаскивание предмета; камера
  // вращается ПКМ. В обычном режиме возвращаем стандартные кнопки.
  useEffect(() => {
    editModeRef.current = editMode;
    const controls = controlsRef.current;
    if (!controls) return;
    if (editMode) {
      controls.mouseButtons.LEFT = null as unknown as THREE.MOUSE;
      controls.mouseButtons.RIGHT = THREE.MOUSE.ROTATE;
      controls.enablePan = false;
    } else {
      controls.mouseButtons.LEFT = THREE.MOUSE.ROTATE;
      controls.mouseButtons.MIDDLE = THREE.MOUSE.DOLLY;
      controls.mouseButtons.RIGHT = THREE.MOUSE.PAN;
      controls.enablePan = true;
    }
  }, [editMode]);

  return <div ref={mountRef} className={className} style={{ width: "100%", height: "100%", cursor: editMode ? "crosshair" : "grab" }} />;
}
