import { Part, TerrainData } from "./types";

const MAX_TERRAIN_RESOLUTION = 257;
export const MAX_WALKABLE_TERRAIN_GRADE = 3.5;

type TerrainAxis = { x: number; y: number; z: number };

function terrainFrame(part: Part): {
  origin: TerrainAxis;
  axisU: TerrainAxis;
  axisV: TerrainAxis;
  axisHeight: TerrainAxis;
} {
  const rx = part.rotation?.x ?? 0;
  const ry = part.rotation?.y ?? 0;
  const rz = part.rotation?.z ?? 0;
  const sx = Math.sin(rx), cx = Math.cos(rx);
  const sy = Math.sin(ry), cy = Math.cos(ry);
  const sz = Math.sin(rz), cz = Math.cos(rz);
  const xAxis = {
    x: cy * cz,
    y: cx * sz + sx * cz * sy,
    z: sx * sz - cx * cz * sy,
  };
  const yAxis = {
    x: -cy * sz,
    y: cx * cz - sx * sy * sz,
    z: sx * cz + cx * sy * sz,
  };
  const zAxis = {
    x: sy,
    y: -sx * cy,
    z: cx * cy,
  };
  const axisU = {
    x: xAxis.x * part.size.x,
    y: xAxis.y * part.size.x,
    z: xAxis.z * part.size.x,
  };
  const axisV = {
    x: zAxis.x * part.size.z,
    y: zAxis.y * part.size.z,
    z: zAxis.z * part.size.z,
  };
  const axisHeight = {
    x: yAxis.x * part.size.y,
    y: yAxis.y * part.size.y,
    z: yAxis.z * part.size.y,
  };
  return {
    origin: {
      x: part.pos.x - (axisU.x + axisV.x) / 2,
      y: part.pos.y - (axisU.y + axisV.y) / 2,
      z: part.pos.z - (axisU.z + axisV.z) / 2,
    },
    axisU,
    axisV,
    axisHeight,
  };
}

export function isTerrainData(value: unknown): value is TerrainData {
  if (!value || typeof value !== "object") return false;
  const data = value as Partial<TerrainData>;
  const resolution = data.resolution;
  if (!Number.isInteger(resolution) || resolution! < 2 || resolution! > MAX_TERRAIN_RESOLUTION) {
    return false;
  }
  const sampleCount = resolution! * resolution!;
  return Array.isArray(data.heights) &&
    data.heights.length === sampleCount &&
    data.heights.every(Number.isFinite) &&
    Array.isArray(data.colors) &&
    data.colors.length === sampleCount * 3 &&
    data.colors.every(Number.isFinite) &&
    Number.isFinite(data.revision);
}

export function sampleTerrainLocal(data: TerrainData, x: number, z: number): number {
  const u = Math.max(0, Math.min(1, x + 0.5)) * (data.resolution - 1);
  const v = Math.max(0, Math.min(1, z + 0.5)) * (data.resolution - 1);
  const x0 = Math.floor(u);
  const z0 = Math.floor(v);
  const x1 = Math.min(x0 + 1, data.resolution - 1);
  const z1 = Math.min(z0 + 1, data.resolution - 1);
  const tx = u - x0;
  const tz = v - z0;
  const topLeft = z0 * data.resolution + x0;
  const a = data.heights[topLeft];
  const b = data.heights[z1 * data.resolution + x0];
  const c = data.heights[z0 * data.resolution + x1];
  const d = data.heights[z1 * data.resolution + x1];
  return tx + tz <= 1
    ? a * (1 - tx - tz) + c * tx + b * tz
    : c * (1 - tz) + b * (1 - tx) + d * (tx + tz - 1);
}

export function terrainSurfaceHeightAt(part: Part, x: number, z: number): number | null {
  if (part.shape !== "terrain" || !part.terrainData ||
      !Number.isFinite(x) || !Number.isFinite(z)) return null;
  const frame = terrainFrame(part);
  const determinant =
    frame.axisU.x * frame.axisV.z - frame.axisU.z * frame.axisV.x;
  if (!Number.isFinite(determinant) || Math.abs(determinant) < 1e-8) return null;
  const baseX = x - frame.origin.x;
  const baseZ = z - frame.origin.z;
  let u = (baseX * frame.axisV.z - baseZ * frame.axisV.x) / determinant;
  let v = (frame.axisU.x * baseZ - frame.axisU.z * baseX) / determinant;

  for (let iteration = 0; iteration < 32; iteration++) {
    if (!Number.isFinite(u) || !Number.isFinite(v)) return null;
    u = Math.max(0, Math.min(1, u));
    v = Math.max(0, Math.min(1, v));
    const height = sampleTerrainLocal(part.terrainData, u - 0.5, v - 0.5);
    const adjustedX = x - frame.origin.x - frame.axisHeight.x * height;
    const adjustedZ = z - frame.origin.z - frame.axisHeight.z * height;
    const targetU =
      (adjustedX * frame.axisV.z - adjustedZ * frame.axisV.x) / determinant;
    const targetV =
      (frame.axisU.x * adjustedZ - frame.axisU.z * adjustedX) / determinant;
    if (!Number.isFinite(targetU) || !Number.isFinite(targetV)) return null;
    const nextU = Math.max(0, Math.min(1, targetU));
    const nextV = Math.max(0, Math.min(1, targetV));
    if (Math.abs(nextU - u) + Math.abs(nextV - v) < 1e-8) {
      u = nextU;
      v = nextV;
      break;
    }
    u = (u + nextU) / 2;
    v = (v + nextV) / 2;
  }

  if (!Number.isFinite(u) || !Number.isFinite(v)) return null;
  u = Math.max(0, Math.min(1, u));
  v = Math.max(0, Math.min(1, v));
  const height = sampleTerrainLocal(part.terrainData, u - 0.5, v - 0.5);
  const projectedX = frame.origin.x + frame.axisU.x * u +
    frame.axisV.x * v + frame.axisHeight.x * height;
  const projectedZ = frame.origin.z + frame.axisU.z * u +
    frame.axisV.z * v + frame.axisHeight.z * height;
  const tolerance = Math.max(1e-5, Math.max(Math.abs(x), Math.abs(z)) * 1e-7);
  if (Math.hypot(x - projectedX, z - projectedZ) > tolerance) return null;
  return frame.origin.y + frame.axisU.y * u +
    frame.axisV.y * v + frame.axisHeight.y * height;
}

export function terrainPenetrationDepth(part: Part, x: number, z: number, feetY: number): number | null {
  const surface = terrainSurfaceHeightAt(part, x, z);
  return surface === null ? null : Math.max(0, surface - feetY);
}

export function terrainBlocksUpwardMotion(part: Part, x: number, z: number, feetY: number, epsilon: number): boolean {
  const surface = terrainSurfaceHeightAt(part, x, z);
  return surface !== null && surface > feetY + epsilon;
}

export function terrainSlopeAllowsMovement(
  part: Part,
  fromX: number,
  fromZ: number,
  toX: number,
  toZ: number,
  maxGrade: number,
): boolean {
  const fromHeight = terrainSurfaceHeightAt(part, fromX, fromZ);
  const toHeight = terrainSurfaceHeightAt(part, toX, toZ);
  if (fromHeight === null || toHeight === null) return false;
  const horizontalDistance = Math.hypot(toX - fromX, toZ - fromZ);
  if (horizontalDistance <= 1e-8) return true;
  return Math.abs(toHeight - fromHeight) / horizontalDistance <= maxGrade;
}

export function shouldFollowTerrainSurface(canStepUp: boolean, verticalVelocity: number): boolean {
  return canStepUp && verticalVelocity <= 0;
}

export function terrainRaycastDistance(
  part: Part,
  origin: { x: number; y: number; z: number },
  direction: { x: number; y: number; z: number },
  maxDistance: number,
): number | null {
  if (part.shape !== "terrain" || !part.terrainData || maxDistance <= 0) return null;
  const horizontalSpeed = Math.hypot(direction.x, direction.z);
  const cellSize = Math.min(part.size.x, part.size.z) / (part.terrainData.resolution - 1);
  const stepDistance = horizontalSpeed > 1e-8 ? cellSize * 0.5 / horizontalSpeed : maxDistance;
  const steps = Math.max(1, Math.min(2048, Math.ceil(maxDistance / stepDistance)));
  let previousT: number | null = null;

  const differenceAt = (distance: number): number | null => {
    const x = origin.x + direction.x * distance;
    const y = origin.y + direction.y * distance;
    const z = origin.z + direction.z * distance;
    const surface = terrainSurfaceHeightAt(part, x, z);
    return surface === null ? null : y - surface;
  };

  for (let step = 0; step <= steps; step++) {
    const distance = (maxDistance * step) / steps;
    const difference = differenceAt(distance);
    if (difference === null) {
      previousT = null;
      continue;
    }
    if (difference <= 0) return previousT === null ? distance : bisect(previousT, distance);
    previousT = distance;
  }
  return null;

  function bisect(start: number, end: number): number {
    let low = start;
    let high = end;
    const lowDifference = differenceAt(low) ?? 0;
    for (let iteration = 0; iteration < 10; iteration++) {
      const middle = (low + high) / 2;
      const middleDifference = differenceAt(middle);
      if (middleDifference === null) {
        low = middle;
      } else if ((middleDifference <= 0) === (lowDifference <= 0)) {
        low = middle;
      } else {
        high = middle;
      }
    }
    return (low + high) / 2;
  }
}

export function terrainBounds(part: Part): {
  minX: number;
  minY: number;
  minZ: number;
  maxX: number;
  maxY: number;
  maxZ: number;
} {
  const data = part.terrainData;
  if (part.shape !== "terrain" || !data) {
    return {
      minX: part.pos.x - part.size.x / 2,
      minY: part.pos.y - part.size.y / 2,
      minZ: part.pos.z - part.size.z / 2,
      maxX: part.pos.x + part.size.x / 2,
      maxY: part.pos.y + part.size.y / 2,
      maxZ: part.pos.z + part.size.z / 2,
    };
  }

  const frame = terrainFrame(part);
  let minHeight = Infinity;
  let maxHeight = -Infinity;
  for (const height of data.heights) {
    minHeight = Math.min(minHeight, height);
    maxHeight = Math.max(maxHeight, height);
  }
  let minX = Infinity, minY = Infinity, minZ = Infinity;
  let maxX = -Infinity, maxY = -Infinity, maxZ = -Infinity;
  for (const u of [0, 1]) {
    for (const v of [0, 1]) {
      for (const height of [minHeight, maxHeight]) {
        const x = frame.origin.x + frame.axisU.x * u + frame.axisV.x * v +
          frame.axisHeight.x * height;
        const y = frame.origin.y + frame.axisU.y * u + frame.axisV.y * v +
          frame.axisHeight.y * height;
        const z = frame.origin.z + frame.axisU.z * u + frame.axisV.z * v +
          frame.axisHeight.z * height;
        minX = Math.min(minX, x);
        minY = Math.min(minY, y);
        minZ = Math.min(minZ, z);
        maxX = Math.max(maxX, x);
        maxY = Math.max(maxY, y);
        maxZ = Math.max(maxZ, z);
      }
    }
  }
  const broadPhasePadding = 0.05;
  return {
    minX,
    minY: minY - broadPhasePadding,
    minZ,
    maxX,
    maxY: maxY + broadPhasePadding,
    maxZ,
  };
}
