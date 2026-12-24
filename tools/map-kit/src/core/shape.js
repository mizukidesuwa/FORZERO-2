import { TAU, UP, cross, dot, length, normalize, placement, rgb, scale, subtract, transform } from './math.js';
import { sceneStorage } from '../data/map-assets.js';

const ellipsoidAngles = new Map();
const tubeAngles = new Map();
const faces = [
  [4, 5, 6, 7, [0, 0, 1]], [1, 0, 3, 2, [0, 0, -1]],
  [0, 4, 7, 3, [-1, 0, 0]], [5, 1, 2, 6, [1, 0, 0]],
  [3, 7, 6, 2, UP], [0, 1, 5, 4, [0, -1, 0]]
];

function circle(sides) {
  let angles = tubeAngles.get(sides);
  if (!angles) {
    angles = Array.from({ length: sides + 1 }, (_, i) => {
      const angle = TAU * i / sides;
      return [Math.cos(angle), Math.sin(angle)];
    });
    tubeAngles.set(sides, angles);
  }
  return angles;
}

function sphereAngles(longitudes, latitudes) {
  const key = longitudes + '/' + latitudes;
  if (!ellipsoidAngles.has(key)) {
    const azimuths = circle(longitudes);
    const rings = Array.from({ length: latitudes + 1 }, (_, i) => {
      const angle = Math.PI * i / latitudes;
      return [Math.cos(angle), Math.sin(angle)];
    });
    ellipsoidAngles.set(key, { azimuths, rings });
  }
  return ellipsoidAngles.get(key);
}

// Only the scene writer consumes these vectors synchronously and never
// retains them. Editable shapes and user-defined sinks still get fresh points.
function placeVertex(m, x, y, z, w, out = []) {
  out[0] = m[0]*x + m[4]*y + m[8]*z + m[12]*w;
  out[1] = m[1]*x + m[5]*y + m[9]*z + m[13]*w;
  out[2] = m[2]*x + m[6]*y + m[10]*z + m[14]*w;
  out[3] = w;
  return out;
}

/**
 * Visit the 18 quads and 8 triangles in mesh order, before placement.
 * @param {number[]} dimensions
 * @param {number} bevelFraction
 * @param {(face:number[][], normal:number[])=>void} visit
 */
export function beveledBoxFaces(dimensions, bevelFraction, visit) {
  const half = scale(dimensions, .5);
  const bevel = Math.min(...dimensions) * bevelFraction;
  const inner = half.map(value => value - bevel);
  const axes = [0, 1, 2], signs = [-1, 1];
  const corner = (direction, face) => direction.map((sign, axis) => sign * (axis === face ? half[axis] : inner[axis]));
  const emit = face => {
    const [a, b, c] = face;
    let normal = normalize(cross(subtract(b, a), subtract(c, a)));
    if (dot(a, normal) < 0) {
      face.reverse();
      normal = scale(normal, -1);
    }
    visit(face, normal);
  };
  for (const axis of axes) {
    const a = (axis + 1) % 3, b = (axis + 2) % 3;
    const point = (along, first, second, face) => {
      const direction = [];
      direction[axis] = along;
      direction[a] = first;
      direction[b] = second;
      return corner(direction, face);
    };
    for (const sign of signs) {
      emit([point(sign, -1, -1, axis), point(sign, 1, -1, axis), point(sign, 1, 1, axis), point(sign, -1, 1, axis)]);
    }
    for (const u of signs) for (const v of signs) {
      emit([point(-1, u, v, a), point(1, u, v, a), point(1, u, v, b), point(-1, u, v, b)]);
    }
  }
  for (const x of signs) for (const y of signs) for (const z of signs) {
    emit(axes.map(face => corner([x, y, z], face)));
  }
}

export class Shape {
  constructor() {
    this.vertices = [];
    this.indices = [];
  }

  clearGeometry() {
    this.vertices.length = this.indices.length = 0;
  }

  vertex(p, n, c, u = 0, v = 0) {
    const index = this.vertices.length / 11;
    this.vertices.push(p[0], p[1], p[2], n[0], n[1], n[2], c[0], c[1], c[2], u, v);
    return index;
  }

  /**
   * @param {number[]} a
   * @param {number[]} b
   * @param {number[]} c
   * @param {string | number[]} color
   * @param {number[]} [normal]
   * @param {[number, number][] | null} [uvs]
   */
  triangle(a, b, c, color, normal = UP, uvs = null) {
    const tint = rgb(color);
    const start = uvs
      ? this.vertex(a, normal, tint, uvs[0][0], uvs[0][1])
      : this.vertex(a, normal, tint);
    if (uvs) {
      this.vertex(b, normal, tint, uvs[1][0], uvs[1][1]);
      this.vertex(c, normal, tint, uvs[2][0], uvs[2][1]);
    } else {
      this.vertex(b, normal, tint);
      this.vertex(c, normal, tint);
    }
    (this.indexWriter ?? this.indices).push(start, start + 1, start + 2);
  }

  quad(a, b, c, d, color, normal = UP) {
    const tint = rgb(color);
    const start = this.vertex(a, normal, tint, 0, 0);
    this.vertex(b, normal, tint, 1, 0);
    this.vertex(c, normal, tint, 1, 1);
    this.vertex(d, normal, tint, 0, 1);
    (this.indexWriter ?? this.indices).push(start, start + 1, start + 2, start, start + 2, start + 3);
  }

  box(center, dimensions, color, yaw = 0, roll = 0) {
    const x = dimensions[0]*.5, y = dimensions[1]*.5, z = dimensions[2]*.5;
    const scratch = this.scratch, m = placement(center, 0, yaw, roll, scratch?.matrix);
    const p = scratch?.corners ?? [];
    for (let i=0; i<8; i++) {
      const corner = i & 3;
      p[i] = placeVertex(m, corner===1 || corner===2 ? x : -x, corner<2 ? -y : y, i<4 ? -z : z, 1, p[i]);
    }
    for (const [a, b, c, d, n] of faces) {
      this.quad(p[a], p[b], p[c], p[d], color, placeVertex(m, n[0], n[1], n[2], 0, scratch?.normal));
    }
  }

  beveledBox(center, dimensions, color, bevelFraction, yaw = 0, roll = 0) {
    const pose = placement(center, 0, yaw, roll);
    beveledBoxFaces(dimensions, bevelFraction, (face, normal) => {
      const [p, q, r, s] = face.map(point => transform(pose, point));
      const direction = transform(pose, normal, 0);
      if (s) this.quad(p, q, r, s, color, direction);
      else this.triangle(p, q, r, color, direction);
    });
  }

  ellipsoid(p, radii, color, lon = 10, lat = 6, roll = 0, yaw = 0) {
    const scratch = this.scratch, m = placement(p, 0, yaw, roll, scratch?.matrix);
    const start = (scratch ? this.used : this.vertices.length) / 11;
    if (this.lodEllipsoids) this.lodEllipsoids.push({ start, lon, lat });
    const c = rgb(color);
    const [rx, ry, rz] = radii, { azimuths, rings } = sphereAngles(lon, lat);
    const indices = this.indexWriter ?? this.indices;
    for (let j = 0; j <= lat; j++) {
      const [y, ring] = rings[j];
      for (let i = 0; i <= lon; i++) {
        const [cos, sin] = azimuths[i], x = cos * ring, z = sin * ring;
        const nx = x/rx, ny = y/ry, nz = z/rz;
        const inv = 1 / Math.max(Math.hypot(nx, ny, nz), 1e-8);
        this.vertex(placeVertex(m, x*rx, y*ry, z*rz, 1, scratch?.point),
          placeVertex(m, nx*inv, ny*inv, nz*inv, 0, scratch?.normal), c);
        if (j && i) {
          const d = start + j * (lon + 1) + i;
          const a = d - lon - 2;
          if (j > 1) indices.push(a, a + 1, d);
          if (j < lat) indices.push(a, d, d - 1);
        }
      }
    }
  }

  tube(a, b, r1, r2, color, sides = 9, capped = true) {
    const delta = subtract(b,a), axis = normalize(delta);
    const u = normalize(cross(axis, Math.abs(axis[1]) > .85 ? [0, 0, 1] : UP));
    const v = cross(axis, u);
    const c = rgb(color);
    const scratch = this.scratch;
    const start = (scratch ? this.used : this.vertices.length) / 11;
    const taper = (r1 - r2) / Math.max(length(delta), 0.001);
    const bottom = scratch?.bottom ?? [], top = scratch?.top ?? [], ring = circle(sides);
    const indices = this.indexWriter ?? this.indices;
    for (let i = 0; i <= sides; i++) {
      const cos = ring[i][0], sin = ring[i][1];
      const x=u[0]*cos+v[0]*sin, y=u[1]*cos+v[1]*sin, z=u[2]*cos+v[2]*sin;
      const nx=x+axis[0]*taper, ny=y+axis[1]*taper, nz=z+axis[2]*taper;
      const inv = 1 / Math.max(Math.hypot(nx, ny, nz), 1e-8);
      const normal = scratch?.sideNormal ?? [];
      normal[0]=nx*inv; normal[1]=ny*inv; normal[2]=nz*inv;
      const lower = bottom[i] ??= [], upper = top[i] ??= [];
      lower[0]=a[0]+x*r1; lower[1]=a[1]+y*r1; lower[2]=a[2]+z*r1;
      upper[0]=b[0]+x*r2; upper[1]=b[1]+y*r2; upper[2]=b[2]+z*r2;
      this.vertex(lower, normal, c);
      this.vertex(upper, normal, c);
      if (i > 0) {
        const current = start + i * 2;
        indices.push(current - 2, current, current + 1, current - 2, current + 1, current - 1);
      }
    }
    if (capped) {
      const down = scale(axis, -1);
      for (let i = 1; i <= sides; i++) {
        this.triangle(a, bottom[i], bottom[i - 1], c, down);
        this.triangle(b, top[i - 1], top[i], c, axis);
      }
    }
  }

  torus(radius, thickness, color, segments = 48, slices = 7, squash = 1) {
    const start = this.vertices.length / 11;
    const c = rgb(color);
    for (let i = 0; i <= segments; i++) {
      const a = TAU * i / segments;
      const x = Math.cos(a), y = Math.sin(a);
      for (let j = 0; j <= slices; j++) {
        const angle = TAU * j / slices;
        const out = Math.cos(angle);
        const r = radius + thickness * out;
        const side = Math.sin(angle);
        this.vertex([r * x, r * y, thickness * side * squash], [x * out, y * out, side], c);
        if (i && j) {
          const d = start + i * (slices + 1) + j;
          const b = d - slices - 1;
          this.indices.push(b - 1, b, d, b - 1, d, d - 1);
        }
      }
    }
  }
}

/** @typedef {{vertices: Float64Array, indices: Uint32Array, channels?: import('./mesh-channels.js').Channel[]}} PreparedGeometry */

/**
 * Read an immutable layer without expanding it into the editable Shape arrays.
 * @template {{vertices: ArrayLike<number>, indices: ArrayLike<number>, borrowedGeometry?: PreparedGeometry | null, uploadLayer?: SceneShape | null}} T
 * @param {T} shape
 * @returns {T | PreparedGeometry | SceneShape}
 */
export function readShapeGeometry(shape) {
  if (shape instanceof PreparedShape) shape.finishPrefix();
  return shape.borrowedGeometry ?? shape.uploadLayer ?? shape;
}

// Private upload layers append triangles into uint32 storage. Like vertices,
// a borrowed index prefix must be read again after extending a layer.
class UploadIndices {
  /** @param {number} count */
  constructor(count) {
    this.used = 0;
    this.storage = new Uint32Array(count);
    this.append = this.push.bind(this);
  }

  /** @param {number} end */
  grow(end) {
    const old = this.storage;
    const length = Math.max(end, sceneStorage.blockVertices * 3, Math.ceil(old.length * 1.5));
    const next = old.buffer.transfer
      ? new Uint32Array(old.buffer.transfer(length * Uint32Array.BYTES_PER_ELEMENT))
      : new Uint32Array(length);
    if (!old.buffer.transfer) next.set(old);
    this.storage = next;
    return next;
  }

  push(a, b, c, d, e, f) {
    const at = this.used, n = arguments.length, end = at + n;
    const data = end <= this.storage.length ? this.storage : this.grow(end);
    if (n === 3 || n === 6) {
      data[at] = a; data[at+1] = b; data[at+2] = c;
      if (n === 6) { data[at+3] = d; data[at+4] = e; data[at+5] = f; }
    } else {
      for (let i = 0; i < n; i++) data[at+i] = arguments[i];
    }
    this.used = end;
    return end;
  }

  read() {
    if (this.view?.length !== this.used) {
      this.view = Object.assign(this.storage.subarray(0, this.used), { push: this.append });
    }
    return this.view;
  }
}

// Large world layers stream directly into double-precision staging buffers.
// Only the live prefix is visible. Re-read it after extending a layer, as a
// growth step may have replaced the backing allocation.
export class SceneShape extends Shape {
  scratch = { matrix: new Float32Array(16), point: [], normal: [], sideNormal: [], corners: [], bottom: [], top: [] };

  /** @param {ArrayLike<number>} values */
  set vertices(values) {
    this.exclusive = false;
    this.storage = new Float64Array(values);
    this.used = values.length;
    this.view = this.storage;
  }

  /** Only for exclusive, short-lived scene layers. Providers can opt in
   * to final float precision for write-only solids. Collision, editing and
   * procedural work always retain double precision.
   * @param {number} count @param {boolean} visualOnly @param {number} [indices] @param {boolean} [fixed]
   * @param {Float32Array} [slice] Non-overlapping part of the final solid vertex buffer.
   * @param {Float64Array} [owned] Private fixed storage for in-place foliage expansion. */
  beginUpload(count, visualOnly, indices = 0, fixed = false, slice, owned) {
    const Type = visualOnly ? Float32Array : Float64Array;
    const limit = (visualOnly ? sceneStorage.visualReserve : sceneStorage.reserveVertices) * 11 * Type.BYTES_PER_ELEMENT;
    this.exclusive = !slice;
    this.sharedUpload = slice?.buffer;
    this.indexWriter = new UploadIndices(indices);
    let storage = slice ?? owned;
    if (!slice && !count && !fixed && ArrayBuffer.prototype.resize && ArrayBuffer.prototype.transferToFixedLength) {
      // A browser may refuse the virtual reservation before any pages are used.
      try { storage = new Type(new ArrayBuffer(0, { maxByteLength: limit })); }
      catch (error) { if (!(error instanceof RangeError)) throw error; }
    }
    this.storage = storage ?? new Type(count * 11);
    this.used = 0;
    this.view = this.storage.subarray(0, 0);
  }

  /** @returns {Float64Array | Float32Array} */
  get vertices() {
    if (this.view.length !== this.used) this.view = this.storage.subarray(0, this.used);
    return this.view;
  }

  get indices() { return this.indexWriter?.read() ?? this.editableIndices; }
  set indices(value) {
    this.indexWriter = null;
    this.editableIndices = value;
  }

  /** Truncate the live index prefix after an in-place foliage remap.
   * @param {number} length */
  truncateIndices(length) {
    if (this.indexWriter) this.indexWriter.used = length;
    else this.indices.length = length;
  }

  releaseIndices() {
    this.indexWriter?.storage.buffer.transfer?.(0);
    this.indexWriter = null;
  }

  clearGeometry() {
    this.releaseIndices();
    this.sharedUpload = undefined;
    this.editableIndices.length = 0;
    if (this.exclusive && this.storage.byteLength) this.storage.buffer.transfer?.(0);
    this.vertices = [];
  }

  /** Reserve a contiguous prefix for indexed copies, followed by normal vertex emission.
   * @param {number} count @param {number} [capacity] @returns {Float64Array} */
  resizeVertices(count, capacity = count) {
    const used = count * 11;
    if (capacity < count) throw new RangeError('Insufficient vertex capacity');
    if (capacity * 11 > this.storage.length) {
      const buffer = this.storage.buffer;
      if (this.exclusive && buffer.transferToFixedLength && this.storage instanceof Float64Array) {
        this.storage = new Float64Array(buffer.transferToFixedLength(capacity * 11 * Float64Array.BYTES_PER_ELEMENT));
        if (used > this.used) this.storage.fill(0, this.used, used);
      } else {
        const next = new Float64Array(capacity * 11);
        next.set(this.vertices);
        if (this.exclusive) buffer.transfer?.(0);
        this.storage = next;
      }
    } else if (used > this.used) this.storage.fill(0, this.used, used);
    this.used = used;
    this.view = this.storage.subarray(0, used);
    return this.view;
  }

  /** Keep allocation and fallback work out of the vertex writer. */
  growStorage(minimum = this.used + 11) {
    const data = this.storage, buffer = data.buffer;
    const step = sceneStorage.blockVertices * 11;
    const bytes = Math.max(minimum, this.used + step) * data.BYTES_PER_ELEMENT;
    if (buffer.resizable && bytes <= buffer.maxByteLength) {
      buffer.resize(bytes);
      return data;
    }
    const Type = data instanceof Float32Array ? Float32Array : Float64Array;
    const length = Math.max(minimum, step, Math.ceil(this.used * 1.5 / 11) * 11);
    const transfer = this.exclusive && buffer.transferToFixedLength;
    const next = transfer ? new Type(buffer.transferToFixedLength(length * data.BYTES_PER_ELEMENT)) : new Type(length);
    if (!transfer) next.set(data);
    this.storage = next;
    return next;
  }

  /** @param {number[]} p @param {number[]} n @param {number[]} c
   * @param {number} [u] @param {number} [v] @returns {number} */
  vertex(p, n, c, u = 0, v = 0) {
    const i = this.used;
    const data = i + 11 <= this.storage.length ? this.storage : this.growStorage();
    data[i] = p[0]; data[i+1] = p[1]; data[i+2] = p[2];
    data[i+3] = n[0]; data[i+4] = n[1]; data[i+5] = n[2];
    data[i+6] = c[0]; data[i+7] = c[1]; data[i+8] = c[2];
    data[i+9] = u; data[i+10] = v;
    this.used += 11;
    return i / 11;
  }
}

/** @type {WeakMap<()=>void,{vertices:number,indices:number,extra:number,elements:number}>} */
const prefixSizes = new WeakMap();

// Complete prepared layers can borrow their retained source until a caller
// requests editable arrays. Ordinary dynamically generated Shapes stay unchanged.
export class PreparedShape extends Shape {
  constructor() {
    super();
    /** @type {PreparedGeometry | null} */
    this.borrowedGeometry = null;
    /** @type {SceneShape | null} */
    this.uploadLayer = null;
    this.surfaceCapacity = 0;
    /** @type {{draw:()=>void, head:SceneShape, capacity:number} | null} */
    this.prefix = null;
  }

  // Generated roads can use the same private binary64 writer as scene
  // solids. A complete prepared layer still takes priority and is never
  // consumed as staging. Inspection and editing retain the plain arrays.
  /** @param {number} count @param {number} [indices] @param {boolean} [visualOnly]
   * @param {number} [surfaceCapacity] Final vertex capacity reserved only when paving is needed. */
  beginUpload(count, indices = 0, visualOnly = false, surfaceCapacity = 0) {
    this.surfaceCapacity = surfaceCapacity;
    this.uploadLayer = new SceneShape();
    this.uploadLayer.beginUpload(count, visualOnly, indices);
  }

  /** Delay a self-contained, deterministic visual surface until the first
   * geometry read. Later primitives use local indices until that point.
   * @param {()=>void} draw Only writes to this layer, with no random draws. */
  visualPrefix(draw) {
    const layer = this.uploadLayer;
    if (!layer || !(layer.storage instanceof Float32Array) || this.prefix) {
      draw();
      return;
    }
    // A small terrain patch may precede the paving. Collision sampling
    // can still read that patch while subsequent markings use a new writer.
    this.prefix = { draw, head:layer, capacity:this.surfaceCapacity };
    const size = prefixSizes.get(draw);
    this.beginUpload(size?.extra ?? 0,size?.elements,true);
  }

  /** Restore source order before any consumer reads vertices or indices. */
  finishPrefix() {
    const prefix = this.prefix, suffix = this.uploadLayer;
    if (!prefix || !suffix) return;
    const {draw, head:combined} = prefix;
    this.prefix = null;
    let vertices = suffix.vertices;
    const indices = suffix.indices;
    this.uploadLayer = combined;
    let joined;
    try {
      const size = prefixSizes.get(draw);
      const writer = combined.indexWriter;
      // At this point the solids and trees have already been submitted.
      // Move just the small terrain prefix into a WebGL-compatible store
      // instead of copying the whole draped surface on final upload.
      if (prefix.capacity && suffix.exclusive && vertices.length && vertices.buffer.transferToFixedLength) {
        // Borrow the end of the final store for the existing suffix. Expose
        // only the free prefix to the emitter. On overflow growStorage copies
        // the prefix to private storage and cannot detach the live suffix.
        const limit=Math.max(prefix.capacity*11-vertices.length,combined.used,(size?.vertices??0)*11);
        const length=limit+vertices.length;
        joined=new Float32Array(vertices.buffer.transferToFixedLength(length*4));
        joined.copyWithin(limit,0,length-limit);
        vertices=joined.subarray(limit);
        joined.set(combined.vertices);
        combined.storage.buffer.transfer?.(0);
        combined.storage=joined.subarray(0,limit);
        combined.exclusive=false;
        combined.view=joined.subarray(0,combined.used);
      } else if (prefix.capacity && combined.storage.length < prefix.capacity*11) {
        const length = Math.max(prefix.capacity*11,(size?.vertices ?? 0)*11+vertices.length);
        const fixed = new Float32Array(length);
        fixed.set(combined.vertices);
        combined.storage.buffer.transfer?.(0);
        combined.storage = fixed;
        combined.view = fixed.subarray(0,combined.used);
      }
      if (size) {
        const total = size.vertices*11 + (joined ? 0 : vertices.length);
        if (total > combined.storage.length) combined.growStorage(total);
        if (size.indices + indices.length > writer.storage.length) writer.grow(size.indices + indices.length);
      }
      draw();
      if(joined && combined.storage.buffer===joined.buffer) combined.storage=joined;
      const base = combined.used/11;
      prefixSizes.set(draw, { vertices:base, indices:writer.used, extra:vertices.length/11, elements:indices.length });
      const length = combined.used + vertices.length;
      if (length > combined.storage.length) combined.growStorage(length);
      combined.storage.set(vertices, combined.used);
      combined.used = length;
      if (writer.used + indices.length > writer.storage.length) writer.grow(writer.used + indices.length);
      for (let i=0;i<indices.length;i++) writer.storage[writer.used++] = base + indices[i];
    } finally {
      if(joined){
        combined.exclusive=true;
        if(combined.storage.buffer!==joined.buffer)joined.buffer.transfer?.(0);
      }
      suffix.clearGeometry();
    }
  }

  get indexWriter() { return this.uploadLayer?.indexWriter; }

  // Only complete faces may address the temporary suffix. An explicit
  // vertex returns an absolute index, so resolve the prefix first.
  triangle(a,b,c,color,normal,uvs) {
    if (this.prefix) return this.uploadLayer.triangle(a,b,c,color,normal,uvs);
    return super.triangle(a,b,c,color,normal,uvs);
  }

  quad(a,b,c,d,color,normal) {
    if (this.prefix) return this.uploadLayer.quad(a,b,c,d,color,normal);
    return super.quad(a,b,c,d,color,normal);
  }

  vertex(p,n,c,u=0,v=0) {
    this.finishPrefix();
    if (this.uploadLayer) return this.uploadLayer.vertex(p,n,c,u,v);
    return super.vertex(p,n,c,u,v);
  }

  get vertices() {
    this.finishPrefix();
    if (this.uploadLayer) return this.uploadLayer.vertices;
    this.makeWritable();
    return this.editableVertices;
  }
  set vertices(value) { this.makeWritable(); this.editableVertices = value; }
  get indices() {
    this.finishPrefix();
    if (this.uploadLayer) return this.uploadLayer.indices;
    this.makeWritable();
    return this.editableIndices;
  }
  set indices(value) { this.makeWritable(); this.editableIndices = value; }

  makeWritable() {
    this.finishPrefix();
    const source = this.borrowedGeometry ?? this.uploadLayer;
    if (!source) return;
    this.editableVertices = Array.from(source.vertices);
    this.editableIndices = Array.from(source.indices);
    this.borrowedGeometry = null;
    this.uploadLayer = null;
  }

  /** Append an immutable source. Populated layers keep their existing vertex offsets.
   * @param {PreparedGeometry} source */
  appendPrepared(source) {
    if (this.uploadLayer) this.makeWritable();
    if (!this.borrowedGeometry && !this.editableVertices.length && !this.editableIndices.length) {
      this.borrowedGeometry = source;
      return;
    }
    this.makeWritable();
    const base = this.editableVertices.length / 11;
    for (const value of source.vertices) this.editableVertices.push(value);
    for (const index of source.indices) this.editableIndices.push(base + index);
  }

  clearGeometry() {
    this.prefix?.head.clearGeometry();
    this.prefix = null;
    this.borrowedGeometry = null;
    this.uploadLayer?.clearGeometry();
    this.uploadLayer = null;
    super.clearGeometry();
  }
}
