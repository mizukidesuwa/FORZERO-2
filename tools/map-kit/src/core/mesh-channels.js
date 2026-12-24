// @ts-check

/** @typedef {{values: Float64Array, ids: Uint8Array | Uint16Array | Uint32Array}} Channel
 * @typedef {{channels: Channel[], indices: Uint32Array}} ChannelMesh */

// A tile shares its corners with neighbours, its normal with the other
// corners, and its UVs with almost every other tile. Index those attributes
// independently. The hash chooses a slot only. Compare every component,
// including the sign of zero, before sharing a tuple.
/** @param {Float64Array} vertices @param {Uint32Array} bits @param {Uint32Array} slots
 * @param {Uint32Array} ids @param {number} offset @param {number} size */
function channel(vertices, bits, slots, ids, offset, size) {
  const count = ids.length;
  const mask = slots.length - 1;
  slots.fill(0);
  let used = 0;
  for (let i = 0, p = offset; i < count; i++, p += 11) {
    let hash = 0;
    for (let j = 2*p; j < 2*(p+size); j++) hash = Math.imul(hash ^ bits[j], 16777619);
    let slot = (hash ^ (hash >>> 16)) & mask;
    while (slots[slot]) {
      const k = (slots[slot]-1) * 11 + offset;
      if (Object.is(vertices[p], vertices[k]) && Object.is(vertices[p+1], vertices[k+1]) &&
          (size === 2 || Object.is(vertices[p+2], vertices[k+2]))) break;
      slot = (slot+1) & mask;
    }
    if (!slots[slot]) {
      slots[slot] = i + 1;
      ids[i] = used++;
    } else ids[i] = ids[slots[slot]-1];
  }
  // A new ID is always the next integer. Copy just its first occurrence
  // into exact-size output, with no full-size double scratch dictionary.
  const values = new Float64Array(used*size);
  for (let i = 0, p = offset, next = 0; next < used; i++, p += 11) {
    if (ids[i] !== next) continue;
    for (let j = 0; j < size; j++) values[next*size+j] = vertices[p+j];
    next++;
  }
  return { values, ids: used <= 256 ? new Uint8Array(ids) : used <= 65536 ? new Uint16Array(ids) : ids.slice() };
}

/** @param {{vertices:Float64Array,indices:Uint32Array}} mesh @returns {ChannelMesh} */
export function packChannels({vertices, indices}) {
  if (vertices.length % 11) throw Error('Incomplete scene vertex');
  const count = vertices.length / 11;
  const bits = new Uint32Array(vertices.buffer, vertices.byteOffset, vertices.length*2);
  const slots = new Uint32Array(2 ** Math.ceil(Math.log2(Math.max(2, count*2))));
  const ids = new Uint32Array(count);
  const channels = [0, 3, 6, 9].map(offset => channel(vertices, bits, slots, ids, offset, offset === 9 ? 2 : 3));
  return { channels, indices };
}

/** A private staging buffer may be resized or detached. A completed layer
 * owns fixed-length buffers suitable for transfer out of its worker.
 * @param {ArrayBuffer} buffer @param {number} bytes */
function resized(buffer,bytes) {
  if (buffer.byteLength===bytes) return buffer;
  if ('transferToFixedLength' in buffer && typeof buffer.transferToFixedLength==='function') {
    return buffer.transferToFixedLength(bytes);
  }
  if (bytes<buffer.byteLength) return buffer.slice(0,bytes);
  const copy=new ArrayBuffer(bytes);
  new Uint8Array(copy).set(new Uint8Array(buffer));
  return copy;
}

/** @param {ArrayBuffer} buffer */
function release(buffer) {
  if (buffer.byteLength && 'transfer' in buffer && typeof buffer.transfer==='function') buffer.transfer(0);
}

// The terrain is never edited between vertex emission and transfer. Insert
// each tuple directly into its destination dictionary, in the same order as
// packChannels. Keep the editable road on the bulk path.
class TupleStream {
  /** @param {number} width @param {number} vertices @param {number} capacity */
  constructor(width,vertices,capacity) {
    this.width=width;
    this.used=0;
    this.slots=new Uint32Array(2**Math.ceil(Math.log2(capacity*2)));
    this.values=new Float64Array(capacity*width);
    this.ids=new Uint32Array(vertices);
  }
  /** @param {number} x @param {number} y @param {number} z */
  slot(x,y,z) {
    // Mix high bits between components so integer grid corners disperse.
    // The hash only selects the first candidate. Never round stored values.
    const mask=this.slots.length-1;
    let hash=Math.imul(x*1048576,73856093);
    hash=Math.imul((hash^(hash>>>16))^(y*1048576),19349663);
    hash=Math.imul((hash^(hash>>>13))^(z*1048576),83492791);
    let slot=(hash^(hash>>>16))&mask;
    while (this.slots[slot]) {
      const k=(this.slots[slot]-1)*this.width;
      if (Object.is(this.values[k],x) && Object.is(this.values[k+1],y) &&
          (this.width===2 || Object.is(this.values[k+2],z))) break;
      slot=(slot+1)&mask;
    }
    return slot;
  }
  grow() {
    const v=this.values=new Float64Array(resized(this.values.buffer,this.values.byteLength*2));
    this.slots=new Uint32Array(this.slots.length*2);
    for (let i=0;i<this.used;i++) {
      const k=i*this.width;
      this.slots[this.slot(v[k],v[k+1],this.width===2 ? 0 : v[k+2])]=i+1;
    }
  }
  /** @param {number} i @param {number} x @param {number} y @param {number} z */
  append(i,x,y,z) {
    if (i===this.ids.length) this.ids=new Uint32Array(resized(this.ids.buffer,this.ids.byteLength*2));
    if (this.used*this.width===this.values.length) this.grow();
    const slot=this.slot(x,y,z);
    let id=this.slots[slot]-1;
    if (id<0) {
      id=this.used++;
      const k=id*this.width;
      this.values[k]=x;
      this.values[k+1]=y;
      if (this.width===3) this.values[k+2]=z;
      this.slots[slot]=id+1;
    }
    this.ids[i]=id;
  }
  /** @param {number} count @returns {Channel} */
  finish(count) {
    release(this.slots.buffer);
    const values=new Float64Array(resized(this.values.buffer,this.used*this.width*8));
    const prefix=this.ids.subarray(0,count);
    const ids=this.used<=256 ? new Uint8Array(prefix) : this.used<=65536 ? new Uint16Array(prefix) :
      new Uint32Array(resized(this.ids.buffer,count*4));
    if (ids.buffer!==this.ids.buffer) release(this.ids.buffer);
    return {values,ids};
  }
}

/** Write-only terrain sink. The emitter observes the logical vertex length
 * and pushes one or two triangles at a time. finish consumes this sink.
 * @param {number} estimate Expected vertices, independent of the final count. */
export function createChannelStream(estimate) {
  const capacity=Math.max(8,estimate);
  // A tile typically shares four corners, one normal and four UV pairs.
  // Clipped edges and joins may exceed any of these initial reservations.
  const positions=new TupleStream(3,capacity,Math.ceil(capacity/3));
  const normals=new TupleStream(3,capacity,Math.ceil(capacity/6));
  const colors=new TupleStream(3,capacity,Math.ceil(capacity/5));
  const uv=new TupleStream(2,capacity,8);
  const vertices={length:0};
  let indices=new Uint32Array(capacity*2), end=0;
  return {
    vertices,
    /** @param {number[]} p @param {number[]} n @param {number[]} color */
    vertex(p,n,color,u=0,v=0) {
      const i=vertices.length/11;
      positions.append(i,p[0],p[1],p[2]);
      normals.append(i,n[0],n[1],n[2]);
      colors.append(i,color[0],color[1],color[2]);
      uv.append(i,u,v,0);
      vertices.length+=11;
      return i;
    },
    indices:{
      /** @param {number} a @param {number} b @param {number} c
       * @param {number} [d] @param {number} [e] @param {number} [f] */
      push(a,b,c,d,e,f) {
        if (end+6>indices.length) indices=new Uint32Array(resized(indices.buffer,indices.byteLength*2));
        indices[end++]=a; indices[end++]=b; indices[end++]=c;
        if (d!==undefined && e!==undefined && f!==undefined) {
          indices[end++]=d; indices[end++]=e; indices[end++]=f;
        }
        return end;
      },
    },
    /** @returns {ChannelMesh} */
    finish() {
      const channels=[positions,normals,colors,uv].map(c=>c.finish(vertices.length/11));
      return {channels,indices:new Uint32Array(resized(indices.buffer,end*4))};
    },
  };
}

/** Write straight into the requested precision. Uploads never need an
 * expanded double-precision copy.
 * @param {Channel[]} channels @param {Float32Array|Float64Array} output @param {number} [start] */
export function writeChannels(channels, output, start = 0) {
  for (let i = 0; i < channels.length; i++) {
    const {values, ids} = channels[i], size = i === 3 ? 2 : 3;
    for (let v = 0, p = start + i*3; v < ids.length; v++, p += 11) {
      const k = ids[v] * size;
      output[p] = values[k];
      output[p+1] = values[k+1];
      if (size === 3) output[p+2] = values[k+2];
    }
  }
}

/** Preserve the editable Shape and inspection API. A retained view is
 * stable but cannot pin the expanded mesh after the caller releases it.
 * @param {ChannelMesh} mesh */
export function borrowChannels({channels, indices}) {
  /** @type {WeakRef<Float64Array> | undefined} */
  let expanded;
  return {
    channels, indices,
    get vertices() {
      const current = expanded?.deref();
      if (current) return current;
      const data = new Float64Array(channels[0].ids.length * 11);
      writeChannels(channels, data);
      if (typeof WeakRef === 'function') expanded = new WeakRef(data);
      return data;
    },
  };
}
