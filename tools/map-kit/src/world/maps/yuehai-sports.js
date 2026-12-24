// @ts-check
import { poolSite } from '../../data/yuehai-campus.js';
import { localModel } from '../assets/index.js';
import { addLampSite, namedSign, plate, road, scenery } from '../geometry.js';
import { drape, elevation } from './yuehai-terrain.js';

/** @typedef {import('./yuehai-layout.js').Layout} Layout */
/** @typedef {{x:number,z:number,r:number}} Site */
const paint='#f7f1d9', metal='#557174', turf='#5e9a63', blue='#477b95';

/** A field is either at grade or on a flat roof. Split its markings on
 * the terrain diagonals too, so long white lines never dip below the turf.
 * @param {number} x @param {number} z @param {number} yaw @param {number} [roof] */
function court(x,z,yaw,roof) {
  const {p,ground}=localModel({x,z,yaw},{scenery});
  /** @param {number} u @param {number} v */
  const floor=(u,v)=>roof??ground(u,v,elevation);
  /** @param {number[][]} pts @param {string} color @param {number} h */
  function fill(pts,color,h) {
    const points=pts.map(([u,v])=>{
      const [a,,b]=p(u,0,v);
      return [a,b];
    });
    if(roof===undefined) drape({points,faces:[0,1,2,0,2,3]},road,color,h);
    else {
      const q=points.map(([a,b])=>[a,roof+h,b]);
      scenery.quad(q[0],q[1],q[2],q[3],color);
    }
  }
  /** @param {number} u @param {number} v @param {number} w @param {number} d */
  function rect(u,v,w,d,color=paint,h=.1) {
    fill([[u-w/2,v-d/2],[u-w/2,v+d/2],[u+w/2,v+d/2],[u+w/2,v-d/2]],color,h);
  }
  /** @param {number} u @param {number} v @param {number} w @param {number} d */
  function border(u,v,w,d) {
    for(const side of [-1,1]) {
      rect(u+side*w/2,v,.112,d);
      rect(u,v+side*d/2,w-.11,.112);
    }
  }
  /** @param {number} v @param {number} r @param {number} width */
  function arc(v,r,width,color=paint,h=.105,start=0,delta=2*Math.PI,n=24) {
    /** @param {number} a @param {number} radius */
    const point=(a,radius)=>[radius*Math.cos(a),v+radius*Math.sin(a)];
    for(let j=0;j<n;j++) {
      const a=start+j*delta/n,b=start+(j+1)*delta/n;
      fill([point(a,r),point(b,r),point(b,r+width),point(a,r+width)],color,h);
    }
  }
  return {rect,border,arc,floor,p,yaw};
}

/** @param {ReturnType<typeof court>} field */
function oval({rect,arc}) {
  // 84.4 m straights, 36.5 m kerb radius and eight 1.22 m lanes.
  for(const s of [-1,1]) {
    const start=s>0?0:Math.PI;
    rect(s*41.38,0,9.76,84.4,'#b75548',.067);
    arc(s*42.2,36.5,9.76,'#b75548',.067,start,Math.PI,32);
    for(let j=0;j<=8;j++) {
      const r=36.5+j*1.22;
      rect(s*r,0,.085,84.4);
      arc(s*42.2,r-.042,.085,paint,.1,start,Math.PI,32);
    }
    for(let j=0;j<8;j++) rect(s*(37.11+j*1.22),s*(38.6-1.53*j),1.13,.13);
  }
}

/** @param {ReturnType<typeof court>} field @param {number} w @param {number} d */
function football({rect,border,arc,floor,p,yaw},w,d) {
  for(let j=0;j<12;j++) rect(0,d*((j+.5)/12-.5),w,d/12,j%2?turf:'#70a769',.058);
  border(0,0,w,d);
  rect(0,0,w-.12,.12);
  arc(0,8.86,.14);
  for(const s of [-1,1]) {
    const end=d*s*.5;
    for(const [a,b] of [[40,16.5],[18.3,5.5]]) {
      rect(0,end-s*b,a,.112);
      for(const k of [-1,1]) rect(k*a/2,end-s*b*.5,.112,b-.112);
    }
    const y=floor(0,end)+2.5;
    scenery.box(p(0,y,end),[7.43,.124,.124],paint,yaw);
    for(const k of [-1,1]) {
      const u=k*3.64;
      scenery.tube(p(u,floor(u,end),end),p(u,y,end),.065,.065,paint,6,false);
      scenery.tube(p(u,floor(u,end)+.06,end+1.85*s),p(u,y,end),.035,.035,metal,5,false);
    }
    for(let j=-5;j<=5;j++) {
      const u=j*.62;
      scenery.tube(p(u,floor(u,end)+.07,end+1.85*s),p(u,y,end),.013,.013,paint,3,false);
    }
  }
}

/** @param {ReturnType<typeof court>} field */
function tennis({rect,border,p,floor,yaw}) {
  rect(0,0,14.58,29.4,'#528e87',.048);
  rect(0,0,10.86,23.68,blue,.073);
  border(0,0,10.95,23.78);
  for(const s of [-1,1]) {
    rect(s*4.1,0,.092,23.67);
    rect(0,s*6.4,8.16,.094);
    const y=floor(6*s,0);
    scenery.tube(p(s*6,y,0),p(s*6,y+1.21,0),.057,.057,metal,6);
  }
  rect(0,0,.088,12.7);
  for(let j=-3;j<=3;j++){
    const u=1.71*j;
    for(const h of [.32,.59,.83,1.08])
      scenery.box(p(u,floor(u,0)+h,0),[1.73,.042,.032],h>1?paint:metal,yaw);
  }
}

/** The tee apron follows the long arc of the teaching building. The
 * practice strip opens to the southeast, inside the north ring road.
 * @param {Site[]} reserved */
function golfRange(reserved) {
  const {p,rect,floor,yaw}=court(457,-726,.822);
  for(let j=0;j<7;j++) {
    rect(0,8+j*16,71.5,16,j%2?'#699858':'#75a25e',.039);
    if(j%2===1) {
      const [x,,z]=p(0,0,8+j*16);
      reserved.push({x,z,r:44});
    }
  }
  for(const [u,v] of [[11,35],[-18,56],[6,76],[-9,98]]) {
    const [x,,z]=p(u,0,v);
    const {arc}=court(x,z,yaw);
    arc(0,4.36,.31,paint,.068,0,Math.PI*2,16);
    const y=floor(u,v);
    scenery.tube(p(u,y,v),p(u,y+1.81,v),.043,.038,paint,5,false);
    scenery.box(p(u+.37,y+1.61,v),[.78,.42,.04],'#e36845',yaw);
  }
  for(let i=-8;i<=8;i++) rect(3.72*i,2.21,2.6,3.83,'#396d58',.069);
  for(const s of [-1,1]) for(let j=0;j<=7;j++) {
    const u=36*s,v=16*j,h=floor(u,v);
    scenery.tube(p(u,h-.17,v),p(u,h+15,v),.157,.104,metal,6,false);
    if(!j) continue;
    for(const k of [5,10,15]) scenery.tube(p(u,floor(u,v-16)+k,v-16),p(u,h+k,v),.042,.042,metal,4,false);
  }
}

/** Horizontal lap pool on a retaining plinth. Keep it out of the three
 * lakes' shared reflection pass and off the riding surface.
 * @param {Site[]} reserved */
function lapPool(reserved) {
  const {x,z,w,depth,yaw}=poolSite;
  const {p,box}=localModel({x,z,y:elevation(x,z)+1.17,yaw},{scenery});
  box([0,-1.21,0],[w,2.4,depth],'#9baea9');
  box([0,.04,0],[w,.14,depth],paint);
  box([0,.142,0],[25,.11,11.47],'#43acb8');
  for(let i=-2;i<=2;i++) {
    box([0,.204,i*2.24],[23,.01,.127],'#327e90');
    for(const s of [-1,1]) {
      box([s*11.48,.204,i*2.24],[.114,.013,.81],'#327e90');
      box([s*12.92,.35,i*2.24],[.55,.52,.58],paint);
      box([s*12.86,.639,i*2.24],[.69,.07,.69],blue);
    }
    if(i<2) for(const j of [-2,-1,0,1,2]) box([j*5,.248,i*2.24+1.12],[5,.084,.087],j%2?paint:'#c25649');
  }
  for(const side of [-1,1]) {
    for(let i=-5;i<=5;i++) box([i*2.7,.69,side*6.74],[.076,1.17,.084],metal);
    for(const h of [.5,1.22]) {
      box([0,h,side*6.74],[27,.076,.078],metal);
      box([side*13.5,h,0],[.081,.076,13.5],metal);
    }
  }
  box([0,.75,-6.83],[5.71,1.07,.11],blue);
  plate(namedSign('南秋馆','SWIMMING POOL',blue,paint),p(0,.75,-6.91),5.61,1.02,yaw+Math.PI);
  reserved.push({x,z,r:15.5});
}

/** @param {ReturnType<typeof court>} field */
function basketball({rect,border,p,floor,arc,yaw}) {
  rect(0,0,15,27.28,'#457f83',.059);
  rect(0,0,14.58,.11);
  border(0,0,14.72,27);
  arc(0,1.79,.095);
  for(const s of [-1,1]) {
    rect(0,s*10.57,4.87,5.78,'#cc7e55',.08);
    arc(s*9.74,1.78,.104);
    arc(s*12.31,6.56,.098,paint,.1,s>0?Math.PI:0,Math.PI,18);
    const y=floor(0,s*13.84);
    scenery.tube(p(0,y-.1,s*13.84),p(0,y+3.36,s*13.84),.115,.095,metal,7);
    scenery.box(p(0,y+3.36,s*13.02),[.143,.143,1.71],metal,yaw);
    scenery.box(p(0,y+3.44,s*12.17),[1.82,1.09,.104],paint,yaw);
    scenery.box(p(0,y+3.3,s*12.09),[.64,.42,.084],'#ae4d3c',yaw);
    scenery.box(p(0,y+3.3,s*12.01),[.52,.31,.086],paint,yaw);
    scenery.tube(p(0,y+3.05,s*11.86),p(0,y+3.11,s*11.86),.251,.251,'#cd5035',10,false);
  }
}

/** @param {number} x @param {number} z @param {number} yaw @param {number} h */
function floodlight(x,z,yaw,h) {
  const {p,box}=localModel({x,z,y:elevation(x,z),yaw},{scenery});
  scenery.tube(p(0,-.22,0),p(0,h,0),.21,.105,metal,8,false);
  box([0,h,0],[4.56,1.42,.37],metal);
  for(let j=-2;j<=2;j++) for(const b of [-.32,.32])
    box([j*.86,h+b,.23],[.68,.51,.15],'#ffedbc');
  addLampSite(p(0,h+.16,.31));
}

/** @param {Layout} layout @param {Site[]} reserved */
export function emitSports(layout,reserved) {
  golfRange(reserved);
  lapPool(reserved);
  const track=court(506,-458,.007);
  oval(track);
  football(track,68,105);
  football(court(392.7,37.17,.728),62,97);
  reserved.push({x:506,z:-458,r:93},{x:393,z:37,r:61},{x:335,z:116,r:47});
  for(const [x,z,yaw] of [[299.8,61.6,-.603],[278,90.8,-.595],[212,168,-.622],[213.8,205,-.623],[234.6,175.1,-.625]]) {
    basketball(court(x,z,yaw));
    reserved.push({x,z,r:18});
  }
  const courts=court(335,115.9,.736);
  for(const u of [-30,-10,10,30]) for(const v of [-16,16]) {
    const [x,,z]=courts.p(u,0,v);
    tennis(court(x,z,courts.yaw));
  }
  const roof=layout.lots.find(l=>l.block.id===230957349)?.roof;
  if(roof!==undefined) {
    for(const x of [227,245.6,265]) tennis(court(x,-609.6-(x-227)*.021,.022,roof));
    for(const v of [-19,19]) {
      const {box}=localModel({x:250,z:-609,y:roof,yaw:.021},{scenery});
      for(let j=-9;j<=9;j++) box([j*4,1.8,v],[.095,3.65,.092],metal);
      for(const y of [1.04,3.64]) box([0,y,v],[72,.083,.082],metal);
    }
  }
  for(const [x,z,yaw,h] of [[454,-517,.87,20],[559,-517,-.87,20],[455,-401,2.26,20],[556,-401,-2.26,20],
    [335,23,1.19,13],[406,94,-2.78,13],[384,-19,.4,13],[448,51,-1.89,13],[311,97,.72,11],[358,135,-2.4,11]]) {
    floodlight(x,z,yaw,h);
    reserved.push({x,z,r:2});
  }
}
