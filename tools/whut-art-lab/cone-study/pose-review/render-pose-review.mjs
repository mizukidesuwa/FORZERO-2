// @ts-check
/**
 * Deterministic offline 2x SSAA software 3D rasterizer for ENV-2B-G1.
 * Reads the exact pose_sweep.json data emitted by generate-sweep.mjs and writes
 * raw PPM image sheets (labeled & converted to PNG via PIL in run_pose_review.py).
 *
 * Notice: Purely offline geometric visualization — NOT real game screenshots!
 */
import { readFileSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { pathToFileURL } from 'node:url';
import {
  add3,
  dot3,
  normalize3,
  scale3,
  sub3,
  transformNormal,
  transformPoint,
} from './pose-geometry.mjs';
import { ENGINEERING_PARAMS, loadConeModels } from './load-cones.mjs';
import { buildWorksConeMatrix, makeCamera, projectPoint } from './generate-sweep.mjs';
import { parseOutDirArgs } from '../cli-args.mjs';

function parseArgs() {
  return parseOutDirArgs('render-pose-review.mjs');
}

class FrameBuffer {
  constructor(width, height) {
    this.width = width;
    this.height = height;
    this.color = new Uint8Array(width * height * 3);
    this.depth = new Float32Array(width * height);
    this.clear(236, 240, 245);
  }
  clear(r, g, b) {
    for (let i = 0; i < this.width * this.height; i++) {
      this.color[i * 3] = r;
      this.color[i * 3 + 1] = g;
      this.color[i * 3 + 2] = b;
      this.depth[i] = Infinity;
    }
  }
  fillRect(x0, y0, x1, y1, r, g, b) {
    const lx0 = Math.max(0, Math.floor(x0));
    const ly0 = Math.max(0, Math.floor(y0));
    const lx1 = Math.min(this.width, Math.ceil(x1));
    const ly1 = Math.min(this.height, Math.ceil(y1));
    for (let y = ly0; y < ly1; y++) {
      for (let x = lx0; x < lx1; x++) {
        const i = (y * this.width + x) * 3;
        this.color[i] = r;
        this.color[i + 1] = g;
        this.color[i + 2] = b;
      }
    }
  }
  blitRectDepth(src, dx, dy) {
    for (let y = 0; y < src.height; y++) {
      const ty = dy + y;
      if (ty < 0 || ty >= this.height) continue;
      for (let x = 0; x < src.width; x++) {
        const tx = dx + x;
        if (tx < 0 || tx >= this.width) continue;
        const si = (y * src.width + x) * 3;
        const di = (ty * this.width + tx) * 3;
        this.color[di] = src.color[si];
        this.color[di + 1] = src.color[si + 1];
        this.color[di + 2] = src.color[si + 2];
      }
    }
  }
  setPixelBlend(x, y, r, g, b, a = 1) {
    const ix = Math.round(x);
    const iy = Math.round(y);
    if (ix < 0 || ix >= this.width || iy < 0 || iy >= this.height) return;
    const i = (iy * this.width + ix) * 3;
    if (a >= 0.999) {
      this.color[i] = r;
      this.color[i + 1] = g;
      this.color[i + 2] = b;
    } else {
      this.color[i] = Math.round(this.color[i] * (1 - a) + r * a);
      this.color[i + 1] = Math.round(this.color[i + 1] * (1 - a) + g * a);
      this.color[i + 2] = Math.round(this.color[i + 2] * (1 - a) + b * a);
    }
  }
  drawLine2D(x0, y0, x1, y1, r, g, b, thickness = 1, dashed = false) {
    const dx = x1 - x0;
    const dy = y1 - y0;
    const len = Math.hypot(dx, dy);
    if (len < 0.5) return;
    const steps = Math.ceil(len * 1.2);
    const half = Math.floor(thickness * 0.5);
    for (let s = 0; s <= steps; s++) {
      const dist = (s / steps) * len;
      if (dashed && Math.floor(dist / 6) % 2 === 1) continue;
      const px = x0 + (dx * s) / steps;
      const py = y0 + (dy * s) / steps;
      for (let oy = -half; oy <= half; oy++) {
        for (let ox = -half; ox <= half; ox++) {
          this.setPixelBlend(px + ox, py + oy, r, g, b, 1);
        }
      }
    }
  }
  drawCircle2D(cx, cy, rad, r, g, b, filled = true) {
    const ir = Math.ceil(rad);
    for (let oy = -ir; oy <= ir; oy++) {
      for (let ox = -ir; ox <= ir; ox++) {
        const d = Math.hypot(ox, oy);
        if (filled ? d <= rad : Math.abs(d - rad) <= 0.9) {
          this.setPixelBlend(cx + ox, cy + oy, r, g, b, 1);
        }
      }
    }
  }
  savePPM(filePath) {
    const header = Buffer.from(`P6\n${this.width} ${this.height}\n255\n`, 'ascii');
    writeFileSync(filePath, Buffer.concat([header, this.color]));
  }
}

function downsample2x(hi) {
  const w = hi.width >> 1;
  const h = hi.height >> 1;
  const out = new FrameBuffer(w, h);
  for (let y = 0; y < h; y++) {
    for (let x = 0; x < w; x++) {
      let r = 0, g = 0, b = 0;
      for (let sy = 0; sy < 2; sy++) {
        for (let sx = 0; sx < 2; sx++) {
          const i = ((y * 2 + sy) * hi.width + (x * 2 + sx)) * 3;
          r += hi.color[i];
          g += hi.color[i + 1];
          b += hi.color[i + 2];
        }
      }
      const di = (y * w + x) * 3;
      out.color[di] = r >> 2;
      out.color[di + 1] = g >> 2;
      out.color[di + 2] = b >> 2;
    }
  }
  return out;
}

function projectToFB(cam, fb, p) {
  const proj = projectPoint(cam, p, { width: fb.width, height: fb.height, near: 0.12 });
  if (!proj) return null;
  return { x: proj.x, y: proj.y, depth: proj.depth };
}

function drawTri3D(fb, cam, p0, p1, p2, col0, col1, col2, alpha = 1, bias = 0, forceBackface = false) {
  const s0 = projectToFB(cam, fb, p0);
  const s1 = projectToFB(cam, fb, p1);
  const s2 = projectToFB(cam, fb, p2);
  if (!s0 || !s1 || !s2) return;
  const area = (s1.x - s0.x) * (s2.y - s0.y) - (s2.x - s0.x) * (s1.y - s0.y);
  if (Math.abs(area) < 0.05) return;
  if (!forceBackface && area > 0) {
    // Note: screen Y is down, so CCW in 3D maps to negative signed area on screen
    // Still render double-sided only when requested; skip strict cull for flat planes
  }
  const minX = Math.max(0, Math.floor(Math.min(s0.x, s1.x, s2.x)));
  const maxX = Math.min(fb.width - 1, Math.ceil(Math.max(s0.x, s1.x, s2.x)));
  const minY = Math.max(0, Math.floor(Math.min(s0.y, s1.y, s2.y)));
  const maxY = Math.min(fb.height - 1, Math.ceil(Math.max(s0.y, s1.y, s2.y)));
  if (minX > maxX || minY > maxY) return;
  const invA = 1 / area;
  const z0 = 1 / s0.depth, z1 = 1 / s1.depth, z2 = 1 / s2.depth;

  for (let y = minY; y <= maxY; y++) {
    const py = y + 0.5;
    for (let x = minX; x <= maxX; x++) {
      const px = x + 0.5;
      const w0 = ((s1.x - px) * (s2.y - py) - (s2.x - px) * (s1.y - py)) * invA;
      const w1 = ((s2.x - px) * (s0.y - py) - (s0.x - px) * (s2.y - py)) * invA;
      const w2 = 1 - w0 - w1;
      if (w0 < -1e-4 || w1 < -1e-4 || w2 < -1e-4) continue;
      const invZ = w0 * z0 + w1 * z1 + w2 * z2;
      if (invZ <= 0) continue;
      const z = 1 / invZ + bias;
      const idx = y * fb.width + x;
      if (z >= fb.depth[idx]) continue;
      if (alpha >= 0.999) fb.depth[idx] = z;
      const b0 = w0 * z0 * z;
      const b1 = w1 * z1 * z;
      const b2 = w2 * z2 * z;
      const r = Math.min(255, Math.max(0, Math.round(b0 * col0[0] + b1 * col1[0] + b2 * col2[0])));
      const g = Math.min(255, Math.max(0, Math.round(b0 * col0[1] + b1 * col1[1] + b2 * col2[1])));
      const b = Math.min(255, Math.max(0, Math.round(b0 * col0[2] + b1 * col1[2] + b2 * col2[2])));
      const ci = idx * 3;
      if (alpha >= 0.999) {
        fb.color[ci] = r;
        fb.color[ci + 1] = g;
        fb.color[ci + 2] = b;
      } else {
        fb.color[ci] = Math.round(fb.color[ci] * (1 - alpha) + r * alpha);
        fb.color[ci + 1] = Math.round(fb.color[ci + 1] * (1 - alpha) + g * alpha);
        fb.color[ci + 2] = Math.round(fb.color[ci + 2] * (1 - alpha) + b * alpha);
      }
    }
  }
}

function drawLine3D(fb, cam, a, b, r, g, bl, thickness = 2, dashed = false) {
  const sa = projectToFB(cam, fb, a);
  const sb = projectToFB(cam, fb, b);
  if (!sa || !sb) return;
  fb.drawLine2D(sa.x, sa.y, sb.x, sb.y, r, g, bl, thickness, dashed);
}

const LIGHT_DIR = normalize3([0.45, 0.82, 0.35]);
const LIGHT2_DIR = normalize3([-0.55, 0.30, -0.78]);

function shadeVert(rgb, n) {
  const ndl = Math.max(0, dot3(n, LIGHT_DIR));
  const rim = Math.max(0, dot3(n, LIGHT2_DIR));
  const k = 0.44 + 0.50 * ndl + 0.14 * rim;
  return [rgb[0] * k * 255, rgb[1] * k * 255, rgb[2] * k * 255];
}

function drawMesh(fb, cam, mesh, mat, opts = {}) {
  const { tintBelowPlane = null, alpha = 1, wireframe = false, wireColor = [20, 175, 220], dashed = false, bias = 0 } = opts;
  const stride = mesh.stride ?? 11;
  const nTris = mesh.indices.length / 3;
  const v = mesh.vertices;
  const idx = mesh.indices;

  for (let t = 0; t < nTris; t++) {
    const ia = idx[t * 3] * stride;
    const ib = idx[t * 3 + 1] * stride;
    const ic = idx[t * 3 + 2] * stride;
    const p0 = transformPoint(mat, [v[ia], v[ia + 1], v[ia + 2]]);
    const p1 = transformPoint(mat, [v[ib], v[ib + 1], v[ib + 2]]);
    const p2 = transformPoint(mat, [v[ic], v[ic + 1], v[ic + 2]]);

    if (wireframe) {
      drawLine3D(fb, cam, p0, p1, wireColor[0], wireColor[1], wireColor[2], 1, dashed);
      drawLine3D(fb, cam, p1, p2, wireColor[0], wireColor[1], wireColor[2], 1, dashed);
      drawLine3D(fb, cam, p2, p0, wireColor[0], wireColor[1], wireColor[2], 1, dashed);
      continue;
    }

    const n0 = transformNormal(mat, [v[ia + 3], v[ia + 4], v[ia + 5]]);
    const n1 = transformNormal(mat, [v[ib + 3], v[ib + 4], v[ib + 5]]);
    const n2 = transformNormal(mat, [v[ic + 3], v[ic + 4], v[ic + 5]]);
    let c0 = shadeVert([v[ia + 6], v[ia + 7], v[ia + 8]], n0);
    let c1 = shadeVert([v[ib + 6], v[ib + 7], v[ib + 8]], n1);
    let c2 = shadeVert([v[ic + 6], v[ic + 7], v[ic + 8]], n2);

    if (tintBelowPlane) {
      const pn = tintBelowPlane.normal;
      const below = (dot3(p0, pn) < -0.002) || (dot3(p1, pn) < -0.002) || (dot3(p2, pn) < -0.002);
      if (below) {
        c0 = [c0[0] * 0.45 + 135, c0[1] * 0.25 + 10, c0[2] * 0.25 + 15];
        c1 = [c1[0] * 0.45 + 135, c1[1] * 0.25 + 10, c1[2] * 0.25 + 15];
        c2 = [c2[0] * 0.45 + 135, c2[1] * 0.25 + 10, c2[2] * 0.25 + 15];
      }
    }
    drawTri3D(fb, cam, p0, p1, p2, c0, c1, c2, alpha, bias, true);
  }
}

function drawGroundPlane(fb, cam, plane, halfSize = 1.6, step = 0.25, showSurface = true) {
  const gx = plane.longGrade;
  const gz = plane.crossGrade;
  const pt = (x, z) => [x, gx * x + gz * z, z];
  if (showSurface) {
    // Translucent ground sheet so underground penetration stays visibly tinted!
    const a = pt(-halfSize, -halfSize);
    const b = pt(halfSize, -halfSize);
    const c = pt(halfSize, halfSize);
    const d = pt(-halfSize, halfSize);
    drawTri3D(fb, cam, a, b, c, [156, 166, 178], [156, 166, 178], [156, 166, 178], 0.42, 0, true);
    drawTri3D(fb, cam, a, c, d, [156, 166, 178], [156, 166, 178], [156, 166, 178], 0.42, 0, true);
  }
  for (let v = -halfSize; v <= halfSize + 1e-4; v += step) {
    const isMajor = Math.abs(v) < 1e-4;
    const col = isMajor ? [70, 86, 108] : [118, 130, 146];
    drawLine3D(fb, cam, pt(v, -halfSize), pt(v, halfSize), col[0], col[1], col[2], isMajor ? 2 : 1);
    drawLine3D(fb, cam, pt(-halfSize, v), pt(halfSize, v), col[0], col[1], col[2], isMajor ? 2 : 1);
  }
}

function drawBoxWire(fb, cam, aabb, col, thick = 1, dashed = false) {
  const [x0, y0, z0] = aabb.min;
  const [x1, y1, z1] = aabb.max;
  const c = [
    [x0, y0, z0], [x1, y0, z0], [x1, y0, z1], [x0, y0, z1],
    [x0, y1, z0], [x1, y1, z0], [x1, y1, z1], [x0, y1, z1],
  ];
  const edges = [[0,1],[1,2],[2,3],[3,0],[4,5],[5,6],[6,7],[7,4],[0,4],[1,5],[2,6],[3,7]];
  for (const [i, j] of edges) drawLine3D(fb, cam, c[i], c[j], col[0], col[1], col[2], thick, dashed);
}

function clipPolyNear(pts, cam, nearD = 0.25) {
  const out = [];
  for (let i = 0; i < pts.length; i++) {
    const a = pts[i];
    const b = pts[(i + 1) % pts.length];
    const da = -dot3(sub3(a, cam.eye), cam.back);
    const db = -dot3(sub3(b, cam.eye), cam.back);
    const aIn = da >= nearD;
    const bIn = db >= nearD;
    if (aIn && bIn) {
      out.push(b);
    } else if (aIn && !bIn) {
      const t = (nearD - da) / (db - da);
      out.push(add3(a, scale3(sub3(b, a), t)));
    } else if (!aIn && bIn) {
      const t = (nearD - da) / (db - da);
      out.push(add3(a, scale3(sub3(b, a), t)));
      out.push(b);
    }
  }
  return out;
}

function drawQuadClipped(fb, cam, quad, col, alpha = 1) {
  const poly = clipPolyNear(quad, cam, 0.25);
  if (poly.length < 3) return;
  for (let i = 1; i + 1 < poly.length; i++) {
    drawTri3D(fb, cam, poly[0], poly[i], poly[i + 1], col, col, col, alpha, 0, true);
  }
}

function drawLine3DClipped(fb, cam, a, b, r, g, bl, thickness = 2, dashed = false) {
  const nearD = 0.25;
  const da = -dot3(sub3(a, cam.eye), cam.back);
  const db = -dot3(sub3(b, cam.eye), cam.back);
  if (da < nearD && db < nearD) return;
  let p0 = a, p1 = b;
  if (da < nearD) {
    const t = (nearD - da) / (db - da);
    p0 = add3(a, scale3(sub3(b, a), t));
  } else if (db < nearD) {
    const t = (nearD - da) / (db - da);
    p1 = add3(a, scale3(sub3(b, a), t));
  }
  drawLine3D(fb, cam, p0, p1, r, g, bl, thickness, dashed);
}

function drawRoadSlab(fb, cam, leftHand, roadW = 7.0) {
  const curbInset = ENGINEERING_PARAMS.works.curb_inset_m;
  const xMin = -42, xMax = 62, seg = 4.0;
  const curbZ = leftHand ? -curbInset : curbInset;
  const farZ = leftHand ? roadW - curbInset : -(roadW - curbInset);
  const zMin = Math.min(curbZ, farZ);
  const zMax = Math.max(curbZ, farZ);
  const swOuter = leftHand ? curbZ - 2.4 : curbZ + 2.4;
  const sw0 = Math.min(curbZ, swOuter), sw1 = Math.max(curbZ, swOuter);
  const edgeZ = leftHand ? curbZ + 0.15 : curbZ - 0.15;
  const midZ = (curbZ + farZ) * 0.5;
  const oppEdgeZ = leftHand ? farZ - 0.15 : farZ + 0.15;

  for (let x = xMin; x < xMax; x += seg) {
    const x1 = x + seg;
    // Asphalt segment (near-plane clipped so 1P & far 3P never lose ground!)
    drawQuadClipped(fb, cam, [[x, -0.005, zMin], [x1, -0.005, zMin], [x1, -0.005, zMax], [x, -0.005, zMax]], [72, 77, 85], 1);
    // Sidewalk segment
    drawQuadClipped(fb, cam, [[x, 0.06, sw0], [x1, 0.06, sw0], [x1, 0.06, sw1], [x, 0.06, sw1]], [178, 174, 165], 1);
    // White edge stripes (own & opposite curb)
    drawLine3DClipped(fb, cam, [x, 0.005, edgeZ], [x1, 0.005, edgeZ], 228, 228, 222, 3);
    drawLine3DClipped(fb, cam, [x, 0.005, oppEdgeZ], [x1, 0.005, oppEdgeZ], 210, 212, 206, 2);
  }
  // Center dashed line
  for (let x = xMin; x < xMax; x += 4.5) {
    drawLine3DClipped(fb, cam, [x, 0.004, midZ], [x + 2.1, 0.004, midZ], 232, 198, 68, 3);
  }
  // Subtle transverse spacing ticks aligned with 3.8 m works cones
  for (let x = -3.8; x <= 26.6; x += 3.8) {
    drawLine3DClipped(fb, cam, [x, 0.003, zMin], [x, 0.003, zMax], 92, 98, 108, 1);
  }
}

function renderSlopeSheet(outDir, sweepData, models) {
  // 3 rows x 4 cols, each cell shows A (left half) and B (right half) side-by-side!
  const cellW = 400, cellH = 300;
  const cols = 4, rows = 3;
  const padTop = 70, gap = 8;
  const canvasW = cols * cellW + (cols + 1) * gap;
  const canvasH = padTop + rows * cellH + (rows + 1) * gap;
  const sheet = new FrameBuffer(canvasW, canvasH);
  sheet.clear(244, 246, 250);

  const rowSpecs = [
    { planeId: 'flat', dir: 'edge', align: 'slope_aligned', eye: [0.32, 0.36, 2.35], target: [0.32, 0.24, 0] },
    { planeId: 'long_up_8', dir: 'edge', align: 'world_vertical', eye: [0.32, 0.42, 2.40], target: [0.32, 0.22, 0] },
    { planeId: 'cross_4', dir: 'corner', align: 'world_vertical', eye: [1.85, 0.85, 1.95], target: [0.22, 0.20, 0.16] },
  ];
  const poseKeys = ['upright', 'over_pivot', 'side_lying', 'inverted'];

  for (let r = 0; r < rows; r++) {
    const rs = rowSpecs[r];
    const plane = ENGINEERING_PARAMS.slopes.find((p) => p.id === rs.planeId);
    for (let c = 0; c < cols; c++) {
      const pk = poseKeys[c];
      const subW = (cellW - 4) >> 1;
      const dxBase = gap + c * (cellW + gap);
      const dyBase = padTop + gap + r * (cellH + gap);

      // One camera per A/B pair. Include both the raw and the supported pose,
      // with room for the caption bars and the projected pivot.
      const points = [];
      for (const key of ['original_a', 'candidate_b']) {
        const shot = sweepData.sweeps[key].find(s => s.plane_id === rs.planeId && s.direction === rs.dir && s.alignment === rs.align).critical_poses[pk];
        const {min, max} = shot.world_aabb_uncorrected;
        for (const x of [min[0], max[0]]) for (const y of [min[1], max[1]]) for (const z of [min[2], max[2]]) {
          points.push([x,y,z], add3([x,y,z], shot.recommended_support_offset.offset_vector_normal_world));
        }
        points.push(shot.pivot_world);
      }
      const center = [0,1,2].map(i => {
        const vals = points.map(pt => pt[i]);
        return (Math.min(...vals) + Math.max(...vals)) / 2;
      });
      const viewAxis = rs.dir === 'corner' ? [-1, 0.24, 1] : sub3(rs.eye, rs.target);
      const basis = makeCamera(viewAxis, [0,0,0], 0.68, subW, cellH);
      const distance = Math.max(...points.map(pt => {
        const v = sub3(pt, center);
        return dot3(v, basis.back) + Math.max(Math.abs(dot3(v, basis.right))/(0.89*basis.tanX),
          Math.abs(dot3(v, basis.up))/(0.70*basis.tanY));
      }));
      const eye = add3(center, scale3(basis.back, distance));
      const cam = makeCamera(eye, center, 0.68, subW * 2, cellH * 2);
      for (let m = 0; m < 2; m++) {
        const modelKey = m === 0 ? 'original_a' : 'candidate_b';
        const mesh = models[modelKey];
        const sw = sweepData.sweeps[modelKey].find((s) => s.plane_id === rs.planeId && s.direction === rs.dir && s.alignment === rs.align);
        const pose = sw.critical_poses[pk];

        const hi = new FrameBuffer(subW * 2, cellH * 2);
        hi.clear(228, 234, 242);

        // Draw cone FIRST then ground translucent overlay, OR draw back-to-front cleanly:
        // Solid cone with red tint below plane
        drawMesh(hi, cam, mesh, pose.pose_matrix, { tintBelowPlane: plane });
        // Dashed cyan wireframe of post-offset pose when residual > 2 mm (subtle 1px)
        if (Math.abs(pose.uncorrected.min_signed_dist_m) > 0.002) {
          drawMesh(hi, cam, mesh, pose.recommended_support_offset.post_offset_matrix, {
            wireframe: true,
            wireColor: [0, 148, 198],
            dashed: true,
          });
        }
        // Subtle geometric AABB envelope
        drawBoxWire(hi, cam, pose.world_aabb_uncorrected, [110, 122, 138], 1, true);
        // Translucent ground plane on top so clipping red region is clearly distinguishable
        drawGroundPlane(hi, cam, plane, 1.15, 0.25, true);
        // Pivot marker (green)
        const sp = projectToFB(cam, hi, pose.pivot_world);
        if (sp) hi.drawCircle2D(sp.x, sp.y, 9, 18, 168, 72, true);
        // Support points (amber)
        for (const sup of pose.uncorrected.support_points_world.slice(0, 6)) {
          const pp = projectToFB(cam, hi, sup);
          if (pp) hi.drawCircle2D(pp.x, pp.y, 6, 245, 168, 0, true);
        }

        const lo = downsample2x(hi);
        sheet.blitRectDepth(lo, dxBase + m * (subW + 4), dyBase);
      }
      // Subtle center divider between A and B
      sheet.fillRect(dxBase + subW, dyBase, dxBase + subW + 4, dyBase + cellH, 244, 246, 250);
    }
  }
  sheet.savePPM(join(outDir, 'slope_grounding_raw.ppm'));
}

function renderWorksKnockdownSheet(outDir, models) {
  const panelW = 800, panelH = 450;
  const padTop = 72, gap = 14;
  const canvasW = 2 * panelW + 3 * gap;
  const canvasH = padTop + 2 * panelH + 3 * gap;
  const sheet = new FrameBuffer(canvasW, canvasH);
  sheet.clear(244, 246, 250);

  const flatPlane = ENGINEERING_PARAMS.slopes[0];
  const panels = [
    { col: 0, row: 0, leftHand: false, modelKey: 'original_a' },
    { col: 1, row: 0, leftHand: false, modelKey: 'candidate_b' },
    { col: 0, row: 1, leftHand: true, modelKey: 'original_a' },
  ];

  for (const p of panels) {
    const mesh = models[p.modelKey];
    const arr = p.leftHand ? ENGINEERING_PARAMS.works.left_hand_array : ENGINEERING_PARAMS.works.right_hand_array;
    const tipYawRad = p.leftHand ? -Math.PI / 2 : Math.PI / 2;
    const riderLatSign = p.leftHand ? 1 : -1;
    const c3 = ENGINEERING_PARAMS.camera.third;
    const riderPos = [-4.2, 0, riderLatSign * 1.15];
    const eye = [riderPos[0] - c3.distance_m, c3.height_m, riderPos[2] + c3.shoulder_m];
    const target = [riderPos[0] + c3.look_ahead_m + 8.0 * 0.087, c3.look_height_m, riderPos[2]];

    const hi = new FrameBuffer(panelW * 2, panelH * 2);
    hi.clear(196, 214, 232);
    const cam = makeCamera(eye, target, c3.fov_rad, hi.width, hi.height);
    drawRoadSlab(hi, cam, p.leftHand, ENGINEERING_PARAMS.assumptions.schematic_road_width_m);

    for (let k = 0; k < 4; k++) {
      const mat = buildWorksConeMatrix(mesh, flatPlane, {
        x: arr[k].x,
        z: arr[k].z,
        knocked: k === 1,
        tipYawRad,
      });
      drawMesh(hi, cam, mesh, mat);
      // Show subtle 0.90 m configured height cap on k=0
      if (k === 0) {
        drawLine3D(hi, cam, [arr[k].x - 0.27, 0.90, arr[k].z], [arr[k].x + 0.27, 0.90, arr[k].z], 40, 220, 120, 3, true);
      }
    }
    const lo = downsample2x(hi);
    sheet.blitRectDepth(lo, gap + p.col * (panelW + gap), padTop + gap + p.row * (panelH + gap));
  }

  // Bottom-right panel background reserved for crisp PIL top-down clearance schematic
  sheet.fillRect(
    gap + panelW + gap,
    padTop + gap + panelH + gap,
    gap + 2 * panelW + gap,
    padTop + gap + 2 * panelH + gap,
    252, 253, 255,
  );
  sheet.savePPM(join(outDir, 'works_knockdown_raw.ppm'));
}

function renderDistanceObliqueSheet(outDir, models) {
  const cellW = 480, cellH = 270;
  const cols = 4, rows = 2;
  const padTop = 72, gap = 10;
  const canvasW = cols * cellW + (cols + 1) * gap;
  const canvasH = padTop + rows * cellH + (rows + 1) * gap;
  const sheet = new FrameBuffer(canvasW, canvasH);
  sheet.clear(244, 246, 250);

  const flatPlane = ENGINEERING_PARAMS.slopes[0];
  const arr = ENGINEERING_PARAMS.works.right_hand_array;
  const tipYawRad = Math.PI / 2; // RH roadward (-Z)
  const views = [
    { mode: '3p', dist: 6.0, yawDeg: 0 },
    { mode: '3p', dist: 14.0, yawDeg: 0 },
    { mode: '3p', dist: 28.0, yawDeg: 0 },
    { mode: '1p', dist: 10.0, yawDeg: 15.0 },
  ];

  for (let r = 0; r < rows; r++) {
    const modelKey = r === 0 ? 'original_a' : 'candidate_b';
    const mesh = models[modelKey];
    for (let c = 0; c < cols; c++) {
      const v = views[c];
      const yawRad = (v.yawDeg * Math.PI) / 180;
      const k1 = arr[1];
      const riderX = k1.x - Math.cos(yawRad) * v.dist;
      const riderZ = k1.z - Math.sin(yawRad) * v.dist + (v.yawDeg === 0 ? -1.15 : 0);
      const heading = v.yawDeg === 0 ? 0 : yawRad;
      const f = [Math.cos(heading), 0, Math.sin(heading)];
      const s = [-f[2], 0, f[0]];
      let cam;
      const hi = new FrameBuffer(cellW * 2, cellH * 2);
      hi.clear(196, 214, 232);
      if (v.mode === '3p') {
        const c3 = ENGINEERING_PARAMS.camera.third;
        const eye = add3([riderX, 0, riderZ], add3(scale3(f, -c3.distance_m), add3(scale3(s, c3.shoulder_m), [0, c3.height_m, 0])));
        const target = add3([riderX, 0, riderZ], add3(scale3(f, c3.look_ahead_m + 8.0 * 0.087), [0, c3.look_height_m, 0]));
        cam = makeCamera(eye, target, c3.fov_rad, hi.width, hi.height);
      } else {
        const c1 = ENGINEERING_PARAMS.camera.first;
        const eye = add3([riderX, 0, riderZ], add3(scale3(f, c1.forward_m), [0, c1.eye_h_bike_m, 0]));
        const gazeY = Math.tan((-c1.gaze_down_deg * Math.PI) / 180) * c1.look_m;
        const target = add3(eye, add3(scale3(f, c1.look_m), [0, gazeY, 0]));
        cam = makeCamera(eye, target, c1.fov_rad, hi.width, hi.height);
      }

      drawRoadSlab(hi, cam, false, ENGINEERING_PARAMS.assumptions.schematic_road_width_m);
      for (let k = 0; k < 4; k++) {
        const mat = buildWorksConeMatrix(mesh, flatPlane, {
          x: arr[k].x,
          z: arr[k].z,
          knocked: k === 1,
          tipYawRad,
        });
        drawMesh(hi, cam, mesh, mat);
        if (c === 0 && k === 0) {
          drawLine3D(hi, cam, [arr[k].x - 0.27, 0.90, arr[k].z], [arr[k].x + 0.27, 0.90, arr[k].z], 40, 220, 120, 3, true);
        }
      }
      const lo = downsample2x(hi);
      sheet.blitRectDepth(lo, gap + c * (cellW + gap), padTop + gap + r * (cellH + gap));
    }
  }
  sheet.savePPM(join(outDir, 'rider_distance_raw.ppm'));
}

async function main() {
  const { outDir } = parseArgs();
  const sweepData = JSON.parse(readFileSync(join(outDir, 'pose_sweep.json'), 'utf8'));
  const models = loadConeModels();
  renderSlopeSheet(outDir, sweepData, models);
  renderWorksKnockdownSheet(outDir, models);
  renderDistanceObliqueSheet(outDir, models);
  console.log('[RENDER] Saved 3 raw PPM sheets to', outDir);
}

if (process.argv[1] && import.meta.url === pathToFileURL(resolve(process.argv[1])).href) {
  main().catch((err) => {
    console.error(err);
    process.exit(1);
  });
}
