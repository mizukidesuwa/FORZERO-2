// @ts-check
/** @typedef {ReturnType<typeof import('../world/map-package-scene.js').createMapPackageScene>} AssetScene */
/** @typedef {ReturnType<AssetScene['authoring']['drawAsset']>} Footprints */
/** @typedef {{code:string,asset:string,part:string,input:unknown,actual:unknown,expected:unknown,hint:string}} Diagnostic */
/** @typedef {{id:string,x:number,z:number,yaw:number,scale?:number,collides?:boolean}} Pose */

/**
 * Structural checks for models made of ordered Shape.box calls. Measure emitted
 * vertices independently of the frame helper, including the map's final lift.
 * @param {Pose} spec @param {import('../core/shape.js').Shape} mesh
 * @param {Footprints} solids @param {(x:number,z:number)=>number} elevation
 * @returns {Diagnostic[]}
 */
export function structureIssues(spec,mesh,solids,elevation) {
  const {id:asset,x,z,yaw,scale=1}=spec;
  /** @type {Diagnostic[]} */
  const issues=[];
  if (!['park-bench','portal-crane','emitCourtyardBench'].includes(asset)) return issues;
  const eps=0.001, c=Math.cos(yaw), s=Math.sin(yaw);
  const base=elevation(x,z);
  const input={...spec,base};
  /** @param {string} code @param {string} part @param {unknown} actual @param {unknown} expected @param {string} hint */
  const issue=(code,part,actual,expected,hint)=>issues.push({code,asset,part,input,actual,expected,hint});
  const boxes=asset==='park-bench'?12:asset==='portal-crane'?20:7;
  if(mesh.vertices.length!==boxes*24*11) {
    issue('PART_COUNT','boxes',mesh.vertices.length/264,boxes,'对照发射顺序检查部件是否齐全。');
    return issues;
  }
  /** @param {number} i */
  function bounds(i) {
    const u=[],v=[],h=[],grounds=[];
    for(let j=i*24*11;j<(i+1)*24*11;j+=11) {
      const [px,y,pz]=mesh.vertices.slice(j,j+3);
      u.push((px-x)*c-(pz-z)*s);
      v.push((px-x)*s+(pz-z)*c);
      h.push(y);
      grounds.push(elevation(px,pz));
    }
    return {left:Math.min(...u),right:Math.max(...u),front:Math.max(...v),back:Math.min(...v),
      low:Math.min(...h),high:Math.max(...h),gap:Math.min(...h)-Math.min(...grounds)};
  }
  if(asset==='portal-crane') {
    if (solids.length!==(spec.collides?4:0)) issue('PADS','footprints',solids.length,spec.collides?4:0,'只在四个支座登记足迹。');
    if (spec.collides) for(const i of [0,1,2,3]) {
      const pad=bounds(i*2+1), u=(pad.left+pad.right)/2, v=(pad.front+pad.back)/2;
      const expected=[(i<2?-5:5)*scale,(i%2?4:-4)*scale];
      const solid=solids.find(f=>Math.hypot(f.x-x-u*c-v*s,f.z-z+u*s-v*c)<eps);
      if(Math.hypot(u-expected[0],v-expected[1])>eps || !solid || Math.abs(solid.yaw-yaw)>eps ||
        Math.abs(solid.w-pad.right+pad.left)>eps || Math.abs(solid.depth-pad.front+pad.back)>eps ||
        Math.abs(Number(solid.height)-base-18*scale)>eps) {
        issue('PAD_ALIGNMENT','pad['+i+']',{u,v,solid},expected,'支脚和足迹使用同一局部位置、尺寸、缩放与朝向。');
      }
    }
    return issues;
  }
  const park=asset==='park-bench';
  const seats=Array.from({length:park?5:4},(_,i)=>bounds(i+(park?4:2)));
  for(const i of [0,1]) {
    const foot=bounds(i*(park?2:1));
    if(park && Math.abs(foot.gap)>eps) issue('GROUND_CONTACT','foot['+i+']',foot.gap,0,'传入相对地面采样 groundAt，中心高程只抬升一次。');
    for(const [j,seat] of seats.entries()) {
      if(foot.left>seat.right || foot.right<seat.left || foot.front<seat.back || foot.back>seat.front || foot.high+eps<seat.low) {
        issue('SEAT_CONTACT','foot['+i+']/seat['+j+']',{foot,seat},'overlap','座板和支脚应使用相同的正 yaw 方向。');
      }
    }
  }
  return issues;
}
