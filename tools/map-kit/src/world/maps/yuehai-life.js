// @ts-check
import { ROAD_Y } from '../../core/math.js';
import { yuehaiTraffic, yuehaiVenues } from '../../data/yuehai-life.js';
import { emitParkBench } from '../assets/index.js';
import { buildCommute } from '../commute.js';
import { commuters, courseFrame, joinTrack, namedSign, offsetVertex, plate, scenery, travelTable } from '../geometry.js';
import { shuttlePlatforms, surveyPath } from './yuehai-shuttle.js';
import { elevation } from './yuehai-terrain.js';
export { yuehaiShuttle } from './yuehai-shuttle.js';

/** @typedef {import('./yuehai-layout.js').Layout} Layout */

/** @param {Layout} layout */
export function buildYuehaiTraffic(layout) {
  const paths=yuehaiTraffic.map(({ways,lane,exitLane})=>{
    const segments=ways.map(id=>surveyPath(layout,id));
    if(segments.length===1) return segments[0];
    /** @type {number[]} */
    const starts=[];
    const route=joinTrack(segments.map(path=>({path,start:0,end:path.length})),starts);
    if(exitLane===undefined) return route;
    // Blend at the last junction before the first lane dash, then rebuild
    // the distance table so speed and replay positions use the same line.
    const end=route.rows[starts[starts.length-1]].distance;
    return travelTable(route.rows.map(({p,distance})=>{
      if(distance<=end-16) return p;
      const t=Math.min(1,(distance-end+16)/16);
      return offsetVertex(courseFrame(route,distance),(exitLane-lane)*t*t*(3-2*t),p[1]);
    }),route.width);
  });
  const lines=yuehaiTraffic.map(({kind,counts,lane,oneWay},via)=>({kind,counts,lane,oneWay,via}));
  commuters.push(...buildCommute('yuehai',{getReplayPaths:()=>paths},lines));
}

/** @param {number} x @param {number} z @param {number} yaw */
function stand(x,z,yaw) {
  const c=Math.cos(yaw),s=Math.sin(yaw),y=elevation(x,z)+ROAD_Y;
  /** @param {number} u @param {number} h @param {number} v */
  const p=(u,h,v)=>[x+c*u+s*v,y+h,z-s*u+c*v];
  /** @param {number} u @param {number} h @param {number} v
   * @param {number[]} size @param {string} tint */
  const box=(u,h,v,size,tint)=>scenery.box(p(u,h,v),size,tint,yaw);
  /** @param {string} title @param {string} sub @param {string} color
   * @param {number} h @param {number} v @param {number} width @param {number} height */
  function sign(title,sub,color,h,v,width,height) {
    box(0,h,v,[width,height,.075],color);
    plate(namedSign(title,sub,color,'#fffadd'),p(0,h,v+.043),width-.06,height-.04,yaw);
  }
  return {box,p,sign};
}

/** @param {ReturnType<typeof shuttlePlatforms>[number]} stop */
function shelter(stop) {
  return stop.platforms.map(({p:[u,,v],heading})=>{
    const yaw=Math.PI-heading,x=u-Math.sin(yaw)*2.4,z=v-Math.cos(yaw)*2.4;
    const {box,sign,p}=stand(x,z,yaw);
    for(const post of [-1.48,1.48]) {
      box(post,1,-.33,[.092,2.95,.11],'#24585c');
      box(post,.16,-.33,[.19,.66,.19],'#969e98');
    }
    box(0,2.5,0,[3.76,.11,1.75],'#1c8278');
    box(0,2.57,0,[3.62,.06,1.61],'#a4dfd1');
    box(0,1.37,-.34,[2.95,.64,.08],'#dbded3');
    sign(stop.name,'荔园小巴    LIYUAN','#156566',2.12,.02,3.22,.72);
    for(let i=-3;i<=3;i++) {
      const [a,b,c]=p(i*.32,1.36,-.27);
      scenery.ellipsoid([a,b,c],[.075,.075,.075],i===0?'#dd7147':'#267777',6,4);
    }
    box(0,1.36,-.29,[1.94,.035,.028],'#197670');
    const [a,,b]=p(0,0,.1);
    emitParkBench({x:a,z:b,yaw},{scenery,groundAt:elevation});
    return {x,z,r:4.2};
  });
}

// Face the roadside marker, keeping the open side of the stalls clear.
/** @type {Record<string,[number,number,number,string]>} */
const booths={
  lychee:[40.6,-285.2,2.79,'#8e3240'],
  graduation:[366.8,-409.3,Math.PI/2,'#963e51'],
  loop:[365.3,-500.7,Math.PI/2,'#155c79'],
  memory:[-347,-88,Math.PI/2,'#255d58'],
};

/** @param {typeof yuehaiVenues[number]} site */
function kiosk(site) {
  const [x,z,yaw,tint]=booths[site.id];
  const {box,p,sign}=stand(x,z,yaw);
  for(const u of [-1.4,1.4]) box(u,1.04,-.56,[.08,2.9,.08],'#7c6049');
  for(let i=0;i<9;i++) {
    const u=(i-4)*.38,ink=i%2?'#faf1d0':tint;
    box(u,2.54,0,[.38,.1,2],ink);
    box(u,2.4,.95,[.38,.19,.1],ink);
  }
  sign(site.name,site.enName,tint,2.04,-.38,2.7,.74);
  box(0,.34,.4,[2.6,1.04,.71],tint);
  box(0,.91,.4,[2.75,.1,.83],'#d4ad76');
  if(site.id==='lychee') {
    for(let i=-1;i<=1;i++) {
      box(i*.77,1,.39,[.68,.09,.63],'#cc985a');
      for(let j=0;j<16;j++) scenery.ellipsoid(p(i*.77+(j%4-1.5)*.138,1.09,Math.floor(j/4)*.133+.19),
        [.075,.074,.072],['#b93438','#df7051','#ad942f'][(j+4+i)%3],5,3);
    }
  } else {
    for(let i=-2;i<=2;i++) box(i*.46,1.04,.39,[.36,.13,.41],i%2?'#ddb44f':'#faf1d2');
  }
  return {x,z,r:3.2};
}

/** @param {Layout} layout @returns {{x:number,z:number,r:number}[]} */
export function emitYuehaiLife(layout) {
  const sites=shuttlePlatforms(layout).flatMap(shelter);
  for(const venue of yuehaiVenues) {
    const [x,z]=venue.entry;
    sites.push({x,z,r:4.5});
    if(booths[venue.id]) sites.push(kiosk(venue));
  }
  return sites;
}
