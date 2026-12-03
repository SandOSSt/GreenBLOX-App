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
  const { ParticleEffects } = await vite.ssrLoadModule("/src/game/ParticleEffects.ts");
  const project = {
    title: "Particle emitter test",
    sceneData: {
      environment: {
        skybox: "Morning",
        skyboxUrl: "/api/textures/77",
        autoAtmosphere: true,
        timeOfDay: 18.5,
        latitude: 46.2,
        atmosphereDensity: 0.6,
        atmosphereOffset: -0.2,
        atmosphereColor: "#abcdee",
        atmosphereDecay: "#667788",
        atmosphereGlare: 2.4,
        atmosphereHaze: 3.1,
        skyColor: "#123456",
        fogColor: "#654321",
        fogDensity: 0.02,
        fogEnabled: false,
        ambientColor: "#eeeeee",
        ambientIntensity: 0.7,
        sunColor: "#ffffcc",
        sunIntensity: 2,
        sunDirection: { x: 1, y: 2, z: 3 },
        shadowsEnabled: false,
        exposure: 1.3,
        enableHDR: true,
        waterLevel: -100,
      },
      rootEntities: [{
        id: "smoke",
        name: "Smoke",
        className: "Part",
        service: "Workspace",
        children: [],
        components: [
          { type: "Transform", position: { x: 2, y: 3, z: 4 }, rotation: { x: 0, y: 0, z: 0 }, scale: { x: 2, y: 2, z: 2 } },
          {
            type: "Mesh",
            geometry: "cube",
            color: "#ffffff",
            transparency: 0.4,
            emissive: "#33aaff",
            emissiveIntensity: 2.5,
          },
          {
            type: "Light",
            enabled: true,
            lightType: "point",
            color: "#ffcc88",
            intensity: 1.8,
            range: 24,
            castShadow: true,
          },
          {
            type: "ParticleEmitter",
            enabled: true,
            rate: 60,
            speed: 3,
            lifetime: 1.2,
            startColor: "#ff8800",
            endColor: "#444444",
            size: 0.5,
            shape: "cone",
            active: true,
            gravity: -1,
          },
        ],
      }, {
        id: "stored-template",
        name: "StoredTemplate",
        className: "Part",
        service: "ReplicatedStorage",
        children: [],
        components: [
          { type: "Transform", position: { x: 0, y: 1, z: 0 }, rotation: { x: 0, y: 0, z: 0 }, scale: { x: 2, y: 2, z: 2 } },
          { type: "Mesh", geometry: "cube", color: "#ff0000" },
        ],
      }],
    },
  };
  const { world, settings } = studioProjectToWorld(project);
  const [part] = world.parts;
  assert.equal(world.parts.length, 1, "replicated resources should not spawn into the workspace runtime");
  assert.equal(part.transparency, 0.4);
  assert.deepEqual(part.light, {
    lightType: "point",
    color: "#ffcc88",
    intensity: 1.8,
    range: 24,
    castShadow: true,
  });
  assert.equal(part.emissiveColor, "#33aaff");
  assert.equal(part.emissiveIntensity, 2.5);
  assert.equal(settings.skyColor, "#123456");
  assert.ok(settings.skyboxUrl.endsWith("/api/textures/77"));
  assert.equal(settings.autoAtmosphere, true);
  assert.equal(settings.timeOfDay, 18.5);
  assert.equal(settings.latitude, 46.2);
  assert.equal(settings.atmosphereDensity, 0.6);
  assert.equal(settings.atmosphereOffset, -0.2);
  assert.equal(settings.atmosphereColor, "#abcdee");
  assert.equal(settings.atmosphereDecay, "#667788");
  assert.equal(settings.atmosphereGlare, 2.4);
  assert.equal(settings.atmosphereHaze, 3.1);
  assert.equal(settings.fogEnabled, false);
  assert.equal(settings.ambientIntensity, 0.7);
  assert.equal(settings.sunIntensity, 2);
  assert.deepEqual(settings.sunDirection, { x: 1, y: 2, z: 3 });
  assert.equal(settings.shadowsEnabled, false);
  assert.equal(settings.exposure, 1.3);
  assert.deepEqual(part.particleEmitter, {
    rate: 60,
    speed: 3,
    lifetime: 1.2,
    startColor: "#ff8800",
    endColor: "#444444",
    size: 0.5,
    shape: "cone",
    active: true,
    gravity: -1,
  });

  const scene = new THREE.Scene();
  const effects = new ParticleEffects(scene, world.parts);
  effects.update(0.05);
  const points = scene.children[0].children[0];
  const alpha = points.geometry.getAttribute("aColor").array;
  assert.equal(Array.from(alpha).filter((value, index) => index % 4 === 3 && value > 0).length, 3);

  effects.setEnabled(false);
  assert.equal(scene.children[0].visible, false, "disabled particle quality still renders particles");
  effects.update(0.05);
  assert.equal(Array.from(alpha).filter((value, index) => index % 4 === 3 && value > 0).length, 0);

  effects.setEnabled(true);
  assert.equal(scene.children[0].visible, true);
  effects.update(0.05);
  assert.equal(Array.from(alpha).filter((value, index) => index % 4 === 3 && value > 0).length, 3);

  part.particleEmitter.active = false;
  effects.update(0.05);
  const alphaAfterStop = points.geometry.getAttribute("aColor").array;
  assert.equal(Array.from(alphaAfterStop).filter((value, index) => index % 4 === 3 && value > 0).length, 3);
  effects.dispose();
  assert.equal(scene.children.length, 0);

  console.log("Particle integration check passed.");
} finally {
  await vite.close();
}
