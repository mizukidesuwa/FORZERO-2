// @ts-check
import assert from 'node:assert/strict';
import {bakeContent} from './bake-content.mjs';
import { mkdir, readFile, rename, writeFile } from 'node:fs/promises';
import { join, resolve } from 'node:path';
import {clearAthletics,pruneDecks} from './roadside/clearance.mjs';
import {measureStems} from './roadside/trunks.mjs';
import { encodeProps } from './roadside/props.mjs';

import '../../FORZERO-6/src/world/bundled-maps.js';
import { CITY_ASPHALT, ROAD_Y, clamp, lerpPoint, mix } from '../../FORZERO-6/src/core/math.js';
import { setActiveCampus } from '../../FORZERO-6/src/core/state.js';
import { mapColliderMargin } from '../../FORZERO-6/src/data/map-authoring.js';
import { campusGeometry } from '../../FORZERO-6/src/data/campus-survey.js';
import { shundeSummitStyle, groundCover as coverLayout } from '../../FORZERO-6/src/data/map-assets.js';
import { shunde2Road } from '../../FORZERO-6/src/data/shunde2-road.js';
import { flyoverClearance } from '../../FORZERO-6/src/data/traffic.js';
import { rainPuddleShape, rainPuddleSites } from '../../FORZERO-6/src/world/environment.js';
import { buildRidingScene } from '../../FORZERO-6/src/world/scene-builder.js';
import {
  along, campusFixtures, campusFootprint, courseFrame, foliage, indexStreets, lampSites, masonry, pavement,
  road, scenery, street, streetCell, streetGapSquared, terrain, treeSites, urban, water,
} from '../../FORZERO-6/src/world/geometry.js';
import { getCampusProvider } from '../../FORZERO-6/src/world/registry.js';
import { createMapPackageScene } from '../../FORZERO-6/src/world/map-package-scene.js';
import { validateMapPackage } from '../../FORZERO-6/src/world/map-package-format.js';
import { campusLayout } from '../../FORZERO-6/src/world/maps/campuses/layout.js';
import { ridgelines } from '../../FORZERO-6/src/render/ridgelines.js';
import { sculptFoliageShape } from '../../FORZERO-6/src/render/foliage-sculpt.js';
import { groundCoverPixels } from '../../FORZERO-6/src/render/ground-cover.js';
import { readShapeGeometry } from '../../FORZERO-6/src/core/shape.js';
import { FRONT, makeRider, REAR, TYRE_RADIUS } from '../../FORZERO-6/src/ride/models.js';
import { mapDefinition } from '../../FORZERO-6/src/data/maps.js';

import {
  mountainIsGravel, parkWaterPoly, parkWidth,
} from '../../FORZERO-6/src/world/maps/shunde.js';
import {
  guihaiWalk, mountainRoads, orchidIslandRim, parkBounds, parkHills, parkPath,
  parkPavilion, parkTower, pavilionRim, pavilionWalk, shundeHighRiskShortcuts,
} from '../../FORZERO-6/src/world/maps/shunde/layout.js';
import { summitCenter } from '../../FORZERO-6/src/world/maps/shunde/overlook.js';

import { park2WidthAt } from '../../FORZERO-6/src/world/maps/shunde2.js';
import {
  park2Bounds, park2BridgePath, park2CanalPoly, park2LakePoly, park2LocalRoads,
  park2Path, park2RoadDistance, park2WestWalk,
} from '../../FORZERO-6/src/world/maps/shunde2/layout.js';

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

function encodeFzmsV4({ mapId, mapRevision, bounds, entries, rig, lamps, cover }) {
  const HEADER_SIZE = 156;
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
    const rawU32 = iArr instanceof Uint32Array
      ? iArr.subarray(0, iCount)
      : Uint32Array.from(iArr.slice(0, iCount));

    let u32 = rawU32;
    if (item.name === 'terrain' || item.name === 'road' || item.name === 'pavement' || item.name === 'water') {
      u32 = new Uint32Array(rawU32);
      const triCount = Math.floor(iCount / 3);
      for (let t = 0; t < triCount; t++) {
        const i0 = u32[t * 3] * 11;
        const i1 = u32[t * 3 + 1] * 11;
        const i2 = u32[t * 3 + 2] * 11;
        const ax = f32[i1] - f32[i0], ay = f32[i1 + 1] - f32[i0 + 1], az = f32[i1 + 2] - f32[i0 + 2];
        const bx = f32[i2] - f32[i0], by = f32[i2 + 1] - f32[i0 + 1], bz = f32[i2 + 2] - f32[i0 + 2];
        const cx = ay * bz - az * by, cy = az * bx - ax * bz, cz = ax * by - ay * bx;
        const nx = f32[i0 + 3] + f32[i1 + 3] + f32[i2 + 3];
        const ny = f32[i0 + 4] + f32[i1 + 4] + f32[i2 + 4];
        const nz = f32[i0 + 5] + f32[i1 + 5] + f32[i2 + 5];
        if (cx * nx + cy * ny + cz * nz < -1e-10) {
          const tmp = u32[t * 3 + 1];
          u32[t * 3 + 1] = u32[t * 3 + 2];
          u32[t * 3 + 2] = tmp;
        }
      }
    }

    const winding = auditWinding(item.name, f32, vCount, u32, iCount);
    const flags = winding.backCull ? FLAG_BACK_CULL : 0;

    const vOff = dataOffset;
    dataOffset += f32.byteLength;
    const iOff = dataOffset;
    dataOffset += u32.byteLength;
    return { ...item, vCount, iCount, vOff, iOff, f32, u32, flags, winding };
  });

  const coverSize = cover ? cover.size : 0;
  const coverOffset = cover ? dataOffset : 0;
  if (cover) {
    assert.equal(cover.pixels.byteLength, coverSize * coverSize, 'groundCover byte length mismatch');
    dataOffset += cover.pixels.byteLength;
  }

  const buf = Buffer.alloc(dataOffset);
  buf.write('FZMS', 0, 'ascii');
  buf.writeUInt32LE(4, 4);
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
  buf.writeFloatLE(cover ? cover.originX : 0, 140);
  buf.writeFloatLE(cover ? cover.originZ : 0, 144);
  buf.writeUInt32LE(coverSize, 148);
  buf.writeUInt32LE(coverOffset, 152);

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

  if (cover) {
    Buffer.from(cover.pixels.buffer, cover.pixels.byteOffset, cover.pixels.byteLength).copy(buf, coverOffset);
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
  const hasTunnels = Array.isArray(w.tunnels) && w.tunnels.length > 0;
  out.pushBuf(Buffer.from('FZWQ', 'ascii'));
  out.u32(hasTunnels ? 2 : 1);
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
    out.u16(rd.cliffMarginCm ?? 0);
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
    out.i32(fp.round ? 1 : 0);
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

  // 15. Optional underpass tunnels (FZWQ v2)
  if (hasTunnels) {
    out.u32(w.tunnels.length);
    for (const t of w.tunnels) {
      out.f64(t.ax); out.f64(t.az); out.f64(t.bx); out.f64(t.bz);
      out.f64(t.half); out.f64(t.apron); out.f64(t.ramp); out.f64(t.drop);
      out.f64(t.shoulder); out.f64(t.wall);
    }
  }

  const buf = out.finish();
  const crc = crc32Bytes(buf, 12, buf.byteLength - 12);
  buf.writeUInt32LE(crc, 8);
  return { buf, crc };
}

function collectSceneSubmeshes(mapId, rig) {
  const ridgeShape = ridgelines(mapId, true);
  const puddles = rainPuddleShape(mapId);
  if (mapId === 'tai-tam-tuk') {
    // map-package-scene.js raises the lane above ROAD_Y. Preserve the
    // original puddle clearance relative to that lane, including its rim.
    const provider = getCampusProvider(mapId);
    const v = puddles.vertices;
    for (let i = 0; i < v.length; i += 11) {
      v[i + 1] += provider.surfaceKindAt(v[i], v[i + 2]) === 'paved' ? .012 : .005;
    }
  }
  foliage.expand?.();
  const sculptedFoliage = sculptFoliageShape(foliage, true, true);
  const candidates = [
    { name: 'terrain', materialId: 1, shape: terrain },
    { name: 'road', materialId: 2, shape: road },
    { name: 'pavement', materialId: 10, shape: pavement },
    { name: 'masonry', materialId: 0, shape: masonry },
    { name: 'scenery', materialId: 0, shape: scenery },
    { name: 'urban', materialId: 0, shape: urban },
    { name: 'foliage', materialId: 3, shape: sculptedFoliage },
    { name: 'water', materialId: 4, shape: water },
    { name: 'rain_puddles', materialId: 12, shape: puddles },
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

function emitSplitPolylineRoads(path, halfWidthFn, surfaceAtFn, stepMeters = 3.0) {
  const out = [];
  const total = path.length;
  if (!(total > 0)) return out;
  const sampleCount = Math.max(1, Math.ceil(total / stepMeters));
  let curPts = [];
  let curSurface = null;
  let curHw = 0;

  const flush = () => {
    if (curPts.length >= 2) {
      out.push({ mode: 1, surface: curSurface, halfWidth: curHw, points: curPts });
    }
  };

  for (let i = 0; i <= sampleCount; i++) {
    const d = (i === sampleCount) ? total : Math.min(total, i * stepMeters);
    const p = along(path, d);
    const pt = [p[0], p[2]];
    if (i === sampleCount) {
      curPts.push(pt);
      flush();
      break;
    }
    const dMid = Math.min(total, d + Math.min(stepMeters, total - d) * 0.5);
    const pm = along(path, dMid);
    const surf = surfaceAtFn(dMid, pm[0], pm[2]);
    const hw = halfWidthFn(dMid, pm[0], pm[2]);
    if (curSurface === null) {
      curSurface = surf;
      curHw = hw;
      curPts = [pt];
    } else if (surf !== curSurface || Math.abs(hw - curHw) > 0.25) {
      curPts.push(pt);
      flush();
      curSurface = surf;
      curHw = hw;
      curPts = [pt];
    } else {
      curPts.push(pt);
    }
  }
  return out;
}

function triangulatePolygonFan(cx, cz, ring) {
  const tris = [];
  for (let i = 0; i < ring.length; i++) {
    const a = ring[i];
    const b = ring[(i + 1) % ring.length];
    tris.push([cx, cz, a[0], a[1], b[0], b[1]]);
  }
  return tris;
}

function rectToTris(cx, cz, rx, rz) {
  const x0 = cx - rx, x1 = cx + rx, z0 = cz - rz, z1 = cz + rz;
  return [
    [x0, z0, x1, z0, x1, z1],
    [x0, z0, x1, z1, x0, z1],
  ];
}

function ellipseToTris(cx, cz, rx, rz, segs = 16) {
  const ring = [];
  for (let i = 0; i < segs; i++) {
    const a = (i * Math.PI * 2) / segs;
    ring.push([cx + rx * Math.cos(a), cz + rz * Math.sin(a)]);
  }
  return triangulatePolygonFan(cx, cz, ring);
}

function sampleWorldGridHeight(w, x, z) {
  if (x < w.bounds.minX || x > w.bounds.maxX || z < w.bounds.minZ || z > w.bounds.maxZ) return 0;
  if (Array.isArray(w.tunnels)) {
    for (const tn of w.tunnels) {
      const length = Math.hypot(tn.bx - tn.ax, tn.bz - tn.az);
      const dx = (tn.bx - tn.ax) / length;
      const dz = (tn.bz - tn.az) / length;
      const d = (x - tn.ax) * dx + (z - tn.az) * dz;
      const off = (z - tn.az) * dx - (x - tn.ax) * dz;
      const width = tn.half + tn.shoulder;
      if (d >= tn.apron && d <= length - tn.apron && Math.abs(off) <= width) {
        const u = clamp((Math.min(d, length - d) - tn.apron) / tn.ramp, 0, 1);
        return -tn.drop * u * u * (3 - 2 * u);
      }
    }
  }
  const u = clamp((x - w.terrainWest) / w.terrainDx, 0, w.terrainCols);
  const v = clamp((z - w.terrainNorth) / w.terrainDz, 0, w.terrainRows);
  const i = Math.min(w.terrainCols - 1, Math.floor(u));
  const j = Math.min(w.terrainRows - 1, Math.floor(v));
  const s = u - i;
  const t = v - j;
  const stride = w.terrainCols + 1;
  const a = w.heights[j * stride + i];
  const c = w.heights[(j + 1) * stride + (i + 1)];
  return s < t
    ? a * (1 - t) + w.heights[(j + 1) * stride + i] * (t - s) + c * s
    : a * (1 - s) + w.heights[j * stride + (i + 1)] * (s - t) + c * t;
}

function crossValidateAndLogStarter(mapId, worldData, prov, courses, elevTolerance) {
  let maxErr = 0;
  let checked = 0;
  const errs = [];
  for (const c of courses) {
    const len = c.path?.length ?? 0;
    if (!(len > 0)) continue;
    const step = Math.max(8, Math.min(20, len / 40));
    for (let d = 0; d <= len; d += step) {
      const p = along(c.path, Math.min(d, len));
      const x = p[0], z = p[2];
      if (x < worldData.bounds.minX || x > worldData.bounds.maxX || z < worldData.bounds.minZ || z > worldData.bounds.maxZ) continue;
      const expected = prov.rideElevation(x, z);
      const got = sampleWorldGridHeight(worldData, x, z);
      const err = Math.abs(got - expected);
      if (err > maxErr) maxErr = err;
      errs.push(err);
      checked++;
    }
  }
  errs.sort((a, b) => a - b);
  const p99 = errs.length > 0 ? errs[Math.floor(errs.length * 0.99)] : 0;
  console.log(`  [${mapId}] elev cross-check: ${checked} pts, p99=${p99.toFixed(4)}m, max=${maxErr.toFixed(4)}m`);
  assert.ok(checked >= 150, `[${mapId}] Too few elev checks: ${checked}`);
  assert.ok(maxErr < elevTolerance, `[${mapId}] Elevation mismatch max=${maxErr.toFixed(4)}m >= ${elevTolerance}m`);

  const c0 = courses[0];
  if (c0?.path && c0.path.length >= 150) {
    const gates = [0, 45, 95, 145].map(d => {
      const f = courseFrame(c0.path, d);
      const x = f.p[0], z = f.p[2];
      const hdg = Math.atan2(f.f[2], f.f[0]);
      assert.ok(prov.safeToRide(x, z, false, false), `[${mapId}] starter gate d=${d} unsafe`);
      assert.equal(prov.surfaceKindAt(x, z, false, false), 'paved', `[${mapId}] starter gate d=${d} not paved`);
      return `{${x.toFixed(2)}, ${z.toFixed(2)}, ${hdg.toFixed(4)}}`;
    });
    console.log(`  [${mapId}] starter gates: ${gates.join(', ')}`);
  }
}

// Bedford Place. Keep original survey indices: London derives each tree's
// size, colour and branches from its index. Skip the site before the builder
// emits the trunk, foliage, canopy shade and collision data.
function buildLondonScene() {
  const {survey} = bData;
  const original = Object.getOwnPropertyDescriptor(survey, 'trees');
  assert.ok(original);
  const sites = survey.trees;
  const excluded = sites.findIndex(([x,z]) => x === 583.2 && z === 385.2);
  assert.ok(excluded >= 0, 'Bedford Place survey changed');
  const local = sites.slice();
  Object.defineProperty(local, 'entries', { value: function* () {
    for (const entry of sites.entries()) if (entry[0] !== excluded) yield entry;
  }});
  Object.defineProperty(survey, 'trees', { value:local, configurable:true });
  try {
    buildRidingScene('bloomsbury');
    assert.ok(!treeSites.some(t => t.x === 583.2 && t.z === 385.2));
  } finally {
    Object.defineProperty(survey, 'trees', original);
  }
}

async function exportMap(mapId, rig) {
  const t0 = performance.now();
  setActiveCampus(mapId);
  const stems=measureStems(scenery,mapId,()=>{
    if (mapId === 'bloomsbury') buildLondonScene();
    else buildRidingScene(mapId);
  });
  const prov = getCampusProvider(mapId);
  const def = mapDefinition(mapId);
  const courses = prov.getCourses();

  const outDir = join(REPO_ROOT, 'assets/maps', mapId);
  const propsPath = join(outDir, 'props.fzpr');
  // Preserve seeding of unrelated roadside clusters when transplanting a tree.
  const seeds=mapId==='whut'?treeSites.map(t=>({...t})):treeSites;
  const transplant=mapId==='whut'?clearAthletics(prov.getCampusPlan(),treeSites,prov):null;
  const props = encodeProps(mapId, seeds, transplant);
  const trunks = r => stems(treeSites,r);
  if (process.argv.includes('--check-props')) {
    assert.ok((await readFile(propsPath)).equals(props), 'Out of date: ' + propsPath);
    return;
  }
  await mkdir(outDir, { recursive: true });
  if (process.argv.includes('--props-only')) {
    await writeFile(propsPath, props);
    return;
  }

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
      { id: 'dam', name: 'Tai Tam Dam', x: -70.20842888112685, z: 116.66043727046285, heading: 0.09078166799256228 },
      { id: 'bend', name: 'Dam Exit Bend', x: 44.01181980057087, z: 155.92305033593516, heading: 0.6383393881110514 },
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
      trees: trunks(.31),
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
      trees: trunks(0.31),
      puddles: rainPuddleSites('yuehai').map(p => ({ x: p.x, z: p.z, r2: p.r2 })),
    };
  } else if (mapId === 'shunde') {
    const bounds = { ...parkBounds };
    const step = .5; // match the half-metre v8 grade probes on authored hills
    const cols = Math.ceil((bounds.maxX - bounds.minX) / step);
    const rows = Math.ceil((bounds.maxZ - bounds.minZ) / step);
    const heights = new Array((cols + 1) * (rows + 1));
    for (let j = 0; j <= rows; j++) {
      const z = bounds.minZ + j * step;
      for (let i = 0; i <= cols; i++) {
        const x = bounds.minX + i * step;
        heights[j * (cols + 1) + i] = prov.rideElevation(x, z);
      }
    }

    const roads = [
      ...emitSplitPolylineRoads(parkPath, (_d, x, z) => parkWidth(x, z), () => 'paved', 3.0),
      { mode: 1, surface: 'paved', halfWidth: pavilionWalk.width, points: pavilionWalk.rows.map(r => [r.p[0], r.p[2]]) },
      { mode: 1, surface: 'paved', halfWidth: guihaiWalk.width, points: guihaiWalk.rows.map(r => [r.p[0], r.p[2]]) },
    ];
    for (const lane of mountainRoads) {
      roads.push(...emitSplitPolylineRoads(
        lane.path,
        () => lane.path.width,
        d => (mountainIsGravel(lane, d) ? 'gravel' : 'paved'),
        2.5,
      ).map(road => ({...road, cliffMarginCm: 420})));
    }
    for (const cut of shundeHighRiskShortcuts) {
      roads.push({
        mode: 1,
        surface: cut.firm ? 'paved' : 'gravel',
        halfWidth: cut.width * 0.5, cliffMarginCm: 350,
        points: cut.points.map(p => [p[0], p[1]]),
      });
    }

    const pavedTris = [
      ...rectToTris(0, 0, 21, 26),
      ...triangulatePolygonFan(parkPavilion[0], parkPavilion[1], pavilionRim),
      ...ellipseToTris(summitCenter[0], summitCenter[2], shundeSummitStyle.radius, shundeSummitStyle.radius, 8),
    ];

    const footprints = campusFixtures.map(fp => ({
      x: fp.x, z: fp.z, w: fp.w, depth: fp.depth,
      yaw: fp.yaw ?? 0, low: -Infinity, height: fp.height ?? Infinity,
      c: fp.c ?? 1, s: fp.s ?? 0, bridgeIndex: -1,
    }));
    footprints.push({ x: parkTower[0], z: parkTower[1], w: 30, depth: 28, yaw: 0, low: -Infinity, height: 40, c: 1, s: 0, bridgeIndex: -1 });
    for (const [hx, hz, rx, rz] of parkHills) {
      if (hx + rx * 0.7 < bounds.minX || hx - rx * 0.7 > bounds.maxX ||
          hz + rz * 0.7 < bounds.minZ || hz - rz * 0.7 > bounds.maxZ) continue;
      footprints.push({ x: hx, z: hz, w: rx * 1.4, depth: rz * 1.4, yaw: 0, low: -Infinity, height: Infinity, c: 1, s: 0, bridgeIndex: -1 });
    }

    const safeCheck = (x, z) => prov.safeToRide(x, z, false, false);
    const spawns = [];
    for (const c of courses.slice(0, 3)) {
      const pt = c.start ?? c.points?.[0] ?? c.path?.rows?.[0]?.p;
      if (pt && safeCheck(pt[0], pt[2])) {
        spawns.push(makeCourseSpawn(c.id, c.name ?? c.id, c, safeCheck));
      }
    }
    assert.ok(spawns.length > 0, 'shunde has no safe spawns');

    worldData = {
      id: mapId,
      mapRevision: def.mapRevision,
      mapColliderMargin: 0.28,
      bounds,
      terrainInterp: 1,
      terrainWest: bounds.minX,
      terrainNorth: bounds.minZ,
      terrainDx: step,
      terrainDz: step,
      terrainCols: cols,
      terrainRows: rows,
      flags: 0,
      spawns,
      heights,
      roads,
      waterBoxes: [],
      waterPolys: [ringBounds(parkWaterPoly)],
      waterIslands: [ringBounds(orchidIslandRim)],
      grassPolys: [],
      pavedTris,
      cliffs: [],
      bridges: [],
      flyoverDecks: [],
      footprints,
      polyLots: [],
      trees: trunks(0.28),
      puddles: rainPuddleSites('shunde').map(p => ({ x: p.x, z: p.z, r2: p.r2 })),
    };
    crossValidateAndLogStarter(mapId, worldData, prov, courses, 0.25);
  } else if (mapId === 'shunde2') {
    const bounds = { ...park2Bounds };
    const step = .5; // match the half-metre v8 grade probes on authored hills
    const cols = Math.ceil((bounds.maxX - bounds.minX) / step);
    const rows = Math.ceil((bounds.maxZ - bounds.minZ) / step);
    const heights = new Array((cols + 1) * (rows + 1));
    for (let j = 0; j <= rows; j++) {
      const z = bounds.minZ + j * step;
      for (let i = 0; i <= cols; i++) {
        const x = bounds.minX + i * step;
        heights[j * (cols + 1) + i] = prov.rideElevation(x, z);
      }
    }

    const gravelStart = park2RoadDistance(shunde2Road.mountainGravel.from);
    const gravelEnd = park2RoadDistance(shunde2Road.mountainGravel.to);
    const roads = [
      ...emitSplitPolylineRoads(
        park2Path,
        d => park2WidthAt(d) * 0.5,
        d => (d >= gravelStart && d < gravelEnd ? 'gravel' : 'paved'),
        3.0,
      ),
      { mode: 1, surface: 'paved', halfWidth: park2BridgePath.width, points: park2BridgePath.rows.map(r => [r.p[0], r.p[2]]) },
      { mode: 1, surface: 'gravel', halfWidth: park2WestWalk.width, points: park2WestWalk.rows.map(r => [r.p[0], r.p[2]]) },
      ...park2LocalRoads.map(({ path, kind }) => ({
        mode: 1,
        surface: kind === 'paved' ? 'paved' : 'gravel',
        halfWidth: path.width,
        points: path.rows.map(r => [r.p[0], r.p[2]]),
      })),
    ];

    const footprints = campusFixtures.map(fp => ({
      x: fp.x, z: fp.z, w: fp.w, depth: fp.depth,
      round: fp.kind==='tree-trunk',
      yaw: fp.yaw ?? 0, low: fp.kind==='tree-trunk' ? fp.base-.2 : -Infinity, height: fp.height ?? Infinity,
      c: fp.c ?? 1, s: fp.s ?? 0, bridgeIndex: -1,
    }));

    const safeCheck = (x, z) => prov.safeToRide(x, z, false, false);
    const spawns = [];
    for (const c of courses.slice(0, 3)) {
      const pt = c.start ?? c.points?.[0] ?? c.path?.rows?.[0]?.p;
      if (pt && safeCheck(pt[0], pt[2])) {
        spawns.push(makeCourseSpawn(c.id, c.name ?? c.id, c, safeCheck));
      }
    }
    assert.ok(spawns.length > 0, 'shunde2 has no safe spawns');

    worldData = {
      id: mapId,
      mapRevision: def.mapRevision,
      mapColliderMargin: 0.28,
      bounds,
      terrainInterp: 1,
      terrainWest: bounds.minX,
      terrainNorth: bounds.minZ,
      terrainDx: step,
      terrainDz: step,
      terrainCols: cols,
      terrainRows: rows,
      flags: 0,
      spawns,
      heights,
      roads,
      waterBoxes: [],
      waterPolys: [ringBounds(park2LakePoly), ringBounds(park2CanalPoly)],
      waterIslands: [],
      grassPolys: [],
      pavedTris: [],
      cliffs: [],
      bridges: [],
      flyoverDecks: [],
      footprints,
      polyLots: [],
      trees: trunks(0.28),
      puddles: rainPuddleSites('shunde2').map(p => ({ x: p.x, z: p.z, r2: p.r2 })),
    };
    crossValidateAndLogStarter(mapId, worldData, prov, courses, 0.25);
  } else if (mapId === 'gdut' || mapId === 'zzu' || mapId === 'whut') {
    const bounds = { ...def.display.bounds };
    const plan = prov.getCampusPlan();
    const layout = campusLayout(plan);
    const g = layout.grid;
    const step = plan.hillStep;
    const baseWest = g[0][0].x;
    const baseNorth = g[0][0].z;

    const terrainCols = g.length - 1;
    const terrainRows = g[0].length - 1;
    const terrainWest = baseWest;
    const terrainNorth = baseNorth;
    const heights = [];
    for (let j = 0; j <= terrainRows; j++) {
      for (let i = 0; i <= terrainCols; i++) {
        heights.push(g[i][j].y);
      }
    }
    // Verify border cells are 0 so clamping outside grid returns exact 0
    for (let i = 0; i <= terrainCols; i++) {
      assert.equal(heights[i], 0, `${mapId} north border non-zero at i=${i}`);
      assert.equal(heights[terrainRows * (terrainCols + 1) + i], 0, `${mapId} south border non-zero at i=${i}`);
    }
    for (let j = 0; j <= terrainRows; j++) {
      assert.equal(heights[j * (terrainCols + 1)], 0, `${mapId} west border non-zero at j=${j}`);
      assert.equal(heights[j * (terrainCols + 1) + terrainCols], 0, `${mapId} east border non-zero at j=${j}`);
    }

    const roads = [];
    for (const line of layout.lines) {
      if (line.kind === 'deck') continue;
      roads.push({
        mode: 1,
        surface: 'paved',
        halfWidth: line.half,
        points: line.path.rows.map(r => [r.p[0], r.p[2]]),
      });
    }
    for (const tr of layout.trails) {
      roads.push({
        mode: 1,
        surface: 'gravel',
        halfWidth: campusGeometry.trailHalf,
        points: tr.path.rows.map(r => [r.p[0], r.p[2]]),
      });
    }

    const pavedTris = [];
    for (const c of plan.courts) {
      if (c.form === 'ring') pavedTris.push(...ellipseToTris(c.x, c.z, c.rx, c.rz, 16));
      else pavedTris.push(...rectToTris(c.x, c.z, c.rx, c.rz));
    }

    const waterPolys = [...plan.lakes, ...(layout.stream.length ? [layout.stream] : [])].map(ring => ringBounds(ring));

    const flyoverDecks = [];
    for (const line of layout.lines) {
      if (line.kind !== 'deck') continue;
      const a = plan.nodes[line.nodes[0]];
      const b = plan.nodes[line.nodes[1]];
      const len = b[0] - a[0];
      const steps = Math.ceil(len / 2.0);
      const deckY = x => {
        const t = clamp(Math.min(x - a[0], b[0] - x) / campusGeometry.ramp, 0, 1);
        return CITY_ASPHALT + campusGeometry.clearance * t * t * (3 - 2 * t);
      };
      for (let k = 1; k <= steps; k++) {
        const x0 = mix(a[0], b[0], (k - 1) / steps);
        const x1 = mix(a[0], b[0], k / steps);
        const dx = x1 - x0;
        let flags = 0;
        if (k === 1) flags |= DECK_FLAG_IS_START;
        if (k === steps) flags |= DECK_FLAG_IS_END;
        flyoverDecks.push({
          ax: x0, az: a[1], bx: x1, bz: a[1],
          ratio: 1 / Math.max(1e-6, dx * dx),
          halfWidth: line.half,
          y0: deckY(x0), y1: deckY(x1),
          leftSlope0: 0, leftSlope1: 0, rightSlope0: 0, rightSlope1: 0,
          fx0: 1, fz0: 0, fx1: 1, fz1: 0,
          flags,
        });
      }
    }

    const footprints = prov.getBuildings().map(b => ({
      x: b.x, z: b.z, w: b.w, depth: b.depth,
      yaw: b.yaw ?? 0, low: -Infinity, height: b.height ?? Infinity,
      c: b.c ?? 1, s: b.s ?? 0, bridgeIndex: -1,
    }));

    const tSpec = campusGeometry.tunnel;
    const tunnels = layout.lines
      .filter(line => line.kind === 'tunnel')
      .map(line => {
        const a = plan.nodes[line.nodes[0]];
        const b = plan.nodes[line.nodes[1]];
        return {
          ax: a[0], az: a[1], bx: b[0], bz: b[1],
          half: line.half,
          apron: tSpec.apron, ramp: tSpec.ramp, drop: tSpec.drop,
          shoulder: tSpec.shoulder, wall: tSpec.wall,
        };
      });

    const safeCheck = (x, z) => prov.safeToRide(x, z, false, false);
    const spawns = [];
    for (const c of courses.slice(0, 3)) {
      const pt = c.start ?? c.points?.[0] ?? c.path?.rows?.[0]?.p;
      if (pt && safeCheck(pt[0], pt[2])) {
        spawns.push(makeCourseSpawn(c.id, c.name ?? c.id, c, safeCheck));
      }
    }
    assert.ok(spawns.length > 0, `${mapId} has no safe spawns`);

    worldData = {
      id: mapId,
      mapRevision: def.mapRevision,
      mapColliderMargin: 0.38,
      bounds,
      terrainInterp: 1,
      terrainWest,
      terrainNorth,
      terrainDx: step,
      terrainDz: step,
      terrainCols,
      terrainRows,
      flags: 0,
      spawns,
      heights,
      roads,
      waterBoxes: [],
      waterPolys,
      waterIslands: [],
      grassPolys: [],
      pavedTris,
      cliffs: [],
      bridges: [],
      flyoverDecks,
      footprints,
      polyLots: [],
      trees: trunks(0.28),
      puddles: rainPuddleSites(mapId).map(p => ({ x: p.x, z: p.z, r2: p.r2 })),
      tunnels,
    };
    crossValidateAndLogStarter(mapId, worldData, prov, courses, 1e-6);
  } else {
    throw new Error(`Unsupported map id: ${mapId}`);
  }

  if (process.argv.includes('--world-only')) {
    const path = join(outDir, 'world.fzwq');
    const temp = path + '.' + process.pid + '.tmp';
    const world = encodeFzwqV1(worldData);
    await writeFile(temp, world.buf);
    await rename(temp, path);
    console.log('[OK]', mapId, 'world only, bytes:', world.buf.length);
    return;
  }
  const coverMeta = prov?.groundCover;
  let cover = null;
  let coverStats = 'none';
  if (coverMeta) {
    const cSize = coverMeta.size ?? coverLayout.size;
    const rawTrees = prov.groundCoverTrees?.() ?? treeSites;
    const safeTrees = Array.from(rawTrees, t => (
      t && Number.isFinite(t.r) ? t : { x: t.x, z: t.z, r: 1.2 }
    ));
    const pixels = groundCoverPixels(coverMeta, safeTrees, readShapeGeometry(road));
    let below = 0, above = 0;
    for (let i = 0; i < pixels.length; i++) {
      if (pixels[i] < 128) below++;
      else if (pixels[i] > 128) above++;
    }
    cover = { originX: coverMeta.x, originZ: coverMeta.z, size: cSize, pixels };
    coverStats = `${cSize}x${cSize} (canopy=${below}, verge=${above})`;
  }

  const entries = collectSceneSubmeshes(mapId, rig);
  const leaves=entries.find(e=>e.name==='foliage');
  if(leaves)leaves.shape=pruneDecks(leaves.shape,worldData.flyoverDecks)??leaves.shape;
  const fzms = encodeFzmsV4({
    mapId,
    mapRevision: worldData.mapRevision,
    bounds: worldData.bounds,
    entries,
    rig,
    lamps: lampSites,
    cover,
  });
  const fzwq = encodeFzwqV1(worldData);

  const meshPath = join(outDir, 'scene.fzmesh');
  const worldPath = join(outDir, 'world.fzwq');
  if (process.argv.includes('--check-map')) {
    for (const [path,expected] of [[propsPath,props],[meshPath,fzms.buf],[worldPath,fzwq.buf]]) {
      assert.ok((await readFile(path)).equals(expected), 'Out of date: ' + path);
    }
    console.log('[OK]',mapId,'props, scene and world match');
    return;
  }
  if (process.argv.includes('--scene-only')) {
    const temp = meshPath + '.' + process.pid + '.tmp';
    await writeFile(temp, fzms.buf);
    await rename(temp, meshPath);
    console.log('[OK]', mapId, 'scene only, puddles:', worldData.puddles.length);
    return;
  }
  await writeFile(propsPath, props);
  await writeFile(meshPath, fzms.buf);
  await writeFile(worldPath, fzwq.buf);

  const dt = performance.now() - t0;
  console.log(
    `[OK] ${mapId} (rev=${worldData.mapRevision}) ${dt.toFixed(0)}ms | ` +
    `scene.fzmesh=${(fzms.buf.byteLength / 1048576).toFixed(2)} MiB (v4 crc=0x${fzms.crc.toString(16).padStart(8, '0')}, ${fzms.packed.length} submeshes, ${lampSites.length} lamps, cover=${coverStats}) | ` +
    `world.fzwq=${(fzwq.buf.byteLength / 1024).toFixed(1)} KiB (crc=0x${fzwq.crc.toString(16).padStart(8, '0')}, ${worldData.spawns.length} spawns, ${worldData.polyLots.length} polyLots, ${worldData.trees.length} trees)`
  );
  for (const m of fzms.packed) {
    if (m.name.startsWith('bike_')) continue;
    console.log(`    ${m.name.padEnd(12)} mat=${m.materialId} verts=${String(m.vCount).padStart(7)} tris=${String(m.iCount / 3).padStart(7)} cw=${String(m.winding.cw).padStart(6)} backCull=${m.winding.backCull}`);
  }
}

async function main() {
  const arg = process.argv.find(a => a.startsWith('--map='))?.slice(6) ?? 'all';
  const allMaps = ['tai-tam-tuk', 'bloomsbury', 'yuehai', 'shunde', 'shunde2', 'gdut', 'zzu', 'whut'];
  const targets = arg === 'all' ? allMaps : arg.split(',').map(s => s.trim()).filter(Boolean);
  const check = process.argv.includes('--check-map');
  if (check && ['--world-only', '--scene-only', '--props-only', '--check-props'].some(k => process.argv.includes(k)))
    throw new Error('Use --check-map on a complete map');
  const rig = makeRider();
  for (const id of targets) {
    await exportMap(id, rig);
  }
  if (!process.argv.includes('--check-props'))
    bakeContent('bake_content.py', check, ['--map=' + (arg === 'all' ? arg : targets.join(','))]);
}

main().catch(err => {
  console.error(err);
  process.exit(1);
});
