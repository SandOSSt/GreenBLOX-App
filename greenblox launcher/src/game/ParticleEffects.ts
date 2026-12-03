import * as THREE from "three";
import { ParticleEmitterData, Part } from "./types";

const MAX_PARTICLES_PER_EMITTER = 300;

interface EmitterState {
  part: Part;
  config: ParticleEmitterData;
  points: THREE.Points<THREE.BufferGeometry, THREE.ShaderMaterial>;
  positions: Float32Array;
  colors: Float32Array;
  sizes: Float32Array;
  velocities: Float32Array;
  ages: Float32Array;
  lifetimes: Float32Array;
  capacity: number;
  spawnRemainder: number;
  startColor: THREE.Color;
  endColor: THREE.Color;
}

function createParticleMaterial(): THREE.ShaderMaterial {
  return new THREE.ShaderMaterial({
    transparent: true,
    depthWrite: false,
    vertexShader: `
      attribute float aSize;
      attribute vec4 aColor;
      varying vec4 vColor;
      void main() {
        vColor = aColor;
        vec4 viewPosition = modelViewMatrix * vec4(position, 1.0);
        gl_PointSize = min(64.0, aSize * (300.0 / max(1.0, -viewPosition.z)));
        gl_Position = projectionMatrix * viewPosition;
      }
    `,
    fragmentShader: `
      varying vec4 vColor;
      void main() {
        float radius = length(gl_PointCoord - vec2(0.5));
        float softness = 1.0 - smoothstep(0.18, 0.5, radius);
        gl_FragColor = vec4(vColor.rgb, vColor.a * softness);
        if (gl_FragColor.a < 0.01) discard;
      }
    `,
  });
}

export class ParticleEffects {
  private readonly emitters: EmitterState[] = [];
  private readonly material = createParticleMaterial();
  private readonly group = new THREE.Group();
  private enabled = true;

  constructor(scene: THREE.Scene, parts: Part[]) {
    scene.add(this.group);
    for (const part of parts) {
      if (!part.particleEmitter) continue;
      const config = part.particleEmitter;
      const capacity = Math.max(8, Math.min(MAX_PARTICLES_PER_EMITTER, Math.ceil(config.rate * config.lifetime * 1.2)));
      const positions = new Float32Array(capacity * 3);
      const colors = new Float32Array(capacity * 4);
      const sizes = new Float32Array(capacity);
      const geometry = new THREE.BufferGeometry();
      geometry.setAttribute("position", new THREE.BufferAttribute(positions, 3));
      geometry.setAttribute("aColor", new THREE.BufferAttribute(colors, 4));
      geometry.setAttribute("aSize", new THREE.BufferAttribute(sizes, 1));

      const points = new THREE.Points(geometry, this.material);
      points.frustumCulled = false;
      points.renderOrder = 2;
      this.group.add(points);
      this.emitters.push({
        part,
        config,
        points,
        positions,
        colors,
        sizes,
        velocities: new Float32Array(capacity * 3),
        ages: new Float32Array(capacity).fill(-1),
        lifetimes: new Float32Array(capacity),
        capacity,
        spawnRemainder: 0,
        startColor: new THREE.Color(config.startColor),
        endColor: new THREE.Color(config.endColor),
      });
    }
  }

  update(dt: number): void {
    if (!this.enabled) return;
    const frameDt = Math.max(0, Math.min(0.05, dt));
    for (const emitter of this.emitters) {
      const { part, config } = emitter;
      const source = part.mesh;
      emitter.points.position.copy(source?.position ?? part.pos);
      if (source) emitter.points.rotation.copy(source.rotation);
      else if (part.rotation) emitter.points.rotation.copy(part.rotation);

      for (let index = 0; index < emitter.capacity; index++) {
        if (emitter.ages[index] < 0) continue;
        const age = emitter.ages[index] + frameDt;
        if (age >= emitter.lifetimes[index]) {
          emitter.ages[index] = -1;
          emitter.colors[index * 4 + 3] = 0;
          continue;
        }

        emitter.ages[index] = age;
        const offset = index * 3;
        emitter.velocities[offset + 1] += (config.gravity ?? 0) * frameDt;
        emitter.positions[offset] += emitter.velocities[offset] * frameDt;
        emitter.positions[offset + 1] += emitter.velocities[offset + 1] * frameDt;
        emitter.positions[offset + 2] += emitter.velocities[offset + 2] * frameDt;

        const progress = age / emitter.lifetimes[index];
        const colorOffset = index * 4;
        emitter.colors[colorOffset] = THREE.MathUtils.lerp(emitter.startColor.r, emitter.endColor.r, progress);
        emitter.colors[colorOffset + 1] = THREE.MathUtils.lerp(emitter.startColor.g, emitter.endColor.g, progress);
        emitter.colors[colorOffset + 2] = THREE.MathUtils.lerp(emitter.startColor.b, emitter.endColor.b, progress);
        emitter.colors[colorOffset + 3] = 1 - progress;
        emitter.sizes[index] = config.size * (1 - 0.5 * progress);
      }

      if (config.active) {
        emitter.spawnRemainder += config.rate * frameDt;
        let spawnCount = Math.min(100, Math.floor(emitter.spawnRemainder));
        emitter.spawnRemainder -= spawnCount;
        while (spawnCount-- > 0) this.spawn(emitter);
      }

      (emitter.points.geometry.getAttribute("position") as THREE.BufferAttribute).needsUpdate = true;
      (emitter.points.geometry.getAttribute("aColor") as THREE.BufferAttribute).needsUpdate = true;
      (emitter.points.geometry.getAttribute("aSize") as THREE.BufferAttribute).needsUpdate = true;
    }
  }

  setEnabled(enabled: boolean): void {
    if (this.enabled === enabled) return;
    this.enabled = enabled;
    this.group.visible = enabled;
    if (enabled) return;

    for (const emitter of this.emitters) {
      emitter.ages.fill(-1);
      emitter.colors.fill(0);
      emitter.spawnRemainder = 0;
      emitter.points.geometry.getAttribute("aColor").needsUpdate = true;
    }
  }

  dispose(): void {
    for (const emitter of this.emitters) {
      emitter.points.geometry.dispose();
      this.group.remove(emitter.points);
    }
    this.material.dispose();
    this.emitters.length = 0;
    this.group.removeFromParent();
  }

  private spawn(emitter: EmitterState): void {
    let index = -1;
    for (let candidate = 0; candidate < emitter.capacity; candidate++) {
      if (emitter.ages[candidate] < 0) {
        index = candidate;
        break;
      }
    }
    if (index < 0) return;

    const { part, config } = emitter;
    const offset = index * 3;
    const halfX = part.size.x * 0.5;
    const halfY = part.size.y * 0.5;
    const halfZ = part.size.z * 0.5;
    let x = (Math.random() * 2 - 1) * halfX;
    let y = (Math.random() * 2 - 1) * halfY;
    let z = (Math.random() * 2 - 1) * halfZ;

    if (config.shape === "sphere") {
      const direction = new THREE.Vector3(Math.random() * 2 - 1, Math.random() * 2 - 1, Math.random() * 2 - 1).normalize();
      const radius = Math.cbrt(Math.random());
      x = direction.x * radius * halfX;
      y = direction.y * radius * halfY;
      z = direction.z * radius * halfZ;
    } else if (config.shape === "cone") {
      const angle = Math.random() * Math.PI * 2;
      const radius = Math.random();
      x = Math.cos(angle) * radius * halfX;
      z = Math.sin(angle) * radius * halfZ;
    }

    emitter.positions[offset] = x;
    emitter.positions[offset + 1] = y;
    emitter.positions[offset + 2] = z;
    emitter.velocities[offset] = (Math.random() - 0.5) * config.speed * 0.7;
    emitter.velocities[offset + 1] = config.speed * (0.65 + Math.random() * 0.7);
    emitter.velocities[offset + 2] = (Math.random() - 0.5) * config.speed * 0.7;
    emitter.ages[index] = 0;
    emitter.lifetimes[index] = config.lifetime * (0.8 + Math.random() * 0.4);
    emitter.colors[index * 4] = emitter.startColor.r;
    emitter.colors[index * 4 + 1] = emitter.startColor.g;
    emitter.colors[index * 4 + 2] = emitter.startColor.b;
    emitter.colors[index * 4 + 3] = 1;
    emitter.sizes[index] = config.size;
  }
}
