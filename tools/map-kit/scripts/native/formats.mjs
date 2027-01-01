// @ts-check
// Writers shared by the official exporter and the isolated author preview.
import assert from 'node:assert/strict';
const FLAG_BACK_CULL = 1;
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

export function crc32Update(crc, buf, start = 0, len = buf.byteLength - start) {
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

export function encodeMesh({ mapId, mapRevision, bounds, entries, mounts, lamps, cover, worldCrc = undefined }) {
  // v5 keeps v4 offsets for geometry metadata. Full identity and world CRC
  // follow the base header so previews cannot mix separately edited files.
  const preview = worldCrc !== undefined;
  const HEADER_SIZE = preview ? 280 : 156;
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
      : vArr instanceof Float64Array ? new Float32Array(vArr.subarray(0, vCount * 11))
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
  buf.writeUInt32LE(preview ? 5 : 4, 4);
  buf.writeUInt32LE(packed.length, 8);
  let hOff = 12;
  for (const v of mounts) {
    buf.writeFloatLE(v, hOff);
    hOff += 4;
  }
  buf.writeUInt32LE(lamps.length, 52);
  if (preview) {
    assert.ok(mapId.length <= 48 && mapRevision.length <= 64);
    buf.write(mapId, 156, 52, 'ascii');
    buf.write(mapRevision, 208, 68, 'ascii');
    buf.writeUInt32LE(worldCrc, 276);
  } else {
    buf.write(mapId.slice(0, 31), 56, 'ascii');
    buf.write(mapRevision.slice(0, 31), 88, 'ascii');
  }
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

// Serialized in the FZWQ header and covered by its CRC. Bit positions are stable.
// A featureless map still carries a schema version. Never infer a rule from its ID.
export const worldFeatures = [
  'defaultPaved', 'strictHeight', 'roundTrunks', 'wideGrade', 'deckEdgeAtRider',
  'grassDrop', 'ridgeMargins', 'windShelter', 'largestNetwork', 'streetNavigation',
  'ephemeralStops', 'longDetours', 'sampleClearance', 'sprintGold', 'roadRecovery', 'busRoutes',
];
export const featureVersion = 1;
function featureWord(features) {
  if (!Array.isArray(features)) throw Error('Missing world features');
  let flags = featureVersion << 24;
  for (const feature of features) {
    const bit = worldFeatures.indexOf(feature);
    if (bit < 0 || flags & (1 << bit)) throw Error('Unknown or duplicate world feature: ' + feature);
    flags |= 1 << bit;
  }
  return flags;
}

export function encodeWorld(w, preview = false) {
  const out = new BinWriter();
  const hasTunnels = Array.isArray(w.tunnels) && w.tunnels.length > 0;
  const hasTreeProfiles = Array.isArray(w.trees) && w.trees.some(t => Number.isFinite(t.leanX));
  const version = preview ? 4 : hasTreeProfiles ? 3 : (hasTunnels ? 2 : 1);
  out.pushBuf(Buffer.from('FZWQ', 'ascii'));
  out.u32(version);
  out.u32(0); // CRC placeholder at offset 8
  out.fixedStr(w.id, preview ? 52 : 32);
  out.fixedStr(w.mapRevision, preview ? 68 : 32);
  if (preview) {
    out.f64(w.rotation);
    out.fixedStr(w.name, 388);
  }
  out.f64(w.mapColliderMargin);
  out.f64(w.bounds.minX);
  out.f64(w.bounds.maxX);
  out.f64(w.bounds.minZ);
  out.f64(w.bounds.maxZ);
  out.u32(w.terrainInterp); // grid lengths count nodes (0) or cells (1)
  out.f64(w.terrainWest);
  out.f64(w.terrainNorth);
  out.f64(w.terrainDx);
  out.f64(w.terrainDz);
  out.u32(w.terrainCols);
  out.u32(w.terrainRows);
  out.u32(featureWord(w.features));

  // 1. Spawns
  out.u32(w.spawns.length);
  for (const sp of w.spawns) {
    out.fixedStr(sp.id, 32);
    out.fixedStr(sp.name, preview ? 388 : 64);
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
    // Fixed-size road header. A street with explicit sidewalk margins
    // uses the centimetre field for those margins, never for a cliff.
    const walk = rd.sidewalkCm ?? 0;
    if (!Number.isInteger(walk) || walk < 0 || walk > 500 ||
        (walk && (rd.mode !== 1 || rd.cliffMarginCm))) throw new Error('Invalid sidewalk margin');
    out.u8(walk ? 3 : rd.mode); // 0=spline, 1=street, 2=footpath, 3=street with sidewalks
    out.u8(surfaceCode(rd.surface));
    out.u16(walk || rd.cliffMarginCm || 0);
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

  // 15. Optional underpass tunnels (FZWQ v2+)
  if (version >= 2) {
    const tunnels = Array.isArray(w.tunnels) ? w.tunnels : [];
    out.u32(tunnels.length);
    for (const t of tunnels) {
      out.f64(t.ax); out.f64(t.az); out.f64(t.bx); out.f64(t.bz);
      out.f64(t.half); out.f64(t.apron); out.f64(t.ramp); out.f64(t.drop);
      out.f64(t.shoulder); out.f64(t.wall);
    }
  }

  // 16. Optional leaning/tapered tree frustum profiles (FZWQ v3)
  if (version >= 3) {
    out.u32(w.trees.length);
    if (w.trees.length > 0) {
      const pb = Buffer.alloc(w.trees.length * 16);
      for (let i = 0; i < w.trees.length; i++) {
        const t = w.trees[i];
        pb.writeFloatLE(t.leanX ?? 0, i * 16);
        pb.writeFloatLE(t.leanZ ?? 0, i * 16 + 4);
        pb.writeFloatLE(t.rTop ?? t.r, i * 16 + 8);
        pb.writeFloatLE(t.topY ?? 1.5, i * 16 + 12);
      }
      out.pushBuf(pb);
    }
  }

  const buf = out.finish();
  const crc = crc32Bytes(buf, 12, buf.byteLength - 12);
  buf.writeUInt32LE(crc, 8);
  return { buf, crc };
}
