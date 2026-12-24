// @ts-check
import { SceneShape } from '../core/shape.js';
import { rgb } from '../core/math.js';

/** @param {{byteLength:number,transfer?:(length:number)=>ArrayBuffer}} buffer */
function discard(buffer) { buffer.transfer?.(0); }

// Two cursors, two vectors, RGB, four primitive parameters and a tag.
const stride=16;
const oval=0, stem=1, cappedStem=2, custom=3;
/** @typedef {(point:number[],size:number[],color:number[],a:number,b:number,c:number,d:number)=>void} Cluster */

/** Opaque solids and crowns need not occupy their full vertex arrays at
 * the same time. Only batch self-contained primitives on write-only layers.
 * Explicit vertices and triangles (including palm pairs) stay addressable.
 */
export class FoliageLayer extends SceneShape {
  /** @type {Float64Array | null} */
  pending=null;
  written=0;
  extraVertices=0;
  extraIndices=0;
  /** @type {{start:number,lon:number,lat:number}[]} */
  lodEllipsoids=[];
  /** @type {Cluster[]} */
  emitters=[];

  /** Record exact placement and colour after the map's random choices.
   * Only call on a freshly opened upload writer. */
  deferPrimitives() {
    this.pending=new Float64Array(stride*128);
    this.written=0;
    this.extraVertices=0;
    this.extraIndices=0;
  }

  /** @param {number} kind @param {number[]} p @param {number[]} q
   * @param {number[] | string} color @param {number} a @param {number} b
   * @param {number} c @param {number} d */
  record(kind,p,q,color,a,b,c,d) {
    let data=this.pending;
    if(!data || !this.indexWriter || this.used===undefined) throw new Error('Missing foliage writer');
    const i=this.written, tint=rgb(color);
    if(i===data.length) {
      const next=new Float64Array(2*i);
      next.set(data);
      discard(data.buffer);
      this.pending=data=next;
    }
    data[i]=this.used; data[i+1]=this.indexWriter.used;
    data[i+2]=p[0]; data[i+3]=p[1]; data[i+4]=p[2];
    data[i+5]=q[0]; data[i+6]=q[1]; data[i+7]=q[2];
    data[i+8]=tint[0]; data[i+9]=tint[1]; data[i+10]=tint[2];
    data[i+11]=a; data[i+12]=b; data[i+13]=c; data[i+14]=d;
    data[i+15]=kind;
    this.written+=stride;
  }

  /** A self-contained cluster has no external indices or random choices.
   * Its emitter must consume all three vectors synchronously. The same
   * emitter runs immediately on editable shapes and during inspection.
   * @param {Cluster} emit @param {number} vertices @param {number} indices
   * @param {number[]} p @param {number[]} size @param {number[]|string} color
   * @param {number} a @param {number} [b] @param {number} [c] @param {number} [d] */
  cluster(emit,vertices,indices,p,size,color,a,b=0,c=0,d=0) {
    if(!this.pending)return emit(p,size,rgb(color),a,b,c,d);
    let id=this.emitters.indexOf(emit);
    if(id<0)id=this.emitters.push(emit)-1;
    this.record(custom+id,p,size,color,a,b,c,d);
    this.extraVertices+=vertices;
    this.extraIndices+=indices;
  }

  /** @param {number[]} p @param {number[]} radii @param {number[] | string} color */
  ellipsoid(p,radii,color,lon=10,lat=6,roll=0,yaw=0) {
    if (!this.pending) return super.ellipsoid(p,radii,color,lon,lat,roll,yaw);
    this.record(oval,p,radii,color,lon,lat,roll,yaw);
    this.extraVertices+=(lon+1)*(lat+1);
    this.extraIndices+=6*lon*(lat-1);
  }

  /** @param {number[]} a @param {number[]} b @param {number} r1 @param {number} r2
   * @param {number[] | string} color */
  tube(a,b,r1,r2,color,sides=9,capped=true) {
    if (!this.pending) return super.tube(a,b,r1,r2,color,sides,capped);
    this.record(capped ? cappedStem : stem,a,b,color,r1,r2,sides,0);
    this.extraVertices+=2*(sides+1)+(capped ? 6*sides : 0);
    this.extraIndices+=(capped ? 12 : 6)*sides;
  }

  /** Restore the original triangle order before palm detection and crown
   * sculpting. Raw indices can refer back across several recorded shapes. */
  expand() {
    const primitives=this.pending;
    this.pending=null;
    if (!primitives) return;
    if (!this.written) return discard(primitives.buffer);
    const original=this.vertices, q=this.indices;
    const rawLength=original.length, total=rawLength/11+this.extraVertices;
    const remap=new Uint32Array(rawLength/11);
    // Keep the original vertices at the end of the expanded store. Each
    // pending cluster has an exact vertex count, so the forward write cursor
    // cannot reach any unread raw vertex, even on the final cluster.
    /** @type {{byteLength:number,transferToFixedLength?:(length:number)=>ArrayBuffer}} */
    const buffer=original.buffer;
    const data=this.exclusive && original instanceof Float64Array && buffer.transferToFixedLength
      ? new Float64Array(buffer.transferToFixedLength(total*11*8)) : null;
    if(data)data.copyWithin(this.extraVertices*11,0,rawLength);
    const v=data ? data.subarray(this.extraVertices*11) : original;
    this.beginUpload(total,false,q.length+this.extraIndices,true,undefined,data??undefined);
    const target=this.indexWriter;
    if (!target) throw new Error('Missing foliage index writer');
    let vi=0, qi=0;
    const p=[0,0,0], r=[0,0,0], tint=[0,0,0];
    for (let j=0;j<=this.written;j+=stride) {
      const last=j===this.written, end=last ? v.length : primitives[j];
      if (vi<end) {
        const start=this.vertices.length;
        this.storage.set(v.subarray(vi,end),start);
        const shift=(start-vi)/11;
        this.used=start+end-vi;
        for(let i=vi/11;i<end/11;i++) remap[i]=i+shift;
        vi=end;
      }
      const stop=last ? q.length : primitives[j+1];
      while(qi<stop) target.storage[target.used++]=remap[q[qi++]];
      if(last) break;
      for(let k=0;k<3;k++) {
        p[k]=primitives[j+2+k]; r[k]=primitives[j+5+k]; tint[k]=primitives[j+8+k];
      }
      const a=primitives[j+11], b=primitives[j+12], c=primitives[j+13], kind=primitives[j+15];
      if(kind>=custom)this.emitters[kind-custom](p,r,tint,a,b,c,primitives[j+14]);
      else if(kind===oval) super.ellipsoid(p,r,tint,a,b,c,primitives[j+14]);
      else super.tube(p,r,a,b,tint,c,kind===cappedStem);
    }
    discard(primitives.buffer);
    if(!data)discard(v.buffer);
    discard(q.buffer);
    discard(remap.buffer);
    this.emitters.length=0;
  }

  clearGeometry() {
    if (this.pending) discard(this.pending.buffer);
    this.pending=null;
    this.emitters.length=0;
    super.clearGeometry();
  }
}
