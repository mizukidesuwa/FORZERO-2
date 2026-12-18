// @ts-check
import assert from 'node:assert/strict';
import { mkdir, writeFile } from 'node:fs/promises';
import { dirname, join, resolve } from 'node:path';

import '../../../FORZERO-6/src/world/bundled-maps.js';
import { setActiveCampus } from '../../../FORZERO-6/src/core/state.js';
import { buildRidingScene } from '../../../FORZERO-6/src/world/scene-builder.js';
import { foliage, lampSites, road, scenery, terrain, water } from '../../../FORZERO-6/src/world/geometry.js';
import { ridgelines } from '../../../FORZERO-6/src/render/ridgelines.js';
import { FRONT, makeRider, REAR, TYRE_RADIUS } from '../../../FORZERO-6/src/ride/models.js';

const REPO_ROOT = resolve(import.meta.dirname, '../..');
const OUT_PATH = join(REPO_ROOT, 'assets/hk-dam-r5/scene.fzmesh');

/**
 * Binary format FZMS v2 (little-endian):
 * Header (56 bytes):
 *   char magic[4] = "FZMS"
 *   uint32 version = 2
 *   uint32 submesh_count
 *   float32 rear[3], front[3], pivot[3], tyre_radius
 *   uint32 lamp_count
 * Submesh table (submesh_count * 64 bytes):
 *   char name[32] (NUL-padded)
 *   uint32 material_id (0=scenery, 1=terrain, 2=road, 3=foliage, 4=water, 5=rider, 7=ridgelines)
 *   uint32 vertex_count (11 float32 per vertex: pos3, norm3, col3, uv2)
 *   uint32 index_count (uint32 per index)
 *   uint32 reserved = 0
 *   uint64 vertex_offset_bytes
 *   uint64 index_offset_bytes
 * Lamp sites table (lamp_count * 12 bytes):
 *   float32 x, y, z per streetlamp
 * Followed by raw vertex buffers and index buffers (4-byte aligned).
 */
async function main() {
  setActiveCampus('tai-tam-tuk');
  buildRidingScene('tai-tam-tuk');
  const rig = makeRider();
  const ridgeShape = ridgelines('tai-tam-tuk', true);

  const entries = [
    { name: 'terrain', materialId: 1, shape: terrain },
    { name: 'road', materialId: 2, shape: road },
    { name: 'scenery', materialId: 0, shape: scenery },
    { name: 'foliage', materialId: 3, shape: foliage },
    { name: 'water', materialId: 4, shape: water },
    ...(ridgeShape ? [{ name: 'ridgelines', materialId: 7, shape: ridgeShape }] : []),
    { name: 'bike_frame', materialId: 5, shape: rig.frame },
    { name: 'bike_wheel', materialId: 5, shape: rig.wheels },
    { name: 'bike_steering', materialId: 5, shape: rig.steering },
    { name: 'bike_fork_lower', materialId: 5, shape: rig.forkLower },
    { name: 'bike_body', materialId: 5, shape: rig.body },
  ];

  const HEADER_SIZE = 56;
  const ENTRY_SIZE = 64;
  const LAMP_TABLE_OFFSET = HEADER_SIZE + entries.length * ENTRY_SIZE;
  const LAMP_TABLE_BYTES = lampSites.length * 12;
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

    const vOff = dataOffset;
    dataOffset += f32.byteLength;
    const iOff = dataOffset;
    dataOffset += u32.byteLength;
    return { ...item, vCount, iCount, vOff, iOff, f32, u32 };
  });

  const buf = Buffer.alloc(dataOffset);
  buf.write('FZMS', 0, 'ascii');
  buf.writeUInt32LE(2, 4);
  buf.writeUInt32LE(packed.length, 8);
  let hOff = 12;
  for (const v of [REAR[0], REAR[1], REAR[2], FRONT[0], FRONT[1], FRONT[2], rig.pivot[0], rig.pivot[1], rig.pivot[2], TYRE_RADIUS]) {
    buf.writeFloatLE(v, hOff);
    hOff += 4;
  }
  buf.writeUInt32LE(lampSites.length, hOff);
  hOff += 4;
  assert.equal(hOff, HEADER_SIZE);

  packed.forEach((m, idx) => {
    const base = HEADER_SIZE + idx * ENTRY_SIZE;
    buf.write(m.name.slice(0, 31), base, 'ascii');
    buf.writeUInt32LE(m.materialId, base + 32);
    buf.writeUInt32LE(m.vCount, base + 36);
    buf.writeUInt32LE(m.iCount, base + 40);
    buf.writeUInt32LE(0, base + 44);
    buf.writeBigUInt64LE(BigInt(m.vOff), base + 48);
    buf.writeBigUInt64LE(BigInt(m.iOff), base + 56);

    Buffer.from(m.f32.buffer, m.f32.byteOffset, m.f32.byteLength).copy(buf, m.vOff);
    Buffer.from(m.u32.buffer, m.u32.byteOffset, m.u32.byteLength).copy(buf, m.iOff);
  });

  for (let i = 0; i < lampSites.length; i++) {
    const lOff = LAMP_TABLE_OFFSET + i * 12;
    buf.writeFloatLE(lampSites[i][0], lOff);
    buf.writeFloatLE(lampSites[i][1], lOff + 4);
    buf.writeFloatLE(lampSites[i][2], lOff + 8);
  }

  await mkdir(dirname(OUT_PATH), { recursive: true });
  await writeFile(OUT_PATH, buf);
  console.log(`[OK] Exported ${OUT_PATH} (${(buf.byteLength / (1024 * 1024)).toFixed(2)} MiB, ${packed.length} submeshes, ${lampSites.length} lampSites)`);
  for (const m of packed) {
    console.log(`  - ${m.name.padEnd(16)} mat=${m.materialId} verts=${m.vCount} tris=${m.iCount / 3}`);
  }
}

main().catch(err => {
  console.error(err);
  process.exit(1);
});
