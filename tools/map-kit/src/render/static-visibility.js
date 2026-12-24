// @ts-check
import { distantDetail, visibilityBlockSize, visibilityMargin } from '../data/map-assets.js';

/** @typedef {{low: number[], high: number[]}} Bounds */
/** @typedef {[{bounds: Bounds, distantEntry?: Entry}, ...unknown[]]} Entry */

/** @param {number[]} plane @param {number[]} low @param {number[]} high */
function outsidePlane(plane, low, high) {
  const x = plane[0], y = plane[1], z = plane[2];
  return x * (x >= 0 ? high[0] : low[0]) + y * (y >= 0 ? high[1] : low[1]) +
    z * (z >= 0 ? high[2] : low[2]) + plane[3] < -.001;
}

/** @param {number[][]} planes @param {Bounds} bounds @param {number} count @returns {boolean} */
export function seesBounds(planes, { low, high }, count = planes.length) {
  for (let i = 0; i < count; i++) if (outsidePlane(planes[i], low, high)) return false;
  return true;
}

/** @param {Entry} entry @param {number[] | null} eye */
function selectLevel(entry, eye) {
  const { bounds, distantEntry } = entry[0];
  if (eye && distantEntry) {
    const dx = Math.max(0, bounds.low[0] - eye[0], eye[0] - bounds.high[0]);
    const dz = Math.max(0, bounds.low[2] - eye[2], eye[2] - bounds.high[2]);
    if (dx * dx + dz * dz > distantDetail.distance ** 2) return distantEntry;
  }
  return entry;
}

/** Linear query for one-off or mutable lists.
 * @param {Entry[]} entries @param {number[][]} planes @param {number[] | null} eye
 * @param {Entry[]} result @param {(bounds:Bounds)=>boolean} [hidden] @returns {Entry[]}
 */
export function visibleStatic(entries, planes, eye = null, result = [], hidden) {
  let used = 0;
  for (let i = 0; i < entries.length; i++) {
    const entry = entries[i];
    if (seesBounds(planes, entry[0].bounds) && !hidden?.(entry[0].bounds)) result[used++] = selectLevel(entry, eye);
  }
  result.length = used;
  return result;
}

/** Bound consecutive draw ranges together so queries preserve EBO order and decal layering.
 * @param {Entry[]} entries @returns {Bounds[]}
 */
function buildBlocks(entries) {
  const blocks = [];
  for (let start = 0; start < entries.length; start += visibilityBlockSize) {
    const low = [Infinity, Infinity, Infinity], high = [-Infinity, -Infinity, -Infinity];
    const end = Math.min(entries.length, start + visibilityBlockSize);
    for (let i = start; i < end; i++) {
      const bounds = entries[i][0].bounds;
      for (let axis = 0; axis < 3; axis++) {
        low[axis] = Math.min(low[axis], bounds.low[axis]);
        high[axis] = Math.max(high[axis], bounds.high[axis]);
      }
    }
    blocks.push({ low, high });
  }
  return blocks;
}

/** Return the planes that cut a block. A plane rejecting the whole block ends the query.
 * @param {number[][]} planes @param {Bounds} bounds @param {number[][]} partial
 */
function intersectBlock(planes, {low, high}, partial) {
  let count = 0;
  for (const plane of planes) {
    if (outsidePlane(plane, low, high)) return -1;
    if (outsidePlane(plane, high, low)) partial[count++] = plane;
  }
  return count;
}

/** A renderer owns this cache. Scene and course uploads supply immutable lists of world-space bounds.
 * Switching a scene or route supplies new lists; unused keys can be collected with their meshes.
 * @returns {typeof visibleStatic}
 */
export function createStaticCuller() {
  /** @type {WeakMap<Entry[], Bounds[]>} */
  const cache = new WeakMap();
  /** @type {number[][]} */
  const partial = [];
  return (entries, planes, eye = null, result = [], hidden) => {
    if (entries.length <= visibilityBlockSize) return visibleStatic(entries, planes, eye, result,hidden);
    let blocks = cache.get(entries);
    if (!blocks) {
      blocks = buildBlocks(entries);
      cache.set(entries, blocks);
    }
    let used = 0;
    for (let b = 0; b < blocks.length; b++) {
      const count = intersectBlock(planes, blocks[b], partial);
      if (count < 0) continue;
      const start = b * visibilityBlockSize, end = Math.min(start + visibilityBlockSize, entries.length);
      for (let i = start; i < end; i++) {
        const entry = entries[i];
        if ((!count || seesBounds(partial, entry[0].bounds, count)) && !hidden?.(entry[0].bounds)) result[used++] = selectLevel(entry, eye);
      }
    }
    result.length = used;
    return result;
  };
}

/** Return conservative absolute scene bounds, including the full wind sweep.
 * @param {{solid:Entry[], foliage:Entry[], ground:Entry[], surfaces:Entry[], labels:Entry[],
 *  roadsideProps:{batches:{bounds:Bounds}[]}}} world */
export function visibilityDomain(world) {
  const limit=[0,0,0];
  /** @param {Bounds} bounds */
  function grow({low,high}) {
    for(let i=0;i<3;i++) limit[i]=Math.max(limit[i],Math.abs(low[i])+1,Math.abs(high[i])+1);
  }
  for(const list of [world.solid,world.foliage,world.ground,world.surfaces,world.labels]) {
    for(const entry of list) grow(entry[0].bounds);
  }
  for(const batch of world.roadsideProps.batches) grow(batch.bounds);
  return limit;
}

/** Cull against an enclosing frustum and prove containment on subsequent
 * frames. For every point in the scene the plane error is bounded by
 * |delta normal| dot domain. The raster projection is never quantized.
 * @param {number} margin */
export function createVisibilityWindow(margin) {
  const planes=Array.from({length:6},()=>[0,0,0,0]);
  const {travel,rise}=visibilityMargin;
  let x=0,y=0,z=0, nearRadius=0;
  /** @type {number[]|undefined} */
  let previous;
  /** @type {object|undefined} */
  let preset;
  return {
    planes,
    /** @param {number[]} domain @param {number[]} eye @param {number[][]} view @param {object} graphics @param {number} [clip] */
    refresh(domain,eye,view,graphics,clip=0) {
      const dx=x-eye[0],dz=z-eye[2];
      if(previous===domain && preset===graphics && clip<=nearRadius && dx*dx+dz*dz<=travel*travel && Math.abs(y-eye[1])<=rise) {
        let contained=true;
        for(let i=0;i<6;i++) {
          const p=planes[i],q=view[i];
          const drift=Math.abs(p[0]-q[0])*domain[0]+Math.abs(p[1]-q[1])*domain[1]+Math.abs(p[2]-q[2])*domain[2];
          if (drift>p[3]-q[3]) { contained=false; break; }
        }
        if(contained) return false;
      }
      previous=domain; preset=graphics; nearRadius=clip; x=eye[0]; y=eye[1]; z=eye[2];
      for (let i=0;i<6;i++) {
        const p=planes[i],q=view[i];
        p[0]=q[0]; p[1]=q[1]; p[2]=q[2];
        p[3]=q[3]+margin*Math.sqrt(q[0]*q[0]+q[1]*q[1]+q[2]*q[2]);
      }
      return true;
    },
  };
}
