// @ts-check
import { readShapeGeometry } from '../core/shape.js';
import { visibilityMargin } from '../data/map-assets.js';

// A column covers a full interval of horizontal ray slopes, not a sample
// at its centre. Store only rectangles that cover the entire interval.
// Incomplete coverage or an eye near a doorway always keeps the object.
const columns=512, scale=columns/4, half=columns/2;

/** @param {(import('../core/shape.js').Shape|import('../core/shape.js').SceneShape)[]} shapes */
export function collectWalls(shapes) {
  const walls=[];
  for(const shape of shapes) {
    const {vertices:v,indices:q}=readShapeGeometry(shape);
    for(let k=0;k+5<q.length;k+=3) {
      if (q[k]!==q[k+3] || q[k+2]!==q[k+4]) continue;
      const a=q[k]*11, c=q[k+2]*11;
      if (Math.abs(v[a+1]-v[c+1])<3.5) continue;
      const dx=v[c]-v[a],dz=v[c+2]-v[a+2];
      if (dx*dx+dz*dz<36) continue;
      let b=q[k+1]*11,d=q[k+5]*11;
      if (v[a]!==v[b] || v[a+2]!==v[b+2]) { const t=b;b=d;d=t; }
      // Two triangles with coincident vertical edges and level top/base.
      // Do not treat a collision box, transparent decal or doorway as a wall.
      if (v[a]===v[b] && v[a+2]===v[b+2] && v[c]===v[d] && v[c+2]===v[d+2] &&
          v[a+1]===v[d+1] && v[c+1]===v[b+1]) {
        walls.push(v[a],v[a+2],v[c],v[c+2],Math.min(v[a+1],v[c+1]),Math.max(v[a+1],v[c+1]));
      }
    }
  }
  return new Float32Array(walls);
}

/** Conservative occlusion for opaque scenery. Project into a vertical
 * cylinder using horizontal camera heading. Roll and pitch do not change
 * which ray intersects a given wall. Shadow and mirrored views stay independent. */
export function createWallVisibility() {
  const near=new Float64Array(columns),bottom=new Float64Array(columns),top=new Float64Array(columns);
  let ex=0,ey=0,ez=0,fx=0,fz=0,span=0;
  // A fixed footprint amortises occlusion during forward motion. Reduce
  // the common wall interval and expand the tested prism for every eye in
  // the footprint. Rotation can only reveal more untested directions.
  const { travel:step, rise }=visibilityMargin;
  let originX=Infinity,originZ=Infinity;
  /** @type {Float32Array|undefined} */
  let previous;
  /** @type {number[]} */
  const local=[];
  /** @param {Float32Array} walls @param {number[]} eye @param {number[]} back */
  function prepare(walls,eye,back) {
    let active=false;
    ex=eye[0];ey=eye[1];ez=eye[2];
    if (previous!==walls || Math.abs(originX-ex)>32 || Math.abs(originZ-ez)>32) {
      previous=walls;originX=ex;originZ=ez;
      let count=0;
      for(let k=0;k<walls.length;k+=6) {
        const x=walls[k]-ex,z=walls[k+1]-ez;
        if(x*x+z*z<260*260) local[count++]=k;
      }
      local.length=count;
    }
    if (!local.length) return false;
    const inv=1/(Math.hypot(back[0],back[2])||1);
    fx=-back[0]*inv;fz=-back[2]*inv;span=Math.abs(fx)+Math.abs(fz);
    near.fill(Infinity);
    for(let j=0;j<local.length;j++) {
      const i=local[j], x=walls[i]-ex,z=walls[i+1]-ez,X=walls[i+2]-ex,Z=walls[i+3]-ez;
      const a=fx*x+fz*z,b=fx*X+fz*Z;
      if(a<=step+1 || b<=step+1) continue;
      const lo=walls[i+4]-ey+.08+rise,hi=walls[i+5]-ey-.08-rise;
      if(lo>=0 || hi<=0) continue;
      const l=(fz*x-fx*z)/a,r=(fz*X-fx*Z)/b;
      const dl=step*(1+Math.abs(l))/(a-step), dr=step*(1+Math.abs(r))/(b-step);
      const start=Math.max(0,Math.ceil(half+scale*(l<r?l+dl:r+dr)+.03));
      const end=Math.min(columns,Math.floor(half+scale*(l<r?r-dr:l-dl)-.03));
      if (start>=end) continue;
      active=true;
      const far=Math.max(a,b)+.12+step, low=lo/far, high=hi/far;
      for(let t=start;t<end;t++) {
        if (near[t]<=far) continue;
        near[t]=far;bottom[t]=low;top[t]=high;
      }
    }
    return active;
  }
  /** A square prism encloses every rotated prototype and the full wind sweep.
   * @param {Float32Array|number[]} data @param {number} i
   * @param {{radius:number,bottom:number,top:number}|null} extent @param {number[]} [upper] */
  function hidden(data,i,extent,upper) {
    let x,z,radius,low,high;
    if (upper) {
      x=(data[0]+upper[0])*.5; z=(data[2]+upper[2])*.5;
      radius=Math.max(x-data[0],z-data[2])+.06;
      low=data[1]-.06;high=upper[1]+.06;
    } else if (extent) {
      const s=data[i+3],y=data[i+1];
      x=data[i];z=data[i+2];
      radius=s*extent.radius+.001;low=y+s*extent.bottom-.001;high=y+s*extent.top+.001;
    } else return false;
    const dx=x-ex,dz=z-ez,w=radius*span+step;
    const depth=fx*dx+fz*dz,front=depth-w;
    if (front<4) return false;
    const horizontal=fz*dx-fx*dz;
    const mid=Math.floor(half+scale*horizontal/depth);
    if(mid<0 || mid>=columns || near[mid]>=front) return false;
    // Expand vertically to the eye plane for objects above/below the eye.
    const lo=Math.min(0,(low-ey-rise)/front),hi=Math.max(0,(high-ey+rise)/front);
    if(bottom[mid]>=lo || top[mid]<=hi) return false;
    const left=horizontal-w,right=horizontal+w;
    const l=Math.floor(half+scale*left/(left<0?front:depth+w));
    const r=Math.floor(half+scale*right/(right>0?front:depth+w));
    if(l<0 || r>=columns) return false;
    for(let t=l;t<=r;t++) if(near[t]>=front || bottom[t]>=lo || top[t]<=hi) return false;
    return true;
  }
  /** @param {{low:number[],high:number[]}} bounds */
  function cellHidden(bounds) {
    return hidden(bounds.low,0,null,bounds.high);
  }
  return { prepare, hidden, cellHidden };
}
