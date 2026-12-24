import { distantDetail } from '../data/map-assets.js';
import { releaseStaging } from './mesh-resources.js';
import { distantIndexBuffer,solidProxies,terrainSpacing } from './distant-detail.js';
import { clamp, identity, mix, multiply, transform } from '../core/math.js';
import { SceneShape, readShapeGeometry } from '../core/shape.js';
import { writeChannels } from '../core/mesh-channels.js';
import { seesBounds } from './static-visibility.js';
export { seesBounds, visibleStatic } from './static-visibility.js';

export function emptyBounds() {
  return { low: [Infinity, Infinity, Infinity], high: [-Infinity, -Infinity, -Infinity] };
}

export function addToBounds({ low, high }, vertices, start) {
  for (let axis = 0; axis < 3; axis++) {
    const coordinate = vertices[start + axis];
    low[axis] = Math.min(low[axis], coordinate);
    high[axis] = Math.max(high[axis], coordinate);
  }
}

export function shapeBounds(vertices) {
  const bounds = emptyBounds();
  for (let i = 0; i < vertices.length; i += 11) addToBounds(bounds, vertices, i);
  return bounds;
}

export function frustumPlanes(matrix, planes = []) {
  for (let axis = 0; axis < 3; axis++) {
    const a = planes[2*axis] ??= [0,0,0,0];
    const b = planes[2*axis+1] ??= [0,0,0,0];
    for (let j = 0; j < 4; j++) {
      const w = matrix[4*j+3], v = matrix[4*j+axis];
      a[j] = w - v;
      b[j] = w + v;
    }
  }
  return planes;
}

// Only a scene upload may consume its independent layers. Narrow binary64
// forward in its own storage, then fill the gaps. A write-only layer can
// already have the final precision and transfer directly into the result.
// Borrowed layers, course meshes and inspection calls remain read-only.
function stageVertices(sources, lengths, consume) {
  const total = lengths.reduce((sum, length) => sum + length, 0);
  const shared = consume && sources[0].sharedUpload;
  if (shared) {
    // The three writers already occupy their final offsets on a repeat
    // visit. If a layer grew past its slice, later data must not be
    // overwritten before it has been copied to the new destination.
    const fits = total*4 <= shared.byteLength && sources.every(source =>
      !source.sharedUpload || source.vertices.buffer === shared);
    const result = fits ? new Float32Array(shared,0,total) : new Float32Array(total);
    let cursor = 0;
    for (const [i,source] of sources.entries()) {
      const v = source.vertices;
      if (v.buffer !== result.buffer || v.byteOffset !== cursor*4) result.set(v,cursor);
      cursor += lengths[i];
      if (source instanceof SceneShape) {
        source.vertices = [];
        source.sharedUpload = undefined;
      }
    }
    if (!fits) releaseStaging(new Uint8Array(shared));
    return result;
  }
  let owner = consume ? sources.findIndex(source => source instanceof SceneShape &&
    source.vertices.buffer.byteLength >= total * Float32Array.BYTES_PER_ELEMENT) : -1;
  if (owner < 0 && consume && ArrayBuffer.prototype.transferToFixedLength) {
    owner = sources.findIndex(source => source instanceof SceneShape && source.vertices instanceof Float32Array);
  }
  let vertices;
  if (owner < 0) vertices = new Float32Array(total);
  else {
    const data = sources[owner].vertices;
    const buffer = data.buffer;
    if (data instanceof Float64Array) {
      const narrow = new Float32Array(buffer, 0, data.length);
      for (let i = 0; i < data.length; i++) narrow[i] = data[i];
    }
    // WebGL uploads need a fixed backing store.
    const trim = sources[owner].exclusive && data instanceof Float64Array && buffer.transferToFixedLength && buffer.byteLength > total * 4;
    vertices = trim || buffer.resizable || buffer.byteLength < total * 4
      ? new Float32Array(buffer.transferToFixedLength(total * 4))
      : new Float32Array(buffer, 0, total);
    if (owner) vertices.copyWithin(lengths.slice(0, owner).reduce((a,b) => a+b, 0), 0, lengths[owner]);
  }
  let position = 0;
  for (const [i, source] of sources.entries()) {
    if (i !== owner) {
      if (source.channels) writeChannels(source.channels, vertices, position);
      else vertices.set(source.vertices, position);
    }
    if (consume && source instanceof SceneShape) {
      if (i !== owner) releaseStaging(source.vertices);
      source.vertices = [];
    }
    position += lengths[i];
  }
  return vertices;
}

// Keep the inner loop independent of the source storage, material and GPU.
// The same cell table is shared across layers, in first-hit order.
function countCells(vertices, indices, base, span, panorama, layerKey, cellsByKey, cells, triangleCells, triangle) {
  let cell;
  for (let i = 0; i < indices.length; i += 3) {
    const a = (indices[i] + base) * 11, b = (indices[i + 1] + base) * 11, c = (indices[i + 2] + base) * 11;
    const ax = vertices[a], bx = vertices[b], cx = vertices[c];
    const az = vertices[a+2], bz = vertices[b+2], cz = vertices[c+2];
    const key = panorama ? Infinity : layerKey +
      Math.floor((ax + bx + cx) / span) * 4096 + Math.floor((az + bz + cz) / span);
    // Consecutive triangles usually belong to one object in one cell.
    if (!cell || key !== cell.key) {
      cell = cellsByKey.get(key);
      if (!cell) {
        cell = { key, number: cells.length, count: 0, cursor: 0, bounds: emptyBounds() };
        cellsByKey.set(key, cell);
        cells.push(cell);
      }
    }
    triangleCells[triangle++] = cell.number;
    cell.count += 3;
    const {low, high} = cell.bounds;
    const ay = vertices[a+1], by = vertices[b+1], cy = vertices[c+1];
    low[0] = Math.min(low[0], ax, bx, cx);
    high[0] = Math.max(high[0], ax, bx, cx);
    low[1] = Math.min(low[1], ay, by, cy);
    high[1] = Math.max(high[1], ay, by, cy);
    low[2] = Math.min(low[2], az, bz, cz);
    high[2] = Math.max(high[2], az, bz, cz);
  }
  return triangle;
}

/** @param {{solid?:boolean,detail?:object,model?:Float32Array,terrainStep?:number|'auto'}|null} [lod]
 * @param {import('../core/shape.js').Shape|null} [horizon] */
export function meshCells(gpu, shapes, material = 0, cellWidth = 32, lod = null, consume = false, horizon = null) {
  const cellsByKey = new Map();
  const cells = [];
  const sources = shapes.map(readShapeGeometry);
  const lengths = sources.map(shape => shape.channels ? shape.channels[0].ids.length * 11 : shape.vertices.length);
  // Keep the original road, paving, water order, even inside one spatial cell.
  const layers = material===8 ? [lengths[0]/11, (lengths[0]+lengths[1])/11] : null;
  const count = sources.reduce((sum, shape) => sum + shape.indices.length, 0);
  if (!count) return [];
  const crowns = new Map();
  const detail=lod?.detail ?? distantDetail;
  if (lod && !lod.solid) {
    let base = 0;
    for (const [i, shape] of shapes.entries()) {
      for (const ring of shape.lodEllipsoids ?? []) {
        if (ring.lon > detail.minColumns || ring.lat > detail.minRows) crowns.set(base + ring.start, ring);
      }
      base += lengths[i] / 11;
    }
  }
  const vertices = stageVertices(sources, lengths, consume);
  const combined = crowns.size || lod?.terrainStep || lod?.solid ? new Uint32Array(count * 2) : null;
  const packedIndices = combined ? combined.subarray(0, count) : new Uint32Array(count);
  const triangleCells = new Uint32Array(count / 3);
  let position = 0, triangle = 0;
  const span = 3 * cellWidth;
  // Count each cell's indices and retain one cell number per triangle for the packing pass.
  for (const [layer, shape] of sources.entries()) {
    const { indices } = shape, base = position / 11;
    const panorama = shapes[layer]===horizon;
    position += lengths[layer];
    triangle = countCells(vertices, indices, base, span, panorama, layers ? layer*2**30 : 0,
      cellsByKey, cells, triangleCells, triangle);
  }
  let first = 0;
  const ordered = cells.slice().sort((a,b)=>a.key-b.key);
  const ranges = ordered.map(cell => {
    const { count, bounds } = cell;
    cell.cursor = first;
    const range = { offset: first * Uint32Array.BYTES_PER_ELEMENT, count, bounds };
    first += count;
    return range;
  });
  position = 0;
  triangle = 0;
  for (const [layer, { indices }] of sources.entries()) {
    const base = position / 11;
    for (let i = 0; i < indices.length; i += 3) {
      const cell = cells[triangleCells[triangle++]];
      packedIndices[cell.cursor++] = indices[i] + base;
      packedIndices[cell.cursor++] = indices[i + 1] + base;
      packedIndices[cell.cursor++] = indices[i + 2] + base;
    }
    if (consume && sources[layer] instanceof SceneShape) sources[layer].releaseIndices();
    position += lengths[layer];
  }
  releaseStaging(triangleCells);
  if(gpu.radiance&&(material===0||material===6)){
    const end=horizon&&ranges.at(-1)?.bounds&&cellsByKey.has(Infinity)?ranges.at(-1).offset/4:count;
    gpu.radiance.rasterize(vertices,packedIndices,end,material);
    if (gpu.radianceOnly) {
      releaseStaging(vertices);
      releaseStaging(packedIndices);
      return [];
    }
  }
  const step=lod?.terrainStep==='auto'?terrainSpacing(vertices,packedIndices):lod?.terrainStep;
  const buffers=lod?.solid ? solidProxies(vertices,packedIndices,ranges,combined,detail,!!horizon,!!gpu.collectPage) : combined
    ? distantIndexBuffer(vertices, packedIndices, ranges, crowns, step ?? 0, combined,detail)
    : { indices: packedIndices, distant: new Map() };
  if (gpu.collectPage) {
    gpu.collectPage(vertices,buffers,ranges,ordered);
    return [];
  }
  const owner = new gpu.Mesh({ vertices, indices: buffers.indices, cellBuffer: true, layers }, material);
  const { vao, texture } = owner;
  return ranges.map(range => {
    const mesh = { ...range, vao, texture, material, owner };
    const far = buffers.distant.get(range);
    if (far) mesh.distantEntry = [{ ...mesh, ...far }, lod.model];
    return mesh;
  });
}

export function waterReflectionArea(camera, frustum, lakes) {
  let left = Infinity, bottom = Infinity, right = -Infinity, top = -Infinity;
  const extend = ([x, y, , w]) => {
    left = Math.min(left, x / w); right = Math.max(right, x / w);
    bottom = Math.min(bottom, y / w); top = Math.max(top, y / w);
  };
  for (const lake of lakes) {
    if (Math.hypot(lake.x - camera.eye[0], lake.z - camera.eye[2]) >= 116 || !seesBounds(frustum, lake)) continue;
    const { low, high } = lake, y = low[1];
    const corners = [[low[0], y, low[2]], [high[0], y, low[2]], [high[0], y, high[2]], [low[0], y, high[2]]]
      .map(p => transform(camera.vp, p));
    // Clip the perimeter at the near plane before dividing by clip-space w.
    for (let i = 0; i < corners.length; i++) {
      const a = corners[i], b = corners[(i + 1) % corners.length];
      const da = a[2] + a[3], db = b[2] + b[3];
      if (da >= 0) extend(a);
      if ((da < 0) !== (db < 0)) extend(a.map((v, j) => mix(v, b[j], da / (da - db))));
    }
  }
  if (left === Infinity) return null;
  const pad = .030;
  left = clamp(left - pad, -1, 1); right = clamp(right + pad, -1, 1);
  bottom = clamp(bottom - pad, -1, 1); top = clamp(top + pad, -1, 1);
  if (right <= left || top <= bottom) return null;
  return { left, right, bottom, top };
}

export function reflectionCrop(projection, area, width, height) {
  const x0 = Math.max(0, Math.floor((area.left * .5 + .5) * width) - 2);
  const y0 = Math.max(0, Math.floor((area.bottom * .5 + .5) * height) - 2);
  const x1 = Math.min(width, Math.ceil((area.right * .5 + .5) * width) + 2);
  const y1 = Math.min(height, Math.ceil((area.top * .5 + .5) * height) + 2);
  const crop = identity(), w = x1 - x0, h = y1 - y0;
  crop[0] = width / w; crop[5] = height / h;
  crop[12] = (width - x0 - x1) / w; crop[13] = (height - y0 - y1) / h;
  return { x: x0, y: y0, width: w, height: h, planes: frustumPlanes(multiply(crop, projection)) };
}
