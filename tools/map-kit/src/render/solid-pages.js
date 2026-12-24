// @ts-check
import { solidPages } from '../data/map-assets.js';
import { mapLod } from '../data/lighting-field.js';
import { IDENTITY } from '../core/math.js';
import { masonry, scenery, urban } from '../world/geometry.js';
import { collectWalls } from './wall-visibility.js';
import { meshCells } from './bounds.js';
import { packStaticMesh, staticStride } from './static-vertices.js';
import { releaseStaging } from './mesh-resources.js';

/** @param {string} id */
export function supportsSolidPages(id) { return Object.hasOwn(solidPages.capacity,id); }

/** @typedef {{offset:number,count:number}} Range
 * @typedef {{low:number[],high:number[]}} Bounds
 * @typedef {{near:Range,far:Range,base:number,indices:Uint16Array|Uint32Array}} Piece
 * @typedef {{key:number,bounds:Bounds,count:number,coarse:number,parts:Piece[][]}} Cell
 * @typedef {{vao:object,texture:object,dispose:()=>void}} Owner
 * @typedef {{append:(bytes:Uint8Array)=>void,finish:(indices:Uint32Array)=>Owner,dispose:()=>void}} Destination
 * @typedef {(stage:string, buffers:ArrayBufferView[])=>void} Sample */

/** Accept only complete write-only models. The vertex buffer is populated in
 * emission order. Index ranges restore the original cell and layer order.
 * @param {Destination} output @param {Sample} [sample] */
export function createSolidPages(output,sample) {
  const sources=[masonry,scenery,urban];
  /** @type {Map<number,Cell>} */
  const cells=new Map();
  /** @type {Float32Array[][]} */
  const walls=[[],[],[]];
  /** @type {(Uint16Array|Uint32Array)[]} */
  const pages=[];
  let base=0,layer=0,committed=false,checkpoint=0;
  /** @param {string} name @param {ArrayBufferView[]} extra */
  function record(name,...extra){
    if(sample)sample(name,[...pages,...walls.flat(),...extra]);
  }
  /** @param {Float32Array} vertices
   * @param {{indices:Uint32Array,distant:Map<Range,Range>}} buffers
   * @param {(Range & {bounds:Bounds})[]} ranges @param {{key:number}[]} keys */
  function collectPage(vertices,{indices,distant},ranges,keys){
    try {
      record('solid-pack',vertices,indices);
      const packed=packStaticMesh(vertices,indices,0);
      if(!packed || packed.stride!==staticStride)throw Error('Unsupported solid format');
      const length=packed.data.byteLength/staticStride;
      output.append(packed.data);
      const data=length<=65535?new Uint16Array(indices):indices.slice();
      pages.push(data);
      for(const [i,near] of ranges.entries()){
        const far=distant.get(near)??near;
        const key=keys[i].key;
        let cell=cells.get(key);
        if(!cell) {
          cell={key,bounds:near.bounds,count:0,coarse:0,parts:[[],[],[]]};
          cells.set(key,cell);
        } else {
          for(let j=0;j<3;j++){
            cell.bounds.low[j]=Math.min(cell.bounds.low[j],near.bounds.low[j]);
            cell.bounds.high[j]=Math.max(cell.bounds.high[j],near.bounds.high[j]);
          }
        }
        cell.count+=near.count;
        cell.coarse+=far.count;
        cell.parts[layer].push({near,far,base,indices:data});
      }
      base+=length;
      record('solid-written',vertices,indices);
    } finally {
      releaseStaging(vertices);
      releaseStaging(indices);
    }
  }

  function flush(last=false) {
    for(layer=0;layer<sources.length;layer++){
      const shape=sources[layer];
      if(!last && (shape.used??0)<solidPages.batch*11)continue;
      if(shape.used){
        if(layer!==1)walls[layer].push(collectWalls([shape]));
        meshCells({collectPage},[shape],0,32,{solid:true,detail:mapLod.solid},true);
      }
      shape.clearGeometry();
      if('lodEllipsoids' in shape && Array.isArray(shape.lodEllipsoids))shape.lodEllipsoids.length=0;
      if(!last)shape.beginUpload(0,true);
    }
  }

  function clear() {
    for(const data of pages)releaseStaging(data);
    for(const group of walls){
      for(const data of group)releaseStaging(data);
      group.length=0;
    }
    pages.length=0;
    cells.clear();
  }

  /** @param {import('../core/shape.js').Shape|null} [mountains] */
  function finish(mountains){
    flush(true);
    if(mountains){
      layer=2;
      meshCells({collectPage},[mountains],0,32,{solid:true,detail:mapLod.solid},true,mountains);
    }
    const ordered=Array.from(cells.values()).sort((a,b)=>a.key-b.key);
    let fine=0,coarse=0;
    for(const cell of ordered){
      if(cell.count<36||cell.coarse>cell.count*(1-mapLod.solid.minSaving))cell.coarse=0;
      fine+=cell.count;
      coarse+=cell.coarse;
    }
    const indices=new Uint32Array(fine+coarse);
    /** @type {{offset:number,farOffset:number}[]} */
    const spans=[];
    let cursor=0,tail=fine;
    for(const cell of ordered){
      spans.push({offset:cursor*4,farOffset:tail*4});
      for(const pieces of cell.parts)for(const {base,near,far,indices:local} of pieces){
        const a=near.offset/4;
        for(let k=a;k<a+near.count;k++)indices[cursor++]=base+local[k];
        if(!cell.coarse)continue;
        const b=far.offset/4;
        for(let k=b;k<b+far.count;k++)indices[tail++]=base+local[k];
      }
    }
    const parts=walls.flat();
    const blockers=new Float32Array(parts.reduce((n,part)=>n+part.length,0));
    let at=0;
    for(const part of parts){blockers.set(part,at);at+=part.length;}
    record('solid-index',indices,blockers);
    clear();
    const owner=output.finish(indices);
    releaseStaging(indices);
    const solid=ordered.map(({bounds,count,coarse},i)=>{
      const mesh={bounds,count,offset:spans[i].offset,material:0,owner,vao:owner.vao,texture:owner.texture};
      if(coarse)Object.assign(mesh,{distantEntry:[{...mesh,count:coarse,offset:spans[i].farOffset},IDENTITY]});
      return [mesh,IDENTITY];
    });
    committed=true;
    return {solid,walls:blockers,owner,mountains};
  }
  return {flush(){
    flush();
    if(pages.length-checkpoint<solidPages.pagesPerStep)return false;
    checkpoint=pages.length;
    return true;
  }, finish, dispose(){
    clear();
    if(!committed)output.dispose();
  }};
}
