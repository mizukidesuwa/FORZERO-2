// @ts-check
import { ROAD_Y } from '../../core/math.js';
import { wayfinding, zebraCrossings } from '../../data/yuehai.js';
import { emitAzaleaBed, emitParkBench } from '../assets/index.js';
import { addLampSite, courseFrame, foliage, lampSites, namedSign, offsetVertex, plate, road, scenery } from '../geometry.js';
import { elevation, onPlaza, submerged } from './yuehai-terrain.js';
import { inCampus } from './yuehai-avenues.js';

/** @typedef {import('./yuehai-layout.js').Layout} Layout */
/** @typedef {Layout['lines'][number]} Line */
/** @typedef {ReturnType<typeof courseFrame>} Frame */
/** @typedef {{x:number,z:number,r:number}} Site */
const limestone='#dfdbc8', slate='#616665', ivory='#e9e8d6', pine='#195255';

/** @param {Frame} frame @param {number} u @param {number} lift */
function ground(frame,u,lift) {
  const [x,,z]=offsetVertex(frame,u,0);
  return [x,elevation(x,z)+ROAD_Y+lift,z];
}

/** @param {Frame} a @param {Frame} b @param {number} lo @param {number} hi
 * @param {number} lift @param {string} ink */
function stripe(a,b,lo,hi,lift,ink) {
  road.quad(ground(a,lo,lift),ground(a,hi,lift),ground(b,hi,lift),ground(b,lo,lift),ink);
}

/** @param {Pick<Line,'path'|'half'>} line @param {number} d */
function crossing({path,half},d) {
  const a=courseFrame(path,d-1.62), b=courseFrame(path,d+1.62);
  for(let j=-4;j<=4;j++) stripe(a,b,j*.9-.21,j*.9+.21,.033,ivory);
  for(const side of [-1,1]) {
    const l=courseFrame(path,d+side*3),r=courseFrame(path,d+side*3.23);
    stripe(l,r,side*.16,side*(half-.32),.031,ivory);
    // Set the ochre tiles back from the asphalt at each flush kerb cut.
    stripe(a,b,side*(half+.38),side*(half+.77),.025,'#e4b666');
  }
}

/** @param {Layout} layout @param {Line} line */
function margins(layout,{path,half,id}) {
  const crossings=zebraCrossings[id]??[];
  for(const d of crossings) crossing({path,half},d);
  const step=half<4?3.8:id===231530787||id===231530782?1.6:2.8;
  for(let d=3;d+step<path.length-3;d+=step) {
    const a=courseFrame(path,d),b=courseFrame(path,d+step);
    const [x,,z]=a.p;
    if(!inCampus(x,z)||crossings.some(c=>Math.abs(c-d-step/2)<3)) continue;
    for(const side of [-1,1]) {
      const [u,,v]=ground(a,side*half,0);
      if(layout.junctionAt(u,v,path,1.2)) continue;
      if(half<4) {
        stripe(a,b,side*(half-.15),side*(half+.04),.029,'#aaa796');
        continue;
      }
      const inside=side*(half-.024), outside=side*(half+.21);
      stripe(a,b,side*(half-.41),side*(half-.31),.022,'#d7d5bb');
      stripe(a,b,inside,outside,.105,limestone);
      road.quad(ground(a,inside,-.01),ground(a,inside,.105),ground(b,inside,.105),ground(b,inside,-.01),
        '#9f9f91',[-side*a.side[0],0,-side*a.side[2]]);
      road.quad(ground(a,outside,-.01),ground(a,outside,.105),ground(b,outside,.105),ground(b,outside,-.01),
        '#b3afa5',[side*a.side[0],0,side*a.side[2]]);
      const joint=courseFrame(path,d+.024);
      stripe(a,joint,outside,side*(half+1.38),.019,'#afac9e');
      if(Math.round(d/step)%13===0) {
        const end=courseFrame(path,d+.69);
        stripe(a,end,side*(half-.29),inside,.026,'#4d5251');
        for(let i=1;i<7;i++) stripe(courseFrame(path,d+i*.098),courseFrame(path,d+i*.098+.035),
          side*(half-.28),side*(half-.045),.036,'#888983');
      }
    }
  }
}

/** A flush timber deck on the two long woodland walks. Each board follows
 * both the longitudinal grade and the cross slope. Short spurs stay stone.
 * @param {Layout} layout @param {Line} line */
function woodland(layout,{id,path,half}) {
  const deck=id===256680438 || id===256680440 || id===256680456;
  const step=deck?.34:1.64;
  const planks=['#b1835f','#b68a64','#b3845d','#bd906b','#b58660'];
  for(let i=0;i*step<path.length-step;i++) {
    const d=i*step, a=courseFrame(path,d),b=courseFrame(path,d+step);
    const [x,,z]=a.p;
    if(layout.junctionAt(x,z,path,.65)) continue;
    if(deck) {
      stripe(a,b,-half,half,.019,planks[i%planks.length]);
      stripe(a,courseFrame(path,d+.021),-half,half,.028,'#684d37');
    } else stripe(a,courseFrame(path,d+.03),-half,half,.018,'#a69a83');
    for(const side of [-1,1]) {
      const [u,,v]=ground(a,half*side,0);
      if(!layout.junctionAt(u,v,path,.4))
        stripe(a,b,(half-.125)*side,half*side,.035,deck?'#765337':'#b29979');
    }
  }
}

/** @param {number} x @param {number} z @param {Frame} frame @param {number} side @param {boolean} trail */
function lamp(x,z,frame,side,trail) {
  const y=elevation(x,z);
  /** @param {number} u @param {number} h */
  const p=(u,h)=>[x-frame.side[0]*side*u,y+h,z-frame.side[2]*side*u];
  if(trail) {
    scenery.tube(p(0,-.09),p(0,.71),.097,.088,'#48524b',6,false);
    scenery.tube(p(0,.71),p(0,.95),.086,.086,'#ffe7a5',6,false);
    scenery.tube(p(0,.95),p(0,1.01),.135,.115,slate,6,true);
    addLampSite(p(0,.85));
    return;
  }
  const yaw=Math.atan2(-frame.side[2],frame.side[0]);
  scenery.tube(p(0,-.14),p(0,.64),.152,.125,'#485859',7,true);
  scenery.tube(p(0,.61),p(0,6.55),.092,.059,ivory,7,true);
  scenery.tube(p(0,5.46),p(1.27,6.41),.033,.033,ivory,5,false);
  for(const k of [1,-.62]) {
    scenery.tube(p(0,6.24),p(2*k,6.52),.058,.044,ivory,6,false);
    scenery.box(p(2*k,6.48),[.79,.11,.36],'#d4d6c8',yaw);
    scenery.box(p(2*k,6.406),[.67,.065,.3],'#fff4cf',yaw);
  }
  addLampSite(p(1.8,6.35));
}

/** North approach to the library. Paving joints line up between the walks
 * and short runs of azalea frame the view across the reflecting pool.
 * @param {Layout} layout @param {Line} line @param {Site[]} reserved */
function approach(layout,line,reserved) {
  const {path,half}=line;
  for(let i=0;i<23;i++) {
    const a=courseFrame(path,i),b=courseFrame(path,i+1);
    stripe(a,courseFrame(path,i+.03),-half,half,.022,'#aba79a');
    for(const side of [-1,1]) {
      const [x,,z]=ground(a,side*half,0);
      if(layout.junctionAt(x,z,path,1)) continue;
      stripe(a,b,side*(half-.15),side*half,.021,'#968679');
      stripe(a,b,side*(half-.185),side*(half-.15),.022,limestone);
      if(i%2) continue;
      const [u,y,v]=ground(a,side*(half+1.38),-ROAD_Y);
      if(submerged(u,v)||onPlaza(u,v)||layout.paved(u,v,1.06)) continue;
      reserved.push({x:u,z:v,r:1.16});
      if(i===4 || i===20) lamp(u,v,a,side,true);
      else emitAzaleaBed({x:u,z:v,y,size:.64+.08*Math.sin(i),yaw:-1.38,flowering:i%6!==2},{foliage});
    }
  }
}

/** @param {Layout} layout @param {Site[]} [reserved] */
export function emitCampusStreets(layout,reserved=[]) {
  /** @param {Line} line @param {number} d @param {number} side @param {number} radius */
  function site(line,d,side,radius) {
    const frame=courseFrame(line.path,d);
    const extra=line.kind==='path'?.51:1.4;
    const [x,y,z]=ground(frame,(line.half+extra+radius)*side,-ROAD_Y);
    if(!inCampus(x,z)||(x> -42&&x<72&&z>8&&z<62)||
      layout.paved(x,z,radius+.13)||layout.buildingAt(x,z,radius+.5)||layout.crossings.flyoverAt(x,z)!==null||
      submerged(x,z)||lampSites.some(([u,,v])=>Math.hypot(x-u,z-v)<radius+5)||
      reserved.some(p=>Math.hypot(x-p.x,z-p.z)<p.r+radius+1)) return null;
    reserved.push({x,z,r:radius});
    return {x,y,z,frame};
  }
  for(const [id,d,side,title,sub] of wayfinding) {
    const line=layout.lines.find(l=>l.id===id);
    if(!line) throw Error('Missing way '+id);
    const trail=line.kind==='path',w=trail?1.65:3.03,h=trail?.62:1.02;
    const pos=[0,3,-3,6,-6].map(delta=>d+delta).reduce(
      /** @param {ReturnType<typeof site>} result */ (result,at)=>result??site(line,at,side,w/2+.08),null);
    if(!pos) continue;
    const {x,y,z,frame:{f}}=pos;
    const yaw=Math.atan2(-f[0],-f[2])-.27*side;
    const skin=trail?'#634332':pine,top=trail?1.64:2.34;
    scenery.box([x,y+top/2,z],[.17,top+.26,.17],skin,yaw);
    scenery.box([x,y+top,z],[w,h,.15],skin,yaw);
    scenery.box([x,y+top+h/2,z],[w+.035,.06,.18],'#deb25e',yaw);
    plate(namedSign(title,sub,skin,'#fff9dc'),[x+.088*Math.sin(yaw),y+top,z+.088*Math.cos(yaw)],w-.12,h-.08,yaw);
  }
  for(const line of layout.lines) {
    const {id,path}=line;
    if(id===232602598) approach(layout,line,reserved);
    const trail=id>=256680425&&id<=256680457;
    if(trail) woodland(layout,line);
    else if(line.kind==='street'&&id!==232097044) margins(layout,line);
    else continue;
    for(let i=0,d=11;d<path.length-5;d+=trail?24:line.half<4?54:32,i++) {
      const side=i%2?1:-1;
      const pos=site(line,d,side,.28);
      if(!pos) continue;
      lamp(pos.x,pos.z,pos.frame,side,trail);
    }
    if(trail) for(let d=31;d<path.length-8;d+=87) {
      const pos=site(line,d,1,1.19);
      if(!pos) continue;
      const {x,z,frame:{side}}=pos;
      emitParkBench({x,z,yaw:Math.atan2(-side[0],-side[2])},{scenery,groundAt:elevation});
    }
  }
  return reserved;
}
