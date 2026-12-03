import assert from "node:assert/strict";
import * as THREE from "three";
import { createServer } from "vite";

const vite = await createServer({
  configFile: "vite.config.ts",
  server: { middlewareMode: true },
  appType: "custom",
  logLevel: "error",
});

try {
  const { studioProjectToWorld } = await vite.ssrLoadModule("/src/game/studioConverter.ts");
  const { shapeGeometry } = await vite.ssrLoadModule("/src/game/WorldBuilder.ts");
  const { SpatialGrid } = await vite.ssrLoadModule("/src/game/SpatialGrid.ts");
  const { RobloxEngine } = await vite.ssrLoadModule("/src/game/RobloxEngine.ts");
  const {
    MAX_WALKABLE_TERRAIN_GRADE,
    terrainBlocksUpwardMotion,
    terrainBounds,
    terrainPenetrationDepth,
    terrainRaycastDistance,
    terrainSlopeAllowsMovement,
    terrainSurfaceHeightAt,
    shouldFollowTerrainSurface,
  } = await vite.ssrLoadModule("/src/game/terrain.ts");
  const terrainData = {
    resolution: 3,
    heights: [0, 0, 0, 0, 1, 0, 0, 0, 0],
    colors: Array.from({ length: 27 }, (_, index) => index % 3 === 1 ? 0.6 : 0.2),
    revision: 4,
  };
  const project = {
    title: "Terrain conversion test",
    sceneData: {
      rootEntities: [{
        id: "hill",
        name: "Hill",
        className: "Terrain",
        children: [],
        components: [
          {
            type: "Transform",
            position: { x: 5, y: 2, z: 7 },
            scale: { x: 12, y: 3, z: 8 },
            rotation: { x: 0, y: 0, z: 0 },
          },
          { type: "Mesh", geometry: "terrain", color: "#ffffff", terrainData },
        ],
      }],
    },
  };

  const { world } = studioProjectToWorld(project);
  const [part] = world.parts;
  assert.equal(part.shape, "terrain");
  assert.deepEqual(part.terrainData, terrainData);
  assert.equal(terrainSurfaceHeightAt(part, 5, 7), 5);
  const saddlePart = {
    ...part,
    size: new THREE.Vector3(2, 1, 2),
    terrainData: {
      resolution: 2,
      heights: [0, 0, 0, 1],
      colors: Array(12).fill(0.5),
      revision: 1,
    },
  };
  assert.equal(terrainSurfaceHeightAt(saddlePart, 5, 7), 2);
  assert.equal(terrainSurfaceHeightAt(saddlePart, 5.5, 7.5), 2.5);
  const saddleRayHit = terrainRaycastDistance(
    saddlePart,
    { x: 5, y: 4, z: 7 },
    { x: 0, y: -1, z: 0 },
    4,
  );
  assert.ok(saddleRayHit !== null && Math.abs(saddleRayHit - 2) < 0.02);
  assert.equal(terrainSurfaceHeightAt(part, -20, 7), null);
  assert.equal(terrainPenetrationDepth(part, 5, 7, 4), 1);
  assert.equal(terrainPenetrationDepth(part, 5, 7, 5), 0);
  assert.equal(terrainPenetrationDepth(part, -20, 7, 4), null);
  assert.equal(terrainBlocksUpwardMotion(part, 5, 7, 5, 0.001), false);
  assert.equal(terrainBlocksUpwardMotion(part, 5, 7, 4, 0.001), true);
  assert.equal(terrainBlocksUpwardMotion(part, -20, 7, 4, 0.001), false);
  const verticalTerrainHit = terrainRaycastDistance(
    part,
    { x: 5, y: 8, z: 7 },
    { x: 0, y: -1, z: 0 },
    10,
  );
  assert.ok(verticalTerrainHit !== null && Math.abs(verticalTerrainHit - 3) < 0.02);
  assert.equal(terrainRaycastDistance(part, { x: -20, y: 8, z: 7 }, { x: 0, y: -1, z: 0 }, 10), null);
  const slopedPart = {
    ...part,
    terrainData: { ...terrainData, heights: [0, 0.5, 1, 0, 0.5, 1, 0, 0.5, 1] },
  };
  assert.equal(terrainSlopeAllowsMovement(slopedPart, 1, 7, 5, 7, 0.5), true);
  assert.equal(terrainSlopeAllowsMovement(slopedPart, 1, 7, 5, 7, 0.2), false);
  const steepPart = {
    ...part,
    pos: new THREE.Vector3(0, 0, 0),
    size: new THREE.Vector3(2, 1, 2),
    terrainData: {
      resolution: 2,
      heights: [0, 6.4, 0, 6.4],
      colors: Array(12).fill(0.5),
      revision: 1,
    },
  };
  assert.equal(
    terrainSlopeAllowsMovement(
      steepPart, -0.5, 0, 0.5, 0, MAX_WALKABLE_TERRAIN_GRADE),
    true,
  );
  assert.equal(
    terrainSlopeAllowsMovement(steepPart, -0.5, 0, 0.5, 0, 3.0),
    false,
  );
  assert.equal(shouldFollowTerrainSurface(true, 0), true);
  assert.equal(shouldFollowTerrainSurface(true, -2), true);
  assert.equal(shouldFollowTerrainSurface(true, 1), false);
  assert.equal(shouldFollowTerrainSurface(false, -2), false);
  assert.equal(terrainSlopeAllowsMovement(part, -20, 7, 4, 5, 1.5), false);
  assert.deepEqual(terrainBounds(part), {
    minX: -1,
    minY: 1.95,
    minZ: 3,
    maxX: 11,
    maxY: 5.05,
    maxZ: 11,
  });
  const flatPart = {
    ...part,
    terrainData: { ...terrainData, heights: new Array(9).fill(0) },
  };
  const flatBounds = terrainBounds(flatPart);
  assert.ok(flatBounds.maxY > flatBounds.minY);
  assert.ok(flatBounds.minY < part.pos.y && flatBounds.maxY > part.pos.y);
  const grid = new SpatialGrid(8);
  grid.rebuild([flatBounds]);
  const candidates = [];
  assert.equal(grid.query(5 - 0.45, 2, 7 - 0.45, 5 + 0.45, 4.4, 7 + 0.45, candidates), 1);
  assert.equal(candidates[0], 0);
  const rotatedPart = { ...part, rotation: { y: Math.PI / 2 } };
  assert.equal(terrainSurfaceHeightAt(rotatedPart, 5, 4), 3.5);
  assert.deepEqual(terrainBounds(rotatedPart), {
    minX: 1,
    minY: 1.95,
    minZ: 1,
    maxX: 9,
    maxY: 5.05,
    maxZ: 13,
  });
  const tiltedPart = {
    ...part,
    rotation: new THREE.Euler(0.17, 0.31, -0.13),
  };
  const tiltedGeometry = shapeGeometry(
    tiltedPart.shape, tiltedPart.size, tiltedPart.terrainData);
  const tiltedObject = new THREE.Object3D();
  tiltedObject.position.copy(tiltedPart.pos);
  tiltedObject.rotation.copy(tiltedPart.rotation);
  tiltedObject.updateMatrixWorld(true);
  const tiltedBounds = terrainBounds(tiltedPart);
  const tiltedPositions = tiltedGeometry.getAttribute("position");
  const tiltedIndices = tiltedGeometry.index.array;
  for (let vertex = 0; vertex < tiltedPositions.count; vertex++) {
    const worldVertex = new THREE.Vector3()
      .fromBufferAttribute(tiltedPositions, vertex)
      .applyMatrix4(tiltedObject.matrixWorld);
    assert.ok(worldVertex.x >= tiltedBounds.minX && worldVertex.x <= tiltedBounds.maxX);
    assert.ok(worldVertex.y >= tiltedBounds.minY && worldVertex.y <= tiltedBounds.maxY);
    assert.ok(worldVertex.z >= tiltedBounds.minZ && worldVertex.z <= tiltedBounds.maxZ);
  }
  for (let triangle = 0; triangle < tiltedIndices.length; triangle += 3) {
    for (const weights of [[0.2, 0.3, 0.5], [0.1, 0.8, 0.1]]) {
      const localPoint = new THREE.Vector3();
      for (let corner = 0; corner < 3; corner++) {
        localPoint.addScaledVector(
          new THREE.Vector3().fromBufferAttribute(
            tiltedPositions, tiltedIndices[triangle + corner]),
          weights[corner],
        );
      }
      const worldPoint = localPoint.applyMatrix4(tiltedObject.matrixWorld);
      const collisionHeight = terrainSurfaceHeightAt(
        tiltedPart, worldPoint.x, worldPoint.z);
      assert.ok(collisionHeight !== null, "tilted Terrain point was outside collision sampling");
      assert.ok(
        Math.abs(collisionHeight - worldPoint.y) < 1e-4,
        `tilted Terrain collision mismatch: ${collisionHeight} vs ${worldPoint.y}`,
      );
    }
  }
  tiltedGeometry.dispose();

  const geometry = shapeGeometry(part.shape, part.size, part.terrainData);
  geometry.computeBoundingBox();
  assert.equal(geometry.getAttribute("position").count, 9);
  assert.equal(geometry.getAttribute("color").count, 9);
  assert.equal(geometry.index.count, 24);
  assert.equal(geometry.boundingBox.max.y, 3);
  const normalAttribute = geometry.getAttribute("normal");
  for (let vertex = 0; vertex < normalAttribute.count; vertex++) {
    const normal = new THREE.Vector3().fromBufferAttribute(normalAttribute, vertex);
    assert.ok(Number.isFinite(normal.x) && Number.isFinite(normal.y) && Number.isFinite(normal.z));
    assert.ok(Math.abs(normal.length() - 1) < 1e-6);
  }
  geometry.dispose();

  const physicsProbe = Object.create(RobloxEngine.prototype);
  Object.assign(physicsProbe, {
    pos: new THREE.Vector3(5, 6.2, 7),
    vel: new THREE.Vector3(),
    playerRadius: 0.45,
    playerHeight: 2.4,
    keys: new Set(["Space", "KeyW"]),
    touchMovement: new THREE.Vector2(),
    controlScheme: "keyboard",
    moveTarget: null,
    camYaw: 0,
    facing: 0,
    cameraMode: "classic",
    grounded: true,
    groundPart: part,
    coyoteTime: 0.12,
    jumpBuffer: 0,
    paused: false,
    queryBuf: [],
    spatialGrid: new SpatialGrid(8),
    parts: [part],
    aabbs: [terrainBounds(part)],
    settings: { voidLevel: -30 },
    waterParts: [],
  });
  physicsProbe.spatialGrid.rebuild(physicsProbe.aabbs);
  let maxJumpHeight = physicsProbe.pos.y;
  for (let frame = 0; frame < 30; frame++) {
    physicsProbe.physics(1 / 60);
    maxJumpHeight = Math.max(maxJumpHeight, physicsProbe.pos.y);
  }
  assert.ok(maxJumpHeight > 8, `moving jump only reached Y=${maxJumpHeight}`);
  assert.ok(physicsProbe.pos.z > 8, `moving jump did not maintain forward motion (Z=${physicsProbe.pos.z})`);

  physicsProbe.pos.set(1, 5.7, 3);
  physicsProbe.vel.set(0, -1, 0);
  physicsProbe.grounded = false;
  physicsProbe.groundPart = null;
  physicsProbe.moveAxis(1, -0.1);
  assert.ok(Math.abs(physicsProbe.pos.y - 5.6) < 1e-9, "falling player snapped to a distant terrain surface");
  assert.equal(physicsProbe.grounded, false);

  physicsProbe.pos.set(1, 3.25, 3);
  physicsProbe.vel.y = -1;
  physicsProbe.moveAxis(1, -0.1);
  assert.ok(Math.abs(physicsProbe.pos.y - 3.2) < 1e-9, "player did not land when crossing the terrain surface");
  assert.equal(physicsProbe.grounded, true);

  const walkableTerrain = {
    ...part,
    pos: new THREE.Vector3(0, 0, 0),
    size: new THREE.Vector3(96, 1, 96),
    terrainData: { ...terrainData, heights: new Array(9).fill(0) },
  };
  const solidBlock = {
    ...part,
    id: 2,
    shape: "block",
    pos: new THREE.Vector3(2, 2, 0),
    size: new THREE.Vector3(2, 4, 4),
    terrainData: undefined,
  };
  physicsProbe.parts = [walkableTerrain, solidBlock];
  physicsProbe.aabbs = [
    terrainBounds(walkableTerrain),
    { minX: 1, minY: 0, minZ: -2, maxX: 3, maxY: 4, maxZ: 2 },
  ];
  physicsProbe.spatialGrid.rebuild(physicsProbe.aabbs);
  physicsProbe.pos.set(0, 1.2, 0);
  physicsProbe.vel.set(1, 0, 0);
  physicsProbe.grounded = true;
  physicsProbe.groundPart = walkableTerrain;
  physicsProbe.moveAxis(0, 1.5);
  assert.ok(physicsProbe.pos.x < 1 - physicsProbe.playerRadius, "terrain movement skipped a solid block collision");
  assert.equal(physicsProbe.vel.x, 0, "solid block collision did not stop horizontal movement");

  physicsProbe.parts = [steepPart];
  physicsProbe.aabbs = [terrainBounds(steepPart)];
  physicsProbe.spatialGrid.rebuild(physicsProbe.aabbs);
  physicsProbe.pos.set(-0.5, 2.8, 0);
  physicsProbe.vel.set(1, 0, 0);
  physicsProbe.grounded = true;
  physicsProbe.groundPart = steepPart;
  physicsProbe.moveAxis(0, 0.1);
  assert.ok(physicsProbe.pos.x > -0.5, "player was blocked while climbing the 3.2:1 Terrain slope");
  assert.ok(physicsProbe.pos.y > 2.8, "player did not rise with the uphill Terrain surface");

  assert.throws(
    () => studioProjectToWorld({
      ...project,
      sceneData: {
        rootEntities: [{
          ...project.sceneData.rootEntities[0],
          components: project.sceneData.rootEntities[0].components.map((component) =>
            component.type === "Mesh" ? { ...component, terrainData: undefined } : component
          ),
        }],
      },
    }),
    /missing or invalid heightfield data/,
  );
  console.log("Terrain integration check passed.");
} finally {
  await vite.close();
}
