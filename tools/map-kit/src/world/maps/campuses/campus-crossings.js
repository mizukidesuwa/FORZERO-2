import { ROAD_Y, UP } from '../../../core/math.js';
import { campusGeometry as style } from '../../../data/campus-survey.js';
import { localModel } from '../../assets/local-model.js';
import { courseFrame, namedSign, offsetVertex, pavement, plate, road, scenery, treeSites } from '../../geometry.js';

const stone='#c7bba3', dark='#374e50', cap='#ebdfc6', gold='#bd904d';

// Flower clusters meet the foliage cushion at their base. The underside
// and the centre of each cluster are buried, so only emit the four facets.
export function flowerHead([x,y,z],w,h,color) {
  const top=[x,y+h,z],a=[x-w,y,z-w],b=[x-w,y,z+w],c=[x+w,y,z+w],d=[x+w,y,z-w];
  const len=Math.hypot(w,h),u=h/len,v=w/len;
  scenery.triangle(a,b,top,color,[-u,v,0]);
  scenery.triangle(b,c,top,color,[0,v,u]);
  scenery.triangle(c,d,top,color,[u,v,0]);
  scenery.triangle(d,a,top,color,[0,v,-u]);
}

// Reuse the exact footprint and post intervals of emitRailFence. Posts and
// panels are centred on the existing solid, leaving the wheel path untouched.
export function bridgeTrim(from,to,side) {
  const [x,z]=from,dx=to[0]-x,dz=to[1]-z;
  const span=Math.hypot(dx,dz), n=Math.ceil(span/1.35), pitch=span/n, yaw=-Math.atan2(dz,dx);
  const {box,p}=localModel({x,z,yaw},{scenery});
  box([span/2,1.13,0],[span,.13,.21],dark);
  box([span/2,1.214,0],[span,.064,.23],gold);
  box([span/2,.305,0],[span,.27,.29],stone);
  for(let i=1;i<n;i++) {
    const u=pitch*i;
    if(i%4===0) {
      box([u,.78,0],[.32,1.12,.36],stone);
      box([u,1.295,0],[.38,.114,.42],dark);
      box([u,1.413,0],[.43,.123,.46],cap);
      box([u,.77,-.185*side],[.156,.53,.031],dark);
      box([u,.77,-.21*side],[.093,.34,.031],gold);
    } else box([u,.723,0],[.079,.63,.112],dark);
  }
  for(let i=0;i<n;i++) {
    const u=pitch*(i+.5);
    if(Math.abs(u-span/2)<2.02) continue;
    for(const j of [-1,1]) for(const k of [-1,1]) {
      const a=p(u,.75+j*.255,0),b=p(u+k*.394,.75,0);
      scenery.tube(a,b,.043,.043,dark,3,false);
    }
  }
  box([span/2,.747,-side*.122],[3.97,.61,.114],gold);
  plate(namedSign('凌波桥','LINGBO BRIDGE',dark,cap),p(span/2,.747,-side*.195),3.87,.557,yaw+(side>0?Math.PI:0));
  for(const d of [0,span]) {
    for(const sign of [-1,1])
      box([d+sign*.37,.079,-side*2.24],[.084,.025,3.49],'#938877');
  }
}

// The campus marking pass already paints the outgoing half of each
// junction. Complete the approaching arms at the engineering turn only.
export function engineeringJunction(layout,{clear,put}) {
  const [x,z]=layout.survey.nodes.tech;
  const blades=[];
  for(const line of layout.lines.filter(l=>l.nodes.includes('tech'))) {
    const {path}=line,i=line.nodes.indexOf('tech'), d=path.rows[i].distance;
    if(i===0||i+1===line.nodes.length) continue;
    const w=path.width, {f}=courseFrame(path,d);
    const bearing=Math.atan2(-f[0],-f[2]);
    blades.push([line.name,line.name==='天健大道'?'TIANJIAN AVE':'BOYUE RD',bearing]);
    const at=(u,v,y)=>offsetVertex(courseFrame(path,d+u),v,y);
    const strip=(mesh,u,t,v,r,tint,y=ROAD_Y+.014)=>
      mesh.quad(at(u,v,y),at(u,r,y),at(t,r,y),at(t,v,y),tint,UP);
    for(let v=-w+1;v<w-1;v+=1.3)strip(road,-10,-7,v,v+.56,style.roadPaint);
    strip(road,-11.62,-11.34,.19,w-.48,style.roadPaint);
    strip(road,11.34,11.62,-w+.48,-.19,style.roadPaint);
    for(const dir of [-1,1]) {
      const u=dir*8.5;
      for(const side of [-1,1]) {
        const v=side*(w+.85);
        strip(pavement,u-1.54,u+1.54,v-.36,v+.36,'#e1b562');
        for(let j=-4;j<=4;j++)strip(pavement,u+j*.32-.037,u+j*.32+.037,v-.31,v+.31,'#ac7e3c',ROAD_Y+.018);
      }
      for(let j=0;j<22;j++) {
        const a=dir>0?11.2+2.82*j:-13.94-2.82*j, b=a+2.74;
        for(const side of [-1,1]) {
          const v=side*(w+.16);
          strip(pavement,a,b,v-.13,v+.13,j%3?'#dcd6c5':'#b2aca0',ROAD_Y+.006);
          const t=side*(w+1.55);
          strip(pavement,a,b,t-.092,t+.092,'#ab9279',ROAD_Y+.005);
        }
      }
    }
  }
  // Two street-name blades meet above each verge, outside the crossings.
  for(const sign of [-1,1]) {
    const px=x+sign*12.7,pz=z+sign*11.75;
    if(!clear(px,pz,.86)) continue;
    // The upper pin must fit inside both angled blades on all four faces.
    scenery.box([px,1.1,pz],[.205,2.2,.205],dark);
    scenery.box([px,3,pz],[.09,1.62,.09],dark);
    scenery.box([px,.29,pz],[.43,.58,.43],stone);
    scenery.box([px,3.91,pz],[.29,.25,.29],cap);
    put(px,pz,.32,.32,0,3.98);
    for(const [i,[name,latin,heading]] of blades.entries()) {
      const h=3.49-.91*i;
      scenery.box([px,h,pz],[3.16,.802,.15],dark,heading);
      scenery.box([px,h+.398,pz],[3.22,.066,.2],cap,heading);
      for(const s of [-1,1]) {
        const a=heading+(s<0?Math.PI:0);
        plate(namedSign(name,latin,'#316054','#fff7de'),[px+.096*Math.sin(a),h,pz+.096*Math.cos(a)],3.05,.701,a);
      }
    }
  }
  for(const t of treeSites) {
    const d=Math.hypot(t.x-x,t.z-z);
    if(d<9||d>51||layout.elevation(t.x,t.z)>.02||layout.paved(t.x,t.z,1.13)) continue;
    const yaw=Math.abs(t.z-z)>Math.abs(t.x-x)?blades[0][2]:blades[1][2]+Math.PI/2;
    const {box,p}=localModel({x:t.x,z:t.z,yaw},{scenery});
    for(const side of [-1,1]) {
      box([side*.845,.124,0],[.145,.247,1.84],stone);
      box([0,.124,side*.845],[1.55,.247,.145],stone);
      box([side*.564,.183,0],[.41,.364,1.46],'#6b884b');
      for(const j of [-1,0,1])flowerHead(p(side*.55,.355,j*.47),.207,.173,j%2?'#c67a51':'#deb76b');
    }
  }
}
