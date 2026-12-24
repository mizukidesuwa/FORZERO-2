// @ts-check
import { ROAD_Y, TAU, randomSource } from '../../core/math.js';
import { survey } from '../../data/yuehai.js';
import { courts, lakeside, parkLoop, pearl } from '../../data/yuehai-city.js';
import { emitAzaleaBed, emitLakeGarden, emitParkBench, emitParkPavilion, emitSedgeBank, faceNormal } from '../assets/index.js';
import { addLampSite, courseFrame, foliage, inOutline, namedSign, offsetVertex, plate, road, scenery } from '../geometry.js';
import { elevation, waterLift } from './yuehai-terrain.js';

/** @typedef {import('./yuehai-layout.js').Layout} Layout */
/** @typedef {import('./yuehai-city.js').Sites} Sites */
const limestone='#e0d8bc',white='#f6efdc',teal='#256365',metal='#505f5e';

/** The north plaza slopes down to the south-west. A stepped stone base
 * lets the basin stay level. The lower, faceted shell surrounds the pearl. */
function fountain() {
  const {x,z,r}=pearl, y=elevation(x,z);
  /** @param {number} u @param {number} h @param {number} radius */
  const p=(u,h,radius)=>[x+Math.cos(u)*radius,y+h,z+Math.sin(u)*radius];
  scenery.tube([x,y-1.45,z],[x,y+1.38,z],r,r,'#908575',32,false);
  scenery.tube([x,y+1.36,z],[x,y+1.52,z],r,r,limestone,32);
  scenery.tube([x,y+1.52,z],[x,y+1.56,z],r-.37,r-.37,'#66a7ad',32);
  scenery.tube([x,y+1.5,z],[x,y+2.53,z],2.95,2.33,'#a38155',24,false);
  scenery.ellipsoid([x,y+6.23,z],[3.67,3.67,3.67],'#b1d4c0',24,12);
  for(let i=0;i<24;i++) {
    const a=i*TAU/24,b=(i+1)*TAU/24;
    const col=i%3===0?'#945a46':'#af6c4a';
    for(const [bottom,top,r0,r1] of [[2.32,3.58,2.11,3.22],[3.58,5.52,3.22,3.87]]) {
      const v=p(a,bottom,r0),u=p(a,top,r1),w=p(b,top,r1);
      scenery.quad(v,u,w,p(b,bottom,r0),col,faceNormal(v,u,w));
    }
    const left=p(a,5.52,3.87),right=p(b,5.52,3.87),tip=p((a+b)/2,6.29,3.74);
    scenery.triangle(left,tip,right,'#cd865b',faceNormal(left,tip,right));
    scenery.tube(left,right,.052,.052,'#dca45f',4,false);
    if(i%2) continue;
    for(let j=0;j<5;j++) {
      /** @param {number} t */
      const arc=t=>p(a,1.54+1.21*t+3.76*t*(1-t),5.73-t*3.21);
      scenery.tube(arc(j/5),arc((j+1)/5),.058,.061,'#b6e3db',4,false);
    }
    if(i%6===0) addLampSite(p(a,2.33,4.92));
  }
  for(const side of [-1,1]) {
    const yaw=side<0?Math.PI:0;
    scenery.box([x,y+1.05,z+side*r],[6.04,1.01,.46],'#646453',yaw);
    plate(namedSign('南山明珠','NANSHAN PEARL','#646453','#fff4c3'),[x,y+1.05,z+side*(r+.24)],5.64,.96,yaw);
  }
  for(const radius of [8.3,9.05,17.3,23.8]) for(let i=0;i<56;i++) {
    /** @param {number} t @param {number} d */
    function joint(t,d) {
      const [u,,v]=p(TAU*t/56,0,d);
      return [u,elevation(u,v)+ROAD_Y+.034,v];
    }
    const outside=radius+.44;
    road.quad(joint(i,radius),joint(i+1,radius),joint(i+1,outside),joint(i,outside),
      i%7?'#ae9370':'#ece4ce');
  }
}

/** @param {typeof courts[number]} court */
function sports({x,z,tennis}) {
  const width=tennis?8.6:9.2,depth=tennis?15:14.6,w=tennis?5.49:7.48,d=tennis?11.88:12.94;
  /** @param {number} a @param {number} b @param {number} lift */
  const pt=(a,b,lift)=>[x+a,elevation(x+a,z+b)+lift,z+b];
  /** @param {number} a @param {number} b @param {number} u @param {number} v
   * @param {number} h @param {string} color */
  function rect(a,b,u,v,h,color) {
    const cols=Math.ceil(Math.abs(u-a)/2.9),rows=Math.ceil(Math.abs(v-b)/2.9);
    for(let j=0;j<cols;j++) for(let k=0;k<rows;k++) {
      const l=a+(u-a)*j/cols,r=a+(u-a)*(j+1)/cols,t=b+(v-b)*k/rows,s=b+(v-b)*(k+1)/rows;
      road.quad(pt(l,t,h),pt(l,s,h),pt(r,s,h),pt(r,t,h),color);
    }
  }
  rect(-width,-depth,width,depth,.051,tennis?'#658f76':'#ab6051');
  rect(-w,-d,w,d,.074,tennis?'#437b91':'#65968f');
  rect(-w,-.047,w,.047,.1,white);
  for(const side of [-1,1]) {
    rect(-w,d*side-.05,w,d*side+.05,.1,white);
    rect(w*side-.05,-d,w*side+.05,d,.1,white);
    if(tennis) {
      rect(side*4.12-.045,-d,side*4.12+.045,d,.1,white);
      rect(-4.12,side*6.4-.045,4.12,side*6.4+.045,.1,white);
      rect(-.045,0,.045,side*6.4,.1,white);
      const a=pt(6.2*side,0,1.15),b=pt(0,0,.97);
      scenery.tube(pt(side*6.2,0,0),a,.067,.067,metal,5);
      scenery.tube(a,b,.034,.034,white,4,false);
      for(let i=1;i<=6;i++) scenery.tube(pt(6.2*side,0,1.15-i*.142),pt(0,0,.97-i*.135),.012,.012,metal,3,false);
    } else {
      rect(-2.46,d*side,2.46,side*(d-5.54),.089,'#c47d54');
      rect(-2.46,side*(d-5.54)-.05,2.46,side*(d-5.54)+.05,.112,white);
      for(const u of [-2.46,2.46]) rect(u-.05,d*side,u+.05,side*(d-5.54),.112,white);
      const y=elevation(x,z+side*13.6);
      scenery.box([x,y+1.76,z+side*13.6],[.22,3.7,.22],teal);
      scenery.box([x,y+3.49,z+side*12.82],[.21,.185,1.69],teal);
      scenery.box([x,y+3.55,z+side*12.02],[1.8,1.14,.104],white);
      scenery.box([x,y+3.42,z+side*11.95],[.62,.48,.05],teal);
      scenery.box([x,y+3.42,z+side*11.91],[.5,.36,.05],limestone);
      for(let i=0;i<12;i++) {
        /** @param {number} t */
        const hoop=t=>[x+.26*Math.cos(t*TAU/12),y+3.13,z+side*11.61+.26*Math.sin(t*TAU/12)];
        scenery.tube(hoop(i),hoop(i+1),.03,.03,'#eb633b',4,false);
      }
    }
  }
  if(!tennis) for(const v of [0,7.4,-7.4]) for(let i=0;i<22;i++) {
    /** @param {number} j @param {number} r */
    const ring=(j,r)=>pt(r*Math.cos(j*TAU/22),v+r*Math.sin(j*TAU/22),.121);
    road.quad(ring(i,1.75),ring(i+1,1.75),ring(i+1,1.85),ring(i,1.85),white);
  }
}

/** @param {Sites} sites */
function shore(sites) {
  const bank=survey.lakes.find(r=>inOutline(-517,-551,r));
  if(!bank) throw Error('Missing Lixiang shoreline');
  const {x,z}=lakeside;
  emitParkPavilion({x,z,y:elevation(x,z)},{scenery});
  const y=elevation(-561,-556.4);
  scenery.box([-560.87,y+.63,-556.43],[.19,1.59,.18],'#82684f');
  scenery.box([-561,y+1.8,-556.4],[2.93,1.01,.16],teal,-1.36);
  plate(namedSign('荔香湖','LIXIANG LAKE',teal,'#fff6d1'),[-561.095,y+1.8,-556.378],2.81,.93,-1.36);
  for(let i=0;i<bank.length;i++) {
    const [a,b]=bank[i],[u,v]=bank[(i+1)%bank.length],length=Math.hypot(u-a,v-b);
    const dx=(u-a)/length,dz=(v-b)/length,y=elevation(a,b);
    /** @param {number} t @param {number} d @param {number} h */
    const p=(t,d,h)=>[a+t*dx-d*dz,y+h,b+t*dz+d*dx];
    const stone=i%3?'#b2aa93':'#cabfa6';
    scenery.quad(p(0,0,.02),p(length,0,.02),p(length,0,.29),p(0,0,.29),stone,[-dz,0,dx]);
    scenery.quad(p(0,0,.29),p(length,0,.29),p(length,-.46,.29),p(0,-.46,.29),limestone);
    scenery.quad(p(0,-.46,.29),p(length,-.46,.29),p(length,-.46,0),p(0,-.46,0),stone,[dz,0,-dx]);
    if(i%3===0) emitLakeGarden({angle:0,index:i,bank:(angle,d)=>p(length*.55+angle*16,d+1.35,waterLift)},{scenery});
    for(let k=1;k<length;k+=1.91) {
      const [mx,,mz]=p(k,.65,0);
      if(i>17&&i<22) continue;
      emitSedgeBank({x:mx,y:y+waterLift,z:mz,yaw:Math.atan2(dz,dx),size:1.24},{foliage});
    }
  }
  for(const [a,b] of [[-542,-559],[-537,-580],[-505,-581],[-486,-551],[-512,-520],[-537,-528],[-556,-555]])
    sites.tree(a,b,10.6,'willow');
}

/** @param {Layout} layout @param {Sites} sites */
function loop(layout,sites) {
  const line=layout.lines.find(l=>l.id===parkLoop);
  if(!line) throw Error('Missing Lixiang circuit');
  const {path,half}=line;
  /** @type {[number,number,string][]} */
  const strips=[[-half+.08,-half+1.37,'#b36652'],[-half+1.37,-half+1.47,white],[half-.18,half-.068,white]];
  for(let d=0;d<path.length;d+=2.7) {
    const a=courseFrame(path,d,true),b=courseFrame(path,Math.min(d+2.7,path.length),true);
    /** @param {typeof a} f @param {number} u */
    function p(f,u) {
      const [x,,z]=offsetVertex(f,u,0);
      return [x,elevation(x,z)+ROAD_Y+.034,z];
    }
    if(layout.junctionAt(a.p[0],a.p[2],path,1.5)) continue;
    for(const [u,v,color] of strips) {
      road.quad(p(a,u),p(a,v),p(b,v),p(b,u),color);
    }
  }
  for(let j=0,d=11;d<path.length-5;j++,d+=31) {
    const f=courseFrame(path,d),side=j%2?-1:1;
    const [x,,z]=offsetVertex(f,(half+1.78)*side,0);
    if(!sites.claim(x,z,1.32,.74)) continue;
    const yaw=Math.atan2(-f.side[0]*side,-f.side[2]*side),y=elevation(x,z);
    scenery.tube([x,y-.12,z],[x,y+3.66,z],.093,.064,metal,5,false);
    scenery.tube([x,y+3.66,z],[x,y+4.07,z],.153,.327,'#ffe7ad',7,false);
    scenery.tube([x,y+4.07,z],[x,y+4.23,z],.39,.17,teal,7);
    addLampSite([x,y+3.8,z]);
    if(j%8===0) {
      scenery.box([x,y+2.08,z],[2.15,.85,.131],teal,yaw);
      plate(namedSign('荔香公园','LIXIANG PARK',teal,'#fff0ce'),[x+.08*Math.sin(yaw),y+2.08,z+.08*Math.cos(yaw)],2.1,.76,yaw);
    }
    if(j%3===0) {
      const [u,,v]=offsetVertex(courseFrame(path,d+5.2),(half+2.1)*side,0);
      if(sites.claim(u,v,1.42,1.3)) emitParkBench({x:u,z:v,yaw},{scenery,groundAt:elevation});
    }
  }
  for(let j=0,d=5;d<path.length;j++,d+=11.4) {
    const f=courseFrame(path,d);
    for(const side of [-1,1]) {
      const [x,,z]=offsetVertex(f,(half+4.71+Math.sin(j))*side,0);
      if(side===1&&d<92 || d>720&&d<802&&side<0) continue;
      sites.tree(x,z,11+Math.sin(j*1.66)*1.8,j%7===0?'banyan':j%11===1?'flame':j%2?'camphor':undefined);
    }
  }
}

/** @param {Layout} layout @param {Sites} sites */
export function emitLixiang(layout,sites) {
  fountain();
  for(const court of courts) sports(court);
  shore(sites);
  loop(layout,sites);
  const rand=randomSource(232097044);
  // Keep the west lawn open. Old lychees cluster above the lawn and the
  // east walk, with palms around the small garden south of the lake.
  for(const [a,b,w,h] of [[-782,-650,55,69],[-657,-592,64,62],[-548,-419,47,73],[-482,-345,38,72],
    [-578,-687,54,55],[-673,-717,34,47],[-671,-781,44,37],[-851,-529,26,86],[-730,-338,62,22],
    [-643,-346,52,36],[-596,-481,37,45],[-494,-628,36,61],[-842,-365,24,55],[-791,-803,17,42]]) {
    for(let j=0;j<40;j++) {
      const r=Math.sqrt(rand()),t=rand()*TAU,x=a+w*r*Math.cos(t),z=b+h*r*Math.sin(t);
      if(submergedNear(x,z)) continue;
      sites.tree(x,z,9.4+rand()*4.1,j===0?'lychee':j%6===0?'banyan':undefined);
    }
  }
  for(let j=0;j<19;j++) {
    const t=TAU*j/19,x=-533+22*Math.cos(t),z=-398+24*Math.sin(t);
    sites.tree(x,z,9.4+rand()*3.21,'palm');
  }
  for(const [a,b] of [[-734,-762],[-761,-783],[-713,-793],[-563,-571],[-556,-494],[-545,-383],[-797,-448]]) {
    for(let j=-2;j<=2;j++) {
      const x=a+j*2.42,z=b+.14*j*j;
      if(!layout.paved(x,z,1.84)&&!submergedNear(x,z))
        emitAzaleaBed({x,y:elevation(x,z),z,yaw:0,size:1.2,flowering:j%3!==0},{foliage});
    }
  }
}

/** Reserve the view through the willows from the main path.
 * @param {number} x @param {number} z */
function submergedNear(x,z) {
  return x>-566 && x<-480 && z>-586 && z<-509;
}
