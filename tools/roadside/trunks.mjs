import assert from 'node:assert/strict';
import {transitSites,treeSites} from '../map-kit/src/world/geometry.js';
import {emitCampusStreetLife} from '../map-kit/src/world/assets/whut-street.js';

// Only the lower stem is solid. treeSites.r describes the canopy. Observe the
// very same tubes that build the scene, without consuming any random numbers.
const siteKey = (x,z) => x+','+z;
const DEFAULT_TOP_Y = 1.5;

// Evaluate a WHUT planeTree prototype's exact butt-joined frustum (matching
// tools/roadside/whut-trees.mjs) at local height `yLocal`.
function samplePlaneTreeProfile(index) {
  let whiteBot = null, whiteTop = null, stemTop = null;
  let rWhiteBot = 0, rWhiteTop = 0, rStemTop = 0;
  emitCampusStreetLife({mode:'plane',index},{scenery:{
    tube([x,y,z],end,r,tip) {
      if (x!==0 || z!==0) return;
      if (Math.abs(y - 0.1) < 1e-4 && Math.abs(end[1] - 1.08) < 1e-4) {
        whiteBot = [x, y, z]; whiteTop = end; rWhiteBot = r; rWhiteTop = tip;
      } else if (Math.abs(y + 0.14) < 1e-4) {
        stemTop = end; rStemTop = tip;
      }
    },
    ellipsoid() {}
  }});
  assert.ok(whiteBot && whiteTop && stemTop, 'Missing planeTree trunk geometry for index ' + index);
  const evalAt = (yLocal) => {
    if (yLocal <= whiteTop[1]) {
      const t = Math.max(0, Math.min(1, (yLocal - whiteBot[1]) / (whiteTop[1] - whiteBot[1])));
      return {
        cx: whiteBot[0] + (whiteTop[0] - whiteBot[0]) * t,
        cz: whiteBot[2] + (whiteTop[2] - whiteBot[2]) * t,
        r: rWhiteBot + (rWhiteTop - rWhiteBot) * t,
      };
    }
    const t = Math.max(0, Math.min(1, (yLocal - whiteTop[1]) / (stemTop[1] - whiteTop[1])));
    // Upper bare wood starts at 0.360 at whiteTop (whut-trees.mjs:WOOD_BOT_AT_BAND_TOP)
    // and tapers to rStemTop (0.260) at stemTop (3.50).
    const rUpperStart = 0.36;
    return {
      cx: whiteTop[0] + (stemTop[0] - whiteTop[0]) * t,
      cz: whiteTop[2] + (stemTop[2] - whiteTop[2]) * t,
      r: rUpperStart + (rStemTop - rUpperStart) * t,
    };
  };
  return { rBase: rWhiteBot, evalAt };
}

export function measureStems(scenery, map, build) {
  const roots=new Map(), rootTubes=new Map(), mountain=new Map(), bamboo=new Map();
  const original=scenery.tube;
  scenery.tube=function (...args) {
    const [[x,y,z],end,r,tip,color]=args;
    if (end[1]>y && r>0) {
      const key=siteKey(x,z);
      if (!roots.has(key)) {
        roots.set(key,r);
        rootTubes.set(key,{dx:end[0]-x,dy:end[1]-y,dz:end[2]-z,r,tip});
      }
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
      // including its thicker painted base, then apply the final placement
      // and shader rotation aPropMeta.x = -yaw (shaders/world.vert.glsl:84).
      const profiles=[0,1,2].map(samplePlaneTreeProfile);
      for(const {mode,x,z,yaw=0,index,scale=1} of transitSites) {
        if(mode!=='plane') continue;
        const prof=profiles[index%3];
        const topWorld=prof.evalAt(DEFAULT_TOP_Y / scale);
        const lx=topWorld.cx*scale, lz=topWorld.cz*scale;
        const c=Math.cos(-yaw), s=Math.sin(-yaw);
        const leanX=lx*c-lz*s, leanZ=lx*s+lz*c;
        extras.set(siteKey(x,z),{
          x,z,r:prof.rBase*scale,
          leanX,leanZ,rTop:topWorld.r*scale,topY:DEFAULT_TOP_Y,
        });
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
      const extra=extras.get(key);
      const radius=extra?.r ?? (!kind ? roots.get(key) : undefined);
      extras.delete(key);
      const r=radius ?? fallback;
      assert.ok(Number.isFinite(x)&&Number.isFinite(z)&&r>0&&r<=10,'Invalid '+map+' stem at '+key);
      if(radius) measured++;
      if (extra) return extra;
      if (map==='whut' && !kind && rootTubes.has(key)) {
        const tb=rootTubes.get(key);
        const t=Math.max(0,Math.min(1,DEFAULT_TOP_Y/Math.max(tb.dy,1e-4)));
        return {
          x,z,r,
          leanX:tb.dx*t,leanZ:tb.dz*t,
          rTop:tb.r+(tb.tip-tb.r)*t,topY:DEFAULT_TOP_Y,
        };
      }
      return {x,z,r};
    });
    console.log(map,'measured stems:',measured,'other sites:',sites.length-measured,'additional:',extras.size);
    return trunks.concat([...extras.values()]);
  };
}
