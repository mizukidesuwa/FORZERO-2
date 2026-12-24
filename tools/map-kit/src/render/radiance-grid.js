// @ts-check
import {radianceGrid as grid} from '../data/lighting-field.js';
import {frontageMaterial as wall} from '../data/map-assets.js';
import {releaseStaging} from './mesh-resources.js';

const {brick:B,cell,width:N,slices:H,columns:C}=grid;
const volume=B**3, slice=B*B, masks=Math.ceil(slice/32), header=B*(1+masks);
/** @param {number} x @param {number} y @param {number} z */
function key(x,y,z){return (y*65536+z)*65536+x;}

/** Sparse world-space surface samples. CPU staging is consumed during upload,
 * so store only a compact albedo and a coverage/material code per occupied cell.
 * Terrain and road height are injected from the live ground projection.
 */
export function createRadianceGrid(){
  /** @type {Map<number,number>} */
  const pages=new Map();
  // A facade or a lamp touches only a small part of an 8³ brick.
  // Reserve rows on first write. Zero offsets denote untouched rows.
  const batch=N, rowsPerBlock=batch*slice;
  /** @type {Uint32Array[]} */
  const offsets=[];
  let rows=0;
  /** @type {Uint32Array[]} */
  const blocks=[];
  /** @type {Uint32Array | null} */
  let packed=null;
  let samples=0,occupied=0,overflow=false,finished=false;
  function releaseBlocks(){
    for(const block of blocks)releaseStaging(block);
    for(const table of offsets)releaseStaging(table);
    offsets.length=0;
    blocks.length=0;
  }
  function stagingBytes(){return (offsets.length*rowsPerBlock+blocks.length*batch*volume)*4;}
  function discard(){
    releaseBlocks();
    if(packed)releaseStaging(packed);
    packed=null;
    pages.clear();
    overflow=true;
  }
  /** @param {number} x @param {number} y @param {number} z @param {number} word */
  function put(x,y,z,word){
    if(overflow)return;
    const a=Math.floor(x/B),b=Math.floor(y/B),c=Math.floor(z/B);
    if(Math.max(Math.abs(a),Math.abs(b),Math.abs(c))>=32768)return;
    const id=key(a,b,c);
    let index=pages.get(id);
    if(index===undefined){
      if(pages.size>=grid.maxBricks){discard();return;}
      index=pages.size;
      if(index%batch===0)offsets.push(new Uint32Array(rowsPerBlock));
      pages.set(id,index);
    }
    const table=offsets[Math.floor(index/batch)], slot=index%batch*slice+(y-b*B)*B+z-c*B;
    let row=table[slot]-1;
    if(row<0){
      row=rows++;
      if(row%rowsPerBlock===0)blocks.push(new Uint32Array(batch*volume));
      table[slot]=row+1;
    }
    const page=blocks[Math.floor(row/rowsPerBlock)],i=row%rowsPerBlock*B+x-a*B;
    if((page[i]>>>24)<(word>>>24)){
      if(!page[i])occupied++;
      page[i]=word;
    }
  }
  /** @param {Float32Array} v @param {Uint32Array} ix @param {number} end @param {number} material */
  function rasterize(v,ix,end,material){
    if(finished)throw Error('Finalized radiance grid');
    if(overflow||!(material===0||material===6))return;
    for(let i=0;i<end;i+=3){
      const a=ix[i]*11,b=ix[i+1]*11,c=ix[i+2]*11;
      const x=v[a]/cell,y=v[a+1]/cell,z=v[a+2]/cell;
      const dx=v[b]/cell-x,dy=v[b+1]/cell-y,dz=v[b+2]/cell-z;
      const ex=v[c]/cell-x,ey=v[c+1]/cell-y,ez=v[c+2]/cell-z;
      const span=Math.max(Math.abs(dx),Math.abs(dy),Math.abs(dz),Math.abs(ex),Math.abs(ey),Math.abs(ez));
      if(samples>grid.maxSamples){discard();return;}
      // Long railings and trim can span many cells while covering almost
      // no solid angle. Keep the load proportional to surface area.
      if(span>.5 && (dy*ez-dz*ey)**2+(dz*ex-dx*ez)**2+(dx*ey-dy*ex)**2 < span*span*.0025)continue;
      const family=v[a+10]<=-wall.origin?Math.floor((v[a+9]+.0001)/wall.familyStride):-1;
      const code=material===6?72:family===wall.residence?224:family>=0&&family!==wall.brickwork?200:156;
      const word=code<<24 | Math.min(255,Math.max(0,v[a+6]*255)) |
        Math.min(255,Math.max(0,v[a+7]*255))<<8 | Math.min(255,Math.max(0,v[a+8]*255))<<16;
      if(span<.5){
        samples++;
        put(Math.floor(x+(dx+ex)/3),Math.floor(y+(dy+ey)/3),Math.floor(z+(dz+ez)/3),word);
      }else{
        const sx=Math.max(0,dx,ex)-Math.min(0,dx,ex);
        const sy=Math.max(0,dy,ey)-Math.min(0,dy,ey);
        const sz=Math.max(0,dz,ez)-Math.min(0,dz,ez);
        const axis=sx>=sy&&sx>=sz?0:sy>=sz?1:2;
        let lo=a,mid=b,hi=c,tmp;
        if(v[lo+axis]>v[mid+axis]){tmp=lo;lo=mid;mid=tmp;}
        if(v[mid+axis]>v[hi+axis]){tmp=mid;mid=hi;hi=tmp;}
        if(v[lo+axis]>v[mid+axis]){tmp=lo;lo=mid;mid=tmp;}
        const steps=Math.min(grid.maxEdgeSteps,Math.ceil(Math.max(sx,sy,sz)*1.15));
        for(let j=0;j<steps;j++){
          const t=(j+.5)/steps;
          const point=v[lo+axis]+(v[hi+axis]-v[lo+axis])*t;
          const pivot=point<v[mid+axis]?lo:hi;
          const u=(point-v[pivot+axis])/(v[mid+axis]-v[pivot+axis]);
          const px=v[lo]+(v[hi]-v[lo])*t,py=v[lo+1]+(v[hi+1]-v[lo+1])*t,pz=v[lo+2]+(v[hi+2]-v[lo+2])*t;
          const ax=v[pivot]+(v[mid]-v[pivot])*u-px;
          const ay=v[pivot+1]+(v[mid+1]-v[pivot+1])*u-py;
          const az=v[pivot+2]+(v[mid+2]-v[pivot+2])*u-pz;
          const across=Math.max(1,Math.min(grid.maxEdgeSteps,Math.ceil(Math.max(Math.abs(ax),Math.abs(ay),Math.abs(az))/cell)));
          samples+=across;
          for(let k=0;k<across;k++){
            const f=(k+.5)/across;
            put(Math.floor((px+ax*f)/cell),Math.floor((py+ay*f)/cell),Math.floor((pz+az*f)/cell),word);
          }
        }
      }
      if(overflow)return;
    }
  }
  /** @param {number[][]} sites */
  function lamps(sites){
    if(finished)throw Error('Finalized radiance grid');
    for(const site of sites){
      if(overflow)return;
      put(Math.floor(site[0]/cell),Math.floor(site[1]/cell),Math.floor(site[2]/cell),0xff428cff);
    }
  }
  /** Freeze the grid after the last lamp. Each horizontal slice has a
   * starting word and occupancy bits, followed by only its nonzero colors.
   * Keep rows if a custom map fills almost every voxel. */
  function finish(){
    if(finished||!pages.size)return;
    finished=true;
    const used=pages.size*header+occupied;
    if(used*4>=stagingBytes())return;
    packed=new Uint32Array(used);
    let cursor=pages.size*header;
    for(let index=0;index<pages.size;index++){
      const table=offsets[Math.floor(index/batch)];
      for(let y=0;y<B;y++){
        const at=index*header+y*(1+masks),start=index%batch*slice+y*B;
        packed[at]=cursor;
        for(let z=0;z<B;z++){
          const row=table[start+z]-1;
          if(row<0)continue;
          const page=blocks[Math.floor(row/rowsPerBlock)],base=row%rowsPerBlock*B;
          for(let x=0;x<B;x++){
            const word=page[base+x],k=z*B+x;
            if(!word)continue;
            packed[at+1+(k>>>5)]|=1<<(k&31);
            packed[cursor++]=word;
          }
        }
      }
    }
    releaseBlocks();
  }
  /** @param {ArrayLike<number>} origin Lower corner, aligned to the probe grid.
   * @param {Uint8Array} data RGBA8 slice atlas in row-major order. */
  function extract(origin,data){
    if(data.length!==N*N*H*4)throw RangeError('Radiance atlas size');
    const dest=new Uint32Array(data.buffer,data.byteOffset,data.length/4);
    dest.fill(0);
    const x=origin[0]/cell,y=origin[1]/cell,z=origin[2]/cell;
    if(x%B||z%B||!Number.isInteger(y))throw RangeError('Misaligned radiance clip');
    for(let j=0;j<H;j++){
      const by=Math.floor((y+j)/B),layer=y+j-by*B;
      const base=Math.floor(j/C)*N*N*C+(j%C)*N;
      for(let k=0;k<N;k+=B)for(let i=0;i<N;i+=B){
        const index=pages.get(key((x+i)/B,by,(z+k)/B));
        if(index===undefined)continue;
        if(packed){
          const at=index*header+layer*(1+masks);
          let cursor=packed[at];
          for(let m=0;m<masks;m++){
            let bits=packed[at+1+m];
            while(bits){
              const pos=m*32+31-Math.clz32(bits&-bits);
              dest[base+(k+Math.floor(pos/B))*N*C+i+pos%B]=packed[cursor++];
              bits&=bits-1;
            }
          }
          continue;
        }
        const table=offsets[Math.floor(index/batch)],start=index%batch*slice+layer*B;
        for(let r=0;r<B;r++){
          const row=table[start+r]-1;
          if(row<0)continue;
          const page=blocks[Math.floor(row/rowsPerBlock)],offset=row%rowsPerBlock*B;
          const out=base+(k+r)*N*C+i;
          for(let q=0;q<B;q++)dest[out+q]=page[offset+q];
        }
      }
    }
  }
  return {rasterize,lamps,finish,extract,dispose:discard,get valid(){return !overflow&&pages.size>0;},
    get bytes(){return packed?.byteLength??stagingBytes();},get samples(){return samples;}};
}
