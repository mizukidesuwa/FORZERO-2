// @ts-check
import assert from 'node:assert/strict';
import { mkdir, readFile, writeFile } from 'node:fs/promises';
import { join, resolve } from 'node:path';

import { placement, transform } from '../../FORZERO-6/src/core/math.js';
import { poweredRiderPose, riderSkinBodyCache, uploadPoweredRig } from '../../FORZERO-6/src/ride/models.js';
import { skinForProfile } from '../../FORZERO-6/src/ride/rider-skin.js';

const REPO_ROOT = resolve(import.meta.dirname, '..');
const FLAG_BACK_CULL = 1 << 0;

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
  const forceNoCull = (name === 'trail_wheel');
  const backCull = !forceNoCull && cw === 0 && vCount > 0 && triCount > 0;
  return { ccw, cw, deg, backCull };
}

function encodeFzmsV3Vehicle({ mapId, mapRevision, entries, rear, front, pivot, tyreRadius }) {
  const HEADER_SIZE = 140;
  const ENTRY_SIZE = 64;
  let dataOffset = HEADER_SIZE + entries.length * ENTRY_SIZE;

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
  for (const v of [rear[0], rear[1], rear[2], front[0], front[1], front[2], pivot[0], pivot[1], pivot[2], tyreRadius]) {
    buf.writeFloatLE(v, hOff);
    hOff += 4;
  }
  buf.writeUInt32LE(0, 52); // 0 lamps
  buf.write(mapId.slice(0, 31), 56, 'ascii');
  buf.write(mapRevision.slice(0, 31), 88, 'ascii');
  buf.writeFloatLE(-1.5, 120);
  buf.writeFloatLE(1.5, 124);
  buf.writeFloatLE(-1.0, 128);
  buf.writeFloatLE(1.0, 132);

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

  // CRC32 over header [0..135] + payload [140..EOF]
  let crc = crc32Update(0xffffffff, buf, 0, 136);
  crc = (crc32Update(crc, buf, 140, buf.byteLength - 140) ^ 0xffffffff) >>> 0;
  buf.writeUInt32LE(crc, 136);

  return { buf, packed, crc };
}

// Keep the shapes that the 6.x ride renderer would upload, without a WebGL context.
const cpu = { Mesh: class { constructor(shape) { this.shape = shape; } } };

function trailRiderMeshes(rig) {
  const entry = riderSkinBodyCache(cpu, 1).prepare(skinForProfile(null));
  assert.equal(entry.skin.id, 'everyday-rider');
  assert.ok(entry.fitted && entry.hasLegs && entry.hasArms);
  const meshes = [];
  for (let foot = 0; foot <= 5; foot++) {
    const mounted = entry.mounted('trail', foot);
    // Verify the selected body and its mount against an unsprung, upright ride pose.
    // Arms are emitted dynamically by the native renderer as the handlebars turn.
    const rider = { footStep: foot / 5, steering: 0, travel: 0 };
    const pose = poweredRiderPose(rig, placement([0, 0, 0]), rider, entry, { arms() {}, mesh: null });
    assert.ok(mounted !== rig.body && pose[1][0] === mounted, 'Expected the fitted trail rider');
    assert.deepEqual(pose[1][1], rig.skinTransform);

    // vehicleSkinTransform is translation and uniform scale, so normals stay unchanged.
    const { vertices: source, indices } = mounted.shape;
    const vertices = Float32Array.from(source);
    for (let i = 0; i < source.length; i += 11) {
      const p = transform(rig.skinTransform, source.slice(i, i + 3));
      vertices.set(p.slice(0, 3), i);
    }
    assert.ok(vertices.every(Number.isFinite));
    assert.ok(!meshes.some(m => m.shape.vertices.every((v, i) => v === vertices[i])),
      `Duplicate mounted trail pose at foot step ${foot}`);
    meshes.push({ name: `trail_rider_${foot}`, materialId: 5, shape: { vertices, indices } });
  }
  return meshes;
}

async function main() {
  const t0 = performance.now();
  const args = process.argv.slice(2);
  assert.ok(!args.length || (args.length === 1 && args[0] === '--check'), 'Usage: node tools/export-vehicles.mjs [--check]');
  const outDir = join(REPO_ROOT, 'assets', 'vehicles');
  const model = uploadPoweredRig(cpu, 'trail');
  const entries = [
    { name: 'trail_frame', materialId: 5, shape: model.frame.shape },
    { name: 'trail_steering', materialId: 5, shape: model.steering.shape },
    { name: 'trail_fork_lower', materialId: 5, shape: model.forkLower.shape },
    { name: 'trail_swing', materialId: 5, shape: model.swing.shape },
    ...trailRiderMeshes(model),
    { name: 'trail_wheel', materialId: 5, shape: model.wheels.shape },
  ];
  assert.ok(!entries.some(m => m.name === 'trail_body' || m.shape === model.body.shape));

  const rear = model.mounts[0].center;
  const front = model.mounts[1].center;
  const pivot = model.pivot;
  const tyreRadius = model.mounts[0].radius;

  const fzms = encodeFzmsV3Vehicle({
    mapId: 'vehicle-trail',
    mapRevision: '2',
    entries,
    rear,
    front,
    pivot,
    tyreRadius,
  });

  const outPath = join(outDir, 'trail.fzmesh');
  if (args.includes('--check')) {
    const existing = await readFile(outPath);
    assert.ok(existing.equals(fzms.buf), 'Stale trail.fzmesh. Run node tools/export-vehicles.mjs to regenerate it.');
  } else {
    await mkdir(outDir, { recursive: true });
    await writeFile(outPath, fzms.buf);
  }
  const dt = performance.now() - t0;

  console.log(
    `[OK] trail.fzmesh (${dt.toFixed(0)}ms) | ${(fzms.buf.byteLength / 1024).toFixed(1)} KiB ` +
    `crc=0x${fzms.crc.toString(16).padStart(8, '0')} | ` +
    `rear=[${rear.join(',')}] front=[${front.join(',')}] pivot=[${pivot.join(',')}] swingPivot=[${model.swingPivot.join(',')}] r=${tyreRadius}`
  );
  for (const m of fzms.packed) {
    console.log(
      `    ${m.name.padEnd(18)} verts=${String(m.vCount).padStart(5)} tris=${String(m.iCount / 3).padStart(5)} ` +
      `ccw=${String(m.winding.ccw).padStart(5)} cw=${String(m.winding.cw).padStart(4)} backCull=${m.winding.backCull}`
    );
  }
}

main().catch(err => {
  console.error(err);
  process.exit(1);
});
