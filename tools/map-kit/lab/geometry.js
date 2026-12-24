// @ts-check
// Shared CPU geometry for the WebGL2 inspectors. Index offsets remain in source bytes.
class Layout {
  /** @type {Record<string,Attribute|Field>} */
  attributes={};
  /** @type {{layers?:number[],bounds:ReturnType<typeof shapeBounds>|null,packed:boolean,vertices:number}|undefined} */
  userData;
  /** @param {string} name @param {Field|Attribute} attr */
  setAttribute(name,attr){this.attributes[name]=attr;}
  /** @param {Attribute} index */
  setIndex(index){this.index=index;}
  /** @param {number} start @param {number} count */
  setDrawRange(start,count){this.drawRange={start,count};}
  dispose(){this.attributes={};this.index=null;}
}
class Attribute {
  /** @param {Int8Array|Uint8Array|Uint16Array|Uint32Array|Float32Array} array @param {number} itemSize */
  constructor(array,itemSize,normalized=false) {
    this.array=array;this.itemSize=itemSize;this.normalized=normalized;this.count=array.length/itemSize;
  }
}
class Field {
  /** @param {{array:Float32Array,stride:number,count:number,needsUpdate?:boolean}} data @param {number} itemSize @param {number} offset */
  constructor(data,itemSize,offset) {
    this.data=data;this.itemSize=itemSize;this.offset=offset;this.count=data.count;
    this.isInterleavedBufferAttribute=true;this.normalized=false;
  }
  /** @param {number} i */
  getX(i){return this.data.array[this.offset+i*this.data.stride];}
  /** @param {number} i */
  getY(i){return this.data.array[this.offset+i*this.data.stride+1];}
  /** @param {number} i */
  getZ(i){return this.data.array[this.offset+i*this.data.stride+2];}
  /** @param {number} i @param {number} x */
  setX(i,x){this.data.array[this.offset+i*this.data.stride]=x;}
  /** @param {number} i @param {number} y */
  setY(i,y){this.data.array[this.offset+i*this.data.stride+1]=y;}
}

import { readShapeGeometry } from '../src/core/shape.js';
import { writeChannels } from '../src/core/mesh-channels.js';
import { packStaticMesh } from '../src/render/static-vertices.js';
import { releaseStaging } from '../src/render/mesh-resources.js';
import { shapeBounds } from '../src/render/bounds.js';

// meshCells transfers its exclusive staging storage. Every other kind, including
// prepared worker geometry and editable rigs, remains borrowed for this call only.
/** @param {Parameters<typeof readShapeGeometry>[0]} shape @param {number} [material] @param {boolean} [dynamic] */
export function convert(shape, material, dynamic = false) {
  /** @type {{vertices:ArrayLike<number>,indices:ArrayLike<number>,cellBuffer?:boolean,layers?:number[],channels?:Parameters<typeof writeChannels>[0]}} */
  const source = readShapeGeometry(shape);
  const exclusive = source.cellBuffer === true;
  let v;
  if (source.channels) {
    v = new Float32Array(source.channels[0].ids.length * 11);
    writeChannels(source.channels, v);
  } else v = exclusive && source.vertices instanceof Float32Array ? source.vertices : new Float32Array(source.vertices);
  for(let i=0;i<source.indices.length;i++){
    const id=source.indices[i];
    if(!Number.isInteger(id)||id<0||id>=v.length/11)throw Error('Out of bounds source index '+id);
  }
  const indices = exclusive && source.indices instanceof Uint32Array ? source.indices : new Uint32Array(source.indices);
  const layers = source.layers?.slice();
  const n = v.length / 11;
  if (!Number.isInteger(n) || indices.length % 3) throw Error('Incomplete triangles or vertex data');
  for (let i = 0; i < indices.length; i++) {
    if (indices[i] >= n) throw Error('Out of bounds at index ' + i);
  }
  for (let i = 0; i < v.length; i++) if (!Number.isFinite(v[i])) throw Error('Non-finite vertex component ' + i);
  const bounds = exclusive || dynamic ? null : shapeBounds(v);
  const geometry = new Layout();
  const packed = exclusive && packStaticMesh(v, indices, material??0, layers);
  let vertices = n;
  if (packed) {
    // InterleavedBuffer has one component type. Preserve SNORM8 normals,
    // UNORM8 colors, the original facade seed and full precision UVs separately.
    const { data, stride } = packed;
    vertices = data.length / stride;
    const xyz = new Float32Array(vertices * 3), normals = new Int8Array(vertices * 3);
    const colors = new Uint8Array(vertices * 3), seed = new Uint8Array(vertices);
    const uv = stride === 28 && new Float32Array(vertices * 2);
    for (let i = 0, p = 0; i < vertices; i++, p += stride) {
      for (let j = 0; j < 3; j++) {
        xyz[i * 3 + j] = v[p / 4 + j];
        normals[i * 3 + j] = data[p + 12 + j];
        colors[i * 3 + j] = data[p + 16 + j];
      }
      seed[i] = data[p + 19];
      if (uv) { uv[i * 2] = v[p / 4 + 5]; uv[i * 2 + 1] = v[p / 4 + 6]; }
    }
    geometry.setAttribute('position', new Attribute(xyz, 3));
    geometry.setAttribute('normal', new Attribute(normals, 3, true));
    geometry.setAttribute('color', new Attribute(colors, 3, true));
    geometry.setAttribute('wallSeed', new Attribute(seed, 1));
    if (uv) geometry.setAttribute('uv', new Attribute(uv, 2));
    releaseStaging(v);
  } else {
    const buffer={array:v,count:n,stride:11,dynamic};
    for (const [name, size, start] of /** @type {const} */ ([['position',3,0],['normal',3,3],['color',3,6],['uv',2,9]])) {
      geometry.setAttribute(name, new Field(buffer, size, start));
    }
  }
  const index = vertices <= 65535 ? new Uint16Array(indices) : indices;
  if (exclusive && index !== indices) releaseStaging(indices);
  geometry.setIndex(new Attribute(index, 1));
  geometry.userData = { layers, bounds, packed: !!packed, vertices };
  return geometry;
}

/** @param {Layout} geometry @param {Float32Array} data */
export function streamPose(geometry, data) {
  const position=geometry.attributes.position;
  if(!(position instanceof Field)) throw Error('Pose requires float positions');
  const buffer = position.data;
  if (data.length !== buffer.count * 6) throw Error('Pose topology mismatch');
  for (let p = 0, q = 0; p < data.length; p += 6, q += 11) {
    for (let i = 0; i < 6; i++) buffer.array[q + i] = data[p + i];
  }
  buffer.needsUpdate = true;
}

// Range offsets in FORZERO are always in *source* uint32 bytes, even
// when the destination has a 16-bit index. No reordering of triangles.
/** @param {Layout} source @param {{offset:number,count:number}} mesh */
export function subGeometry(source, mesh) {
  const part = new Layout();
  if(!source.index)throw Error('Disposed mesh');
  part.setIndex(source.index);
  for (const [key, attribute] of Object.entries(source.attributes)) part.setAttribute(key, attribute);
  const first = mesh.offset / 4;
  if (!Number.isInteger(mesh.count) || mesh.count<=0 || mesh.count%3 || first%3 || !Number.isInteger(first) || first < 0 || first + mesh.count > source.index.count) throw Error('Bad mesh range');
  part.setDrawRange(first, mesh.count);
  return part;
}
