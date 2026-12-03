import assert from "node:assert/strict";
import { createServer } from "vite";

const vite = await createServer({
  configFile: "vite.config.ts",
  server: { middlewareMode: true },
  appType: "custom",
  logLevel: "error",
});

try {
  const { studioProjectToWorld } = await vite.ssrLoadModule("/src/game/studioConverter.ts");
  const result = studioProjectToWorld({
    title: "Water conversion test",
    sceneData: {
      environment: { waterLevel: 3.5, waterColor: "#176b9c" },
      rootEntities: [
        {
          id: "ocean",
          name: "Ocean",
          className: "Water",
          children: [],
          components: [
            {
              type: "Transform",
              position: { x: 0, y: 1, z: 0 },
              scale: { x: 20, y: 2, z: 20 },
              rotation: { x: 0, y: 0, z: 0 },
            },
            { type: "Mesh", geometry: "cube", color: "#176b9c" },
          ],
        },
        {
          id: "water-zone",
          name: "Pool Volume",
          className: "Part",
          children: [],
          components: [
            {
              type: "Transform",
              position: { x: 30, y: 2, z: 0 },
              scale: { x: 8, y: 4, z: 8 },
              rotation: { x: 0, y: 0, z: 0 },
            },
            { type: "Mesh", geometry: "cube", color: "#2080aa" },
            { type: "WaterZone", enabled: true },
          ],
        },
        {
          id: "water-material",
          name: "Water Material Part",
          className: "Part",
          children: [],
          components: [
            {
              type: "Transform",
              position: { x: 60, y: 1, z: 0 },
              scale: { x: 10, y: 2, z: 10 },
              rotation: { x: 0, y: 0, z: 0 },
            },
            { type: "Mesh", geometry: "cube", color: "#176b9c", material: "water" },
          ],
        },
        {
          id: "ground",
          name: "Ground",
          className: "Part",
          children: [],
          components: [
            {
              type: "Transform",
              position: { x: 0, y: 0, z: 0 },
              scale: { x: 20, y: 1, z: 20 },
              rotation: { x: 0, y: 0, z: 0 },
            },
            { type: "Mesh", geometry: "cube", color: "#779955" },
          ],
        },
      ],
    },
  });

  const [ocean, waterZone, waterMaterial, ground] = result.world.parts;
  assert.equal(ocean.material, "water");
  assert.equal(ocean.collidable, false);
  assert.equal(waterZone.material, "water");
  assert.equal(waterZone.collidable, false);
  assert.equal(waterMaterial.material, "water");
  assert.equal(waterMaterial.collidable, false);
  assert.equal(ground.material, "plastic");
  assert.equal(ground.collidable, true);
  assert.equal(result.settings.waterLevel, 3.5);
  assert.equal(result.settings.waterColor, "#176b9c");
  console.log("Water material integration check passed.");
} finally {
  await vite.close();
}
