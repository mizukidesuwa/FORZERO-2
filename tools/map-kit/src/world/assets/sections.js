// @ts-check
import { TAU } from '../../core/math.js';
import { faceNormal, localFrame } from './local-model.js';

/** @typedef {[number,number,number]} Point3 */
/** @typedef {import('../../core/shape.js').Shape} Shape */

/**
 * Sweep ellipses along an XY profile. Each row is [x,y,in-plane radius,Z radius]
 * in metres. Ring zero starts on the left normal of the profile tangent.
 * @param {readonly (readonly number[])[]} profile @param {number} sides
 * @param {(point:Point3)=>Point3} [at] @returns {Point3[][]}
 */
export function ellipseSections(profile,sides,at=p=>p) {
  if(profile.length<2 || !Number.isInteger(sides) || sides<3) throw new RangeError('Need two sections and at least three sides');
  return profile.map(([u,v,radius,width],i)=>{
    const prev=profile[Math.max(i-1,0)], next=profile[Math.min(i+1,profile.length-1)];
    const du=next[0]-prev[0], dv=next[1]-prev[1], span=Math.hypot(du,dv);
    if(![u,v,radius,width,span].every(Number.isFinite) || radius<=0 || width<=0 || span===0 ||
        (i>0 && prev[0]===u && prev[1]===v)) throw new RangeError('Invalid radius or tangent at section '+i);
    return Array.from({length:sides},(_,n)=>{
      const angle=n*TAU/sides, r=Math.cos(angle)*radius;
      return at([u-r*dv/span,v+r*du/span,width*Math.sin(angle)]);
    });
  });
}

/**
 * Connect consecutive rings with flat shading. Omit the repeated closing point.
 * The caller owns both end caps and the colour of each facet pair.
 * @param {Pick<Shape,'triangle'>} mesh @param {readonly (readonly Point3[])[]} rings
 * @param {(side:number,segment:number)=>string|number[]} colorAt
 * @returns {void}
 */
export function loftRings(mesh,rings,colorAt) {
  const sides=rings[0]?.length;
  if(rings.length<2 || sides<3 || rings.some(r=>r.length!==sides)) throw new RangeError('Need matching rings of at least three points');
  for(let i=1;i<rings.length;i++) for(let j=0;j<sides;j++) {
    const a=rings[i-1][j], b=rings[i-1][(j+1)%sides];
    const d=rings[i][j], e=rings[i][(j+1)%sides];
    const color=colorAt(j,i-1);
    mesh.triangle(a,e,d,color,faceNormal(a,e,d));
    mesh.triangle(a,b,e,color,faceNormal(a,b,e));
  }
}

/**
 * Append a trusted local mesh, preserving hard edges, vertex colours and UV tags.
 * Positive uniform scale only. Source and destination must have independent storage.
 * @param {Pick<Shape,'indices'|'vertex'> & {vertices:ArrayLike<number>}} target
 * @param {Pick<Shape,'vertices'|'indices'>} source
 * @param {import('./local-model.js').Site} site @returns {void}
 */
export function appendModel(target,source,site) {
  const {vertices,indices}=source;
  if(target.vertices===vertices || target.indices===indices) throw new Error('Cannot append a mesh to itself');
  const {x,y=0,z}=site, {direction,k}=localFrame(site);
  const base=target.vertices.length/11;
  for(let i=0;i<vertices.length;i+=11) {
    const [u,v,w]=direction(vertices[i],vertices[i+1],vertices[i+2]);
    target.vertex([x+k*u,y+k*v,z+k*w],direction(vertices[i+3],vertices[i+4],vertices[i+5]),
      [vertices[i+6],vertices[i+7],vertices[i+8]],vertices[i+9],vertices[i+10]);
  }
  // A streamed scene exposes a fresh prefix view after each push. Keep the
  // bound writer across this copy instead of asking for every intermediate view.
  const destination=target.indices;
  for(const index of indices) destination.push(base+index);
}
