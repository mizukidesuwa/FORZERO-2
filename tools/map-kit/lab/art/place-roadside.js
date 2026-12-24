// @ts-check
import { appendModel, localFrame } from '../../src/world/assets/index.js';

/** @typedef {{vertices:number[],indices:number[]}} Decoration */
/** @typedef {Partial<Record<string,Decoration>>} Decorations */
/**
 * Only receives the solid colour layer and height/light adapters. No saved
 * player data, physics, map object or footprint writer reaches this pass.
 * @param {Decorations} models
 * @param {Record<string,number>} placed
 * @returns {import('../../src/world/map-package-scene.js').DecorationRenderer}
 */
export function replacementRenderer(models,placed) {
  return (spec,{scenery,groundAt,lamp})=>{
    const {id,x,z,yaw}=spec;
    const model=models[id];
    if (!model) return false;
    const frame=localFrame({x,z,yaw});
    const count=spec.id==='road-chevron'?spec.count:1;
    for(let n=0;n<count;n++) {
      const u=spec.id==='road-chevron'?(n-(count-1)*.5)*spec.spacing:0;
      const [px,,pz]=frame.p(u,0,0);
      let y=groundAt(px,pz);
      let mesh=model;
      if(id==='park-bench') {
        // Fit each plate to its four corners. Finish the transition below
        // the seat so the slats stay level on a sloped roadside.
        const v=model.vertices.slice();
        for(let i=0;i<v.length;i+=11)if(v[i+1]<.001) {
          y=Math.max(y,frame.ground(v[i],v[i+2],groundAt));
        }
        for(let i=0;i<v.length;i+=11)if(v[i+1]<.36) {
          v[i+1]+=(frame.ground(v[i],v[i+2],groundAt)-y)*(1-v[i+1]/.36);
        }
        mesh={vertices:v,indices:model.indices};
      }
      appendModel(scenery,mesh,{x:px,y,z:pz,yaw});
      if(id==='street-lamp')lamp(frame.p(.80,y+3.527,0));
      placed[id]=(placed[id]??0)+1;
    }
    return true;
  };
}
