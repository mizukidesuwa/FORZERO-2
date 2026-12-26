// @ts-check
import { ROAD_Y, randomSource, TAU, tint } from '../../core/math.js';
import { viaductWays } from '../../data/yuehai.js';
import { arterialCrosswalks, expressLinks, lobbies, onCityPaving, parkedCars, parking, promenades, twoWayRoads,
  viaductPiers } from '../../data/yuehai-city.js';
import { localFrame, localModel } from '../assets/index.js';
import { addLampSite, courseFrame, foliage, lampSites, namedSign, offsetVertex, plate, putObstacle,
  road, scenery, streetCell, treeSites } from '../geometry.js';
import { elevation, onPlaza, submerged } from './yuehai-terrain.js';
import { emitTree } from './yuehai-trees.js';
import { emitLixiang } from './yuehai-park.js';
import { emitBusinessDistrict } from './yuehai-offices.js';
import { atArterialCrossing, emitArterialMargins, emitBaishiCorners, emitArterialCrossing, emitMedians,
  emitXuefuWalks, treeWell } from './yuehai-baishi.js';

/** @typedef {import('./yuehai-layout.js').Layout} Layout */
/** @typedef {Layout['lines'][number]} Line */
/** @typedef {ReturnType<typeof courseFrame>} Frame */
/** @typedef {import('./yuehai-trees.js').Species} Species */
/** @typedef {{x:number,z:number,r:number}} Site */
/** @typedef {ReturnType<typeof citySites>} Sites */
const white='#eaeadd', yellow='#f1c572', metal='#607478';

/** A flared trunk and a low, irregular skirt trained above the traffic.
 * Adjacent facets share vertices so the long avenues fit in a single
 * foliage upload without expanding every treetop into two spheres.
 * @param {number} x @param {number} z @param {number} h @param {number} seed */
function canopy(x,z,h,seed) {
  const y=elevation(x,z), yaw=seed*.017, r=h*.51;
  const c=Math.cos(yaw),s=Math.sin(yaw);
  scenery.tube([x,y-.12,z],[x+c*.3,y+.64*h,z+s*.3],.29,.165,'#766655',3,false);
  const leaf=['#608547','#447651','#597840','#6e904f'][seed%4];
  foliage.cluster(drawCanopy,12,60,[x,y,z],[h,r,0],leaf,yaw,c,s);
}

/** @type {import('../foliage-layer.js').Cluster} */
function drawCanopy([x,y,z],[h,r],leaf,yaw,c,s) {
  const top=tint(leaf,1.28),mid=tint(leaf,1.03),base=tint(leaf,.74);
  const root=foliage.vertex([x,y+.49*h,z],[0,-1,0],base);
  foliage.vertex([x-c*r*.33,y+1.04*h,z-s*r*.33],[0,1,0],top);
  for(let i=0;i<5;i++) {
    const a=yaw+i*TAU/5, b=a+.39, reach=r*(1+.19*Math.cos(3*a));
    foliage.vertex([x+reach*Math.cos(a)+c*.7,y+h*(.64+.071*Math.sin(2*b)),z+reach*Math.sin(a)+s*.7],
      [.92*Math.cos(a),-.39,.92*Math.sin(a)],base);
    foliage.vertex([x+.83*reach*Math.cos(b),y+h*(.88+.073*Math.cos(3*b)),z+.83*reach*Math.sin(b)],
      [.81*Math.cos(b),.59,.81*Math.sin(b)],i%2?mid:top);
    const l=root+2+2*i,k=root+2+2*((i+1)%5);
    foliage.indices.push(root,l,k,l,l+1,k,k,l+1,k+1,root+1,k+1,l+1);
  }
}

/** Space for crowns, lamp arms, signs and existing stops. Reserve each
 * trunk for later planting passes as well as the collision index.
 * @param {Layout} layout @param {Site[]} [reserved] */
export function citySites(layout,reserved=[]) {
  /** @type {Map<number,Site[]>} */
  const index=new Map();
  /** @param {Site} site */
  const add=site=>putObstacle(index,site,site.x,site.z,site.r+6,site.r+6);
  for(const site of reserved) add(site);
  for(const {x,z} of treeSites) add({x,z,r:3});
  for(const [x,,z] of lampSites) add({x,z,r:2.6});
  /** @param {number} x @param {number} z @param {number} r @param {number} gap */
  function claim(x,z,r,gap) {
    if(!layout.inBounds(x,z)||submerged(x,z)||layout.paved(x,z,gap)||onCityPaving(x,z)||
      layout.crossings.flyoverAt(x,z)!==null||layout.buildingAt(x,z,Math.min(3,r+.36))||
      index.get(streetCell(x,z))?.some(s=>(s.x-x)**2+(s.z-z)**2<(r+s.r)**2)) return false;
    const site={x,z,r};
    add(site);
    reserved.push(site);
    return true;
  }
  /** @param {number} x @param {number} z @param {number} h @param {Species} [kind] */
  function tree(x,z,h,kind) {
    if((Math.abs(x+740)<7.4&&z> -820&&z< -733)||
      onPlaza(x,z)||onPlaza(x+.53,z)||onPlaza(x-.53,z)||onPlaza(x,z+.53)||onPlaza(x,z-.53)||
      !claim(x,z,kind==='palm'?1.75:.32*h,kind==='lychee'?3.5:2.03)) return;
    const seed=(Math.imul(Math.round(x*10),73856093)^Math.imul(Math.round(z*10),19349663))>>>0;
    if(kind) emitTree({x,z,h,kind,seed,detail:kind==='lychee'},layout.paved);
    else canopy(x,z,h,seed);
    treeSites.push({x,z,r:kind==='palm'?2.2:.5*h,color:kind==='palm'?1:0});
    return true;
  }
  return {claim,tree};
}

/** Short strokes follow the terrain or, for the Nanhai viaduct, sample
 * the very same deck that carries the rider.
 * @param {Layout} layout @param {Line} line @param {number} d @param {number} end
 * @param {number} l @param {number} r @param {string} color */
function paint(layout,line,d,end,l,r,color) {
  const deck=viaductWays.has(line.id);
  /** @param {number} t @param {number} u */
  function vertex(t,u) {
    const [x,,z]=offsetVertex(courseFrame(line.path,t),u,0);
    const y=deck?layout.crossings.flyoverAt(x,z):null;
    return [x,(y??(elevation(x,z)+ROAD_Y))+.026,z];
  }
  const a=vertex(d,l), b=vertex(d,r), c=vertex(end,r), f=vertex(end,l);
  if(end-d>2.2 && Math.abs(vertex((end+d)/2,l)[1]-(a[1]+f[1])*.5)>.016) {
    paint(layout,line,d,(d+end)/2,l,r,color);
    paint(layout,line,(d+end)/2,end,l,r,color);
  } else road.quad(a,b,c,f,color);
}

/** Paint both halves of a divided street separately. Each crosswalk
 * lies across its own carriageway before the mouth of a side road.
 * @param {Layout} layout @param {Line} line */
function markings(layout,line) {
  const {id,half,path}=line;
  emitBaishiCorners(line);
  emitArterialMargins(line);
  emitArterialCrossing(line);
  const twoWay=twoWayRoads.has(id), viaduct=viaductWays.has(id), major=half>=4.6;
  if((half<4&&!twoWay)||expressLinks.has(id)) return;
  const lanes=twoWay?2:half>=5.6?3:2;
  const w=2*half/lanes;
  /** @param {number} d @param {number} extra */
  function clear(d,extra) {
    const [x,,z]=courseFrame(path,d).p;
    return viaduct||!layout.junctionAt(x,z,path,extra);
  }
  // Both incoming carriageways at the staggered east-side crossroads,
  // including the short block between two successive junctions.
  const approach=id===26922965||id===1463318599||
    (path.length>145&&(half<5.6||arterialCrosswalks.has(id)));
  const zebra=!viaduct&&!twoWay&&approach&&!clear(path.length-2,2)&&clear(path.length-14,1);
  const limit=path.length-(zebra?19:4);
  for(let d=6;d+3.6<limit;d+=10.8) {
    if(!clear(d+1.8,2.1)||atArterialCrossing(id,d,d+3.6)) continue;
    for(let i=1;i<lanes;i++) paint(layout,line,d,d+3.6,w*i-half-.076,w*i-half+.076,twoWay?yellow:white);
  }
  if(major) for(let d=1;d<limit-1;d+=8) {
    const end=Math.min(d+8,limit);
    if(!clear((d+end)/2,.35)||atArterialCrossing(id,d,end)) continue;
    for(const side of [-1,1]) {
      const u=(half-.48)*side;
      const [x,,z]=offsetVertex(courseFrame(path,(d+end)/2),u,0);
      if(!viaduct&&layout.junctionAt(x,z,path,.03)) continue;
      paint(layout,line,d,end,u-.071,u+.071,side<0&&!twoWay?yellow:white);
    }
  }
  if(zebra) {
    const d=path.length-14;
    const n=Math.floor(half*2/.92);
    for(let i=0;i<n;i++) {
      const u=(i-(n-1)*.5)*.92;
      paint(layout,line,d-1.8,d+1.8,u-.235,u+.235,white);
    }
    paint(layout,line,d-3.8,d-3.48,.21-half,half-.21,white);
  }
  if((!major&&!zebra)||twoWay) return;
  /** @param {number} d @param {number} u */
  function arrow(d,u) {
    paint(layout,line,d-2.5,d+1,u-.145,u+.145,white);
    const point=courseFrame(path,d+1);
    /** @param {Frame} frame @param {number} off */
    function vertex(frame,off) {
      const [x,,z]=offsetVertex(frame,off,0);
      const y=viaduct?layout.crossings.flyoverAt(x,z):null;
      return [x,(y??(elevation(x,z)+ROAD_Y))+.031,z];
    }
    road.triangle(vertex(point,u-.63),vertex(point,u+.63),vertex(courseFrame(path,d+2.97),u),white);
  }
  for(let d=48;d<limit-(zebra?36:10);d+=134) {
    if(!clear(d,2.1)||atArterialCrossing(id,d-3,d+3)) continue;
    if(viaduct) for(const u of [-w,0,w]) arrow(d,u);
    else arrow(d,lanes===3?0:-w/2);
  }
  if(zebra&&clear(limit-14,1.68)) {
    for(let i=0;i<lanes;i++) arrow(limit-14,(i+.5)*w-half);
  }
}

/** @param {number} x @param {number} z @param {Frame} frame @param {number} side
 * @param {number} lift */
function luminaire(x,z,frame,side,lift) {
  const y=elevation(x,z)+lift;
  /** @param {number} u @param {number} h @param {number} [v] */
  const p=(u,h,v=0)=>[x-frame.side[0]*side*u+v*frame.f[0],y+h,z-frame.side[2]*side*u+v*frame.f[2]];
  scenery.tube(p(0,-.15-lift),p(0,8.76),.144,.072,metal,4,false);
  scenery.tube(p(0,8.13),p(2.4,8.94),.077,.058,'#cfdad6',3,false);
  for(const v of [-.23,.23]) scenery.quad(p(2.1,8.81,v),p(3.15,8.81,v),
    p(3,8.98,v),p(2.2,8.98,v),'#dae2db',v<0?[-frame.f[0],0,-frame.f[2]]:frame.f);
  scenery.quad(p(2.1,8.81,-.23),p(3.15,8.81,-.23),p(3.15,8.81,.23),p(2.1,8.81,.23),'#ffedc0',[0,-1,0]);
  scenery.quad(p(2.2,8.98,-.23),p(2.2,8.98,.23),p(3,8.98,.23),p(3,8.98,-.23),'#a1b4bc');
  addLampSite(p(2.64,8.75));
}

/** @type {[number,number,string,string][]} */
const guides=[
  [25482634,193,'荔香公园    →','LIXIANG PARK'],[231067704,205,'深圳大学    →','SHENZHEN UNIVERSITY'],
  [633620767,373,'深南大道','SHENNAN BLVD'],[633620701,640,'南海大道    ↑','NANHAI BLVD'],
  [28240194,284,'白石路','BAISHI RD'],[328900405,413,'致远门    →','ZHIYUAN GATE'],
  [1466225963,386,'学府路    ↑','XUEFU RD'],[689220807,256,'白石路    ↑','BAISHI RD'],
  [96327307,190,'软件产业基地    →','SOFTWARE INDUSTRIAL BASE'],
  [689220808,785,'高新南十道','GAOXIN S 10TH RD'],
];

// Stop names follow the municipal route list. The platform positions are
// estimated along the service lanes and do not alter the campus shuttle.
/** @type {[number,number,string][]} */
const platforms=[
  [220071405,110,'荔香公园'],[220071404,69,'深圳大学'],[183402036,363,'深大北门①'],
  [96327307,272,'软件产业基地'],[69570022,472,'深大西门'],
];

/** @param {Layout} layout @param {Sites} sites */
function shelters(layout,sites) {
  for(const [id,start,name] of platforms) {
    const line=layout.lines.find(l=>l.id===id);
    if(!line) continue;
    for(const delta of [0,-6,6,-12,12]) {
      const f=courseFrame(line.path,start+delta),yaw=Math.atan2(f.f[2],-f.f[0]);
      const [x,,z]=offsetVertex(f,line.half+1.9,0);
      const y=elevation(x,z),{box,p}=localModel({x,y,z,yaw},{scenery});
      if([-3,0,3].some(u=>{
        const [a,,b]=p(u,0,0);
        return layout.paved(a,b,1.04)||layout.buildingAt(a,b,1.2)||Math.abs(elevation(a,b)-y)>.34;
      })||!sites.claim(x,z,3.7,1.1)) continue;
      for(const u of [-2.84,-.66,2.84]) {
        const [a,,b]=p(u,0,-.63),foot=elevation(a,b)-y-.13;
        box([u,(3+foot)/2,-.63],[.12,3-foot,.16],metal);
      }
      box([0,3.01,0],[6.55,.18,2.24],metal);
      box([0,3.19,0],[6.73,.21,2.38],white);
      box([0,2.74,1.02],[6.48,.63,.15],'#286368');
      plate(namedSign(name,'市区公交    CITY BUS','#286368','#fff6d9'),p(0,2.74,1.11),4.75,.61,yaw);
      box([-1.74,1.61,-.62],[1.99,1.47,.15],'#d5dcd2');
      for(let i=0;i<5;i++) box([-1.83,2.04-i*.21,-.526],[1.48-i*.05,.063,.04],i?metal:'#cb704e');
      box([1,.53,-.28],[2.98,.19,.56],'#a4724c');
      for(const u of [-.22,2.22]) box([u,.14,-.28],[.13,.72,.37],metal);
      addLampSite(p(0,2.85,.41));
      break;
    }
  }
}

// Low clipping hedges distinguish the central reservation on Shennan,
// the main campus from Baishi Road and the Xuefu neighbourhood frontage.
/** @param {Layout} layout */
function borders(layout) {
  for(const [id,side] of [[633620767,-1],[1050921384,-1],[633620701,-1],[1466225963,1],
    [328900405,1],[987583389,1],[689220808,1],[231067709,1],[28240194,1]]) {
    const line=layout.lines.find(l=>l.id===id);
    if(!line) continue;
    const {path,half}=line;
    /** @param {number} d */
    function profile(d) {
      const frame=courseFrame(path,d);
      const offset=side*(half+(side<0?4.88:5.96));
      const [x,,z]=offsetVertex(frame,offset,0);
      if(layout.paved(x,z,2)||onPlaza(x,z)||onCityPaving(x,z)||layout.buildingAt(x,z,2)||
        layout.crossings.flyoverAt(x,z)!==null||submerged(x,z)) return null;
      /** @param {number} u @param {number} h */
      function p(u,h) {
        const [a,,b]=offsetVertex(frame,offset+u,0);
        return [a,elevation(a,b)+h,b];
      }
      return [p(-.54,-.14),p(-.42,.46),p(.39,.5),p(.54,-.14)];
    }
    let a=profile(4);
    for(let d=13;d<path.length-4;d+=9) {
      const b=profile(d);
      if(a&&b&&profile(d-4.5)) {
        const green=d%5<3?'#52723e':'#587d45';
        const f=courseFrame(path,d).side;
        foliage.quad(a[0],a[1],b[1],b[0],green,[-f[0],0,-f[2]]);
        foliage.quad(a[1],a[2],b[2],b[1],'#819e52');
        foliage.quad(a[2],a[3],b[3],b[2],green,f);
      }
      a=b;
    }
  }
}

/** @param {Layout} layout @param {Sites} sites */
function boulevards(layout,sites) {
  for(const [id,at,title,sub] of guides) {
    const line=layout.lines.find(l=>l.id===id);
    if(!line) continue;
    for(const delta of [0,7,-7,14,-14,22,-22]) {
      const frame=courseFrame(line.path,at+delta), yaw=Math.atan2(-frame.f[0],-frame.f[2]);
      const [x,,z]=offsetVertex(frame,line.half+2.83,0);
      if(!sites.claim(x,z,2.35,.7)) continue;
      const {box,p}=localModel({x,z,y:elevation(x,z),yaw},{scenery});
      box([0,2.53,0],[.18,5.54,.18],metal);
      box([-2.05,5.4,0],[4.7,.19,.19],metal);
      box([-2.05,5.39,.14],[5.29,1.76,.12],white);
      plate(namedSign(title,sub,'#1f688f','#f2f8e9'),p(-2.05,5.39,.215),5.17,1.64,yaw);
      break;
    }
  }
  const rand=randomSource(124654);
  for(const line of layout.lines) {
    const {half,id,path,kind}=line;
    if(kind!=='city') continue;
    markings(layout,line);
    if(half<4||path.length<53) continue;
    const sides=twoWayRoads.has(id)?[-1,1]:[1];
    for(let i=0,d=17;d<path.length-7;d+=half>=4.6?64:83,i++) {
      const side=sides[i%sides.length];
      const frame=courseFrame(path,d);
      const [x,,z]=offsetVertex(frame,side*(half+1.16),0);
      const [u,,v]=offsetVertex(frame,side*(half-1.48),0);
      const deck=layout.crossings.flyoverAt(u,v);
      if(sites.claim(x,z,1.07,.58)) luminaire(x,z,frame,side,deck===null?0:Math.max(0,deck-elevation(x,z)));
    }
    if(viaductWays.has(id)) continue;
    for(const side of sides) for(let d=9;d<path.length-6;d+=half>=4.6?20:39) {
      const frame=courseFrame(path,d);
      const [x,,z]=offsetVertex(frame,side*(half+3.6+rand()*.7),0);
      if(x>=-565&&x<=175&&z>=-55&&z<=420) continue;
      if(sites.tree(x,z,10.1+rand()*3,rand()<.055?'camphor':undefined) &&
        ((id===1466225963&&d>550&&d<650)||(id===328900405&&d>65&&d<130)||
        (id===28240194&&d>180&&d<265))) treeWell(x,z,-Math.atan2(frame.f[2],frame.f[0]));
    }
  }
}

/** @param {Sites} sites */
function plazas(sites) {
  for(const apron of [...lobbies,...promenades]) {
    const {x,half,reach,yaw}=apron,{p}=localFrame(apron);
    const cols=Math.ceil(2*half/3.7), rows=Math.ceil(reach/3.5);
    /** @param {number} u @param {number} v */
    function point(u,v) {
      const [a,,b]=p(u,0,v);
      return [a,elevation(a,b)+.039,b];
    }
    const park=x<0;
    const palette=park?['#d3be93','#c5b084']:['#c4c1b6','#cdcbbc'];
    for(let j=0;j<cols;j++) for(let i=0;i<rows;i++) {
      const u=half*(2*j/cols-1),v=u+2*half/cols;
      const a=reach*i/rows,b=reach*(i+1)/rows;
      road.quad(point(u,a),point(u,b),point(v,b),point(v,a),palette[(i+j)%2]);
    }
    if(park) continue;
    // Set planters outside the entry axis and preserve the cross streets.
    const lobby=half<18;
    for(const side of [-1,1]) {
      const n=lobby?Math.max(1,Math.floor(reach/9)):Math.floor(half/10);
      for(let i=0;i<n;i++) {
        const u=lobby?side*(half+1.38):side*(i+.5)*half/n;
        const v=lobby?(i+.48)*reach/n:reach+1.89;
        const [a,,b]=p(u,0,v);
        if(lobby||i%2===0) sites.tree(a,b,9.7+.41*i,lobby?'palm':undefined);
        else if(sites.claim(a,b,1.97,1.85)) {
          const y=elevation(a,b);
          scenery.box([a,y+.17,b],[3.63,.62,1.22],'#d7d5c6',yaw);
          foliage.ellipsoid([a,y+.56,b],[1.89,.59,.71],'#55814d',6,3,0,yaw);
        }
      }
    }
  }
}

/** @param {Layout} layout */
function supports(layout) {
  for(const [x,z] of viaductPiers) {
    const y=elevation(x,z), joint=y+4.66;
    scenery.box([x,y+2.23,z],[.89,4.94,1.18],'#b5c1ba');
    for(const side of [-1,1]) {
      const u=x+side*6.7,deck=layout.crossings.flyoverAt(u,z);
      if(deck===null) throw Error('Pier outside Nanhai deck');
      const cap=deck-.51;
      scenery.box([u,cap,z],[7.18,.42,1.24],'#a0afaa');
      const reach=4.85,delta=cap-joint;
      scenery.box([x+side*reach*.5,joint+delta*.5,z],[Math.hypot(reach,delta),.57,1.12],
        '#c1c8bb',0,side*Math.atan2(delta,reach));
      scenery.box([x+side*.454,y+1.41,z],[.026,.44,1.18],'#e5a942');
    }
  }
}

function parkingBays() {
  for(const {x,z,slots} of parking) {
    /** @param {number} u @param {number} v @param {number} h */
    const point=(u,v,h)=>[x+u,elevation(x+u,z+v)+h,z+v];
    /** @param {number} l @param {number} r @param {number} a @param {number} b
     * @param {number} h @param {string} ink */
    function surface(l,r,a,b,h,ink) {
      road.quad(point(l,a,h),point(l,b,h),point(r,b,h),point(r,a,h),ink);
    }
    for(let i=0;i<=slots;i++) {
      const u=(i-slots/2)*2.8;
      surface(u-.05,u+.05,-3.96,.99,.061,white);
      if(i===slots) break;
      for(let j=-2;j<2;j++) surface(u-(i?0:.55),u+2.8+(i===slots-1?.55:0),2.1*j,2.1*(j+1),.036,'#86908d');
      surface(u+.05,u+2.75,-3.96,-3.86,.061,white);
    }
  }
  for(const [i,{x,z,yaw}] of parkedCars.entries()) {
    const {p,box}=localModel({x,z,y:elevation(x,z)+.04,yaw},{scenery});
    const color=['#eaece6','#557b8a','#883e41','#c4c7bc','#505b65'][i%5];
    box([0,.604,0],[1.85,.69,4.34],color);
    box([0,.26,0],[1.62,.29,3.85],'#3a4143');
    box([0,1.15,-.14],[1.61,.53,2.65],'#334950');
    box([0,1.441,-.14],[1.61,.077,2.64],color);
    for(const side of [-1,1]) {
      box([.815*side,1.18,-.145],[.044,.48,.082],metal);
      box([side*.62,.726,2.188],[.43,.134,.055],'#fdf7db');
      box([side*.62,.652,-2.188],[.46,.167,.055],'#b33e34');
      for(const v of [-1.39,1.39]) {
        scenery.tube(p(.76*side,.325,v),p(.95*side,.325,v),.33,.33,'#2b333b',7);
      }
    }
  }
}

/** Assemble the off-campus furniture after all transit and venue sites have
 * been reserved. The returned list can be shared with campus planting.
 * @param {Layout} layout @param {Site[]} [reserved] */
export function emitCity(layout,reserved=[]) {
  const sites=citySites(layout,reserved);
  emitMedians();
  emitXuefuWalks();
  supports(layout);
  parkingBays();
  shelters(layout,sites);
  plazas(sites);
  borders(layout);
  emitBusinessDistrict(layout);
  emitLixiang(layout,sites);
  boulevards(layout,sites);
  return reserved;
}
