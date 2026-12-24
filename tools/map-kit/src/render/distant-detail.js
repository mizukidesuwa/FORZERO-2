// @ts-check
import { distantDetail,frontageMaterial } from '../data/map-assets.js';

/** @typedef {{lon:number,lat:number}} Rings */
/** @typedef {{offset:number,count:number}} IndexRange */

/** Keep the original poles, seam, vertex colors and normals.
 * @param {Uint32Array} out @param {number} cursor @param {number} start @param {Rings} rings
 * @param {{minColumns:number,minRows:number,ringScale:number}} detail */
function writeCrown(out, cursor, start, { lon, lat }, detail) {
  const columns = Math.min(lon, Math.max(detail.minColumns, Math.ceil(lon * detail.ringScale)));
  const rows = Math.min(lat, Math.max(detail.minRows, Math.ceil(lat * detail.ringScale)));
  const vertex = (/** @type {number} */ i, /** @type {number} */ j) =>
    start + Math.round(j * lat / rows) * (lon + 1) + Math.round(i * lon / columns);
  for (let j = 1; j <= rows; j++) for (let i = 1; i <= columns; i++) {
    const a = vertex(i - 1, j - 1), d = vertex(i, j);
    if (j > 1) {
      out[cursor++] = a;
      out[cursor++] = vertex(i, j - 1);
      out[cursor++] = d;
    }
    if (j < rows) {
      out[cursor++] = a;
      out[cursor++] = d;
      out[cursor++] = vertex(i - 1, j);
    }
  }
  return cursor;
}

/**
 * Merge complete, nearly planar grid patches. Road cuts and cell boundaries keep their original edges.
 * @param {Float32Array} v @param {Uint32Array} ix @param {number} first @param {number} end @param {number} step
 */
function terrainPatches(v, ix, first, end, step) {
  const n = distantDetail.terrainBlock;
  /** @type {Map<string, Map<number,number>>} */
  const blocks = new Map();
  for (let i = first; i + 5 < end; i += 3) {
    const a = ix[i], p = a * 11;
    if (ix[i+1] !== a+1 || ix[i+2] !== a+2 || ix[i+3] !== a || ix[i+4] !== a+2 || ix[i+5] !== a+3) continue;
    const x = v[p], z = v[p+2];
    if (v[p+11] !== x || v[p+13] !== z+step || v[p+22] !== x+step || v[p+24] !== z+step ||
        v[p+33] !== x+step || v[p+35] !== z) continue;
    const col = Math.round(x/step), row = Math.round(z/step);
    const bx = Math.floor(col/n), bz = Math.floor(row/n), key = bx+','+bz;
    let block = blocks.get(key);
    if (!block) blocks.set(key, block = new Map());
    block.set((row-bz*n)*n+col-bx*n,i);
    i += 3;
  }
  /** @type {Map<number, number[]>} */
  const replacements = new Map();
  for (const block of blocks.values()) {
    if (block.size !== n*n) continue;
    const at = (/** @type {number} */ x, /** @type {number} */ z) => {
      const offset = /** @type {number} */ (block.get(Math.min(z,n-1)*n+Math.min(x,n-1)));
      return ix[offset] + (x===n ? (z===n ? 2 : 3) : z===n ? 1 : 0);
    };
    const origin = at(0,0)*11, y = v[origin+1];
    const dx = (v[at(n,0)*11+1]-y)/n, dz = (v[at(0,n)*11+1]-y)/n;
    let flat = true;
    for (let z=0; z<=n && flat; z++) for (let x=0; x<=n; x++) {
      const p = at(x,z)*11;
      if (Math.abs(v[p+1]-y-x*dx-z*dz) > distantDetail.terrainError/2 ||
          Math.max(Math.abs(v[p+6]-v[origin+6]), Math.abs(v[p+7]-v[origin+7]),
            Math.abs(v[p+8]-v[origin+8])) > distantDetail.colorTolerance) { flat=false; break; }
    }
    if (!flat) continue;
    const rim = [];
    for (let k=0;k<n;k++) rim.push(at(0,k));
    for (let k=0;k<n;k++) rim.push(at(k,n));
    for (let k=0;k<n;k++) rim.push(at(n,n-k));
    for (let k=0;k<n;k++) rim.push(at(n-k,0));
    const center=at(n/2,n/2), fan=[];
    for (let k=0;k<rim.length;k++) fan.push(center,rim[k],rim[(k+1)%rim.length]);
    for (const offset of block.values()) replacements.set(offset,[]);
    replacements.set(/** @type {number} */ (block.get(0)),fan);
  }
  return replacements;
}

/** @param {Float32Array} vertices @param {Uint32Array} indices @param {IndexRange[]} ranges
 * @param {Map<number,Rings>} crowns @param {number} terrainStep
 * @param {Uint32Array} [storage] Owned space including the near prefix and room for the far LOD.
 * @param {{minColumns:number,minRows:number,ringScale:number,minSaving?:number}} [detail] */
export function distantIndexBuffer(vertices, indices, ranges, crowns, terrainStep, storage, detail=distantDetail) {
  /** @type {Map<IndexRange,IndexRange>} */
  const distant = new Map();
  /** @type {Uint32Array | null} */
  let combined = null;
  let copyFrom = 0, cursor = indices.length;
  // The far topology fits in one fine index stream. Copy unchanged spans in bulk and
  // upload only the used subarray. Cells keep the same adjacency for batched draws.
  /** @param {number} first @param {number} skip */
  function startReplacement(first, skip) {
    if (!combined) {
      combined = storage ?? new Uint32Array(indices.length * 2);
      if (!storage) combined.set(indices);
    }
    if (first > copyFrom) {
      combined.set(indices.subarray(copyFrom, first), cursor);
      cursor += first - copyFrom;
    }
    copyFrom = first + skip;
    return combined;
  }
  for (const range of ranges) {
    const first = range.offset / 4, end = first + range.count;
    const begin = cursor + first - copyFrom;
    const patches = terrainStep ? terrainPatches(vertices, indices, first, end, terrainStep) : null;
    const scanEnd = crowns.size || patches?.size ? end : first;
    for (let i = first; i < scanEnd;) {
      const patch = patches?.get(i);
      if (patch) {
        const out = startReplacement(i, 6);
        out.set(patch, cursor);
        cursor += patch.length;
        i += 6;
        continue;
      }
      const v = indices[i], ring = crowns.get(v);
      if (ring) {
        const count = 6 * ring.lon * (ring.lat - 1), last = v + (ring.lat + 1) * (ring.lon + 1) - 1;
        // A crown split across cell boundaries keeps its fine topology on both sides.
        if (i + count <= end && indices[i + 1] === v + ring.lon + 2 && indices[i + count - 1] === last) {
          const out = startReplacement(i, count);
          cursor = writeCrown(out, cursor, v, ring, detail);
          i += count;
          continue;
        }
      }
      i += 3;
    }
    distant.set(range, { offset: begin * 4, count: cursor + end - copyFrom - begin });
  }
  const used = cursor + indices.length - copyFrom;
  if (!combined || used === indices.length * 2) {
    distant.clear();
    return { indices, distant };
  }
  // Flush the final unchanged span after the last reduced cell.
  const out = startReplacement(indices.length, 0);
  if (detail.minSaving) {
    // Skip cells without meaningful simplification. Compact the remaining
    // proxies in-place, leaving near offsets and the uploaded vertices intact.
    let tail=indices.length;
    for(const [range,far] of distant){
      if(far.count>range.count*(1-detail.minSaving)){
        distant.delete(range);
        continue;
      }
      out.copyWithin(tail,far.offset/4,far.offset/4+far.count);
      far.offset=tail*4;
      tail+=far.count;
    }
    return {indices:out.subarray(0,tail),distant};
  }
  return { indices: out.subarray(0, used), distant };
}

/** The far index stream keeps all facade bays and broad silhouettes. Collapse
 * slivers narrower than a projected pixel along their longest edge. Reject
 * unproductive cells and share the fine VBO, materials and transforms.
 * @param {Float32Array} v @param {Uint32Array} indices @param {IndexRange[]} ranges
 * @param {Uint32Array} storage @param {{width:number,minSaving:number}} detail
 * @param {boolean} horizon @param {boolean} [partial] Defer thresholds until all pieces of each cell are present. */
export function solidProxies(v,indices,ranges,storage,detail,horizon,partial=false){
  /** @type {Map<IndexRange,IndexRange>} */
  const distant=new Map();
  let tail=indices.length;
  const threshold=detail.width**2;
  for(let r=0;r<ranges.length-(horizon?1:0);r++){
    const range=ranges[r];
    if(!partial&&range.count<36)continue;
    const start=tail;
    const begin=range.offset/4,end=begin+range.count;
    for(let i=begin;i<end;i+=3){
      const a=11*indices[i],b=11*indices[i+1],c=11*indices[i+2];
      if(v[a+10]>-frontageMaterial.origin&&v[b+10]>-frontageMaterial.origin&&v[c+10]>-frontageMaterial.origin){
        const x=v[b]-v[a],y=v[b+1]-v[a+1],z=v[b+2]-v[a+2];
        const u=v[c]-v[a],w=v[c+1]-v[a+1],t=v[c+2]-v[a+2];
        const edge2=Math.max(x*x+y*y+z*z,u*u+w*w+t*t,(x-u)**2+(y-w)**2+(z-t)**2);
        const cross2=(y*t-z*w)**2+(z*u-x*t)**2+(x*w-y*u)**2;
        if(cross2<=threshold*edge2)continue;
      }
      storage[tail++]=indices[i];storage[tail++]=indices[i+1];storage[tail++]=indices[i+2];
    }
    const count=tail-start;
    if(partial ? count===range.count : count===0||count>range.count*(1-detail.minSaving))tail=start;
    else distant.set(range,{count,offset:start*4});
  }
  return {indices:storage.subarray(0,tail),distant};
}

/** Detect axis-aligned quad spacing from the upload, including custom maps.
 * Irregular terrain and clipped road margins stay in the fine stream.
 * @param {Float32Array} v @param {Uint32Array} ix */
export function terrainSpacing(v,ix){
  for(let i=0;i+5<ix.length;i+=3){
    const a=ix[i],p=a*11;
    if(ix[i+1]!==a+1||ix[i+2]!==a+2||ix[i+3]!==a||ix[i+4]!==a+2||ix[i+5]!==a+3)continue;
    const step=v[p+13]-v[p+2];
    if(step>0&&v[p+11]===v[p]&&v[p+22]===v[p]+step&&v[p+24]===v[p+13]&&v[p+33]===v[p]+step&&v[p+35]===v[p+2])return step;
  }
  return 0;
}
