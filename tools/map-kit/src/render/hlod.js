// @ts-check
import {canopyLod,mapLod} from '../data/lighting-field.js';
import {seesBounds} from './static-visibility.js';

/** @typedef {{low:number[],high:number[]}} Bounds */
/** @typedef {[{offset:number,count:number,bounds:Bounds,owner:object,material:number,vao:object,texture:object,distantEntry?:Entry},Float32Array]} Entry */
/** @typedef {{bounds:Bounds, near:Entry|null, proxy:Entry|null, first?:Branch, second?:Branch, cells:number, indices:number, distant:boolean}} Branch */

/** Contiguous children can share a parent draw in the same buffer. A cut
 * through a crown keeps the original topology from distantIndexBuffer.
 * @param {Entry[]} entries @param {number} begin @param {number} end @param {number} groupWidth @returns {Branch} */
function build(entries,begin,end,groupWidth){
  if(end===begin+1){
    const near=entries[begin],mesh=near[0];
    return {bounds:mesh.bounds,near,proxy:mesh.distantEntry??null,cells:1,indices:mesh.count,distant:false};
  }
  const mid=(begin+end)>>>1;
  const first=build(entries,begin,mid,groupWidth),second=build(entries,mid,end,groupWidth);
  const low=first.bounds.low.map((n,i)=>Math.min(n,second.bounds.low[i]));
  const high=first.bounds.high.map((n,i)=>Math.max(n,second.bounds.high[i]));
  const bounds={low,high};
  const left=first.proxy,right=second.proxy;
  /** @type {Entry|null} */
  let proxy=null;
  if(left&&right&&Math.max(high[0]-low[0],high[2]-low[2])<=groupWidth){
    const a=left[0],b=right[0];
    if(a.owner===b.owner && a.vao===b.vao && a.material===b.material && a.texture===b.texture &&
      left[1]===right[1] && a.offset+4*a.count===b.offset){
      proxy=[{...a,count:a.count+b.count,bounds},left[1]];
    }
  }
  return {bounds,first,second,near:null,proxy,cells:end-begin,indices:first.indices+second.indices,distant:false};
}

/** Only accept a whole parent if all descendants are in view. Test occlusion
 * conservatively. Mixed and near groups descend to their original cells.
 * @param {number[][]} planes @param {Bounds} bounds */
function contains(planes,{low,high}){
  for(let i=0;i<planes.length;i++){
    const [x,y,z,w]=planes[i];
    if(w+x*(x<0?high[0]:low[0])+y*(y<0?high[1]:low[1])+z*(z<0?high[2]:low[2])<0)return false;
  }
  return true;
}

/** @param {{enter:number,leave:number,maxGroupWidth:number}} [rule] */
export function createHierarchy(rule=canopyLod){
  /** @type {WeakMap<Entry[],Branch>} */
  const cache=new WeakMap();
  const stats={parents:0,cells:0,saved:0};
  /** @param {Entry[]} entries @param {number[][]} planes @param {number[]} eye @param {Entry[]} result
   * @param {(b:Bounds)=>boolean} [hidden] @param {number} [focal] */
  function query(entries,planes,eye,result,hidden,focal=mapLod.referenceFocal){
    const scale=Math.max(1,focal/mapLod.referenceFocal);
    stats.parents=stats.cells=stats.saved=0;
    let used=0;
    /** @param {Branch} node */
    function visit(node){
      const {bounds,near,proxy}=node;
      if(!seesBounds(planes,bounds)||hidden?.(bounds))return;
      if(proxy){
        const dx=Math.max(0,bounds.low[0]-eye[0],eye[0]-bounds.high[0]);
        const dz=Math.max(0,bounds.low[2]-eye[2],eye[2]-bounds.high[2]);
        const distance=scale*(node.distant?rule.leave:rule.enter);
        node.distant=dx*dx+dz*dz>distance*distance;
        if(node.distant&&(near||contains(planes,bounds))){
          result[used++]=proxy;
          stats.cells+=node.cells;
          if(!near)stats.parents++;
          stats.saved+=(node.indices-proxy[0].count)/3;
          return;
        }
      }
      if(near)result[used++]=near;
      else if(node.first&&node.second){visit(node.first);visit(node.second);}
    }
    if(entries.length){
      let root=cache.get(entries);
      if(!root){root=build(entries,0,entries.length,rule.maxGroupWidth);cache.set(entries,root);}
      visit(root);
    }
    result.length=used;
  }
  return {query,stats};
}

/** @typedef {{solid:Entry[],foliage:Entry[],ground:Entry[]}} Layers */
export function createMapHierarchy(){
  const solid=createHierarchy(mapLod.solid),foliage=createHierarchy(mapLod.foliage),ground=createHierarchy(mapLod.ground);
  const stats={parents:0,cells:0,saved:0,solid:solid.stats,foliage:foliage.stats,ground:ground.stats};
  /** @param {Layers} scene @param {Layers} lists @param {number[][]} planes @param {number[]} eye
   * @param {number} focal @param {(b:Bounds)=>boolean} [hidden] */
  function query(scene,lists,planes,eye,focal,hidden){
    solid.query(scene.solid,planes,eye,lists.solid,hidden,focal);
    foliage.query(scene.foliage,planes,eye,lists.foliage,hidden,focal);
    ground.query(scene.ground,planes,eye,lists.ground,undefined,focal);
    for(const k of /** @type {const} */(['parents','cells','saved']))stats[k]=solid.stats[k]+foliage.stats[k]+ground.stats[k];
  }
  return {query,stats};
}
