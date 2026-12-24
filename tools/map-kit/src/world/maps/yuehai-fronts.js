// @ts-check
import { frontageMaterial as material } from '../../data/map-assets.js';
import { easternResidences, frontDoors, gymnasium, huixing, northLibrary, southDorms,
  stadium, southwestResidences } from '../../data/yuehai-campus.js';
import { emitFrontageCourse, faceNormal, localModel } from '../assets/index.js';
import { inOutline, masonry, namedSign, plate } from '../geometry.js';
import { elevation } from './yuehai-terrain.js';

/** @typedef {import('./yuehai-layout.js').Layout['lots'][number]} Lot */
/** @typedef {ReturnType<typeof localModel>} Model */
const pearl='#e6e5d7', gray='#97a7a5', shadow='#556e72', frame='#eff0e5';
const halls=['#d6c7ac','#d3c5ad','#cead8e','#d7d2bf','#e3d7c4','#dbb596'];
const living=['#d3a581','#db9d73','#dcbaa1','#ccd4c3','#dbcdb0'];
const labs=['#5e8a91','#67989d','#68919a','#506f77'];
const features=new Map(frontDoors.map(([id,,,,,use])=>[id,use]));

/** @param {Lot} lot */
function useOf({x,z,block:{id}}) {
  const use=features.get(id);
  if(use) return use;
  if(southDorms.has(id)||easternResidences.has(id)||southwestResidences.has(id)||
    (x<0&&z>342&&z<588)||(x>=0&&x<163&&z>283&&z<486)) return 'dorm';
  return x>65&&x<575&&z>212?'lab':'hall';
}

/** Three exposed surfaces of a slab or vertical fin, with its fourth face
 * against the wall. Keep the projections thin on the narrow side paths.
 * @param {Model['p']} p @param {number} x0 @param {number} x1 @param {number} y0
 * @param {number} y1 @param {number} depth @param {string} tint @param {boolean} [fin] */
function relief(p,x0,x1,y0,y1,depth,tint,fin=false) {
  const a=p(x0,y0,depth),b=p(x1,y0,depth),c=p(x1,y1,depth),d=p(x0,y1,depth);
  masonry.quad(a,b,c,d,tint,faceNormal(a,b,c));
  const e=p(x0,y0,0),f=p(x1,y0,0),g=p(x1,y1,0),h=p(x0,y1,0);
  if(fin) {
    masonry.quad(e,a,d,h,tint,faceNormal(e,a,d));
    masonry.quad(b,f,g,c,tint,faceNormal(b,f,g));
  } else {
    masonry.quad(e,f,b,a,gray,faceNormal(e,f,b));
    masonry.quad(d,c,g,h,tint,faceNormal(d,c,g));
  }
}

/** @param {Model} face @param {number} length @param {number} base @param {number} roof
 * @param {number} floors @param {number} family @param {string} color @param {string} use
 * @param {boolean} primary */
function facade({p,direction},length,base,roof,floors,family,color,use,primary) {
  const dorm=use==='dorm', library=use==='library', arts=use==='arts', lab=use==='lab';
  const n=Math.max(1,Math.min(124,Math.round(length/(dorm?3.24:library?1.52:lab?2.16:3.58))));
  const top=roof-.66, step=(top-base)/floors;
  const normal=direction(0,0,1), face={point:p,normal};
  emitFrontageCourse({face,left:0,right:length,base,top,bays:n,floors,family,color,offset:0},{masonry});
  masonry.quad(p(0,top,0),p(length,top,0),p(length,roof,0),p(0,roof,0),pearl,normal);
  if(length<6) return;
  const depth=primary?.75:.41, projecting=library||arts||lab||use==='gym';
  relief(p,0,length,roof-.11,roof+.08,depth,pearl);
  if(length<10) return;
  if(!primary&&length<18) return;
  const stride=primary||length>30?1:2;
  for(let j=1;j<floors;j+=stride) {
    const y=base+step*j;
    relief(p,.03,length-.03,y-.16,y+.075,dorm?.61:projecting?.47:.32,pearl);
    if(dorm&&length>17) {
      const v=.56, h=y+.95;
      masonry.quad(p(.03,y+.072,v),p(length-.03,y+.072,v),p(length-.03,h,v),p(.03,h,v),
        j%4===0?'#759691':'#8aa59b',normal);
      masonry.quad(p(.03,h,v),p(length-.03,h,v),p(length-.03,h+.083,v),p(.03,h+.083,v),shadow,normal);
    }
    if((lab||arts)&&primary&&step>=3) relief(p,0,length,y-.86,y-.7,.38,gray);
  }
  const pitch=library?1.56:arts?2.62:lab?6.32:dorm?6.75:primary?4.48:9;
  const count=Math.max(2,Math.round((length-.5)/pitch));
  for(let j=0;j<=count;j++) {
    const u=.23+(length-.46)*j/count;
    const w=library?.172:dorm?.138:arts&&j%4===0?.225:.113;
    relief(p,u-w,u+w,base,top,library?1.07:dorm?.69:projecting?.63:.44,
      arts&&j%4===0?'#b87658':lab&&j%3===0?gray:frame,true);
    if(library) relief(p,u+.184,u+.237,base,top,.82,gray,true);
  }
  if(primary&&dorm&&length>23) {
    // End stair bay and louvred ventilation panels.
    const u=length*.17;
    relief(p,u-1.29,u+1.29,base,roof,.8,'#ae735d',true);
    for(let j=1;j<floors;j++) {
      const y=base+step*j;
      masonry.quad(p(u-.89,y-.67,.82),p(u+.89,y-.67,.82),p(u+.89,y+.46,.82),p(u-.89,y+.46,.82),shadow,normal);
    }
    // Covered threshold and glazed vestibule below the stair tower.
    relief(p,u-2.65,u+2.65,base+2.54,base+2.88,1.41,pearl);
    emitFrontageCourse({face,left:u-1.57,right:u+1.57,base:base-.61,top:base+2.54,
      floors:1,bays:3,family:material.shop,color:'#3c5558',offset:.86},{masonry});
    for(const s of [-1,1]) relief(p,u+s*1.67-.092,u+s*1.67+.092,base-.47,base+2.6,.96,shadow,true);
  }
  if(primary&&use==='dining') {
    // Brick piers and close-set timber shades distinguish the restaurants
    // even where the north wall stands tight against the coach lane.
    const n=Math.max(3,Math.round(length/6.25));
    for(let i=0;i<n;i++) {
      const a=(i+.26)*length/n;
      relief(p,a-.36,a+.36,base-.35,roof,.83,'#c08059',true);
      for(let j=1;j<=3;j++) {
        const u=a+.36+j*.34;
        relief(p,u-.06,u+.06,base+step,roof,.88,'#bf9764',true);
      }
    }
    for(let j=1;j<floors;j++) {
      const y=base+j*step;
      relief(p,0,length,y-.42,y-.1,.98,'#814a37');
      relief(p,0,length,y-.12,y+.093,1.08,'#c39566');
    }
  }
  if(primary&&use==='gym') {
    for(let j=0;j<12;j++) {
      const u=length*(j+.5)/12;
      if(Math.abs(u-length*.5)<10) continue;
      const a=p(u,base+.34,.51), b=p(u-2.6,top,1.29), c=p(u+2.6,top,1.29);
      masonry.tube(a,b,.293,.139,pearl,5,false);
      masonry.tube(a,c,.293,.139,pearl,5,false);
    }
    for(let j=0;j<6;j++) relief(p,0,length,top-2.54+j*.41,top-2.43+j*.41,1.08,gray);
  }
  if(primary&&lab&&length>32) {
    for(const s of [.134,.823]) {
      const a=length*s;
      relief(p,a-1.78,a+1.78,base,roof+.31,.93,shadow,true);
      for(let j=-3;j<=3;j++) relief(p,a+j*.48-.083,a+j*.48+.083,base,roof+.49,1.08,pearl,true);
    }
  }
}

/** @param {Lot} lot @param {number} top */
function tower(lot,top) {
  const {x,z,roof}=lot, yaw=.009;
  const {p,box}=localModel({x,z,yaw},{scenery:masonry});
  // The two surveyed podium storeys stop at the terrace. Recessed upper
  // offices and stair cores rise above it, away from the road boundary.
  const height=roof-top;
  for(const side of [-1,1]) {
    const u=side*21.3;
    box([u,top+height/2,0],[39.4,height,32.7],'#658b90');
    for(const k of [-1,1]) {
      const [a,,b]=p(u,0,k*16.4);
      const face=localModel({x:a,z:b,yaw:yaw+(k<0?Math.PI:0)},{scenery:masonry});
      emitFrontageCourse({face:{point:face.p,normal:face.direction(0,0,1)},left:-19.71,right:19.71,
        base:top,top:roof,bays:21,floors:9,family:material.curtainWall,color:'#34777f',offset:0},{masonry});
      for(let j=-4;j<=4;j++) face.box([j*4.64,top+height/2,.24],[.136,height,.67],pearl);
      for(let j=0;j<9;j++) {
        const y=top+j*height/9;
        face.box([0,y+.29,.18],[39.7,.61,.55],gray);
        face.box([0,y+.65,.33],[39.85,.14,.97],frame);
      }
    }
    box([u+side*17.74,top+height*.5+.46,0],[4.7,height+.92,15.61],pearl);
    for(const s of [-1,1]) {
      box([u+side*19.74,top+height/2,11.96*s],[.35,height,6.72],shadow);
      for(let j=0;j<9;j++) box([u+side*19.94,top+j*height/9,11.96*s],[.84,.36,7.14],pearl);
    }
    box([u,roof+.19,0],[40.38,.46,34.35],pearl);
    box([u,roof+1.33,-2.7],[12.26,2.31,10.03],'#aab3a9');
    for(let j=0;j<5;j++) box([u,roof+.8+j*.33,2.39],[10.41,.17,.21],shadow);
    box([u,roof+2.61,-2.7],[12.94,.23,10.93],frame);
  }
  box([0,top+height*.49,-.2],[4.2,height*.98,25.54],shadow);
  for(const k of [-1,1]) {
    box([0,top+.57,29.88*k],[104.84,.094,.087],shadow);
    for(let j=-12;j<=12;j++) box([j*4.36,top+.26,29.88*k],[.06,.63,.067],gray);
  }
}

/** A shallow vaulted roof with structural ribs and split lights.
 * @param {Lot} lot */
function arena({x,z,roof}) {
  const {p,box}=localModel({x,z,y:roof,yaw:.285},{scenery:masonry});
  /** @param {number} u @param {number} v */
  const arch=(u,v)=>p(u,.52+6.79*(1-(u/42)**2),v);
  for(let j=0;j<18;j++) {
    const l=-42+j*84/18, r=l+84/18;
    const a=arch(l,-39),b=arch(l,39),c=arch(r,39),d=arch(r,-39);
    masonry.quad(a,b,c,d,j===6||j===11?'#6798a0':'#c4d0ca',faceNormal(a,b,c));
    for(const s of [-1,1]) {
      const u=s<0?r:l,v=s<0?l:r;
      const a=p(u,-.12,39*s),b=p(v,-.12,39*s),c=arch(v,39*s);
      masonry.quad(a,b,c,arch(u,39*s),j%2?'#547980':'#6b9396',faceNormal(a,b,c));
    }
    for(const v of [-39,-26,-13,0,13,26,39]) masonry.tube(arch(l,v),arch(r,v),.19,.19,pearl,5,false);
  }
  for(const s of [-1,1]) {
    box([s*42,.31,0],[.44,.81,78.75],pearl);
    box([0,.19,s*39.08],[84,.4,.59],pearl);
  }
}

/** Press gallery and grandstands use the same outer and inner contours as
 * the published obstacle. The infield remains visible through the open roof.
 * @param {Lot} lot */
function stands({block,roof,low}) {
  const [outer,inner]=block.walls;
  const cx=506,cz=-458;
  /** @param {number[][]} ring @param {number} a */
  function radius(ring,a) {
    const dx=Math.cos(a), dz=Math.sin(a);
    let r=Infinity;
    for(let j=0;j<ring.length;j++) {
      const [x,z]=ring[j], [u,v]=ring[(j+1)%ring.length];
      const den=(v-z)*dx-(u-x)*dz;
      if(Math.abs(den)<1e-6) continue;
      const t=((x-cx)*dz-(z-cz)*dx)/den;
      const d=((v-z)*(x-cx)-(u-x)*(z-cz))/den;
      if(t>=0&&t<=1&&d>0) r=Math.min(r,d);
    }
    return r;
  }
  const n=88, base=roof-9.2;
  const rows=Array.from({length:n},(_,j)=>{
    const a=2*Math.PI*j/n, r=radius(inner,a), d=radius(outer,a)-r;
    const dx=Math.cos(a),dz=Math.sin(a);
    /** @param {number} t @param {number} h */
    return (t,h)=>[cx+(r+d*t)*dx,h,cz+(r+d*t)*dz];
  });
  for(let j=0;j<n;j++) {
    const l=rows[j],r=rows[(j+1)%n];
    /** @param {number} s @param {number} y0 @param {number} t @param {number} y1 @param {string} color */
    function panel(s,y0,t,y1,color) {
      const a=l(s,y0),b=r(s,y0),c=r(t,y1);
      masonry.quad(a,b,c,l(t,y1),color,faceNormal(a,b,c));
    }
    panel(0,low,0,base,'#b0ab98');
    for(let i=0;i<12;i++) {
      const a=i/14,b=(i+1)/14,y=base+.56*i;
      panel(a,y,b,y,j%7===0?pearl:j%11<3?'#d47962':i%2?'#6397ac':'#45829b');
      panel(b,y,b,y+.56,j%7===0?gray:'#456779');
    }
    panel(12/14,base+6.72,1,base+6.72,pearl);
    panel(1,base+6.72,1,low,'#b8b0a1');
    panel(1.008,base+6.16,1.008,base-.84,j%5?'#517883':'#355662');
    panel(1.01,base-.99,1.01,low,'#8a8173');
    for(const h of [base-.65,base+6.13,base+6.67]) {
      panel(1.002,h,1.085,h,pearl);
      panel(1.085,h,1.085,h-.28,pearl);
    }
    masonry.tube(l(1.044,low),l(1.044,base+6.58),.36,.25,pearl,6,false);
    if((j>=35&&j<53)||j>=81||j<7) {
      panel(.06,roof+.85,.99,roof+.16,j%2?frame:'#d0d6ca');
      panel(.06,roof+.56,.06,roof+.85,gray);
      masonry.tube(l(.93,base+6.63),l(.93,roof+.22),.21,.16,pearl,6,false);
      masonry.tube(l(.93,roof-1.64),l(.1,roof+.77),.1,.1,silverSteel,5,false);
    }
  }
  for(const z of [-484,-456,-428]) {
    const y=elevation(423,z);
    const {box,p,direction}=localModel({x:423.5,z,y,yaw:-Math.PI/2},{scenery:masonry});
    box([0,4.26,1.62],[13.77,.34,4.87],pearl);
    box([0,4.63,4.04],[9.41,1.53,.25],shadow);
    box([0,1.58,.62],[10.35,5.18,1.63],shadow);
    emitFrontageCourse({face:{point:p,normal:direction(0,0,1)},left:-4.9,right:4.9,
      base:-.53,top:4.04,bays:8,floors:1,family:material.shop,color:'#345b69',offset:1.458},{masonry});
    for(let j=-4;j<=4;j++) box([j*1.22,1.56,1.57],[.125,5.14,.22],pearl);
    for(const s of [-1,1]) {
      box([s*5.38,1.55,1.29],[.72,5.18,1.36],'#b16349');
      box([s*5.38,3.85,2.55],[.58,.32,2.96],shadow);
    }
    const label=z===-456?'北区田径场':z<-456?'北看台':'南看台';
    plate(namedSign(label,z===-456?'ATHLETICS FIELD':'SPECTATOR ENTRANCE',shadow,'#fff3d3'),p(0,4.63,4.194),9.21,1.48,-Math.PI/2);
  }
}
const silverSteel='#95a8a8';

/** @param {Lot} lot */
export function campusBuilding(lot) {
  const {block,x,z,low}=lot;
  const {id,points,faces,walls}=block;
  if(id===stadium) {stands(lot);return;}
  const use=useOf(lot), dorm=use==='dorm', lab=use==='lab';
  const glass=lab||use==='tower'||use==='arts'||use==='gym'||use==='library'||use==='dining';
  const family=glass?material.curtainWall:dorm?material.residence:material.classroom;
  const palette=glass?labs:dorm?living:halls;
  const tint=use==='library'?'#425f67':palette[id%palette.length];
  const roof=id===huixing?lot.roof-28:lot.roof;
  const levels=id===gymnasium?3:use==='arts'&&block.levels===1?2:
    Math.max(1,Math.min(30,block.levels||Math.round((roof-low-3)/3.68)));
  const cap=points.map(([u,v])=>[u,roof,v]);
  for(let i=0;i<faces.length;i+=3)
    masonry.triangle(cap[faces[i]],cap[faces[i+1]],cap[faces[i+2]],'#b3b7aa');
  for(const ring of walls) {
    const widths=ring.map(([a,b],i)=>Math.hypot(a-ring[(i+1)%ring.length][0],b-ring[(i+1)%ring.length][1]));
    const max=Math.max(...widths);
    for(let i=0;i<ring.length;i++) {
      const [a,b]=ring[i], [c,d]=ring[(i+1)%ring.length], length=widths[i];
      if(length<.001) continue;
      const yaw=Math.atan2(d-b,a-c);
      const model=localModel({x:c,z:d,yaw},{scenery:masonry});
      const {p,direction}=model;
      const primary=length>=max*.74;
      const base=length<2.6?roof:Math.min(roof-2.2,Math.max(low+.32,elevation(x,z)+.32));
      masonry.quad(p(0,low,0),p(length,low,0),p(length,base,0),p(0,base,0),
        base===roof?(glass?gray:tint):'#988e81',direction(0,0,1));
      if(base<roof) facade(model,length,base,roof,levels,family,tint,use,primary);
    }
  }
  if(id===huixing) tower(lot,roof);
  else if(id===gymnasium) arena(lot);
  else if(lot.w>26&&lot.depth>17&&id!==230957349) {
    for(const [a,b] of [[x,z],[x-lot.w*.23,z],[x,z+lot.depth*.23]]) {
      if(![a-3,a+3].every(u=>[b-2,b+2].every(v=>inOutline(u,v,walls[0])&&!walls.slice(1).some(r=>inOutline(u,v,r))))) continue;
      masonry.box([a,roof+1.04,b],[5.21,2.08,3.23],gray);
      masonry.box([a,roof+2.15,b],[5.84,.18,3.74],pearl);
      for(const s of [-1,1]) masonry.box([a,roof+1.03,b+s*1.63],[4.21,.85,.09],shadow);
      break;
    }
  }
  if(id===northLibrary&&lot.w>60) {
    // Link the three blocks over both path slots, with a clear ground floor.
    const {box}=localModel({x:-40.7,z:-137.2,y:roof,yaw:.187},{scenery:masonry});
    box([0,-8.5,0],[53,16.5,10.45],'#485e65');
    box([0,.13,0],[53.76,.37,10.98],pearl);
    for(let j=-16;j<=16;j++) box([1.57*j,-8.2,5.31],[.27,16.75,.81],frame);
    for(const s of [-1,1]) {
      box([s*17.68,1.72,-25.6],[7.44,3.46,13.76],pearl);
      for(let i=0;i<5;i++) box([s*17.68,.67+i*.48,-18.64],[6.9,.21,.33],shadow);
    }
  }
}
