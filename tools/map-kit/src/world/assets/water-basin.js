// @ts-check
import { UP, WATER_Y, rgb } from '../../core/math.js';

/**
 * Even-odd fill for a closed, possibly folded shoreline. Split where two
 * banks exchange order, so each wet interval is a trapezoid. Bank depth
 * can fade at an open channel. The supplied ring repeats the first point.
 * @param {{bank:number[][], shallows:number, deepUv:number, foamUv:number}} spec
 * @param {{water:Pick<import('../../core/shape.js').Shape,'vertex'|'indices'>,
 *   opening:(x:number,z:number)=>number}} sinks
 */
export function emitWaterBasin({ bank, shallows, deepUv, foamUv }, { water, opening }) {
  const levels = new Set(bank.slice(0, -1).map(p => p[1]));
  const edges = [];
  for (let i = 1; i < bank.length; i++) {
    const [x,z] = bank[i-1], [u,v] = bank[i === bank.length - 1 ? 0 : i];
    if (z === v) continue;
    const slope = (u-x) / (v-z), min = Math.min(z,v), max = Math.max(z,v);
    /** @param {number} y */
    const at = y => x + slope * (y-z);
    for (const e of edges) {
      const a = Math.max(min, e.min), b = Math.min(max, e.max);
      if (a >= b || (at(a)-e.at(a)) * (at(b)-e.at(b)) >= 0) continue;
      levels.add(a + (e.at(a)-at(a)) / (slope-e.slope));
    }
    edges.push({ min, max, at, slope });
  }
  const color = rgb('#6caa99');
  /** @param {number} x @param {number} u @param {number} z */
  function row(x,u,z) {
    const inset = u-x > 1e-8 ? Math.min((u-x) * .36, shallows) : 0;
    const left = foamUv - opening(x,z) * (foamUv-deepUv);
    const right = foamUv - opening(u,z) * (foamUv-deepUv);
    const depth = Math.max(deepUv, Math.min(left,right) - inset / shallows * (foamUv-deepUv));
    return [water.vertex([x, WATER_Y, z], UP, color, left, 0),
      water.vertex([x+inset, WATER_Y, z], UP, color, depth, 0),
      water.vertex([u-inset, WATER_Y, z], UP, color, depth, 0),
      water.vertex([u, WATER_Y, z], UP, color, right, 0)];
  }
  const heights = [...levels].sort((a,b) => a-b);
  for (let i = 1; i < heights.length; i++) {
    const a = heights[i-1], b = heights[i], z = (a+b) / 2;
    if (b-a < 1e-8) continue;
    const hits = edges.filter(e => e.min < z && z < e.max).sort((p,q) => p.at(z)-q.at(z));
    for (let k = 0; k < hits.length; k += 2) {
      const p = hits[k], q = hits[k+1];
      const l = p.at(a), r = q.at(a), u = p.at(b), v = q.at(b);
      const near = row(l,r,a), far = row(u,v,b);
      for (let j = 0; j < 3; j++) {
        if (v-u > 1e-8) water.indices.push(near[j], far[j], far[j+1]);
        if (r-l > 1e-8) water.indices.push(near[j], far[j+1], near[j+1]);
      }
    }
  }
}

/**
 * A stepped channel in increasing z order. One cross-section describes
 * both shores. Keep the water edges on the same lines as the hazard.
 * @param {{sections:ReadonlyArray<{x:number,y:number,z:number,half:number}>}} spec
 * @param {{water:Pick<import('../../core/shape.js').Shape,'vertex'|'indices'>,
 * scenery:Pick<import('../../core/shape.js').Shape,'triangle'|'quad'|'ellipsoid'>}} sinks
 */
export function emitRockCascade({sections},{water,scenery}) {
  const tint=rgb('#74b5ae');
  for(let i=1;i<sections.length;i++) {
    const a=sections[i-1], b=sections[i];
    const drop=a.y-b.y, span=b.z-a.z, length=Math.hypot(drop,span);
    const n=[0,span/length,drop/length];
    /** @param {typeof a} row @param {number} t @param {number} [lift] */
    const at=(row,t,lift=0)=>[row.x+row.half*t,row.y+WATER_Y+lift,row.z];
    /** @param {typeof a} row */
    function strip(row) {
      return [-1,-.65,0,.65,1].map(t=>water.vertex(at(row,t),n,tint,Math.abs(t)===1?.99:drop>.5?.78:.48,0));
    }
    const upper=strip(a),lower=strip(b);
    for(let j=0;j<4;j++) water.indices.push(upper[j],lower[j],lower[j+1],upper[j],lower[j+1],upper[j+1]);
    if(drop>.35) for(let j=0;j<11;j++) {
      const u=(j-5)*.164+Math.sin(i*29+j)*.034;
      const start=at(a,u),end=at(b,u);
      const ripple=Math.sin(i*73+j*58),width=.025+.014*ripple;
      /** @param {number} f @param {number} dx */
      const foam=(f,dx)=>[start[0]+(end[0]-start[0])*f+dx,start[1]-drop*f+.048,start[2]+span*f];
      const top=.38+.36*Math.cos(j*17+i),w=width*b.half;
      scenery.quad(foam(top,-w*.29),foam(1,-w),foam(1,w),foam(top,w*.42),
        j%2?'#b9e5e1':'#9eced3',n);
      if(j%2) scenery.ellipsoid(end,[.83+.28*ripple,.13,.42],'#d8ede3',6,2,0,i);
    }
    for(const side of [-1,1]) {
      const left=at(a,side),right=at(b,side);
      // Stagger the boulders on each bank and sink their bases into the
      // terrain. They stay on the channel margin, away from the riding line.
      const k=Math.sin(i*19+side*5);
      for(const f of [0,.5]) {
        const radius=(a.y>0?1.25:.56)+.43*Math.cos(i*13+f*33+side);
        const x=left[0]+(right[0]-left[0])*f+side*(.44+.21*k);
        const y=a.y-drop*f,z=a.z+span*f;
        scenery.ellipsoid([x,y-.56+.24*k,z],[radius,radius*(.81+.4*f),span*.63],
          k>.4?'#908779':k<-.3?'#5b6155':'#756e5c',6,3,.32*k,i+f);
      }
      const l=[left[0]+side*(.57+.3*Math.sin(i-1)),a.y+.11,left[2]];
      const r=[right[0]+side*(.57+.3*Math.sin(i)),b.y+.11,right[2]];
      const base=[l[0]+side*1.6,a.y-3,l[2]],end=[r[0]+side*1.6,b.y-3,r[2]];
      scenery.quad([left[0],a.y-3,left[2]],[right[0],b.y-3,right[2]],r,l,'#817761',[-side*.91,.41,0]);
      scenery.quad(l,r,end,base,i%2?'#948c73':'#797c61',[side*.56,.83,0]);
    }
  }
}
