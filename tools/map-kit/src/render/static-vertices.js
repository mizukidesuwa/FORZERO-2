// @ts-check
import { frontageMaterial } from '../data/map-assets.js';

// Cell vertices have one owner. Only compact the temporary Float32 staging buffer,
// after computing bounds and distant indices. Editable shapes and worker data stay intact.
export const staticStride = 28;

/**
 * Keep world positions and UVs (including chainage and facade codes) at full precision.
 * Signed normalized bytes cover unit normals. Colors are in display space.
 * @param {Float32Array} staging
 * @returns {Uint8Array | null} A view of the same allocation, or null for extended-range data.
 */
export function compactStaticVertices(staging) {
  if (staging.length % 11) throw Error('Incomplete scene vertex');
  // Check the entire buffer before writing. Imported meshes may use extended colors.
  for (let i = 0; i < staging.length; i += 11) {
    if (Math.abs(staging[i+3]) > 1 || Math.abs(staging[i+4]) > 1 || Math.abs(staging[i+5]) > 1 ||
        staging[i+6] < 0 || staging[i+6] > 1 || staging[i+7] < 0 || staging[i+7] > 1 ||
        staging[i+8] < 0 || staging[i+8] > 1) return null;
  }
  const bytes = new Uint8Array(staging.buffer, staging.byteOffset, staging.length / 11 * staticStride);
  for (let i = 0, out = 0; i < staging.length; i += 11, out += 7) {
    // Store a per-wall seed in the spare color channel. Project with the original
    // normal: even slight quantization can put the two ends of a long wall in
    // different integer bins, splitting one window into two lighting states.
    const wall = staging[i+10] <= -frontageMaterial.origin
      ? Math.floor((staging[i] * staging[i+3] + staging[i+2] * staging[i+5]) * .73 + .379) : 255;
    staging[out] = staging[i];
    staging[out+1] = staging[i+1];
    staging[out+2] = staging[i+2];
    const k = out * 4 + 12;
    // Read each source channel before overwriting it, including the first vertex.
    bytes[k] = Math.round(staging[i+3] * 127);
    bytes[k+1] = Math.round(staging[i+4] * 127);
    bytes[k+2] = Math.round(staging[i+5] * 127);
    bytes[k+3] = 0;
    bytes[k+4] = Math.round(staging[i+6] * 255);
    bytes[k+5] = Math.round(staging[i+7] * 255);
    bytes[k+6] = Math.round(staging[i+8] * 255);
    bytes[k+7] = wall;
    staging[out+5] = staging[i+9];
    staging[out+6] = staging[i+10];
  }
  return bytes;
}

/**
 * Reuse the 16 bytes per vertex freed by packing for a remap and a bounded
 * hash table. A collision can only miss a reuse opportunity. Every match
 * must agree bit-for-bit on all attributes read by that material. Apply the
 * same remap to both LODs without changing any draw ranges or triangle order.
 * @param {Float32Array} staging @param {Uint32Array} indices @param {number} material
 * @param {number[]|null} [layers] Layer boundaries, remapped in place for gl_VertexID.
 */
export function packStaticMesh(staging, indices, material, layers=null) {
  const bytes = compactStaticVertices(staging);
  if (!bytes) return null;
  const count = bytes.length / staticStride;
  // Ground and paving use world coordinates. Foliage uses the solid shader
  // in the main view, so keep any special facade or rock codes there.
  let uv = material !== 1 && material !== 4 && material !== 6;
  if (material === 6) {
    for (let i = 5; i < count*7; i += 7) {
      if (staging[i] < 0 || staging[i] > 1 || staging[i+1] < 0 || staging[i+1] > 1) { uv = true; break; }
    }
  }
  const width = uv ? 7 : 5;
  if (!count) return { data: bytes, stride: width*4 };
  const words = new Uint32Array(staging.buffer, staging.byteOffset, staging.length);
  const remap = words.subarray(count*7, count*8);
  const table = words.subarray(count*8, count*8 + 2**Math.ceil(Math.log2(count)));
  table.fill(0);
  let used = 0, layer=0, first=0;
  // The packed prefix and source share one buffer. Read all words once,
  // before writing the destination. Keep the original FNV order so even
  // collisions in this one-slot table produce identical vertex indices.
  for (let i = 0, at = 0; i < count; i++, at += 7) {
    while(layers && i===layers[layer]) {
      layers[layer++]=first=used;
    }
    const x = words[at], y = words[at+1], z = words[at+2];
    const normal = words[at+3], color = words[at+4], u = words[at+5], v = words[at+6];
    let hash = Math.imul(x, 16777619);
    hash = Math.imul(hash ^ y, 16777619);
    hash = Math.imul(hash ^ z, 16777619);
    hash = Math.imul(hash ^ normal, 16777619);
    hash = Math.imul(hash ^ color, 16777619);
    if (uv) hash = Math.imul(Math.imul(hash ^ u, 16777619) ^ v, 16777619);
    const slot = (hash ^ (hash >>> 16)) & (table.length-1);
    const prior = table[slot]-1, offset = prior * width;
    if (prior >= first && words[offset] === x && words[offset+1] === y && words[offset+2] === z &&
        words[offset+3] === normal && words[offset+4] === color &&
        (!uv || (words[offset+5] === u && words[offset+6] === v))) {
      remap[i] = prior;
      continue;
    }
    const dest = used * width;
    if (dest !== at) {
      words[dest] = x;
      words[dest+1] = y;
      words[dest+2] = z;
      words[dest+3] = normal;
      words[dest+4] = color;
      if (uv) { words[dest+5] = u; words[dest+6] = v; }
    }
    remap[i] = used++;
    table[slot] = used;
  }
  if (layers) while(layer<layers.length) layers[layer++]=used;
  for (let i = 0; i < indices.length; i++) indices[i] = remap[indices[i]];
  return { data: bytes.subarray(0, used*width*4), stride: width*4 };
}

/** @param {WebGL2RenderingContext} gl @param {number} [stride] */
export function enableStaticAttributes(gl, stride = staticStride) {
  for (let index = 0; index < 3; index++) gl.enableVertexAttribArray(index);
  gl.vertexAttribPointer(0, 3, gl.FLOAT, false, stride, 0);
  gl.vertexAttribPointer(1, 4, gl.BYTE, true, stride, 12);
  gl.vertexAttribPointer(2, 4, gl.UNSIGNED_BYTE, true, stride, 16);
  if (stride === staticStride) {
    gl.enableVertexAttribArray(3);
    gl.vertexAttribPointer(3, 2, gl.FLOAT, false, stride, 20);
  }
}
