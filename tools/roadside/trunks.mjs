import assert from 'node:assert/strict';
import {transitSites,treeSites} from '../../../FORZERO-6/src/world/geometry.js';
import {emitCampusStreetLife} from '../../../FORZERO-6/src/world/assets/whut-street.js';

// Only the lower stem is solid. treeSites.r describes the canopy. Observe the
// very same tubes that build the scene, without consuming any random numbers.
const siteKey = (x,z) => x+','+z;
export function measureStems(scenery, map, build) {
  const roots=new Map(), mountain=new Map(), bamboo=new Map();
  const original=scenery.tube;
  scenery.tube=function (...args) {
    const [[x,y,z],end,r,tip,color]=args;
    if (end[1]>y && r>0) {
      const key=siteKey(x,z);
      if (!roots.has(key)) roots.set(key,r);
      // yuehai-trees.js emits each clump's green stems before yuehai-grove.js
      // appends one planting site. The centre of the clump can be empty.
      if (map==='yuehai' && (color==='#73793c' || color==='#8a9054')) {
        const site=treeSites.length;
        if (!bamboo.has(site)) bamboo.set(site,[]);
        bamboo.get(site).push({x,z,r});
      }
      // Shunde's mountain stands use emitMountainTree without a footprint
      // sink. Match the two stem tapers from assets/trees.js. Branches use
      // the same bark but a different taper and start above the rider.
      if (map==='shunde' && ((color==='#756750' && r===.15 && tip===.07) ||
          ((color==='#716452' || color==='#665741') && Math.abs(tip/r-2/3)<1e-10)))
        mountain.set(key,{x,z,r});
    }
    return original.apply(this,args);
  };
  try { build(); } finally { delete scenery.tube; }
  return (sites,fallback) => {
    const extras=new Map(mountain);
    if (map==='whut') {
      // Avenue trees are instanced separately. Measure each local prototype
      // including its thicker painted base, then apply the final placement.
      const radii=[0,1,2].map(index=>{
        let radius=0;
        emitCampusStreetLife({mode:'plane',index},{scenery:{
          tube([x,,z],end,r) { if(x===0 && z===0) radius=Math.max(radius,r); },
          ellipsoid() {}
        }});
        assert.ok(radius>0);
        return radius;
      });
      for(const {mode,x,z,index,scale=1} of transitSites) {
        if(mode==='plane') extras.set(siteKey(x,z),{x,z,r:radii[index%3]*scale});
      }
    }
    let measured=0;
    const trunks=sites.flatMap(({x,z,kind},index)=>{
      if (bamboo.has(index)) {
        const stems=bamboo.get(index);
        assert.ok(stems.every(s=>Math.hypot(s.x-x,s.z-z)<=sites[index].r),'Misplaced bamboo at '+siteKey(x,z));
        measured++;
        return stems;
      }
      const key=siteKey(x,z);
      const radius=extras.get(key)?.r ?? (!kind ? roots.get(key) : undefined);
      extras.delete(key);
      const r=radius ?? fallback;
      assert.ok(Number.isFinite(x)&&Number.isFinite(z)&&r>0&&r<=10,'Invalid '+map+' stem at '+key);
      if(radius) measured++;
      return {x,z,r};
    });
    console.log(map,'measured stems:',measured,'other sites:',sites.length-measured,'additional:',extras.size);
    return trunks.concat([...extras.values()]);
  };
}
