// @ts-check
import { Shape } from '../core/shape.js';
import { releaseStaging } from './mesh-resources.js';

/** Project the actual outer branches onto eight support directions. Retain
 * the source colour, height and normal at every support. Crowns on static
 * stems must not acquire a second trunk in the distant silhouette.
 * @param {Shape} tree @param {boolean} crownOnly */
function canopyEnvelope(tree, crownOnly) {
  const out = new Shape(), v = tree.vertices;
  const trunk = [v[6],v[7],v[8]];
  if (!crownOnly) out.tube([0,-.14,0],[0,6.2,0],.41,.24,trunk,4,false);
  /** @param {number} x @param {number} y @param {number} z */
  function support(x,y,z) {
    let best = -Infinity, at = 0;
    for (let i=0; i<v.length; i+=11) {
      if (v[i+1] < 4 || v[i+7] < v[i+6]) continue;
      const t = v[i]*x + v[i+1]*y + v[i+2]*z;
      if (t > best) { best = t; at = i; }
    }
    return out.vertex(v.slice(at,at+3),v.slice(at+3,at+6),v.slice(at+6,at+9));
  }
  const peak = support(0,1,0), base = support(0,-1,0);
  for (let i=0; i<8; i++) {
    const a = i*Math.PI/4;
    support(Math.cos(a),.82,Math.sin(a));
    support(Math.cos(a),-.46,Math.sin(a));
  }
  for (let i=0; i<8; i++) {
    const a = base+1+i*2, b = base+1+((i+1)%8)*2;
    out.indices.push(peak,b,a, a,b,b+1, a,b+1,a+1, a+1,b+1,base);
  }
  return out;
}

/** @typedef {Shape & {lodEllipsoids?:Array<{start:number,lon:number,lat:number}>}} Prototype
 * @typedef {{offset:number, count:number}} Span
 * @typedef {{vertices:Float32Array, indices:Uint32Array}} PropGeometry */

/** Closed ellipsoids have outward winding. Keep the open branches, the
 * distant envelope and all shadow draws double-sided. Index ranges share
 * the original vertices, including normals and colour at the poles.
 * @param {Prototype} tree @param {number} base @param {Uint32Array} indices @param {number} first */
function splitCanopy(tree,base,indices,first) {
  const v=tree.vertices, closed=new Uint8Array(v.length/11);
  let low=Infinity, high=-Infinity, radius=0;
  for(const {start,lon,lat} of tree.lodEllipsoids ?? []) {
    const end=start+(lon+1)*(lat+1);
    closed.fill(1,start,end);
    for(let i=start*11;i<end*11;i+=11) {
      low=Math.min(low,v[i+1]); high=Math.max(high,v[i+1]);
      radius=Math.max(radius,Math.hypot(v[i],v[i+2]));
    }
  }
  let start=first;
  for(const i of tree.indices) if(!closed[i]) indices[start++]=i+base;
  let end=start;
  for(const i of tree.indices) if(closed[i]) indices[end++]=i+base;
  return {low,high,radius,branches:{offset:first*4,count:start-first},leaves:{offset:start*4,count:end-start}};
}

/** @typedef {Span & {far?:Span,crown?:ReturnType<typeof splitCanopy>}} Range
 * @typedef {{vao:WebGLVertexArrayObject,dispose():void}} Owner */

/** Lay out each prototype once, then write directly to upload precision.
 * The synchronous upload consumes only the packed copies, never a shared
 * placement or an editable source.
 * @param {{shape:Prototype,avenue?:boolean,isFoliage?:boolean}[]} entries @param {(s:PropGeometry)=>Owner} make */
export function uploadPropGeometry(entries,make) {
  /** @type {Map<Prototype,{mesh:Range,envelope:Shape|null}>} */
  const prototypes=new Map();
  let floats=0, elements=0;
  /** @param {Shape} source @returns {Span} */
  function reserve(source) {
    const offset=elements*4, count=source.indices.length;
    floats+=source.vertices.length;
    elements+=count;
    return {offset,count};
  }
  const meshes=entries.map(({shape,avenue,isFoliage})=>{
    const existing=prototypes.get(shape);
    if(existing) return existing.mesh;
    /** @type {Range} */
    const mesh=reserve(shape);
    const envelope=avenue ? canopyEnvelope(shape,!!isFoliage) : null;
    if(envelope) {
      if(shape.lodEllipsoids?.length) elements+=mesh.count;
      mesh.far=reserve(envelope);
    }
    prototypes.set(shape,{mesh,envelope});
    return mesh;
  });
  const vertices=new Float32Array(floats), indices=new Uint32Array(elements);
  let cursor=0;
  /** @param {Shape} source @param {Span} span */
  function write(source,span) {
    const base=cursor/11;
    vertices.set(source.vertices,cursor);
    cursor+=source.vertices.length;
    const first=span.offset/4;
    for(let i=0;i<span.count;i++) indices[first+i]=source.indices[i]+base;
    return base;
  }
  for(const [shape,{mesh,envelope}] of prototypes) {
    const base=write(shape,mesh);
    if(envelope && mesh.far) {
      if(shape.lodEllipsoids?.length) mesh.crown=splitCanopy(shape,base,indices,mesh.offset/4+mesh.count);
      write(envelope,mesh.far);
    }
  }
  try {
    const owner=entries.length ? make({vertices,indices}) : null;
    return { meshes, vao:owner?.vao, dispose() { owner?.dispose(); } };
  } finally {
    releaseStaging(vertices);
    releaseStaging(indices);
  }
}
