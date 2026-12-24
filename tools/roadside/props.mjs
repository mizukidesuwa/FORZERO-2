// Capture the same prototype buffers, distant canopies and seeded placements
// as FORZERO 6. Keep the original order of instances within each prototype.
import {londonPlanting} from './clearance.mjs';
import { rebuildWhutPlaneTreeTrunk } from './whut-trees.mjs';
import assert from 'node:assert/strict';
import { crc32 } from 'node:zlib';
import { buildRoadsideProps } from '../map-kit/src/render/roadside-props.js';
import { uploadPropGeometry } from '../map-kit/src/render/prop-stream.js';

export function encodeProps(campus, treeSites, transplant=null) {
  let geometry;
  const { batches } = buildRoadsideProps({
    instanceMeshes(entries) {
      return uploadPropGeometry(entries, ({ vertices, indices }) => {
        // uploadPropGeometry releases staging as soon as the callback returns.
        geometry = { vertices: vertices.slice(), indices: indices.slice() };
        return { vao: null, dispose() {} };
      });
    },
  }, campus, treeSites);
  const prototypes = new Map();
  const planting=campus==='bloomsbury'?londonPlanting():null;
  for (const batch of batches) {
    if(transplant&&batch.kind!=='street'&&batch.kind!=='tower'){
      const f=batch.instances;
      for(let i=0;i<f.length;i+=8){
        const shift=transplant(f[i],f[i+2],batch.extent.radius*f[i+3]);
        if(shift){f[i]+=shift.dx; f[i+2]+=shift.dz;}
      }
    }
    if(planting)for(let i=0;i<batch.instances.length;i+=8)
      planting.place(batch.kind,batch.instances,i,batch.extent.radius);
    if (!prototypes.has(batch.mesh)) prototypes.set(batch.mesh, { batch, instances: [] });
    prototypes.get(batch.mesh).instances.push(Buffer.from(batch.instances.buffer,
      batch.instances.byteOffset, batch.instances.byteLength));
  }
  planting?.report();
  function unpack(span, patchWhutTree = false) {
    if (!span) return [Buffer.alloc(0), Buffer.alloc(0)];
    const indices = geometry.indices.slice(span.offset / 4, span.offset / 4 + span.count);
    let lo = Infinity, hi = -Infinity;
    for (const n of indices) {
      lo = Math.min(lo, n);
      hi = Math.max(hi, n);
    }
    assert.ok(lo >= 0 && hi < geometry.vertices.length / 11);
    const vertices = geometry.vertices.slice(lo * 11, (hi + 1) * 11);
    for (let i = 0; i < indices.length; ++i) indices[i] -= lo;
    if (patchWhutTree) {
      const rebuilt = rebuildWhutPlaneTreeTrunk(vertices, indices);
      return [Buffer.from(rebuilt.vertices.buffer), Buffer.from(rebuilt.indices.buffer)];
    }
    return [Buffer.from(vertices.buffer), Buffer.from(indices.buffer)];
  }
  // FZPR v1, consumed by src/render/map_extras.cpp.
  const table = Buffer.alloc(16 + 112 * prototypes.size);
  table.write('FZPR');
  table.writeUInt32LE(1, 4);
  table.writeUInt32LE(prototypes.size, 12);
  const chunks = [table];
  let offset = table.length, total = 0, index = 0;
  for (const { batch, instances } of prototypes.values()) {
    const { kind, mesh, extent, castsShadow, isFoliage } = batch;
    const entry = 16 + index * 112;
    table.write(kind + '-' + index++, entry, 31);
    table.writeUInt32LE(Number(castsShadow) | (isFoliage ? 2 : 0) | (mesh.far ? 4 : 0), entry + 32);
    table.writeFloatLE(extent.radius, entry + 36);
    table.writeFloatLE(extent.bottom, entry + 40);
    table.writeFloatLE(extent.top, entry + 44);
    const parts = [...unpack(mesh, campus === 'whut' && Boolean(mesh.far)), ...unpack(mesh.far), Buffer.concat(instances)];
    total += parts[4].length / 32;
    for (const [i, part] of parts.entries()) {
      table.writeUInt32LE(part.length / [44, 4, 44, 4, 32][i], entry + 48 + i * 4);
      table.writeBigUInt64LE(BigInt(offset), entry + 72 + i * 8);
      chunks.push(part);
      offset += part.length;
    }
  }
  const bytes = Buffer.concat(chunks);
  bytes.writeUInt32LE(crc32(bytes.subarray(12)), 8);
  console.log(campus, { prototypes: prototypes.size, instances: total, bytes: bytes.length });
  return bytes;
}
