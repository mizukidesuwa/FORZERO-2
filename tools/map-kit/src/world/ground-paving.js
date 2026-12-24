// @ts-check
import { mix, UP } from '../core/math.js';

/** @param {number[][]} points */
function streetArea(points) {
  let twiceArea=0;
  for(let i=0;i<points.length;i++) {
    const a=points[i],b=points[(i+1)%points.length];
    twiceArea+=a[0]*b[1]-a[1]*b[0];
  }
  return twiceArea/2;
}

// Polygon fragments and intersections only live until one convex patch
// has emitted all of its triangles. The occupied grid keeps original inputs.
function clippingScratch() {
  /** @type {number[][][]} */
  const fragments=[];
  /** @type {number[][]} */
  const points=[];
  /** @type {number[]} */
  const distances=[];
  let f=0,p=0;
  return {
    distances,
    reset() { f=p=0; },
    polygon() { return fragments[f++] ??= []; },
    point() { return points[p++] ??= [0,0]; },
  };
}

/** Split a convex polygon along each boundary just once. Keep both pieces
 * until the final overlap passes the area test. A rejected cut restores the
 * entire original polygon, with its original tessellation and winding.
 * @param {number[][]} points @param {number[][]} cover @param {number[][][]} exposed
 * @param {ReturnType<typeof clippingScratch>} scratch
 */
function subtractInto(points,cover,exposed,scratch) {
  const {distances}=scratch;
  const start=exposed.length;
  let shared=points;
  for(let i=0;i<cover.length&&shared.length>=3;i++) {
    const a=cover[i],b=cover[(i+1)%cover.length],dx=b[0]-a[0],dz=b[1]-a[1];
    // Most candidate pieces lie strictly on one side of the boundary.
    // Don't build two clipped arrays until an edge actually cuts or
    // touches this polygon. Keep the signed distances for interpolation.
    let low=Infinity, high=-Infinity;
    for(let j=0;j<shared.length;j++) {
      const p=shared[j];
      const d=dx*(p[1]-a[1])-dz*(p[0]-a[0]);
      distances[j]=d;
      low=Math.min(low,d);
      high=Math.max(high,d);
    }
    if(low>0) continue;
    if(high<0) {
      exposed.length=start;
      exposed.push(points);
      return;
    }
    let previous=shared[shared.length-1], before=distances[shared.length-1];
    const inside=scratch.polygon(),outside=scratch.polygon();
    let insideCount=0,outsideCount=0;
    for(let j=0;j<shared.length;j++) {
      const point=shared[j], after=distances[j];
      // Points exactly on a boundary belong to both half planes. Retain
      // the intersections on the entering/leaving side even at t = 0 or 1.
      const enter=(before>=0)!==(after>=0),leave=(before<=0)!==(after<=0);
      if(enter||leave) {
        const t=before/(before-after);
        const hit=scratch.point();
        hit[0]=mix(previous[0],point[0],t);
        hit[1]=mix(previous[1],point[1],t);
        if(enter) inside[insideCount++]=hit;
        if(leave) outside[outsideCount++]=hit;
      }
      if(after>=0) inside[insideCount++]=point;
      if(after<=0) outside[outsideCount++]=point;
      previous=point;
      before=after;
    }
    inside.length=insideCount;
    outside.length=outsideCount;
    if(outsideCount>=3&&streetArea(outside)>.000003) exposed.push(outside);
    shared=inside;
  }
  if(shared.length<3||streetArea(shared)<.000003) {
    exposed.length=start;
    exposed.push(points);
  }
}

/** @param {number[][]} points @param {number[][]} cover */
export function streetMinus(points,cover) {
  /** @type {number[][][]} */
  const exposed=[];
  subtractInto(points,cover,exposed,clippingScratch());
  return exposed;
}

/** Draw convex ground polygons in priority order. Only uncovered pieces reach the mesh. */
export function createPavingSurface() {
  const occupied=new Map(),tile=14;
  const scratch=clippingScratch();
  /** @type {number[][][]} */
  const queueA=[];
  /** @type {number[][][]} */
  const queueB=[];
  let stamp=0;
  /** @param {Pick<import('../core/shape.js').Shape, 'triangle'>} mesh @param {number[][]} vertices @param {number} y @param {string} color */
  function surface(mesh,vertices,y,color) {
    const area=streetArea(vertices);
    // A tight bend can invert one corner of a road ribbon. Cut along the
    // interior diagonal before using it as a convex clipping boundary.
    if (vertices.length === 4 && vertices.some((a,i) => {
      const b=vertices[(i+1)%4], c=vertices[(i+2)%4];
      const twice=(a[0]*b[1]-a[1]*b[0])+(b[0]*c[1]-b[1]*c[0])+(c[0]*a[1]-c[1]*a[0]);
      return twice/2*area < 0;
    })) {
      const [a,b,c,d] = vertices;
      const split = [[a,b,c],[a,c,d]];
      const triangles = split.every(part=>streetArea(part)*area>0) ? split : [[a,b,d],[b,c,d]];
      for (const part of triangles) surface(mesh,part,y,color);
      return;
    }
    if(Math.abs(area)<.000003) return;
    if(area<0) vertices.reverse();
    let left=Infinity,right=-Infinity,near=Infinity,far=-Infinity;
    for(const p of vertices) {
      left=Math.min(left,p[0]); right=Math.max(right,p[0]);
      near=Math.min(near,p[1]); far=Math.max(far,p[1]);
    }
    const cells=[];
    scratch.reset();
    let pieces=queueA;
    pieces.length=1;
    pieces[0]=vertices;
    const visit=++stamp;
    for(let x=Math.floor(left/tile);x<=Math.floor(right/tile);x++) {
      for(let z=Math.floor(near/tile);z<=Math.floor(far/tile);z++) {
        const key=x*4096+z;
        if(!occupied.has(key)) occupied.set(key,[]);
        const cell=occupied.get(key);
        cells.push(cell);
        for(const region of cell) {
          // A patch in several cells clips only once, in first-hit order.
          if(region.visit===visit) continue;
          region.visit=visit;
          if(right<=region.left+1e-6||left>=region.right-1e-6||far<=region.near+1e-6||near>=region.far-1e-6) continue;
          const next=pieces===queueA?queueB:queueA;
          next.length=0;
          for(const polygon of pieces) subtractInto(polygon,region.vertices,next,scratch);
          if(!next.length) return;
          pieces=next;
        }
      }
    }
    for(const outline of pieces) {
      const points=outline.map(([x,z])=>[x,y,z]);
      for(let i=1;i<points.length-1;i++) mesh.triangle(points[0],points[i+1],points[i],color,UP);
    }
    const region={vertices,left,right,near,far,visit};
    for(const cell of cells) cell.push(region);
  }

  return surface;
}
