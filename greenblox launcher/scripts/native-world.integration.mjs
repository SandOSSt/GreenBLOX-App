import assert from "node:assert/strict";
import { createServer } from "vite";

const vite = await createServer({
  configFile: "vite.config.ts",
  server: { middlewareMode: true },
  appType: "custom",
  logLevel: "error",
});

try {
  const { buildObby } = await vite.ssrLoadModule("/src/game/WorldBuilder.ts");
  const { nativeProjectFromWorld } = await vite.ssrLoadModule("/src/game/nativeProject.ts");
  const { studioProjectToWorld } = await vite.ssrLoadModule("/src/game/studioConverter.ts");
  const world = buildObby();

  for (const geometry of ["sphere", "Sphere", "ball", "Ball", "Enum.PartType.Ball"]) {
    const imported = studioProjectToWorld({
      title: "Sphere shape import",
      sceneData: {
        rootEntities: [{
          id: "sphere",
          name: "Round Part",
          className: "Part",
          service: "Workspace",
          components: [
            { type: "Transform", position: { x: 0, y: 1, z: 0 }, scale: { x: 2, y: 2, z: 2 } },
            { type: "Mesh", geometry },
          ],
        }],
      },
    });
    assert.equal(imported.world.parts[0].shape, "sphere", `${geometry} should import as a sphere`);
    const nativeSphere = nativeProjectFromWorld("Sphere shape import", imported.world)
      .sceneData.rootEntities[0]
      .components.find((component) => component.type === "Mesh");
    assert.equal(nativeSphere.geometry, "sphere", `${geometry} should reach Native Engine as a sphere`);
  }

  Object.assign(world.parts[0], {
    textureUrl: "http://127.0.0.1:3001/api/textures/42",
    textureTiling: { u: 3, v: 5 },
    textureOffset: { u: 0.125, v: -0.25 },
    textureTint: "#80c0ff",
    normalMapUrl: "http://127.0.0.1:3001/api/textures/43",
    roughnessMapUrl: "http://127.0.0.1:3001/api/textures/44",
    metalnessMapUrl: "http://127.0.0.1:3001/api/textures/45",
    emissiveMapUrl: "http://127.0.0.1:3001/api/textures/46",
  });
  world.parts.push({
    ...world.parts[0],
    id: 9999,
    shape: "terrain",
    transparency: 0.25,
    textureUrl: "http://127.0.0.1:3001/api/textures/42",
    terrainData: {
      resolution: 2,
      heights: [0, 0, 0, 0],
      colors: Array(12).fill(0.5),
      revision: 1,
    },
  });
  const primitiveShapes = ["sphere", "capsule", "cylinder", "cone", "wedge", "plane"];
  world.parts.push(...primitiveShapes.map((shape, index) => ({
    ...world.parts[0],
    id: 10000 + index,
    shape,
  })));
  const project = nativeProjectFromWorld("Built-in Obby", world, {
    exposure: 0.8,
    enableHDR: true,
    shadowsEnabled: true,
    waterLevel: 12,
    waterColor: "#16a6cf",
  });
  const entities = project.sceneData.rootEntities;

  assert.equal(entities.length, world.parts.filter((part) => !part.collisionOnly).length);
  assert.ok(entities.some((entity) => entity.className === "SpawnLocation"));
  const mappedEntity = entities.find((entity) => entity.id === `native-part-${world.parts[0].id}`);
  assert.ok(mappedEntity, "built world should preserve the mapped part");
  const mappedMesh = mappedEntity.components.find((component) => component.type === "Mesh");
  assert.equal(mappedMesh.textureUrl, "/api/textures/42");
  assert.deepEqual(mappedMesh.textureTiling, { u: 3, v: 5 });
  assert.deepEqual(mappedMesh.textureOffset, { u: 0.125, v: -0.25 });
  assert.equal(mappedMesh.textureTint, "#80c0ff");
  assert.equal(mappedMesh.normalMapUrl, "/api/textures/43");
  assert.equal(mappedMesh.roughnessMapUrl, "/api/textures/44");
  assert.equal(mappedMesh.metalnessMapUrl, "/api/textures/45");
  assert.equal(mappedMesh.emissiveMapUrl, "/api/textures/46");
  const terrainEntity = entities.find((entity) => entity.id === "native-part-9999");
  const terrainMesh = terrainEntity.components.find((component) => component.type === "Mesh");
  assert.equal(terrainMesh.textureUrl, "/api/textures/42", "native project should pass the terrain texture through the API proxy");
  assert.equal(terrainMesh.transparency, 0.25, "native project should preserve Terrain transparency");
  for (const [index, shape] of primitiveShapes.entries()) {
    const shapeEntity = entities.find((entity) => entity.id === `native-part-${10000 + index}`);
    assert.ok(shapeEntity, `native project should preserve the ${shape} primitive`);
    const shapeMesh = shapeEntity.components.find((component) => component.type === "Mesh");
    assert.equal(shapeMesh.geometry, shape, `native project should preserve the ${shape} primitive`);
  }

  const triggers = entities.flatMap((entity) => {
    const gameplay = entity.components.find((component) => component.type === "GameplayTrigger");
    return gameplay ? [{ entity, gameplay }] : [];
  });
  for (const kind of ["coin", "kill", "checkpoint", "win"]) {
    assert.ok(triggers.some(({ gameplay }) => gameplay.kind === kind), `missing ${kind} trigger`);
  }
  for (const { entity } of triggers) {
    const body = entity.components.find((component) => component.type === "RigidBody");
    assert.equal(body.isTrigger, true);
    assert.equal(body.collisionLayer, "Trigger");
  }

  const checkpoint = triggers.find(({ gameplay }) => gameplay.kind === "checkpoint");
  assert.equal(typeof checkpoint.gameplay.stage, "number");
  assert.equal(project.sceneData.environment.exposure, 0.8);
  assert.equal(project.sceneData.environment.enableHDR, true);
  assert.equal(project.sceneData.environment.shadowsEnabled, true);
  assert.equal(project.sceneData.environment.waterLevel, 12);
  assert.equal(project.sceneData.environment.waterColor, "#16a6cf");
  console.log(`Native world conversion passed: ${entities.length} entities, ${triggers.length} gameplay triggers.`);
} finally {
  await vite.close();
}
