// @ts-check
import { rgb } from '../../core/math.js';
import { signSource } from '../../core/sign-source.js';
import { szuEntrances } from '../../data/map-assets.js';
import { gateSites, parkingRows, poolSite } from '../../data/yuehai-campus.js';
import { emitAzaleaBed, emitCampusEntrance, faceNormal, localModel } from '../assets/index.js';
import { addLampSite, campusFootprint, foliage, masonry, plate, scenery } from '../geometry.js';
import { elevation } from './yuehai-terrain.js';
import { medianFixtures } from './yuehai-baishi.js';

/** @typedef {ReturnType<typeof campusFootprint>} Fixture */
/** @typedef {{x:number,z:number,r:number}} Site */
const ivory='#e6e3d3', stone='#a19787', steel='#445e5f', silver='#b0c1c0', slate='#586967';
const emptyMesh={box(){},tube(){},triangle(){},quad(){},ellipsoid(){}};

/** Signs on small gatehouses are legible from *both* directions.
 * @param {string} name @param {number[]} at @param {number} w @param {number} h
 * @param {number} yaw @param {string} background */
function lettering(name,at,w,h,yaw,background) {
  const vertical=w<h, ink='#fff1cf';
  const bitmap=signSource(Math.round(120*w),Math.round(120*h),(ctx,width,height,mask)=>{
    ctx.fillStyle=mask?'#000':background;
    ctx.fillRect(0,0,width,height);
    ctx.textAlign='center';
    ctx.textBaseline='middle';
    ctx.fillStyle=mask?'#fff':ink;
    ctx.font='700 '+.83*Math.min(vertical?height/name.length:width/name.length,vertical?width:height)+'px "Microsoft YaHei","PingFang SC",sans-serif';
    Array.from(name).forEach((ch,i)=>{
      const t=.06+.88*(i+.5)/name.length;
      ctx.fillText(ch,width*(vertical?.5:t),height*(vertical?t:.5));
    });
  },new Float32Array([...rgb(background),...rgb(ink)]));
  plate(bitmap,at,w,h,yaw);
}

/** The survey has two adjacent cycle paths at the north and west gates.
 * Adapt the spacing of the lodges instead of scaling doors and letterforms.
 * @param {import('../../data/yuehai-campus.js').Entry} entry @param {Fixture[]} fixtures @param {boolean} draw */
function portal([name,x,z,yaw,left,right],fixtures,draw) {
  const {form,accent}=szuEntrances[name];
  const y=elevation(x,z);
  const {p,ground,box,solid}=localModel({x,z,yaw,y,collides:true},{scenery:draw?masonry:emptyMesh,
    footprint:(a,b,w,d,turn,top)=>fixtures.push(campusFootprint(a,b,w,d,turn,top))});
  /** @param {number} u */
  const level=u=>ground(u,0,elevation)-y;
  if(form==='walk'||form==='east'||form==='south'||form==='library') {
    const offset=form==='walk'?3.62:5.98;
    /** @param {number} u */
    const wing=u=>u+Math.sign(u)*((u>0?right:left)-offset);
    /** @param {number} u @param {number} h @param {number} v */
    const point=(u,h,v)=>p(wing(u),h+level(wing(u)),v);
    emitCampusEntrance({name,form,yaw,point,accent},{
      scenery:draw?scenery:emptyMesh,foliage:draw?foliage:emptyMesh,
      solid:(u,v,w,d,h)=>solid(wing(u),v,w,d,h+level(wing(u))),
      plaque:(text,u,h,v,w,b,rev)=>{
        if(draw) lettering(text,point(u,h,v),w,b,yaw+(rev?Math.PI:0),accent);
      },
    });
    if(draw) for(const u of [-left,right]) {
      box([u,level(u)-.24,0],[2.44,.55,1.15],stone);
      const lamp=p(u,level(u)+2.85,.94);
      scenery.box(lamp,[.7,.05,.13],'#ffeeb8',yaw);
      addLampSite(lamp);
    }
    return;
  }

  const west=form==='west', fold=form==='fold', towers=form==='towers', span=left+right, mid=(right-left)/2;
  const top=5.82+Math.max(level(-left),level(right));
  for(const u of [-left,right]) {
    const h=level(u), s=Math.sign(u);
    const plinth=west&&s<0;
    const w=plinth?7.82:2.84, d=plinth?1.58:2.79;
    solid(u,0,w,d,h+(plinth?2.36:3.34));
    box([u,h-.01,0],[w,.96,d],stone);
    if(plinth) {
      // Keep the inscription clear of both carriageways of Lide Road.
      box([u,h+1.41,0],[w-.17,1.92,1.23],accent);
      box([u,h+2.42,0],[w,.12,1.45],'#deb492');
      if(draw) for(const side of [-1,1])
        lettering('深圳大学',p(u,h+1.42,side*.633),6.48,1.57,yaw+(side<0?Math.PI:0),accent);
      continue;
    }
    if(fold) {
      if(draw) masonry.tube(p(u,h+.45,0),p(u,h+2.96,0),1.39,1.39,'#47727a',18);
      for(let j=0;j<14;j++){
        const a=j*Math.PI/7;
        box([u+1.39*Math.cos(a),h+1.65,1.39*Math.sin(a)],[.093,2.39,.091],steel);
      }
    } else {
      box([u,h+1.63,0],[w-.1,2.35,d-.1],'#436570');
      for(const k of [-1,0,1]) for(const side of [-1,1]) {
        box([u+k*1.36,h+1.64,side*1.35],[.093,2.43,.112],silver);
        if(!k) box([u+side*1.36,h+1.64,0],[.11,2.35,.1],silver);
      }
    }
    for(const side of [-1,1]) {
      box([u,h+.97,side*1.41],[w,.099,.094],steel);
      box([u,h+1.84,side*1.42],[2.53,.83,.1],accent);
      if(draw) lettering(name,p(u,h+1.84,side*1.49),2.39,.75,yaw+(side<0?Math.PI:0),accent);
    }
    box([u,h+2.83,0],[w+.54,.17,d+.69],steel);
    box([u,h+3.06,0],[w+1.3,.29,d+1.11],ivory);
    for(let j=-3;j<=3;j++) box([u+j*.48,h+3.24,0],[.11,.118,4.03],silver);
    if(draw) {
      const at=p(u-s*1.76,h+2.89,0);
      scenery.box(at,[.34,.07,1.45],'#ffeabb',yaw);
      addLampSite(at);
    }
    if(towers||west) {
      const a=u+s*2.18;
      solid(a,0,1.42,3.25,h+7.6);
      box([a,h+3.61,0],[1.42,8,3.25],accent);
      for(let j=0;j<15;j++) box([a,h+3.53+j*.3,0],[1.58,.105,3.46],silver);
      if(draw) for(const side of [-1,1])
        lettering('深圳大学',p(a,h+1.77,side*1.65),.77,2.79,yaw+(side<0?Math.PI:0),accent);
    } else {
      box([u,(top+h+3.1)/2,0],[1.92,top-h-3.1,2.43],fold?silver:accent);
    }
  }
  if(!draw) return;
  if(fold) {
    // Continuous triangulated folded soffit spanning both glass drums.
    const stations=[[0,-1.1],[.21,-.11],[.54,-1.14],[.81,-.21],[1,-.88]];
    for(let j=1;j<stations.length;j++) {
      const [a,b]=stations[j-1], [c,d]=stations[j];
      const l=a*span-left, r=c*span-left;
      const q=[p(l,top+b,-2),p(r,top+d,-2),p(r,top+d,2),p(l,top+b,2)];
      masonry.quad(q[0],q[1],q[2],q[3],slate,faceNormal(q[0],q[1],q[2]));
      for(const s of [-1,1]) {
        const k=s===1?2:0;
        masonry.quad(q[k+1],q[k],p(s===1?r:l,top+1,2*s),p(s===1?l:r,top+1,2*s),
          j%2?silver:'#9eacad',[s*Math.sin(yaw),0,s*Math.cos(yaw)]);
      }
    }
    for(let j=0;j<4;j++) for(const s of [-1,1])
      box([mid,top+.26*j,2.023*s],[span,.051,.08],ivory);
    for(const u of [-left,right]) box([u,top-.14,0],[2.09,2.36,4.03],silver);
    box([mid,top+1.1,0],[span+2.47,.22,4.29],ivory);
  }
  if(form==='portal') {
    box([mid,top-.42,0],[span+2,.87,1.65],accent);
    box([mid,top+.07,0],[span+2.5,.12,1.89],ivory);
  }
  if(fold||form==='portal') for(const s of [-1,1]) {
    const v=s*(fold?2.13:.86), h=top+(fold?.35:-.44);
    box([mid,h,v],[6.54,1.32,.1],accent);
    lettering('深圳大学',p(mid,h,v+.061*s),5.63,1.16,yaw+(s<0?Math.PI:0),accent);
  }
  for(const a of [-left,right]) {
    const length=west?5:3.44;
    box([a,level(a)+.09,2.56],[length,.62,1.24],stone);
    box([a,level(a)+.43,2.56],[length+.12,.12,1.33],ivory);
    for(let j=-1;j<=1;j++) {
      const [u,b,v]=p(a+j*length*.33,level(a)+.52,2.56);
      emitAzaleaBed({x:u,y:b,z:v,size:length*.125,flowering:true,yaw:-yaw},{foliage});
    }
  }
}

/** The same gate setbacks are used when rendering and by headless simulation. */
export function campusFixtures() {
  /** @type {Fixture[]} */
  const fixtures=medianFixtures();
  for(const gate of gateSites) portal(gate,fixtures,false);
  for(const [x,z,r,h] of [[-159.8,-102,4.12,6.3],[373.3,-453.5,2.8,7.75],[299,404,3.1,6.05]])
    fixtures.push(campusFootprint(x,z,2*r,2*r,0,elevation(x,z)+h));
  for(const [x,z,yaw,slots] of parkingRows) for(const j of slots) {
    const a=x+2.68*j*Math.cos(yaw), b=z-2.68*j*Math.sin(yaw);
    fixtures.push(campusFootprint(a,b,1.65,3.82,yaw,elevation(a,b)+1.43));
  }
  const {x,z,w,depth,yaw}=poolSite;
  fixtures.push(campusFootprint(x,z,w,depth,yaw,elevation(x,z)+2.43));
  return fixtures;
}

/** @param {Site[]} reserved */
export function emitCampusGates(reserved) {
  for(const site of gateSites) {
    portal(site,[],true);
    const [,x,z,,a,b]=site;
    reserved.push({x,z,r:Math.max(a,b)+3.6});
  }
}
