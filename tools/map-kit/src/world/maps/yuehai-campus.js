// @ts-check
import { frontageMaterial } from '../../data/map-assets.js';
import { frontDoors, parkingRows } from '../../data/yuehai-campus.js';
import { emitAzaleaBed, emitCityTrafficVehicle, emitFrontageCourse, emitParkBench, localModel } from '../assets/index.js';
import { addLampSite, foliage, masonry, namedSign, plate, road, scenery } from '../geometry.js';
import { emitCampusGates } from './yuehai-gates.js';
import { emitSports } from './yuehai-sports.js';
import { drape, elevation } from './yuehai-terrain.js';

/** @typedef {import('./yuehai-layout.js').Layout} Layout */
/** @typedef {{x:number,z:number,r:number}} Site */
/** @typedef {ReturnType<typeof localModel>} Model */
const pearl='#e5e5d9', stone='#aba597', dark='#394f51', white='#f2ecd7', brass='#bf9253';
const teal='#20535b', maroon='#884238', ochre='#dfac5c';

/** @param {Model['p']} p @param {number} u @param {number} v @param {number} w
 * @param {number} d @param {string} color @param {number} [lift] */
function paving(p,u,v,w,d,color,lift=.065) {
  const points=[[-1,-1],[-1,1],[1,1],[1,-1]].map(([a,b])=>{
    const [x,,z]=p(u+a*w/2,0,v+b*d/2);
    return [x,z];
  });
  drape({points,faces:[0,1,2,0,2,3]},road,color,lift);
}

/** Project the approach onto a wall wide enough for a set of double doors.
 * The same way can have multiple parts, often separated by a covered walk.
 * @param {Layout} layout @param {import('../../data/yuehai-campus.js').FrontDoor} door */
function entranceSite(layout,[id,a,b]) {
  let best=null, distance=Infinity;
  for(const {block} of layout.lots) {
    if(block.id!==id) continue;
    const ring=block.walls[0];
    for(let i=0;i<ring.length;i++) {
      const [l,t]=ring[i], [r,k]=ring[(i+1)%ring.length], length=Math.hypot(r-l,k-t);
      if(length<11) continue;
      const yaw=Math.atan2(k-t,l-r), c=Math.cos(yaw),s=Math.sin(yaw);
      const u=Math.min(length-5.5,Math.max(5.5,(a-r)*c-(b-k)*s));
      const x=r+c*u,z=k-s*u, d=Math.hypot(a-x,b-z);
      if(d>=distance) continue;
      best={x,z,yaw,width:Math.min(u,length-u)*2};
      distance=d;
    }
  }
  if(!best) throw Error('No surveyed entrance wall for '+id);
  return best;
}

/** @param {Layout} layout @param {Site[]} reserved @param {import('../../data/yuehai-campus.js').FrontDoor} door */
function entrance(layout,reserved,door) {
  const {x,z,yaw,width}=entranceSite(layout,door),[id,,,name,subtitle,use]=door;
  const courtyard=id===231086125&&z>449;
  const hall=use==='tower'||use==='arts'||use==='library'||use==='gym';
  const dining=use==='dining', lab=use==='lab';
  const accent=dining||use==='arts'||use==='dorm'?maroon:lab?'#365473':teal;
  const {p,box,ground,direction}=localModel({x,y:elevation(x,z),z,yaw},{scenery:masonry});
  const w=Math.min(width-.5,hall?14.6:9.4);
  /** @param {number} u @param {number} v @param {number} pad */
  function free(u,v,pad) {
    const [a,,b]=p(u,0,v);
    return !layout.paved(a,b,pad)&&!layout.buildingAt(a,b,pad)&&!layout.waterHazardAt(a,b);
  }
  // The north library's projecting white brise-soleil sets its door line.
  const start=use==='library'?1.13:.76;
  let reach=start;
  while(reach<(courtyard?30:16)&&[-.38,0,.38].every(a=>free(w*a,reach+.36,.28))) reach+=.36;
  const steps=Math.min(hall?6:3,Math.floor((reach-start)/.34));
  const sill=.13+steps*.145, doors=w*.69, canopy=sill+(hall?4.21:3.59);
  const depth=hall?4.3:2.95;
  const bays=hall?8:6;
  box([0,canopy*.44,start*.48],[w*.87,canopy*1.22,start],dark);
  emitFrontageCourse({face:{point:p,normal:direction(0,0,1)},left:-doors/2,right:doors/2,
    base:sill,top:canopy-.13,bays,floors:1,family:frontageMaterial.shop,color:'#29555f',offset:start+.04},{masonry});
  for(let j=0;j<=bays;j++) {
    const u=doors*(j/bays-.5);
    box([u,(canopy+sill)/2,start+.106],[.091,canopy-sill,.13],pearl);
    if(j%2) for(const s of [-1,1]) box([u+s*.145,sill+1.21,start+.213],[.041,.95,.089],brass);
  }
  for(const h of [sill+.096,sill+.93,sill+2.67,canopy-.14]) box([0,h,start+.106],[doors,.077,.116],pearl);
  for(let j=0;j<=steps;j++) {
    const y=sill-j*.145,v=start+.181+.34*j;
    box([0,y-.52,v],[w*.84,1.04,.35],stone);
    box([0,y-.015,v],[w*.85,.057,.37],pearl);
  }
  for(const s of [-1,1]) {
    for(let j=0;j<4;j++) box([s*(doors/2+.17+j*.157),canopy*.44,start+.062],[.091,canopy*1.21,.34],
      dining?'#ab744e':hall?pearl:stone);
    if(steps>=3) {
      const u=s*w*.4;
      masonry.tube(p(u,sill+.91,start+.21),p(u,.94,start+.34*steps+.17),.044,.044,dark,7,false);
      for(const i of [0,steps]) {
        const v=start+.2+i*.34;
        masonry.tube(p(u,sill-i*.145,v),p(u,sill+.91-i*.145,v),.032,.032,dark,6,false);
      }
    }
    const u=s*w*.46, v=depth-.43;
    if(free(u,v,.61)) {
      const h=ground(u,v,elevation)-elevation(x,z);
      masonry.tube(p(u,h-.11,v),p(u,canopy-.13,v),.233,.233,pearl,10,false);
      masonry.tube(p(u,h-.09,v),p(u,h+.34,v),.29,.29,stone,10);
    }
    const at=p(s*w*.31,canopy-.32,depth-.64);
    scenery.box(at,[.96,.09,.16],'#ffe9af',yaw);
    addLampSite(at);
  }
  box([0,canopy,depth/2],[w+.73,.38,depth+.03],pearl);
  box([0,canopy-.224,(depth+start)/2],[w-.71,.093,depth-start],dining?'#885338':dark);
  if(hall) for(let j=-10;j<=10;j++)
    box([j*w*.043,canopy-.284,(depth+start)/2],[.081,.073,depth-start],dining?'#e5c898':stone);
  const board=Math.min(w-.51,hall?10.16:7.7), h=board*.19;
  box([0,canopy+.29,depth+.03],[board+.32,h+.23,.32],accent);
  plate(namedSign(name,subtitle,accent,'#fff4d3'),p(0,canopy+.29,depth+.213),board,h,yaw);
  if(use==='clinic') {
    const u=board*.49;
    box([u,canopy+1.92,depth],[.47,1.47,.25],'#478875');
    box([u,canopy+1.92,depth],[1.47,.47,.26],'#478875');
  }
  if(use==='arts'||use==='gym') {
    for(const s of [-1,1]) {
      box([s*w*.64,canopy+1.6,.78],[2,4.82,.27],accent);
      for(let j=0;j<4;j++) box([s*w*.64,canopy+j*.77,.96],[1.73,.27,.07],j===2?brass:pearl);
    }
  }
  if(use==='tower'||use==='library'||courtyard) {
    const tower=use==='tower', library=use==='library';
    const len=tower?16:library?5.13:7.33;
    const count=tower?7:3;
    const awning=tower?'#859894':library?pearl:'#ae805e';
    for(const s of [-1,1]) {
      const u=s*((w+len)/2+.07);
      box([u,canopy-.43,1.78],[len,.26,3.14],awning);
      box([u,canopy-.31,3.35],[len,.21,.37],pearl);
      box([u,canopy-.62,3.19],[len,.19,.31],dark);
      for(let j=0;j<=count;j++) {
        const a=s*(w/2+j*len/count);
        box([a,canopy-.12,1.88],[.18,.25,3.4],pearl);
        if(j%2===1) {
          masonry.tube(p(a,canopy-.11,3.36),p(a,canopy+2.34,.1),.048,.048,dark,6,false);
          if(free(a,1.58,.5)) {
            const y=ground(a,1.58,elevation)-elevation(x,z);
            box([a,(y+canopy-.73)/2,1.58],[.4,canopy-.19-y,.44],pearl);
            box([a,y+.21,1.58],[.61,.65,.63],stone);
          }
        }
      }
      if(tower) {
        for(let j=0;j<4;j++) box([u,canopy+1.26+j*.46,.56],[len,.218,.83],pearl);
      }
      const [a,,b]=p(u,0,1.78);
      reserved.push({x:a,z:b,r:len*.56});
    }
  }
  reserved.push({x,z,r:w*.68});
  // Keep the sign visible from the opposite pavement on the bridge approach.
  if(id===319101979) reserved.push({x:501,z:163,r:6.2});
  if(reach<2.65) return;
  const len=reach-start+(use==='library'?1.24:0);
  paving(p,0,start+len/2,w,len,'#d6c9b5');
  for(const s of [-1,1]) {
    paving(p,s*w*.452,start+len/2,.29,len,ochre,.083);
    const u=s*(w*.5+1.16);
    if([-.8,.8].every(a=>free(u+a,reach*.54,1.78))) {
      const v=reach*.54, y=ground(u,v,elevation)-elevation(x,z);
      box([u,y+.035,v],[1.6,.73,3.42],stone);
      box([u,y+.447,v],[1.71,.165,3.55],pearl);
      for(const l of [-.82,.82]) {
        const [a,h,b]=p(u,y+.49,v+l);
        emitAzaleaBed({x:a,z:b,y:h,size:.55,flowering:true,yaw:Math.PI/2-yaw},{foliage});
      }
    }
  }
  for(let j=2;j<len;j+=1.58) paving(p,0,j+start,w-.52,.046,'#acaa99',.078);
  const [a,,b]=p(0,0,reach*.65);
  reserved.push({x:a,z:b,r:Math.max(w*.67,reach*.55)});
  if(courtyard) for(const side of [-1,1]) for(const v of [8,22]) {
    const [x,,z]=p(6.5*side,0,v);
    emitParkBench({x,z,yaw:yaw-side*Math.PI/2},{scenery,groundAt:elevation});
  }
}

/** @param {Site[]} reserved */
function westGarden(reserved) {
  // Two low, interrupted flowering beds leave a clear view along the
  // central lawn from Lide Gate, right up to the dial at Time Square.
  const {p,ground}=localModel({x:-236,z:-107.45,yaw:-.017},{scenery});
  for(const side of [-1,1]) {
    for(let j=-6;j<=6;j++) {
      const u=j*5.49,v=side*4.81;
      if(j===0) continue;
      const [x,,z]=p(u,0,v);
      const y=ground(u,v,elevation);
      emitAzaleaBed({x,z,y,size:1.39,yaw:.017,flowering:Math.abs(j)%3!==0},{foliage});
      reserved.push({x,z,r:2.74});
    }
    for(let j=-7;j<=6;j++) {
      if(j===0||j===-1) continue;
      const yaw=-.017;
      const [x,,z]=p(j*5.42+2.71,0,side*6.28);
      scenery.box([x,elevation(x,z)-.16,z],[5.49,.74,.25],'#a89c89',yaw);
    }
  }
}

/** The garage mouth is on the building wall. Only the paved apron projects
 * into the forecourt. No false tunnel runs through a surveyed footprint.
 * @param {Site[]} reserved */
function garageAprons(reserved) {
  for(const [x,z,yaw,reach] of [[94,-731.27,-3.124,19.2],[-30,-702,Math.PI/2,11]]) {
    const {p,box}=localModel({x,z,yaw,y:elevation(x,z)},{scenery:masonry});
    paving(p,0,reach/2,7.95,reach,'#717778');
    for(const s of [-1,1]) {
      paving(p,s*3.72,reach/2,.16,reach,ochre,.082);
      box([s*4,1.72,.81],[.39,4.63,1.72],stone);
    }
    for(let j=0;j<6;j++) paving(p,0,1.44+1.51*j,.16,.89,white,.083);
    box([0,1.32,.41],[7.72,4.35,.65],'#283a40');
    box([0,3.75,1.09],[8.64,.43,2.24],pearl);
    box([0,3.78,2.19],[7.67,1.44,.22],teal);
    plate(namedSign('P    地下车库','PARKING',teal,white),p(0,3.78,2.32),7.26,1.34,yaw);
    for(let j=-6;j<=6;j++) box([j*.52,2.89,1.19],[.51,.21,.21],j%2?dark:ochre);
    for(let j=0;j<5;j++) box([0,.66+j*.43,.809],[7.5,.065,.08],dark);
    reserved.push({x,z,r:6});
  }
}

/** @param {Site[]} reserved */
function parking(reserved) {
  const tint=['#c3c4bc','#6c8894','#884e48','#e2dfcf','#405c6b'];
  for(const [x,z,yaw,slots] of parkingRows) {
    const {p}=localModel({x,z,yaw},{scenery});
    paving(p,0,1.05,14.35,8.13,'#788281');
    for(let j=-2.5;j<=2.5;j++) paving(p,j*2.68,0,.089,5.21,white,.084);
    for(const s of [-1,1]) paving(p,0,2.6*s,13.4,.08,white,.085);
    for(const j of slots) {
      const [a,,b]=p(j*2.68,0,0);
      const frame=localModel({x:a,z:b,y:elevation(a,b)+.066,yaw:yaw-Math.PI/2},{scenery});
      emitCityTrafficVehicle({paint:tint[(j+2+Math.floor(Math.abs(x)))%5]},{
        shape:{box:frame.box,
          /** @param {number[]} start @param {number[]} end @param {number} r @param {number} radius
           * @param {string} color */
          tube:([u,h,v],[l,k,t],r,radius,color)=>scenery.tube(frame.p(u,h,v),frame.p(l,k,t),r,radius,color,7)},
      });
      for(const u of [-.93,.53]) frame.box([u,.95,0],[.107,.51,1.53],tint[(j+2+Math.floor(Math.abs(x)))%5]);
    }
    reserved.push({x,z,r:9});
  }
}

/** @param {Site[]} reserved */
function plazas(reserved) {
  for(const [x,z,r] of [[-159.8,-102,19.5],[373.3,-453.5,9.85],[299,404,8.44]]) {
    const time=x<0,star=x>330;
    const {p}=localModel({x,y:elevation(x,z),z},{scenery});
    const count=time?48:32;
    for(let j=0;j<count;j++) {
      const a=j*Math.PI*2/count,b=(j+1)*Math.PI*2/count;
      /** @param {number} angle @param {number} radius */
      const polar=(angle,radius)=>[x+radius*Math.cos(angle),z+radius*Math.sin(angle)];
      const l=polar(a,r),k=polar(b,r),v=polar(a,r-.49),w=polar(b,r-.49);
      drape({points:[[x,z],w,v],faces:[0,1,2]},road,j%6<3?'#d4c3ac':'#cbbca4',.062);
      drape({points:[v,w,k,l],faces:[0,1,2,0,2,3]},road,j%4?stone:brass,.068);
      if(j%(time?3:4)!==0) continue;
      const [u,d]=polar(a,r*.73),yaw=-a;
      emitAzaleaBed({x:u,z:d,y:elevation(u,d)+.12,size:time?1.32:.71,yaw:Math.PI/2-yaw,flowering:j%3===0},{foliage});
      if(time&&j%6===0) {
        const [x,z]=polar(a,r*.56);
        emitParkBench({x,z,yaw:yaw-Math.PI/2},{scenery,groundAt:elevation});
      }
    }
    const size=time?4.11:star?2.79:3.06;
    scenery.tube(p(0,-.6,0),p(0,.48,0),size,size,stone,28);
    scenery.tube(p(0,.48,0),p(0,.72,0),size,size-.23,white,28);
    if(time) {
      // Equatorial dial. The gnomon is normal to the tilted bronze face.
      const a=p(0,2.81,0),b=p(0,2.925,-.276);
      scenery.tube(p(0,.67,0),a,1.31,.63,'#bf7454',10);
      scenery.tube(a,b,2.34,2.34,'#886346',32);
      scenery.tube(b,p(0,4.1,-3.1),.118,.047,brass,9);
      for(let j=0;j<24;j++) {
        const angle=j*Math.PI/12;
        /** @param {number} d */
        const tip=d=>p(d*Math.cos(angle),2.945+d*Math.sin(angle)*.923,-.31+d*Math.sin(angle)*.384);
        scenery.tube(tip(j%3?2:1.75),tip(2.23),.038,.044,white,5,false);
      }
    } else {
      // Two contrasting landmarks at the sports and southern academic plazas.
      for(let j=0;j<5;j++) {
        const a=2*Math.PI*j/5,b=a+.98;
        const lo=p(1.74*Math.cos(a),.72,1.74*Math.sin(a));
        const hi=p(1.52*Math.cos(b),star?5.42:4.38,1.52*Math.sin(b));
        const peak=p(.3*Math.sin(a),star?6.03:5.64,.3*Math.cos(a));
        scenery.tube(lo,hi,.28,.13,star?'#ae6456':brass,5);
        scenery.tube(hi,peak,.13,.26,star?brass:teal,5);
      }
      if(star) scenery.ellipsoid(p(0,6.78,0),[.93,.93,.93],brass,12,6);
    }
    reserved.push({x,z,r:r+1.8});
  }
}

/** @param {Layout} layout @param {Site[]} [reserved] */
export function emitCampus(layout,reserved=[]) {
  emitCampusGates(reserved);
  emitSports(layout,reserved);
  westGarden(reserved);
  garageAprons(reserved);
  for(const door of frontDoors) entrance(layout,reserved,door);
  parking(reserved);
  plazas(reserved);
  return reserved;
}
