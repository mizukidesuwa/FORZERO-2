// @ts-check
/**
 * Pure Node.js 22 deterministic 3D software z-buffer rasterizer (2x SSAA)
 * for offline construction cone A/B visual comparison. Zero external deps.
 */
import { readFile, mkdir, writeFile } from 'node:fs/promises';
import { join } from 'node:path';
import { computeWorksConeArray, rigidTransformNormal, rigidTransformPoint } from './cone-candidate.mjs';
import { parseOutDirArgs } from './cli-args.mjs';

function parseArgs() {
  return parseOutDirArgs('render-cone-study.mjs');
}

const sub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]];
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
const norm = (v) => {
  const l = Math.hypot(v[0], v[1], v[2]) || 1;
  return [v[0] / l, v[1] / l, v[2] / l];
};
const clamp = (x, lo, hi) => Math.max(lo, Math.min(hi, x));
const srgb = (c) => Math.round(clamp(Math.pow(clamp(c, 0, 1), 1 / 2.2), 0, 1) * 255);
const lin = (c) => Math.pow(clamp(c, 0, 1), 2.2);

function makeCamera(eye, target, fovDeg = 38, up = [0, 1, 0]) {
  const fwd = norm(sub(target, eye));
  const right = norm(cross(fwd, up));
  const camUp = cross(right, fwd);
  const focal = 1 / Math.tan((fovDeg * Math.PI) / 360);
  return { eye, fwd, right, camUp, focal };
}

function project(cam, p, w, h) {
  const rel = sub(p, cam.eye);
  const z = dot(rel, cam.fwd);
  if (z <= 0.05) return null;
  const x = dot(rel, cam.right);
  const y = dot(rel, cam.camUp);
  const halfH = h * 0.5;
  return {
    sx: w * 0.5 + (x / z) * cam.focal * halfH,
    sy: h * 0.5 - (y / z) * cam.focal * halfH,
    z,
    invZ: 1 / z,
  };
}

class Framebuffer {
  constructor(width, height, ssaa = 2) {
    this.w = width;
    this.h = height;
    this.ss = ssaa;
    this.sw = width * ssaa;
    this.sh = height * ssaa;
    this.rgb = new Float32Array(this.sw * this.sh * 3);
    this.depth = new Float32Array(this.sw * this.sh);
    this.depth.fill(1e9);
  }

  fillSkyAndGround(cam, showRoadMarkings = true, shadowPolys = [], mirrorMarkings = false) {
    const sw = this.sw, sh = this.sh;
    const halfH = sh * 0.5;
    const sunDir = norm([0.62, 0.72, 0.34]);
    const shoulderZ = mirrorMarkings ? -0.55 : 0.55;
    const centerZ = mirrorMarkings ? 2.85 : -2.85;
    for (let y = 0; y < sh; y++) {
      const ndcY = (halfH - (y + 0.5)) / (cam.focal * halfH);
      for (let x = 0; x < sw; x++) {
        const ndcX = (x + 0.5 - sw * 0.5) / (cam.focal * halfH);
        const dir = norm([
          cam.fwd[0] + cam.right[0] * ndcX + cam.camUp[0] * ndcY,
          cam.fwd[1] + cam.right[1] * ndcX + cam.camUp[1] * ndcY,
          cam.fwd[2] + cam.right[2] * ndcX + cam.camUp[2] * ndcY,
        ]);
        const idx = y * sw + x;
        if (dir[1] < -0.001) {
          const t = -cam.eye[1] / dir[1];
          if (t > 0.05 && t < 160) {
            const gx = cam.eye[0] + dir[0] * t;
            const gz = cam.eye[2] + dir[2] * t;
            // Clean neutral asphalt with subtle grid & optional lane markings
            const tile = (Math.floor(gx * 2) + Math.floor(gz * 2)) & 1;
            const macro = Math.sin(gx * 0.7) * Math.cos(gz * 0.7) * 0.008;
            let r = (tile ? 0.14 : 0.13) + macro;
            let g = (tile ? 0.145 : 0.135) + macro;
            let b = (tile ? 0.155 : 0.145) + macro;
            if (showRoadMarkings) {
              // Subtle white shoulder line and center dashed line for spatial reference
              if (Math.abs(gz - shoulderZ) < 0.055) {
                r = 0.62; g = 0.60; b = 0.54;
              } else if (Math.abs(gz - centerZ) < 0.055 && ((Math.floor(gx * 0.35) % 2) === 0)) {
                r = 0.64; g = 0.53; b = 0.25;
              }
            }
            // Faint world grid lines at 0.5m spacing on close-up ground plane
            const fx = Math.abs(gx - Math.round(gx * 2) / 2);
            const fz = Math.abs(gz - Math.round(gz * 2) / 2);
            if ((fx < 0.005 || fz < 0.005) && t < 12) {
              r *= 0.85; g *= 0.85; b *= 0.85;
            }
            // Ground contact ambient darkening & projected sun shadow
            let shFactor = 1.0;
            for (const shd of shadowPolys) {
              const dx = gx - shd.cx;
              const dz = gz - shd.cz;
              const d = Math.hypot(dx, dz);
              if (d < shd.aoRadius) {
                const f = d / shd.aoRadius;
                shFactor = Math.min(shFactor, 0.42 + 0.58 * (f * f));
              }
              // Simple directional capsule shadow along -sunDir projection
              const sx = -sunDir[0] / sunDir[1];
              const sz = -sunDir[2] / sunDir[1];
              const p0x = shd.x0, p0z = shd.z0;
              const p1x = shd.x1 + shd.h * sx, p1z = shd.z1 + shd.h * sz;
              const vx = p1x - p0x, vz = p1z - p0z;
              const vlen2 = vx * vx + vz * vz + 1e-6;
              const u = clamp(((gx - p0x) * vx + (gz - p0z) * vz) / vlen2, 0, 1);
              const px = p0x + vx * u, pz = p0z + vz * u;
              const dist = Math.hypot(gx - px, gz - pz);
              const rad = shd.r0 + (shd.r1 - shd.r0) * u;
              if (dist < rad) {
                shFactor = Math.min(shFactor, 0.50);
              }
            }
            r *= shFactor; g *= shFactor; b *= shFactor;
            // Subtle horizon fog for depth readability (never masks defects)
            const fog = clamp((t - 22) / 90, 0, 0.48);
            const hr = 0.52, hg = 0.62, hb = 0.72;
            this.rgb[idx * 3] = r + (hr - r) * fog;
            this.rgb[idx * 3 + 1] = g + (hg - g) * fog;
            this.rgb[idx * 3 + 2] = b + (hb - b) * fog;
            this.depth[idx] = t;
            continue;
          }
        }
        // Clean clear-day sky gradient
        const hT = clamp(dir[1] * 1.4, 0, 1);
        this.rgb[idx * 3] = 0.52 * (1 - hT) + 0.14 * hT;
        this.rgb[idx * 3 + 1] = 0.62 * (1 - hT) + 0.30 * hT;
        this.rgb[idx * 3 + 2] = 0.72 * (1 - hT) + 0.62 * hT;
      }
    }
  }

  shadeColor(n, baseRgb, eyeDir) {
    const sunDir = norm([0.62, 0.72, 0.34]);
    const rimDir = norm([-0.68, 0.38, -0.62]);
    const ndl = Math.max(0, dot(n, sunDir));
    const hemi = n[1] * 0.5 + 0.5;
    const rim = Math.max(0, dot(n, rimDir)) * (0.28 + 0.72 * Math.max(0, 1 - Math.abs(dot(n, eyeDir))));
    const lr = lin(baseRgb[0]), lg = lin(baseRgb[1]), lb = lin(baseRgb[2]);
    const keyR = 1.05 * ndl, keyG = 0.99 * ndl, keyB = 0.90 * ndl;
    const ambR = 0.24 + 0.16 * hemi, ambG = 0.25 + 0.19 * hemi, ambB = 0.24 + 0.28 * hemi;
    const rimW = 0.22 * rim;
    return [
      lr * (keyR + ambR + rimW),
      lg * (keyG + ambG + rimW * 0.98),
      lb * (keyB + ambB + rimW * 1.05),
    ];
  }

  drawTriangle(cam, pa, pb, pc, na, nb, nc, color) {
    // Backface cull relative to eye (using geometric normal)
    const e1 = sub(pb, pa), e2 = sub(pc, pa);
    const fn = cross(e1, e2);
    const toEye = sub(cam.eye, pa);
    if (dot(fn, toEye) <= 0) return;

    const a = project(cam, pa, this.sw, this.sh);
    const b = project(cam, pb, this.sw, this.sh);
    const c = project(cam, pc, this.sw, this.sh);
    if (!a || !b || !c) return;

    const area = (b.sx - a.sx) * (c.sy - a.sy) - (b.sy - a.sy) * (c.sx - a.sx);
    if (Math.abs(area) < 0.01) return;
    const invArea = 1 / area;

    const minX = Math.max(0, Math.floor(Math.min(a.sx, b.sx, c.sx)));
    const maxX = Math.min(this.sw - 1, Math.ceil(Math.max(a.sx, b.sx, c.sx)));
    const minY = Math.max(0, Math.floor(Math.min(a.sy, b.sy, c.sy)));
    const maxY = Math.min(this.sh - 1, Math.ceil(Math.max(a.sy, b.sy, c.sy)));

    const eyeDir = norm(toEye);
    // Flat-faceted low-poly shading using triangle average normal
    const nAvg = norm([na[0] + nb[0] + nc[0], na[1] + nb[1] + nc[1], na[2] + nb[2] + nc[2]]);
    const shaded = this.shadeColor(nAvg, color, eyeDir);

    for (let y = minY; y <= maxY; y++) {
      const py = y + 0.5;
      for (let x = minX; x <= maxX; x++) {
        const px = x + 0.5;
        const w0 = ((b.sx - px) * (c.sy - py) - (b.sy - py) * (c.sx - px)) * invArea;
        const w1 = ((c.sx - px) * (a.sy - py) - (c.sy - py) * (a.sx - px)) * invArea;
        const w2 = 1 - w0 - w1;
        if (w0 < -1e-4 || w1 < -1e-4 || w2 < -1e-4) continue;
        const invZ = w0 * a.invZ + w1 * b.invZ + w2 * c.invZ;
        const z = 1 / invZ;
        const idx = y * this.sw + x;
        if (z < this.depth[idx]) {
          this.depth[idx] = z;
          this.rgb[idx * 3] = shaded[0];
          this.rgb[idx * 3 + 1] = shaded[1];
          this.rgb[idx * 3 + 2] = shaded[2];
        }
      }
    }
  }

  drawContactMarker(cam, pt, radius = 0.042, color = [0.22, 0.96, 0.72]) {
    const segs = 12;
    for (let i = 0; i < segs; i++) {
      const a0 = (i * Math.PI * 2) / segs;
      const a1 = ((i + 1) * Math.PI * 2) / segs;
      const p0 = [pt[0] + Math.cos(a0) * radius, 0.004, pt[2] + Math.sin(a0) * radius];
      const p1 = [pt[0] + Math.cos(a1) * radius, 0.004, pt[2] + Math.sin(a1) * radius];
      const pc = [pt[0], 0.004, pt[2]];
      // Emit thin ring triangle visible above ground
      const q0 = [pt[0] + Math.cos(a0) * radius * 0.65, 0.004, pt[2] + Math.sin(a0) * radius * 0.65];
      const q1 = [pt[0] + Math.cos(a1) * radius * 0.65, 0.004, pt[2] + Math.sin(a1) * radius * 0.65];
      this.drawUnlitTri(cam, p0, q0, p1, color);
      this.drawUnlitTri(cam, p1, q0, q1, color);
    }
    // Small glowing center pip
    const r = radius * 0.35;
    this.drawUnlitTri(cam, [pt[0] - r, 0.006, pt[2] - r], [pt[0] + r, 0.006, pt[2] - r], [pt[0] + r, 0.006, pt[2] + r], [1, 1, 1]);
    this.drawUnlitTri(cam, [pt[0] - r, 0.006, pt[2] - r], [pt[0] + r, 0.006, pt[2] + r], [pt[0] - r, 0.006, pt[2] + r], [1, 1, 1]);
  }

  drawUnlitTri(cam, pa, pb, pc, color) {
    const a = project(cam, pa, this.sw, this.sh);
    const b = project(cam, pb, this.sw, this.sh);
    const c = project(cam, pc, this.sw, this.sh);
    if (!a || !b || !c) return;
    const area = (b.sx - a.sx) * (c.sy - a.sy) - (b.sy - a.sy) * (c.sx - a.sx);
    if (Math.abs(area) < 0.01) return;
    const invArea = 1 / area;
    const minX = Math.max(0, Math.floor(Math.min(a.sx, b.sx, c.sx)));
    const maxX = Math.min(this.sw - 1, Math.ceil(Math.max(a.sx, b.sx, c.sx)));
    const minY = Math.max(0, Math.floor(Math.min(a.sy, b.sy, c.sy)));
    const maxY = Math.min(this.sh - 1, Math.ceil(Math.max(a.sy, b.sy, c.sy)));
    for (let y = minY; y <= maxY; y++) {
      const py = y + 0.5;
      for (let x = minX; x <= maxX; x++) {
        const px = x + 0.5;
        const w0 = ((b.sx - px) * (c.sy - py) - (b.sy - py) * (c.sx - px)) * invArea;
        const w1 = ((c.sx - px) * (a.sy - py) - (c.sy - py) * (a.sx - px)) * invArea;
        const w2 = 1 - w0 - w1;
        if (w0 < -1e-4 || w1 < -1e-4 || w2 < -1e-4) continue;
        const invZ = w0 * a.invZ + w1 * b.invZ + w2 * c.invZ;
        const z = 1 / invZ;
        const idx = y * this.sw + x;
        if (z <= this.depth[idx] + 0.005) {
          this.depth[idx] = z;
          this.rgb[idx * 3] = lin(color[0]);
          this.rgb[idx * 3 + 1] = lin(color[1]);
          this.rgb[idx * 3 + 2] = lin(color[2]);
        }
      }
    }
  }

  toPPM() {
    const out = Buffer.alloc(this.w * this.h * 3);
    const inv = 1 / (this.ss * this.ss);
    for (let y = 0; y < this.h; y++) {
      for (let x = 0; x < this.w; x++) {
        let r = 0, g = 0, b = 0;
        for (let sy = 0; sy < this.ss; sy++) {
          for (let sx = 0; sx < this.ss; sx++) {
            const idx = ((y * this.ss + sy) * this.sw + (x * this.ss + sx)) * 3;
            r += this.rgb[idx];
            g += this.rgb[idx + 1];
            b += this.rgb[idx + 2];
          }
        }
        const oi = (y * this.w + x) * 3;
        out[oi] = srgb(r * inv);
        out[oi + 1] = srgb(g * inv);
        out[oi + 2] = srgb(b * inv);
      }
    }
    const header = Buffer.from(`P6\n${this.w} ${this.h}\n255\n`, 'ascii');
    return Buffer.concat([header, out]);
  }
}

function drawMesh(fb, cam, mesh, poseName, tx = 0, tz = 0, showContacts = false) {
  const { vertices, indices, poses } = mesh;
  const pose = poses[poseName];
  const nTris = indices.length / 3;
  for (let t = 0; t < nTris; t++) {
    const ia = indices[t * 3], ib = indices[t * 3 + 1], ic = indices[t * 3 + 2];
    const tp = (k) => {
      const p = rigidTransformPoint([vertices[k * 11], vertices[k * 11 + 1], vertices[k * 11 + 2]], pose.angle_rad, pose.pivot, pose.offset_y);
      return [p[0] + tx, p[1], p[2] + tz];
    };
    const tn = (k) => rigidTransformNormal([vertices[k * 11 + 3], vertices[k * 11 + 4], vertices[k * 11 + 5]], pose.angle_rad);
    const col = [vertices[ia * 11 + 6], vertices[ia * 11 + 7], vertices[ia * 11 + 8]];
    fb.drawTriangle(cam, tp(ia), tp(ib), tp(ic), tn(ia), tn(ib), tn(ic), col);
  }
  if (showContacts) {
    for (const c of pose.contacts) {
      fb.drawContactMarker(cam, [c[0] + tx, c[1], c[2] + tz], 0.036);
    }
  }
}

function shadowFor(tx, tz, pose) {
  if (pose.name === 'upright') {
    return { cx: tx, cz: tz, aoRadius: 0.42, x0: tx, z0: tz, x1: tx, z1: tz, h: 0.86, r0: 0.30, r1: 0.08 };
  }
  const top = rigidTransformPoint([0, 0.86, 0], pose.angle_rad, pose.pivot, pose.offset_y);
  const bot = rigidTransformPoint([0, 0.05, 0], pose.angle_rad, pose.pivot, pose.offset_y);
  return {
    cx: tx + (bot[0] + top[0]) * 0.5,
    cz: tz,
    aoRadius: 0.52,
    x0: tx + bot[0], z0: tz + bot[2],
    x1: tx + top[0], z1: tz + top[2],
    h: Math.max(0.15, top[1]),
    r0: 0.27, r1: 0.12,
  };
}

function renderShot(mesh, shot, w = 640, h = 420) {
  const fb = new Framebuffer(w, h, 2);
  const cam = makeCamera(shot.eye, shot.target, shot.fov);
  const shadows = shot.instances.map((inst) => shadowFor(inst.x, inst.z, mesh.poses[inst.pose]));
  fb.fillSkyAndGround(cam, shot.roadMarkings, shadows, !!shot.mirrorMarkings);
  for (const inst of shot.instances) {
    drawMesh(fb, cam, mesh, inst.pose, inst.x, inst.z, !!shot.showContacts);
  }
  return fb.toPPM();
}

async function main() {
  const { outDir } = parseArgs();
  const rawDir = join(outDir, 'raw');
  await mkdir(rawDir, { recursive: true });
  const data = JSON.parse(await readFile(join(outDir, 'cones_mesh.json'), 'utf8'));

  // Exact construction taper positions derived from runtime formula:
  // Right-hand (+X forward, first cone at origin): x=k*3.8, z=-k*0.28
  // Left-hand mirror:                              x=k*3.8, z=+k*0.28
  const row4RH = computeWorksConeArray({ leftHand: false });
  const row4LH = computeWorksConeArray({ leftHand: true });

  const shots = [
    {
      name: 'closeup_upright',
      title: '单体近景 · 直立',
      eye: [1.35, 0.88, 1.45],
      target: [0.0, 0.40, 0.0],
      fov: 38,
      roadMarkings: false,
      showContacts: false,
      instances: [{ x: 0, z: 0, pose: 'upright' }],
    },
    {
      name: 'closeup_tipping',
      title: '单体近景 · 倾倒中间姿态示意 (38°)',
      eye: [1.35, 0.88, 1.45],
      target: [0.16, 0.36, 0.0],
      fov: 38,
      roadMarkings: false,
      showContacts: true,
      instances: [{ x: 0, z: 0, pose: 'tipping' }],
    },
    {
      name: 'closeup_side_lying',
      title: '单体近景 · 侧躺姿态示意',
      eye: [1.35, 0.88, 1.45],
      target: [0.42, 0.22, 0.0],
      fov: 38,
      roadMarkings: false,
      showContacts: true,
      instances: [{ x: 0, z: 0, pose: 'side_lying' }],
    },
    {
      name: 'underside_contact',
      title: '底面与接地点特写 · 侧躺（绿环=地面接触点）',
      eye: [-0.95, 0.36, 0.88],
      target: [0.32, 0.24, 0.0],
      fov: 38,
      roadMarkings: false,
      showContacts: true,
      instances: [{ x: 0, z: 0, pose: 'side_lying' }],
    },
    {
      name: 'row_4cones_upright',
      title: '四件施工间距排列 · 右行 (+X前进, z=-i*0.28m)',
      eye: [-4.8, 2.35, 3.65],
      target: [5.4, 0.35, -0.45],
      fov: 38,
      roadMarkings: true,
      mirrorMarkings: false,
      showContacts: false,
      instances: row4RH.map((p) => ({ x: p.x, z: p.z, pose: 'upright' })),
    },
    {
      name: 'row_4cones_left_hand',
      title: '四件施工间距排列 · 左行镜像 (+X前进, z=+i*0.28m)',
      eye: [-4.8, 2.35, -3.65],
      target: [5.4, 0.35, 0.45],
      fov: 38,
      roadMarkings: true,
      mirrorMarkings: true,
      showContacts: false,
      instances: row4LH.map((p) => ({ x: p.x, z: p.z, pose: 'upright' })),
    },
    {
      name: 'row_4cones_pose_mix',
      title: '四件混合姿态示意 · 右行（直立 / 38°倾倒 / 侧躺）',
      eye: [-4.8, 2.35, 3.65],
      target: [5.4, 0.35, -0.45],
      fov: 38,
      roadMarkings: true,
      mirrorMarkings: false,
      showContacts: false,
      instances: [
        { x: row4RH[0].x, z: row4RH[0].z, pose: 'upright' },
        { x: row4RH[1].x, z: row4RH[1].z, pose: 'tipping' },
        { x: row4RH[2].x, z: row4RH[2].z, pose: 'side_lying' },
        { x: row4RH[3].x, z: row4RH[3].z, pose: 'upright' },
      ],
    },
    {
      name: 'rider_approach',
      title: '骑行视角 · 右行接近 (距首锥 13m, 眼高 1.45m)',
      eye: [-13.0, 1.45, -1.35],
      target: [4.2, 0.48, -0.45],
      fov: 44,
      roadMarkings: true,
      mirrorMarkings: false,
      showContacts: false,
      instances: row4RH.map((p) => ({ x: p.x, z: p.z, pose: 'upright' })),
    },
    {
      name: 'rider_passby',
      title: '骑行视角 · 右行掠过 (眼高 1.45m)',
      eye: [1.5, 1.45, -1.65],
      target: [8.8, 0.38, -0.25],
      fov: 46,
      roadMarkings: true,
      mirrorMarkings: false,
      showContacts: false,
      instances: [
        { x: row4RH[0].x, z: row4RH[0].z, pose: 'upright' },
        { x: row4RH[1].x, z: row4RH[1].z, pose: 'side_lying' },
        { x: row4RH[2].x, z: row4RH[2].z, pose: 'upright' },
        { x: row4RH[3].x, z: row4RH[3].z, pose: 'upright' },
      ],
    },
  ];

  const manifest = [];
  for (const shot of shots) {
    const ppmA = renderShot(data.original_a, shot, 640, 420);
    const ppmB = renderShot(data.candidate_b, shot, 640, 420);
    const fileA = `${shot.name}_A.ppm`;
    const fileB = `${shot.name}_B.ppm`;
    await writeFile(join(rawDir, fileA), ppmA);
    await writeFile(join(rawDir, fileB), ppmB);
    manifest.push({ name: shot.name, title: shot.title, fileA, fileB });
    console.log(`[RENDER] ${shot.name}`);
  }
  await writeFile(join(rawDir, 'manifest.json'), JSON.stringify(manifest, null, 2) + '\n', 'utf8');
}

main().catch((err) => {
  console.error(err);
  process.exit(1);
});
