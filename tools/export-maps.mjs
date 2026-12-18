// @ts-check
import assert from 'node:assert/strict';
import { mkdir, readFile, writeFile } from 'node:fs/promises';
import { join, resolve } from 'node:path';

import '../../FORZERO-6/src/world/bundled-maps.js';
import { ROAD_Y, clamp, lerpPoint, mix } from '../../FORZERO-6/src/core/math.js';
import { setActiveCampus } from '../../FORZERO-6/src/core/state.js';
import { mapColliderMargin } from '../../FORZERO-6/src/data/map-authoring.js';
import { flyoverClearance } from '../../FORZERO-6/src/data/traffic.js';
import { rainPuddleSites } from '../../FORZERO-6/src/world/environment.js';
import { buildRidingScene } from '../../FORZERO-6/src/world/scene-builder.js';
import {
  campusFootprint, courseFrame, foliage, indexStreets, lampSites, masonry, pavement,
  road, scenery, street, streetCell, streetGapSquared, terrain, treeSites, urban, water,
} from '../../FORZERO-6/src/world/geometry.js';
import { getCampusProvider } from '../../FORZERO-6/src/world/registry.js';
import { createMapPackageScene } from '../../FORZERO-6/src/world/map-package-scene.js';
import { validateMapPackage } from '../../FORZERO-6/src/world/map-package-format.js';
import { ridgelines } from '../../FORZERO-6/src/render/ridgelines.js';
import { FRONT, makeRider, REAR, TYRE_RADIUS } from '../../FORZERO-6/src/ride/models.js';
import { mapDefinition } from '../../FORZERO-6/src/data/maps.js';

import * as bData from '../../FORZERO-6/src/data/bloomsbury.js';
import { terrainGrid as bTerrainGrid } from '../../FORZERO-6/src/data/bloomsbury-altitude.js';
import { quadObstacles } from '../../FORZERO-6/src/data/bloomsbury-wilkins.js';
import { stations as bStations } from '../../FORZERO-6/src/data/bloomsbury-stations.js';
import { localFrame } from '../../FORZERO-6/src/world/assets/local-model.js';
import { makeLayout as makeBloomsburyLayout } from '../../FORZERO-6/src/world/maps/bloomsbury-layout.js';
import { elevation as bElevation } from '../../FORZERO-6/src/world/maps/bloomsbury-terrain.js';

import * as yData from '../../FORZERO-6/src/data/yuehai.js';
import { cityObstacles } from '../../FORZERO-6/src/data/yuehai-city.js';
import { campusFixtures as yCampusFixtures } from '../../FORZERO-6/src/world/maps/yuehai-gates.js';
import { makeLayout as makeYuehaiLayout } from '../../FORZERO-6/src/world/maps/yuehai-layout.js';
import { elevation as yElevation, terrainGrid as yTerrainGrid } from '../../FORZERO-6/src/world/maps/yuehai-terrain.js';

const REPO_ROOT = resolve(import.meta.dirname, '..');
const FORZERO6_ROOT = resolve(REPO_ROOT, '../FORZERO-6');

const FLAG_BACK_CULL = 1 << 0;
const FZWQ_FLAG_DEFAULT_PAVED = 1 << 0;
const DECK_FLAG_IS_START = 1 << 0;
const DECK_FLAG_IS_END = 1 << 1;
const DECK_FLAG_FORK_START = 1 << 2;

// Standard IEEE 802.3 CRC32 (0xEDB88320)
const CRC32_TABLE = (() => {
  const t = new Uint32Array(256);
  for (let i = 0; i < 256; i++) {
    let c = i;
    for (let k = 0; k < 8; k++) c = (c & 1) ? (0xedb88320 ^ (c >>> 1)) : (c >>> 1);
    t[i] = c >>> 0;
  }
  return t;
})();

function crc32Update(crc, buf, start = 0, len = buf.byteLength - start) {
  let c = crc >>> 0;
  const end = start + len;
  for (let i = start; i < end; i++) c = (CRC32_TABLE[(c ^ buf[i]) & 0xff] ^ (c >>> 8)) >>> 0;
  return c >>> 0;
}

function crc32Bytes(buf, start = 0, len = buf.byteLength - start) {
  return (crc32Update(0xffffffff, buf, start, len) ^ 0xffffffff) >>> 0;
}

function surfaceCode(name) {
  if (name === 'dirt') return 1;
  if (name === 'gravel') return 2;
  if (name === 'grass') return 3;
  return 0; // paved
}

function ringBounds(pts) {
  let x0 = Infinity, x1 = -Infinity, z0 = Infinity, z1 = -Infinity;
  for (const [x, z] of pts) {
    if (x < x0) x0 = x;
    if (x > x1) x1 = x;
    if (z < z0) z0 = z;
    if (z > z1) z1 = z;
  }
  return { x0, x1, z0, z1, pts };
}

function auditWinding(name, vArr, vCount, iArr, iCount) {
  const triCount = Math.floor(iCount / 3);
  let ccw = 0, cw = 0, deg = 0;
  for (let t = 0; t < triCount; t++) {
    const i0 = iArr[t * 3] * 11;
    const i1 = iArr[t * 3 + 1] * 11;
    const i2 = iArr[t * 3 + 2] * 11;
    const ax = vArr[i1] - vArr[i0], ay = vArr[i1 + 1] - vArr[i0 + 1], az = vArr[i1 + 2] - vArr[i0 + 2];
    const bx = vArr[i2] - vArr[i0], by = vArr[i2 + 1] - vArr[i0 + 1], bz = vArr[i2 + 2] - vArr[i0 + 2];
    const cx = ay * bz - az * by, cy = az * bx - ax * bz, cz = ax * by - ay * bx;
    const nx = vArr[i0 + 3] + vArr[i1 + 3] + vArr[i2 + 3];
    const ny = vArr[i0 + 4] + vArr[i1 + 4] + vArr[i2 + 4];
    const nz = vArr[i0 + 5] + vArr[i1 + 5] + vArr[i2 + 5];
    const d = cx * nx + cy * ny + cz * nz;
    if (Math.abs(d) < 1e-10) deg++;
    else if (d > 0) ccw++;
    else cw++;
  }
  const forceNoCull = (name === 'foliage' || name === 'bike_wheel');
  const backCull = !forceNoCull && cw === 0 && vCount > 0 && triCount > 0;
  return { ccw, cw, deg, backCull };
}

function encodeFzmsV3({ mapId, mapRevision, bounds, entries, rig, lamps }) {
  const HEADER_SIZE = 140;
  const ENTRY_SIZE = 64;
  const LAMP_TABLE_OFFSET = HEADER_SIZE + entries.length * ENTRY_SIZE;
  const LAMP_TABLE_BYTES = lamps.length * 12;
  let dataOffset = LAMP_TABLE_OFFSET + LAMP_TABLE_BYTES;

  const packed = entries.map(item => {
    const vArr = item.shape.vertices;
    const iArr = item.shape.indices;
    const vCount = item.shape.vertexCount ?? Math.floor(vArr.length / 11);
    const iCount = item.shape.indexCount ?? iArr.length;
    assert.ok(vCount > 0 && iCount > 0, `Empty submesh: ${item.name}`);

    const f32 = vArr instanceof Float32Array
      ? vArr.subarray(0, vCount * 11)
      : Float32Array.from(vArr.slice(0, vCount * 11));
    const u32 = iArr instanceof Uint32Array
      ? iArr.subarray(0, iCount)
      : Uint32Array.from(iArr.slice(0, iCount));

    const winding = auditWinding(item.name, f32, vCount, u32, iCount);
    const flags = winding.backCull ? FLAG_BACK_CULL : 0;

    const vOff = dataOffset;
    dataOffset += f32.byteLength;
    const iOff = dataOffset;
    dataOffset += u32.byteLength;
    return { ...item, vCount, iCount, vOff, iOff, f32, u32, flags, winding };
  });

  const buf = Buffer.alloc(dataOffset);
  buf.write('FZMS', 0, 'ascii');
  buf.writeUInt32LE(3, 4);
  buf.writeUInt32LE(packed.length, 8);
  let hOff = 12;
  for (const v of [REAR[0], REAR[1], REAR[2], FRONT[0], FRONT[1], FRONT[2], rig.pivot[0], rig.pivot[1], rig.pivot[2], TYRE_RADIUS]) {
    buf.writeFloatLE(v, hOff);
    hOff += 4;
  }
  buf.writeUInt32LE(lamps.length, 52);
  buf.write(mapId.slice(0, 31), 56, 'ascii');
  buf.write(mapRevision.slice(0, 31), 88, 'ascii');
  buf.writeFloatLE(bounds.minX, 120);
  buf.writeFloatLE(bounds.maxX, 124);
  buf.writeFloatLE(bounds.minZ, 128);
  buf.writeFloatLE(bounds.maxZ, 132);

  packed.forEach((m, idx) => {
    const base = HEADER_SIZE + idx * ENTRY_SIZE;
    buf.write(m.name.slice(0, 31), base, 'ascii');
    buf.writeUInt32LE(m.materialId, base + 32);
    buf.writeUInt32LE(m.vCount, base + 36);
    buf.writeUInt32LE(m.iCount, base + 40);
    buf.writeUInt32LE(m.flags, base + 44);
    buf.writeBigUInt64LE(BigInt(m.vOff), base + 48);
    buf.writeBigUInt64LE(BigInt(m.iOff), base + 56);

    Buffer.from(m.f32.buffer, m.f32.byteOffset, m.f32.byteLength).copy(buf, m.vOff);
    Buffer.from(m.u32.buffer, m.u32.byteOffset, m.u32.byteLength).copy(buf, m.iOff);
  });

  for (let i = 0; i < lamps.length; i++) {
    const lOff = LAMP_TABLE_OFFSET + i * 12;
    buf.writeFloatLE(lamps[i][0], lOff);
    buf.writeFloatLE(lamps[i][1], lOff + 4);
    buf.writeFloatLE(lamps[i][2], lOff + 8);
  }

  // CRC32 over header [0..135] + payload [140..EOF]
  let crc = crc32Update(0xffffffff, buf, 0, 136);
  crc = (crc32Update(crc, buf, 140, buf.byteLength - 140) ^ 0xffffffff) >>> 0;
  buf.writeUInt32LE(crc, 136);

  return { buf, packed, crc };
}

class BinWriter {
  constructor() {
    this.chunks = [];
    this.bytes = 0;
  }
  pushBuf(b) {
    this.chunks.push(b);
    this.bytes += b.byteLength;
  }
  u8(v) { const b = Buffer.alloc(1); b.writeUInt8(v, 0); this.pushBuf(b); }
  u16(v) { const b = Buffer.alloc(2); b.writeUInt16LE(v, 0); this.pushBuf(b); }
  u32(v) { const b = Buffer.alloc(4); b.writeUInt32LE(v >>> 0, 0); this.pushBuf(b); }
  i32(v) { const b = Buffer.alloc(4); b.writeInt32LE(v | 0, 0); this.pushBuf(b); }
  f64(v) { const b = Buffer.alloc(8); b.writeDoubleLE(v, 0); this.pushBuf(b); }
  fixedStr(s, len) {
    const b = Buffer.alloc(len);
    const enc = Buffer.from(String(s ?? ''), 'utf8');
    enc.subarray(0, Math.min(enc.length, len - 1)).copy(b, 0);
    this.pushBuf(b);
  }
  pad(n) { this.pushBuf(Buffer.alloc(n)); }
  finish() { return Buffer.concat(this.chunks, this.bytes); }
}

function encodeFzwqV1(w) {
  const out = new BinWriter();
  out.pushBuf(Buffer.from('FZWQ', 'ascii'));
  out.u32(1);
  out.u32(0); // CRC placeholder at offset 8
  out.fixedStr(w.id, 32);
  out.fixedStr(w.mapRevision, 32);
  out.f64(w.mapColliderMargin);
  out.f64(w.bounds.minX);
  out.f64(w.bounds.maxX);
  out.f64(w.bounds.minZ);
  out.f64(w.bounds.maxZ);
  out.u32(w.terrainInterp); // 0=bilinear, 1=nw_se_diag
  out.f64(w.terrainWest);
  out.f64(w.terrainNorth);
  out.f64(w.terrainDx);
  out.f64(w.terrainDz);
  out.u32(w.terrainCols);
  out.u32(w.terrainRows);
  out.u32(w.flags ?? 0);

  // 1. Spawns
  out.u32(w.spawns.length);
  for (const sp of w.spawns) {
    out.fixedStr(sp.id, 32);
    out.fixedStr(sp.name, 64);
    out.f64(sp.x);
    out.f64(sp.z);
    out.f64(sp.heading);
  }

  // 2. Terrain heights
  out.u32(w.heights.length);
  const hb = Buffer.alloc(w.heights.length * 8);
  for (let i = 0; i < w.heights.length; i++) hb.writeDoubleLE(w.heights[i], i * 8);
  out.pushBuf(hb);

  // 3. Roads
  out.u32(w.roads.length);
  for (const rd of w.roads) {
    out.u8(rd.mode); // 0=catmull_rom, 1=polyline
    out.u8(surfaceCode(rd.surface));
    out.u16(0);
    out.f64(rd.halfWidth);
    out.u32(rd.points.length);
    const pb = Buffer.alloc(rd.points.length * 16);
    for (let i = 0; i < rd.points.length; i++) {
      pb.writeDoubleLE(rd.points[i][0], i * 16);
      pb.writeDoubleLE(rd.points[i][1], i * 16 + 8);
    }
    out.pushBuf(pb);
  }

  const writeRings = rings => {
    out.u32(rings.length);
    for (const pr of rings) {
      out.f64(pr.x0);
      out.f64(pr.x1);
      out.f64(pr.z0);
      out.f64(pr.z1);
      out.u32(pr.pts.length);
      const pb = Buffer.alloc(pr.pts.length * 16);
      for (let i = 0; i < pr.pts.length; i++) {
        pb.writeDoubleLE(pr.pts[i][0], i * 16);
        pb.writeDoubleLE(pr.pts[i][1], i * 16 + 8);
      }
      out.pushBuf(pb);
    }
  };

  // 4. Water boxes
  out.u32(w.waterBoxes.length);
  for (const b of w.waterBoxes) {
    out.f64(b.minX); out.f64(b.maxX); out.f64(b.minZ); out.f64(b.maxZ); out.f64(b.level);
  }

  // 5. Water polys + islands
  writeRings(w.waterPolys);
  writeRings(w.waterIslands);

  // 6. Grass polys
  writeRings(w.grassPolys);

  // 7. Paved triangles
  out.u32(w.pavedTris.length);
  if (w.pavedTris.length > 0) {
    const tb = Buffer.alloc(w.pavedTris.length * 48);
    for (let i = 0; i < w.pavedTris.length; i++) {
      const t = w.pavedTris[i];
      const o = i * 48;
      tb.writeDoubleLE(t[0], o); tb.writeDoubleLE(t[1], o + 8);
      tb.writeDoubleLE(t[2], o + 16); tb.writeDoubleLE(t[3], o + 24);
      tb.writeDoubleLE(t[4], o + 32); tb.writeDoubleLE(t[5], o + 40);
    }
    out.pushBuf(tb);
  }

  // 8. Cliffs
  out.u32(w.cliffs.length);
  for (const cl of w.cliffs) {
    out.f64(cl.minX); out.f64(cl.maxX); out.f64(cl.minZ); out.f64(cl.maxZ); out.f64(0);
  }

  // 9. HK Bridges
  out.u32(w.bridges.length);
  for (const br of w.bridges) {
    out.f64(br.x); out.f64(br.z); out.f64(br.yaw);
    out.f64(br.half); out.f64(br.w); out.f64(br.run); out.f64(br.top);
    out.f64(br.feet[0]); out.f64(br.feet[1]);
  }

  // 10. Flyover deck segments
  out.u32(w.flyoverDecks.length);
  for (const seg of w.flyoverDecks) {
    out.f64(seg.ax); out.f64(seg.az); out.f64(seg.bx); out.f64(seg.bz);
    out.f64(seg.ratio); out.f64(seg.halfWidth);
    out.f64(seg.y0); out.f64(seg.y1);
    out.f64(seg.leftSlope0); out.f64(seg.leftSlope1);
    out.f64(seg.rightSlope0); out.f64(seg.rightSlope1);
    out.f64(seg.fx0); out.f64(seg.fz0);
    out.f64(seg.fx1); out.f64(seg.fz1);
    out.u8(seg.flags);
    out.pad(7);
  }

  // 11. Footprints
  out.u32(w.footprints.length);
  for (const fp of w.footprints) {
    out.f64(fp.x); out.f64(fp.z); out.f64(fp.w); out.f64(fp.depth);
    out.f64(fp.yaw ?? 0); out.f64(fp.low ?? -Infinity); out.f64(fp.height ?? Infinity);
    out.f64(fp.c ?? 1); out.f64(fp.s ?? 0);
    out.i32(fp.bridgeIndex ?? -1);
    out.i32(0);
  }

  // 12. Polygon building lots
  out.u32(w.polyLots.length);
  for (const lot of w.polyLots) {
    out.f64(lot.x); out.f64(lot.z); out.f64(lot.w); out.f64(lot.depth);
    out.f64(lot.low); out.f64(lot.roof);
    out.u32(lot.rings.length);
    for (const ring of lot.rings) {
      out.u32(ring.length);
      const pb = Buffer.alloc(ring.length * 16);
      for (let i = 0; i < ring.length; i++) {
        pb.writeDoubleLE(ring[i][0], i * 16);
        pb.writeDoubleLE(ring[i][1], i * 16 + 8);
      }
      out.pushBuf(pb);
    }
  }

  // 13. Tree trunks
  out.u32(w.trees.length);
  if (w.trees.length > 0) {
    const trb = Buffer.alloc(w.trees.length * 24);
    for (let i = 0; i < w.trees.length; i++) {
      const t = w.trees[i];
      trb.writeDoubleLE(t.x, i * 24);
      trb.writeDoubleLE(t.z, i * 24 + 8);
      trb.writeDoubleLE(t.r, i * 24 + 16);
    }
    out.pushBuf(trb);
  }

  // 14. Puddles
  out.u32(w.puddles.length);
  for (const p of w.puddles) {
    out.f64(p.x); out.f64(p.z); out.f64(p.r2);
  }

  const buf = out.finish();
  const crc = crc32Bytes(buf, 12, buf.byteLength - 12);
  buf.writeUInt32LE(crc, 8);
  return { buf, crc };
}

function collectSceneSubmeshes(mapId, rig) {
  const ridgeShape = ridgelines(mapId, true);
  const candidates = [
    { name: 'terrain', materialId: 1, shape: terrain },
    { name: 'road', materialId: 2, shape: road },
    { name: 'pavement', materialId: 2, shape: pavement },
    { name: 'masonry', materialId: 0, shape: masonry },
    { name: 'scenery', materialId: 0, shape: scenery },
    { name: 'urban', materialId: 0, shape: urban },
    { name: 'foliage', materialId: 3, shape: foliage },
    { name: 'water', materialId: 4, shape: water },
    ...(ridgeShape ? [{ name: 'ridgelines', materialId: 7, shape: ridgeShape }] : []),
    { name: 'bike_frame', materialId: 5, shape: rig.frame },
    { name: 'bike_wheel', materialId: 5, shape: rig.wheels },
    { name: 'bike_steering', materialId: 5, shape: rig.steering },
    { name: 'bike_fork_lower', materialId: 5, shape: rig.forkLower },
    { name: 'bike_body', materialId: 5, shape: rig.body },
  ];
  return candidates.filter(c => {
    const ic = c.shape.indexCount ?? c.shape.indices?.length ?? 0;
    const vc = c.shape.vertexCount ?? Math.floor((c.shape.vertices?.length ?? 0) / 11);
    return ic > 0 && vc > 0;
  });
}

function buildYuehaiCrossingsData(layout) {
  const kerb = 0.20, slab = 0.32, railHeight = 1.18;
  const point = (frame, v, y) => [
    frame.p[0] + frame.side[0] * v,
    frame.p[1] + y + (v < 0 ? frame.leftSlope : frame.rightSlope) * v,
    frame.p[2] + frame.side[2] * v,
  ];
  const insidePaths = paths => {
    const grid = indexStreets(paths);
    return (x, z) => grid.get(streetCell(x, z))?.some(s => streetGapSquared(s, x, z) < (s.path.width - kerb / 2) ** 2) ?? false;
  };
  const occupied = (x, z, m) => layout.paved(x, z, m + 1.5) || Boolean(layout.buildingAt(x, z, m));
  // Match yuehai-layout.js line 70: occupied checks paved || lotAt (approx buildingAt with y = elevation)
  const flyoverDecks = [];
  const bridgeFootprints = [];

  const emitCrossing = (spec, fork) => {
    const { from, via = [], to, width, clearance, piers, riseEnd = 0.25 } = spec;
    const half = width / 2, edge = half - kerb / 2;
    const ramp = fork?.ramp;
    const path = ramp?.path ?? street([from, ...via, to], half);
    const start = yElevation(from[0], from[1]) + ROAD_Y;
    const end = yElevation(to[0], to[1]) + ROAD_Y;
    let high = -Infinity;
    for (const { p, distance } of path.rows) {
      if (distance >= path.length * 0.25 && distance <= path.length * 0.8) {
        high = Math.max(high, yElevation(p[0], p[2]));
      }
    }
    const top = high + ROAD_Y + clearance + slab;
    const flat = (ramp?.flat ?? 0) / path.length;
    const profile = !ramp ? [
      [0, start], [0.02, mix(start, top, 0.04)],
      [riseEnd - 0.02, mix(start, top, 0.96)], [riseEnd, top],
      [0.8, top], [0.816, mix(end, top, 0.96)], [0.984, mix(end, top, 0.04)], [1, end],
    ] : [
      [0, ramp.level], [flat, ramp.level],
      [flat + 0.52 * (1 - flat), mix(ramp.level, end, ramp.drop)],
      [0.976, mix(ramp.level, end, 0.976)], [1, end],
    ];
    const section = t => {
      const frame = courseFrame(path, t * path.length);
      for (let i = 1; i < profile.length; i++) {
        const [b, h1] = profile[i];
        if (t > b) continue;
        const [a, h0] = profile[i - 1];
        frame.p[1] = mix(h0, h1, (t - a) / (b - a));
        break;
      }
      const blend = 1 - Math.min(ramp ? 1 : t, 1 - t) * path.length / 7;
      const slope = offset => {
        if (blend <= 0) return 0;
        const x = frame.p[0] + frame.side[0] * offset;
        const z = frame.p[2] + frame.side[2] * offset;
        return (yElevation(x, z) - yElevation(frame.p[0], frame.p[2])) * blend / offset;
      };
      const tyre = half - 0.55;
      return { ...frame, leftSlope: slope(-tyre), rightSlope: slope(tyre) };
    };
    const rows = [section(0)];
    for (let i = 1; i < profile.length; i++) {
      const a = profile[i - 1][0], b = profile[i][0];
      const count = Math.ceil((b - a) * path.length / 2.8);
      for (let j = 1; j <= count; j++) rows.push(section(mix(a, b, j / count)));
    }
    if (fork) {
      const trimmed = [rows[0]];
      for (let i = 1; i < rows.length; i++) {
        const left = rows[i - 1], right = rows[i];
        const splits = [];
        for (const side of [-edge, edge]) {
          const [a, , b] = point(left, side, 0), [c, , d] = point(right, side, 0);
          const startOpen = fork.open(a, b);
          if (startOpen === fork.open(c, d)) continue;
          let lo = 0, hi = 1;
          for (let k = 0; k < 10; k++) {
            const mid = (lo + hi) * 0.5;
            if (fork.open(mix(a, c, mid), mix(b, d, mid)) === startOpen) lo = mid;
            else hi = mid;
          }
          const f = (lo + hi) * 0.5;
          if (f < 0.015 || f > 0.985) continue;
          splits.push(f);
        }
        for (const f of [...new Set(splits)].sort((a, b) => a - b)) {
          trimmed.push({
            p: lerpPoint(left.p, right.p, f),
            f: lerpPoint(left.f, right.f, f),
            side: lerpPoint(left.side, right.side, f),
            leftSlope: mix(left.leftSlope, right.leftSlope, f),
            rightSlope: mix(left.rightSlope, right.rightSlope, f),
          });
        }
        trimmed.push(right);
      }
      rows.splice(0, rows.length, ...trimmed);
    }

    const deckHalf = half - kerb - mapColliderMargin;
    const forkStart = Boolean(ramp);
    for (let i = 1; i < rows.length; i++) {
      const a = rows[i - 1], b = rows[i];
      const dx = b.p[0] - a.p[0], dz = b.p[2] - a.p[2];
      const ratio = 1 / Math.max(1e-6, dx * dx + dz * dz);
      let flags = 0;
      if (i === 1) flags |= DECK_FLAG_IS_START;
      if (i === rows.length - 1) flags |= DECK_FLAG_IS_END;
      if (forkStart) flags |= DECK_FLAG_FORK_START;
      flyoverDecks.push({
        ax: a.p[0], az: a.p[2], bx: b.p[0], bz: b.p[2],
        ratio, halfWidth: deckHalf,
        y0: a.p[1], y1: b.p[1],
        leftSlope0: a.leftSlope, leftSlope1: b.leftSlope,
        rightSlope0: a.rightSlope, rightSlope1: b.rightSlope,
        fx0: a.f[0], fz0: a.f[2], fx1: b.f[0], fz1: b.f[2],
        flags,
      });
    }

    // Rails
    for (let i = 1; i < rows.length; i++) {
      for (const side of [-edge, edge]) {
        const [x, y, z] = point(rows[i - 1], side, 0);
        const [u, h, v] = point(rows[i], side, 0);
        const length = Math.hypot(u - x, v - z);
        const yaw = -Math.atan2(v - z, u - x);
        const lot = campusFootprint((u + x) / 2, (v + z) / 2, length, kerb, yaw, Math.max(y, h) + railHeight);
        if (fork?.open(lot.x, lot.z)) continue;
        bridgeFootprints.push({
          ...lot,
          low: Math.min(y, h) - flyoverClearance.obstructionHeight,
          bridgeIndex: -1,
        });
      }
    }
    // Piers
    for (const t of piers ?? [0.125, 0.25, 0.375, 0.625, 0.75, 0.9]) {
      const { p: [x, y, z], f } = section(t);
      const base = yElevation(x, z) - 0.12, cap = y - slab;
      if (cap - base < 1 || occupied(x, z, Math.hypot(0.43, width * 0.18))) continue;
      const lot = campusFootprint(x, z, 0.86, width * 0.36, -Math.atan2(f[2], f[0]), cap);
      bridgeFootprints.push({ ...lot, low: -Infinity, bridgeIndex: -1 });
    }
    if (ramp) {
      for (const metre of [ramp.flat + 14, ramp.flat + 35]) {
        const frame = section(metre / path.length), cap = frame.p[1] - slab;
        if (cap - yElevation(frame.p[0], frame.p[2]) < 3.88) continue;
        for (const side of [-1, 1]) {
          const x = frame.p[0] + frame.side[0] * side * (half + 2.7);
          const z = frame.p[2] + frame.side[2] * side * (half + 2.7);
          const base = yElevation(x, z) - 0.12;
          if (occupied(x, z, 0.84) || fork?.open(x, z) || cap - base < 3.88) continue;
          const lot = campusFootprint(x, z, 1.16, 1.12, -Math.atan2(frame.f[2], frame.f[0]), cap);
          bridgeFootprints.push({ ...lot, low: -Infinity, bridgeIndex: -1 });
          break;
        }
      }
    }
    return { path, top };
  };

  const slip = (id, reverse, flat, drop) => {
    const way = yData.survey.lines.find(line => line[0] === id);
    assert.ok(way, `Missing ramp ${id}`);
    const nodes = reverse ? [...way[3]].reverse() : way[3];
    const spec = { from: nodes[0], via: nodes.slice(1, -1), to: nodes[nodes.length - 1], width: 2 * way[2], clearance: 0, piers: [] };
    return { id, flat, drop, spec, path: street(nodes, way[2]) };
  };

  const links = [slip(182832990, false, 37, 0.51), slip(374801333, true, 54, 0.38)];
  const west = yData.bridgeSpecs.find(spec => links.every(({ spec: { from } }) =>
    spec.via?.some(([x, z]) => x === from[0] && z === from[1])));
  const fork = { open: insidePaths(links.map(s => s.path)) };
  const bridges = yData.bridgeSpecs.map(spec => emitCrossing(spec, spec === west ? fork : undefined));
  const host = west && bridges[yData.bridgeSpecs.indexOf(west)];
  const onMain = host && insidePaths([host.path]);
  if (host && onMain) {
    for (const { spec, flat, drop, path } of links) {
      emitCrossing(spec, { ramp: { level: host.top, flat, drop, path }, open: onMain });
    }
  }

  // Cross-validate exported deck segments directly against FORZERO-6's layout.crossings.flyoverAt
  let maxDeckErr = 0;
  let checked = 0;
  for (let i = 0; i < flyoverDecks.length; i += 4) {
    const s = flyoverDecks[i];
    const mx = (s.ax + s.bx) * 0.5;
    const mz = (s.az + s.bz) * 0.5;
    const expected = layout.crossings.flyoverAt(mx, mz);
    if (expected === null) continue;
    const got = (s.y0 + s.y1) * 0.5;
    const err = Math.abs(got - expected);
    if (err > maxDeckErr) maxDeckErr = err;
    checked++;
  }
  assert.ok(checked > 50, `Too few Yuehai deck checks: ${checked}`);
  assert.ok(maxDeckErr < 1e-4, `Yuehai flyover deck mismatch vs FORZERO-6: maxErr=${maxDeckErr}`);
  return { flyoverDecks, bridgeFootprints, maxDeckErr, checked };
}

function makeCourseSpawn(id, name, course, safeCheck) {
  const pt = course.start ?? course.points?.[0] ?? course.path?.rows?.[0]?.p;
  const pt2 = course.points?.[1] ?? course.path?.rows?.[1]?.p;
  assert.ok(pt, `Missing start point for course ${id}`);
  const x = pt[0], z = pt[2];
  const heading = pt2 ? Math.atan2(pt2[2] - z, pt2[0] - x) : (course.heading ?? 0);
  assert.ok(safeCheck(x, z), `Spawn ${id} (${x}, ${z}) is not safeToRide in FORZERO-6!`);
  return { id, name, x, z, heading };
}

async function exportMap(mapId, rig) {
  const t0 = performance.now();
  setActiveCampus(mapId);
  buildRidingScene(mapId);
  const prov = getCampusProvider(mapId);
  const def = mapDefinition(mapId);
  const courses = prov.getCourses();

  const outDir = join(REPO_ROOT, 'assets/maps', mapId);
  await mkdir(outDir, { recursive: true });

  let worldData;
  if (mapId === 'tai-tam-tuk') {
    const rawBuf = await readFile(join(FORZERO6_ROOT, 'src/world/maps/packs/tai-tam-tuk.json'));
    const pack = validateMapPackage(JSON.parse(rawBuf.toString('utf8')));
    const scene = createMapPackageScene(pack);
    const bridgeSpecs = pack.assets.filter(a => a.id === 'cycle-footbridge');
    const bridges = scene.authoring.bridges.map((br, idx) => {
      const spec = bridgeSpecs[idx];
      return {
        x: spec.x, z: spec.z, yaw: br.yaw, half: br.half, w: br.w, run: br.run, top: br.top,
        feet: [br.height(-1, br.run), br.height(1, br.run)],
      };
    });
    const pierBridgeIndex = [];
    scene.authoring.bridges.forEach((br, bIdx) => {
      for (let p = 0; p < br.piers.length; p++) pierBridgeIndex.push(bIdx);
    });
    const footprints = scene.authoring.footprints.map((lot, idx) => ({
      x: lot.x, z: lot.z, w: lot.w, depth: lot.depth,
      yaw: lot.yaw ?? 0, low: -Infinity, height: lot.height ?? Infinity,
      c: lot.c ?? 1, s: lot.s ?? 0,
      bridgeIndex: idx < pierBridgeIndex.length ? pierBridgeIndex[idx] : -1,
    }));
    const dx = (pack.bounds.maxX - pack.bounds.minX) / (pack.terrain.columns - 1);
    const dz = (pack.bounds.maxZ - pack.bounds.minZ) / (pack.terrain.rows - 1);
    const spawns = [
      { id: 'dam', name: 'Tai Tam Dam', x: -65.02984157857293, z: 117.13185380584028, heading: 0.08976359699527147 },
      { id: 'bend', name: 'Dam Exit Bend', x: 44.01181980057087, z: 155.92305033593516, heading: 0.56 },
      { id: 'ridge', name: 'Mt. Parker Ridge', x: -183.91276346157375, z: -180.2608588223959, heading: 1.6083649067782826 },
    ];
    for (const sp of spawns) assert.ok(prov.safeToRide(sp.x, sp.z, false, false), `HK spawn ${sp.id} unsafe`);
    worldData = {
      id: pack.id,
      mapRevision: pack.mapRevision,
      mapColliderMargin,
      bounds: pack.bounds,
      terrainInterp: 0,
      terrainWest: pack.bounds.minX,
      terrainNorth: pack.bounds.minZ,
      terrainDx: dx,
      terrainDz: dz,
      terrainCols: pack.terrain.columns,
      terrainRows: pack.terrain.rows,
      flags: 0,
      spawns,
      heights: pack.terrain.heights,
      roads: pack.roads.map(r => ({ mode: 0, surface: r.surface, halfWidth: r.halfWidth, points: r.points })),
      waterBoxes: pack.water ?? [],
      waterPolys: [],
      waterIslands: [],
      grassPolys: [],
      pavedTris: [],
      cliffs: pack.cliffs ?? [],
      bridges,
      flyoverDecks: [],
      footprints,
      polyLots: [],
      trees: [],
      puddles: rainPuddleSites('tai-tam-tuk').map(p => ({ x: p.x, z: p.z, r2: p.r2 })),
    };
  } else if (mapId === 'bloomsbury') {
    const layout = makeBloomsburyLayout();
    const { west, north, pitch, rows } = bTerrainGrid;
    const cols = rows[0].length - 1;
    const rowCount = rows.length - 1;
    const heights = [];
    for (let j = 0; j < rows.length; j++) for (let i = 0; i < rows[j].length; i++) heights.push(rows[j][i]);

    const entrance = localFrame(bData.engineering);
    const footprints = bData.entranceFixtures.map(([u, v, w, d, h]) => {
      const [x, , z] = entrance.p(u, 0, v);
      return { ...campusFootprint(x, z, w, d, bData.engineering.yaw, h), low: -Infinity, bridgeIndex: -1 };
    });
    const { x: cx, z: cz, yaw } = bData.wilkinsSite ?? (await import('../../FORZERO-6/src/data/bloomsbury-wilkins.js')).wilkinsSite;
    for (const { u, v, w, depth, height } of quadObstacles) {
      footprints.push({
        ...campusFootprint(cx + u * Math.cos(yaw) + v * Math.sin(yaw), cz - u * Math.sin(yaw) + v * Math.cos(yaw), w, depth, yaw, height),
        low: -Infinity,
        bridgeIndex: -1,
      });
    }
    const polyLots = layout.lots.map(lot => ({
      x: lot.x, z: lot.z, w: lot.w, depth: lot.depth,
      low: lot.low, roof: lot.roof, rings: lot.block.walls,
    }));
    const safeCheck = (x, z) => layout.safeToRide(x, z, false, false, undefined);
    const spawns = [
      makeCourseSpawn('quad', 'UCL Main Quad', courses[0], safeCheck),
    ];
    for (const st of bStations.slice(0, 2)) {
      if (safeCheck(st.x, st.z)) spawns.push({ id: st.id, name: st.name, x: st.x, z: st.z, heading: 0.0 });
    }
    // Cross-validate terrain elevation
    for (const sp of spawns) {
      assert.ok(Number.isFinite(bElevation(sp.x, sp.z)), `Invalid elevation at ${sp.id}`);
    }
    worldData = {
      id: mapId,
      mapRevision: def.mapRevision,
      mapColliderMargin: 0.38,
      bounds: bData.survey.bounds,
      terrainInterp: 1,
      terrainWest: west,
      terrainNorth: north,
      terrainDx: pitch,
      terrainDz: pitch,
      terrainCols: cols,
      terrainRows: rowCount,
      flags: FZWQ_FLAG_DEFAULT_PAVED,
      spawns,
      heights,
      roads: bData.survey.lines.map(([, , half, pts]) => ({ mode: 1, surface: 'paved', halfWidth: half, points: pts })),
      waterBoxes: [],
      waterPolys: [],
      waterIslands: [],
      grassPolys: bData.survey.parks.map(ring => ringBounds(ring)),
      pavedTris: [],
      cliffs: [],
      bridges: [],
      flyoverDecks: [],
      footprints,
      polyLots,
      trees: treeSites.map(t => ({ x: t[0], z: t[2], r: 0.31 })),
      puddles: rainPuddleSites('bloomsbury').map(p => ({ x: p.x, z: p.z, r2: p.r2 })),
    };
  } else if (mapId === 'yuehai') {
    const layout = makeYuehaiLayout();
    const { flyoverDecks, bridgeFootprints, maxDeckErr, checked } = buildYuehaiCrossingsData(layout);
    console.log(`  [yuehai] flyoverDeck cross-check: ${checked} pts, maxErr=${maxDeckErr.toExponential(3)} m`);

    const footprints = yCampusFixtures().map(lot => ({ ...lot, low: -Infinity, bridgeIndex: -1 }));
    for (const { x, z, w, depth, yaw, height } of cityObstacles) {
      footprints.push({ ...campusFootprint(x, z, w, depth, yaw, yElevation(x, z) + height), low: -Infinity, bridgeIndex: -1 });
    }
    for (const bf of bridgeFootprints) footprints.push(bf);

    const polyLots = layout.lots.map(lot => ({
      x: lot.x, z: lot.z, w: lot.w, depth: lot.depth,
      low: lot.low, roof: lot.roof, rings: lot.block.walls,
    }));

    const { points: wp, faces: wf } = yData.survey.walk;
    const pavedTris = [];
    for (let i = 0; i < wf.length; i += 3) {
      const a = wp[wf[i]], b = wp[wf[i + 1]], c = wp[wf[i + 2]];
      pavedTris.push([a[0], a[1], b[0], b[1], c[0], c[1]]);
    }

    const safeCheck = (x, z) => layout.safeToRide(x, z, false, false, undefined);
    const spawns = [
      makeCourseSpawn('wenshan', 'Wenshan Lake', courses[0], safeCheck),
    ];
    if (courses[1]) {
      const pt = courses[1].start ?? courses[1].points?.[0] ?? courses[1].path?.rows?.[0]?.p;
      if (pt && safeCheck(pt[0], pt[2])) {
        spawns.push(makeCourseSpawn(courses[1].id, courses[1].id, courses[1], safeCheck));
      }
    }

    worldData = {
      id: mapId,
      mapRevision: def.mapRevision,
      mapColliderMargin: 0.38,
      bounds: yData.survey.bounds,
      terrainInterp: 1,
      terrainWest: yTerrainGrid.west,
      terrainNorth: yTerrainGrid.north,
      terrainDx: yTerrainGrid.dx,
      terrainDz: yTerrainGrid.dz,
      terrainCols: yTerrainGrid.cols,
      terrainRows: yTerrainGrid.rows,
      flags: 0,
      spawns,
      heights: Array.from(yTerrainGrid.heights),
      roads: yData.survey.lines.map(([, , half, pts]) => ({ mode: 1, surface: 'paved', halfWidth: half, points: pts })),
      waterBoxes: [],
      waterPolys: yData.survey.lakes.map(ring => ringBounds(ring)),
      waterIslands: yData.survey.islands.map(ring => ringBounds(ring)),
      grassPolys: [],
      pavedTris,
      cliffs: [],
      bridges: [],
      flyoverDecks,
      footprints,
      polyLots,
      trees: treeSites.map(t => ({ x: t[0], z: t[2], r: 0.31 })),
      puddles: rainPuddleSites('yuehai').map(p => ({ x: p.x, z: p.z, r2: p.r2 })),
    };
  } else {
    throw new Error(`Unsupported map id: ${mapId}`);
  }

  const entries = collectSceneSubmeshes(mapId, rig);
  const fzms = encodeFzmsV3({
    mapId,
    mapRevision: worldData.mapRevision,
    bounds: worldData.bounds,
    entries,
    rig,
    lamps: lampSites,
  });
  const fzwq = encodeFzwqV1(worldData);

  const meshPath = join(outDir, 'scene.fzmesh');
  const worldPath = join(outDir, 'world.fzwq');
  await writeFile(meshPath, fzms.buf);
  await writeFile(worldPath, fzwq.buf);

  const dt = performance.now() - t0;
  console.log(
    `[OK] ${mapId} (rev=${worldData.mapRevision}) ${dt.toFixed(0)}ms | ` +
    `scene.fzmesh=${(fzms.buf.byteLength / 1048576).toFixed(2)} MiB (crc=0x${fzms.crc.toString(16).padStart(8, '0')}, ${fzms.packed.length} submeshes, ${lampSites.length} lamps) | ` +
    `world.fzwq=${(fzwq.buf.byteLength / 1024).toFixed(1)} KiB (crc=0x${fzwq.crc.toString(16).padStart(8, '0')}, ${worldData.spawns.length} spawns, ${worldData.polyLots.length} polyLots, ${worldData.trees.length} trees)`
  );
  for (const m of fzms.packed) {
    if (m.name.startsWith('bike_')) continue;
    console.log(`    ${m.name.padEnd(12)} mat=${m.materialId} verts=${String(m.vCount).padStart(7)} tris=${String(m.iCount / 3).padStart(7)} cw=${String(m.winding.cw).padStart(6)} backCull=${m.winding.backCull}`);
  }
}

async function main() {
  const arg = process.argv.find(a => a.startsWith('--map='))?.slice(6) ?? 'all';
  const targets = arg === 'all' ? ['tai-tam-tuk', 'bloomsbury', 'yuehai'] : [arg];
  const rig = makeRider();
  for (const id of targets) {
    await exportMap(id, rig);
  }
}

main().catch(err => {
  console.error(err);
  process.exit(1);
});
