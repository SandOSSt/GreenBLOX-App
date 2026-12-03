import type { NativeEngineProject } from "../config/server";
import type { BuiltWorld } from "./WorldBuilder";
import type { SceneSettings } from "./RobloxEngine";

function nativeTexturePath(url: string | undefined): string | undefined {
  if (!url) return undefined;
  const match = url.match(/\/api\/textures\/\d+/);
  return match?.[0] ?? url;
}

export function nativeProjectFromWorld(
  title: string,
  world: BuiltWorld,
  settings?: SceneSettings,
): NativeEngineProject {
  const colorHex = (value: number) => `#${(value & 0xffffff).toString(16).padStart(6, "0")}`;
  const triggerKinds = new Set(["coin", "kill", "checkpoint", "win"]);
  const rootEntities = world.parts
    .filter((part) => !part.collisionOnly)
    .map((part) => {
      const gameplayKind = triggerKinds.has(part.kind) ? part.kind : null;
      const components: object[] = [
        {
          type: "Transform",
          position: { x: part.pos.x, y: part.pos.y, z: part.pos.z },
          rotation: {
            x: part.rotation?.x ?? 0,
            y: part.rotation?.y ?? 0,
            z: part.rotation?.z ?? 0,
          },
          scale: { x: part.size.x, y: part.size.y, z: part.size.z },
        },
        {
          type: "Mesh",
          geometry: part.shape === "block" ? "cube" : part.shape,
          material: part.material,
          color: colorHex(part.color),
          ...(part.emissiveColor ? { emissive: part.emissiveColor } : {}),
          ...(part.emissiveIntensity !== undefined ? { emissiveIntensity: part.emissiveIntensity } : {}),
          ...(part.transparency !== undefined ? { transparency: part.transparency } : {}),
          ...(nativeTexturePath(part.textureUrl) ? { textureUrl: nativeTexturePath(part.textureUrl) } : {}),
          ...(part.textureTiling ? { textureTiling: part.textureTiling } : {}),
          ...(part.textureOffset ? { textureOffset: part.textureOffset } : {}),
          ...(part.textureTint ? { textureTint: part.textureTint } : {}),
          ...(nativeTexturePath(part.normalMapUrl) ? { normalMapUrl: nativeTexturePath(part.normalMapUrl) } : {}),
          ...(nativeTexturePath(part.roughnessMapUrl) ? { roughnessMapUrl: nativeTexturePath(part.roughnessMapUrl) } : {}),
          ...(nativeTexturePath(part.metalnessMapUrl) ? { metalnessMapUrl: nativeTexturePath(part.metalnessMapUrl) } : {}),
          ...(nativeTexturePath(part.emissiveMapUrl) ? { emissiveMapUrl: nativeTexturePath(part.emissiveMapUrl) } : {}),
          ...(part.terrainData ? { terrainData: part.terrainData } : {}),
        },
        {
          type: "RigidBody",
          mass: 0,
          useGravity: false,
          isTrigger: Boolean(gameplayKind) || !part.collidable,
          ...((gameplayKind || !part.collidable) ? { collisionLayer: "Trigger" } : {}),
        },
      ];
      if (part.light) {
        components.push({
          type: "Light",
          enabled: true,
          lightType: part.light.lightType,
          color: part.light.color,
          intensity: part.light.intensity,
          range: part.light.range,
          castShadow: part.light.castShadow,
        });
      }
      if (gameplayKind) {
        components.push({
          type: "GameplayTrigger",
          kind: gameplayKind,
          ...(gameplayKind === "checkpoint" && typeof part.meta?.stage === "number"
            ? { stage: part.meta.stage }
            : {}),
        });
      }
      return {
        id: `native-part-${part.id}`,
        name: `${part.kind}-${part.id}`,
        className: part.kind === "spawn" ? "SpawnLocation" : "Part",
        service: "Workspace",
        components,
        children: [],
      };
    });

  const environment = {
    ...(settings?.skyColor ? { skyColor: settings.skyColor } : {}),
    ...(settings?.ambientColor ? { ambientColor: settings.ambientColor } : {}),
    ...(settings?.ambientIntensity !== undefined ? { ambientIntensity: settings.ambientIntensity } : {}),
    ...(settings?.sunColor ? { sunColor: settings.sunColor } : {}),
    ...(settings?.sunIntensity !== undefined ? { sunIntensity: settings.sunIntensity } : {}),
    ...(settings?.sunDirection ? { sunDirection: settings.sunDirection } : {}),
    ...(settings?.waterLevel !== undefined ? { waterLevel: settings.waterLevel } : {}),
    ...(settings?.waterColor ? { waterColor: settings.waterColor } : {}),
    ...(settings?.fogEnabled !== undefined ? { fogEnabled: settings.fogEnabled } : {}),
    ...(settings?.fogColor ? { fogColor: settings.fogColor } : {}),
    ...(settings?.fogFar ? { fogDensity: Math.min(0.2, 1 / Math.max(settings.fogFar, 1)) } : {}),
    ...(settings?.exposure !== undefined ? { exposure: settings.exposure } : {}),
    ...(settings?.enableHDR !== undefined ? { enableHDR: settings.enableHDR } : {}),
    ...(settings?.shadowsEnabled !== undefined ? { shadowsEnabled: settings.shadowsEnabled } : {}),
  };
  return { title, sceneData: { rootEntities, environment } };
}
