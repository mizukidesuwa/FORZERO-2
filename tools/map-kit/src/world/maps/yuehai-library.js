// @ts-check
import { frontageMaterial } from '../../data/map-assets.js';
import { emitAzaleaBed, emitFrontageCourse, emitGatePalm, faceNormal, localFrame, localModel } from '../assets/index.js';
import { addLampSite, foliage, masonry, namedSign, plate, scenery, treeSites } from '../geometry.js';
import { elevation } from './yuehai-terrain.js';

/** @typedef {import('./yuehai-layout.js').Layout} Layout */
/** @typedef {ReturnType<typeof localModel>} Frame */
/** @typedef {Layout['lots'][number]} Lot */

// The axis runs between the two paths to the circular recesses in the
// surveyed north wall. +u is east along the elevation, +v into the lobby.
const axis = { x:-6.05, z:51.55, yaw:.181 };
const c=Math.cos(axis.yaw), s=Math.sin(axis.yaw);
/** Keep the whole entrance apron on the paved surface between the surveyed walks.
 * @param {number} x @param {number} z */
export function onLibraryPaving(x,z) {
  const u=(x-axis.x)*c-(z-axis.z)*s,v=(x-axis.x)*s+(z-axis.z)*c;
  return v>=-23.44 && v<=-1.44 && Math.abs(u)<=(v< -16.44?8.6:5.38);
}
const white='#eae9de', pearl='#c9d4d1', shadow='#627479', iron='#263c40', teak='#966348';

/** Local facade with positive depth towards the street. The ground storey
 * follows the outline, the upper screens span between structural corners.
 * @param {number[]} start @param {number[]} end */
function wall(start,end) {
  const [x,y,z]=start, dx=end[0]-x, dz=end[2]-z;
  const yaw=Math.atan2(-dz,dx), width=Math.hypot(dx,dz);
  const {p,box,direction}=localModel({x,y,z,yaw},{scenery:masonry});
  const face={point:p,normal:direction(0,0,1)};
  /** @param {number} bottom @param {number} top @param {number} bays @param {number} floors
   * @param {string} color @param {number} [family] */
  function windows(bottom,top,bays,floors,color,family=frontageMaterial.curtainWall) {
    emitFrontageCourse({face,left:0,right:width,base:bottom,top,bays,floors,color,family,offset:0},{masonry});
  }
  return {p,box,direction,width,windows,normal:face.normal};
}

/** The library alternates recessed clear bays and projecting blue-green
 * screens. Long fins run continuously behind the white floor bands.
 * @param {ReturnType<typeof wall>} face @param {number} bottom @param {number} top
 * @param {number} floors @param {number} bays @param {boolean} [louvres] */
function curtain({p,box,direction,width,windows,normal},bottom,top,floors,bays,louvres=true) {
  const pitch=width/bays, h=top-bottom, mid=bottom+h*.5;
  windows(bottom,top,bays*4,floors,'#1f5964');
  const right=direction(1,0,0), left=direction(-1,0,0);
  /** @param {number} a @param {number} d @param {number} b @param {number} f
   * @param {string} tint @param {number[]} n */
  function strip(a,d,b,f,tint,n) {
    masonry.quad(p(a,bottom,d),p(b,bottom,f),p(b,top,f),p(a,top,d),tint,n);
  }
  for(let i=0;i<bays;i++) {
    const x=(i+.5)*pitch, a=x-pitch*.248, b=x+pitch*.248;
    const hue=['#379e98','#307e81','#268f86','#3aa399','#328586'][(i+Math.floor(width))%5];
    // Deep jambs reveal the change of plane when riding along the facade.
    strip(a,0,a,.45,'#275665',left);
    strip(b,.45,b,0,'#244e5a',right);
    strip(a,.45,b,.45,hue,normal);
    // Broad shallow fins stay legible when the long wing is seen obliquely.
    if(louvres) for(let j=1;j<4;j++) {
      const u=a+(b-a)*j/4;
      strip(u-.04,.45,u-.04,.51,'#33777c',left);
      strip(u-.04,.51,u+.04,.51,'#529f9c',normal);
      strip(u+.04,.51,u+.04,.45,'#40868b',right);
    }
    for(const s of [-1,1]) {
      box([x+s*pitch*.27,mid,.24],[.15,h,.56],white);
      box([x+s*pitch*.459,mid,.115],[.10,h,.29],pearl);
    }
  }
  for(let i=0;i<=floors;i++) {
    const y=bottom+h*i/floors;
    const cap=i===floors, sill=i===0;
    box([width/2,y-.107,.10],[width,.22,.31],shadow);
    box([width/2,y,.26],[width+.015,cap||sill ? .34 : .19,.72],white);
    if(cap) box([width/2,y+.19,.25],[width+.07,.076,.81],pearl);
    if(!sill) box([width/2,y-.92,.048],[width,.062,.136],'#759296');
  }
}

/** The survey ring supplies every ground-level return, including both
 * notches at the entrance and the path up to the south reading rooms.
 * @param {Lot} lot @param {number} y @param {number} floor */
function plinth({block,low},y,floor) {
  const {points,faces,walls}=block;
  const cap=points.map(([x,z])=>[x,y+floor,z]);
  for(let i=0;i<faces.length;i+=3)
    masonry.triangle(cap[faces[i]],cap[faces[i+1]],cap[faces[i+2]],'#b7b7a8');
  for(const ring of walls) for(let i=0;i<ring.length;i++) {
    const [x,z]=ring[i], [u,v]=ring[(i+1)%ring.length];
    const {p,box,width,normal,windows}=wall([u,y,v],[x,y,z]);
    const base=low-y, sill=Math.min(floor-1.65,Math.max(elevation(x,z),elevation(u,v))-y+.28);
    /** @param {number} a @param {number} b @param {string} color */
    function panel(a,b,color) {
      masonry.quad(p(0,a,0),p(width,a,0),p(width,b,0),p(0,b,0),color,normal);
    }
    if(width<5 || i===0) {
      panel(base,floor,i===0?iron:pearl);
      continue;
    }
    panel(base,sill,'#7e8a86');
    const n=Math.max(1,Math.round(width/4.1));
    windows(sill,floor-.31,n*3,1,'#315961',frontageMaterial.shop);
    panel(floor-.31,floor,shadow);
    box([width/2,floor-.18,.16],[width,.24,.41],pearl);
    box([width/2,sill,.09],[width,.16,.23],'#acb6ad');
    for(let j=0;j<=n;j++)
      box([.17+(width-.34)*j/n,(base+floor)/2,.055],[.295,floor-base,.28],white);
  }
}

/** @param {Frame} frame @param {number} floor */
function readingRooms({p,box},floor) {
  // Room positions follow the floor plans linked in campus-plan/YUEHAI.md.
  // The western stack, eastern reading rooms and the lower southern annex
  // leave an open slot above the entrance with a single high crossing.
  /** @param {number} a @param {number} b @param {number} front @param {number} rear
   * @param {number} from @param {number} to @param {number} count */
  function wing(a,b,front,rear,from,to,count) {
    const x=(a+b)*.5, z=(front+rear)*.5, w=b-a, d=rear-front;
    const base=from*floor, top=to*floor, sides=Math.max(2,Math.round(d/4));
    curtain(wall(p(b,0,front),p(a,0,front)),base,top,to-from,count);
    curtain(wall(p(a,0,front),p(a,0,rear)),base,top,to-from,sides);
    curtain(wall(p(b,0,rear),p(b,0,front)),base,top,to-from,sides);
    curtain(wall(p(a,0,rear),p(b,0,rear)),base,top,to-from,count,d>12);
    box([x,base-.13,z],[w+.91,.30,d+.91],pearl);
    box([x,top-.08,z],[w-.12,.16,d-.12],'#a8b1ab');
    for(const s of [-1,1]) {
      box([x,top+.24,z+s*(d/2-.12)],[w,.48,.21],white);
      box([x+s*(w/2-.12),top+.24,z],[.21,.48,d-.47],white);
      for(const side of [-1,1])
        box([x+s*w/2,(top+base)/2,z+side*d/2],[.37,top-base,.37],white);
    }
  }
  wing(-33.95,-14.39,.18,29,1,5,5);
  wing(13.95,74.03,.32,29.55,1,5,15);
  wing(-17.08,56.56,35.84,53.82,1,2,18);

  // Two floors cantilever above the recessed east side of the lobby.
  const upper=floor*3, roof=floor*5;
  box([11.52,4*floor,14.94],[4.96,2*floor,28.98],white);
  curtain(wall(p(13.95,0,.32),p(8.94,0,.32)),upper,roof,2,1);
  box([11.46,upper-.105,14.92],[5.51,.21,29.68],pearl);
  box([11.46,roof+.05,14.92],[5.06,.19,29.18],'#b5bbae');
  curtain(wall(p(8.94,0,.48),p(8.94,0,29.43)),upper,roof,2,7,false);
  for(const v of [2.17,13.8,25.53])
    masonry.tube(p(11.33,floor,v),p(11.33,upper,v),.41,.41,white,14,false);
  // The south return projects above the terrace on circular columns.
  wing(6.55,54.4,29.91,37.43,3,5,12);
  for(const u of [9.1,23.35,37.6,51.86]) {
    masonry.tube(p(u,floor,33),p(u,upper,33),.56,.56,white,14,false);
    box([u,upper-.29,33],[1.65,.36,1.65],pearl);
  }
  // Open-air link across the upper reading room void, with slim balusters.
  const high=4*floor, x=-2.72;
  box([x,high-.25,21.86],[23.53,.5,3.36],white);
  box([x,high-.58,21.86],[23.43,.19,2.93],shadow);
  for(const z of [20.38,23.34]) {
    box([x,high+1.16,z],[23.35,.084,.09],iron);
    for(let j=-19;j<=19;j++) box([x+j*.60,high+.56,z],[.044,1.18,.044],iron);
  }
  // Low rail around the lobby roof, with a circular skylight over the hall.
  for(const v of [4.4,29.03]) {
    box([-.2,floor+1.09,v],[28.32,.066,.09],iron);
    box([-.2,floor+.35,v],[28.32,.054,.065],shadow);
    for(let j=-10;j<=10;j++) box([-.2+1.33*j,floor+.55,v],[.053,1.12,.065],iron);
  }
  masonry.tube(p(2,floor,15),p(2,floor+.68,15),4.21,4.21,white,32,false);
  masonry.tube(p(2,floor+.68,15),p(2,floor+1.29,15),4.21,2.23,'#518286',32);
  // The flat services cores sit back from the fascia.
  for(const u of [-24.3,23.1,62.3]) {
    box([u,roof+.46,17],[7.5,.92,6.8],'#c1c6bc');
    box([u,roof+.99,17],[7.92,.18,7.22],white);
    for(let j=-2;j<=2;j++) box([u,roof+.51+j*.126,13.55],[5.7,.07,.13],shadow);
  }
}

/** @param {Frame} frame @param {number} floor */
function entrance({p,box,ground},floor) {
  // Keep the stair noses behind the nearest cross-path. The first tread
  // sinks into the grade on its uphill end while the threshold stays level.
  for(let i=0;i<4;i++) {
    const v=-.975+i*.271, y=(i-3)*.16;
    box([0,y-.57,v],[10.35,1.14,.272],'#b9b4a7');
    box([0,y-.021,v-.022],[10.38,.051,.289],'#ddd8c9');
  }
  for(const s of [-1,1]) {
    const a=p(s*4.89,.38,-1.04), b=p(s*4.89,.94,-.025);
    masonry.tube(a,b,.04,.04,iron,7);
    masonry.tube(p(s*4.89,-.54,-1.04),a,.028,.028,iron,6,false);
    masonry.tube(p(s*4.89,-.03,-.025),b,.028,.028,iron,6,false);
  }
  // Paired glazed doors, brushed metal handles, transom and timber soffit.
  const doors=wall(p(5.1,0,-.049),p(-5.1,0,-.049));
  doors.windows(0,3.54,8,1,'#1f5055');
  for(let i=-4;i<=4;i++) box([i*1.275,1.84,-.092],[.082,3.68,.13],'#a2b4ae');
  for(const h of [.12,1.05,2.78,3.59]) box([0,h,-.12],[10.28,.082,.10],pearl);
  for(const u of [-2.55,0,2.55]) for(const side of [-1,1])
    box([u+side*.127,1.24,-.205],[.038,1.17,.089],'#c1a879');
  for(const side of [-1,1]) {
    box([side*5.02,1.98,-.186],[.39,4.19,.24],'#5a4235');
    for(let i=-1;i<=1;i++) box([side*5.02+i*.123,1.98,-.341],[.079,4.19,.11],teak);
  }
  box([4.08,1.89,-.234],[1.87,.64,.16],'#b5a07d');
  plate(namedSign('汇智楼','HUIZHI BUILDING','#774339','#fff4ce'),
    p(4.08,1.89,-.336),1.79,.56,axis.yaw+Math.PI);
  box([0,floor-.06,-1.02],[21.54,.47,8.87],white);
  box([0,floor-.345,-2.38],[13.85,.109,5.93],teak);
  for(let i=-12;i<=12;i++)
    box([i*.55,floor-.42,-2.57],[.083,.12,5.42],'#674c38');
  for(const v of [-.55,-2.67,-4.79]) box([0,floor-.536,v],[20.83,.24,.26],pearl);
  for(const s of [-1,1]) {
    for(const v of [-4.41,-.81]) {
      const u=s*9.44, y=ground(u,v,elevation);
      const [x,,z]=p(u,0,v);
      masonry.tube([x,y-.21,z],p(u,floor-.23,v),.405,.405,white,16,false);
      masonry.tube([x,y-.15,z],[x,y+.21,z],.447,.447,'#84908d',16);
    }
    const at=p(s*3.55,floor-.68,-3.77);
    masonry.box(at,[1.31,.083,.27],'#ffdfa0',axis.yaw);
    addLampSite(at);
  }
  box([0,floor-.08,-5.48],[10.62,2.08,.21],white);
  plate(namedSign('图书馆南馆','SHENZHEN UNIVERSITY LIBRARY    ·    SOUTH','#20535b','#fff7dc'),
    p(0,floor-.08,-5.617),10.35,1.93,axis.yaw+Math.PI);
}

/** Broad, folded foliage and upright red inflorescences by the terrace.
 * @param {Frame['p']} p @param {number} u @param {number} h @param {number} v
 * @param {number} size */
function flowers(p,u,h,v,size) {
  for(let i=0;i<6;i++) {
    const a=u+i*2.4, r=.42*size, du=r*Math.cos(a), dv=r*Math.sin(a);
    const base=p(u,h,v), tip=p(u+du,h+size*(.76+.15*(i%3)),v+dv);
    const l=p(u+du*.48+dv*.28,h+size*.52,v+dv*.48-du*.28);
    const b=p(u+du*.48-dv*.28,h+size*.52,v+dv*.48+du*.28);
    foliage.triangle(base,l,tip,'#396b3a',faceNormal(base,l,tip));
    foliage.triangle(base,tip,b,'#799e42',faceNormal(base,tip,b));
    if(i%2) continue;
    const top=p(u+du*.68,h+size*(1.36-.074*i),v+dv*.68);
    const root=p(u+du*.28,h+size*.53,v+dv*.28);
    const left=p(u+du*.43-.09*size,h+size*.94,v+dv*.43);
    const right=p(u+du*.61+.12*size,h+size*.88,v+dv*.61);
    foliage.triangle(root,left,top,'#ed352a',faceNormal(root,left,top));
    foliage.triangle(root,top,right,'#ff6141',faceNormal(root,top,right));
  }
}

/** @param {Frame} frame @param {number} y */
function forecourt({p,box,ground},y) {
  /** @param {number} u @param {number} v */
  const grade=(u,v)=>ground(u,v,elevation)-y;
  /** @param {number} u @param {number} v */
  const tile=(u,v)=>p(u,grade(u,v)+.022,v);
  // The existing transverse walks pass over the ends of the paving.
  const edges=[-5.38,-3.94,-2.49,-2.34,-1.17,0,1.17,2.34,2.49,3.94,5.38];
  const apron=[-8.6,-7,-6.1,...edges,6.1,7,8.6];
  for(let i=-1;i<21;i++) {
    const v=-22.44+i, row=i<6 ? apron : edges;
    for(let j=1;j<row.length;j++) {
      const u=row[j-1], w=row[j];
      const a=tile(u,v), b=tile(u,v+1), c=tile(w,v+1), d=tile(w,v);
      scenery.quad(a,b,c,d,w-u<.2?'#87958c':i%3?'#d3c7b3':'#c9bfaf',faceNormal(a,b,c));
    }
  }
  for(const side of [-1,1]) {
    for(const x of [side*3.98,side*10.38]) {
      const outer=Math.abs(x)>8;
      const h=grade(x,-9.87)+.45;
      box([x,h-.51,-9.87],[2.12,1.02,7.53],'#a9a798');
      box([x,h,-9.87],[2.28,.16,7.66],'#e7e0cb');
      box([x,h+.091,-9.87],[1.94,.057,7.33],'#544c37');
      for(let i=0;i<6;i++) {
        const [u,b,v]=p(x+.11*Math.sin(i*2.5),h+.13,-12.94+i*1.23);
        emitAzaleaBed({x:u,y:b,z:v,size:.54,yaw:-axis.yaw+.12*Math.cos(i),flowering:i%3!==1},{foliage});
        flowers(p,x+.52*Math.sin(i*3.34+x),h+.1,-13.04+i*1.23,.64+.16*Math.cos(i*3+x));
      }
      if(outer) {
        const u=x+side*.95;
        for(let j=0;j<10;j++) box([u,h+.45,-13.28+j*.76],[.045,.88,.045],iron);
        for(const d of [.26,.59,.89]) box([u,h+d,-9.86],[.043,.043,6.91],iron);
      }
    }
  }
  // Staggered groups leave a clear strip of lawn in front of the glazing.
  for(const [u,v,n] of [[-31,-4.38,5],[16,-4.5,6],[38,-7.35,7],[54,-8.13,4]]) {
    for(let j=0;j<n;j++) {
      const a=u+2.98*j, b=v-.42*Math.sin(j*1.1), h=grade(a,b);
      const [x,base,z]=p(a,h,b);
      emitAzaleaBed({x,y:base,z,size:.84+.17*Math.cos(a),yaw:-axis.yaw,flowering:j%3===1},{foliage});
      if(j%3!==2) flowers(p,a,h,b-.46,.94+.21*Math.sin(a));
    }
  }
  // Slender palms preserve the opening seen from Tianren Square.
  for(const [u,v,height] of [[-26,-15.8,11.8],[-19,-15.8,13.2],[-12,-15.8,12.7],
    [11,-15.8,13.6],[18,-15.8,11.5],[25,-15.8,13.1],[32,-15.8,12.4],[43,-8,11.3],[52,-8.4,12.6]]) {
    const h=grade(u,v)-.11, r=1.48+.11*Math.sin(u);
    const [x,base,z]=p(u,h,v);
    const {p:point}=localFrame({x,y:base,z,yaw:u,scale:r});
    emitGatePalm({point,u:0,v:0,height:height/r},{scenery,foliage});
    scenery.ellipsoid(point(.18,height/r-.23,-.15),[.31,.54,.31],'#547246',7,4);
    scenery.tube(p(u,h,v),p(u,h+.55,v),.29,.18,'#75694e',9,false);
    treeSites.push({x,z,r:2.2*r,color:1});
  }
}

/** Emit Huizhi Hall over its existing survey collision and path network.
 * @param {Layout} layout */
export function emitSouthLibrary(layout) {
  const lot=layout.lots.find(({block})=>block.id===237484981);
  if(!lot) throw new Error('Missing Huizhi Hall survey footprint');
  const y=elevation(axis.x,axis.z)+.61;
  const frame=localModel({...axis,y},{scenery:masonry});
  const floor=(lot.roof-y)/lot.block.levels;
  plinth(lot,y,floor);
  readingRooms(frame,floor);
  entrance(frame,floor);
  forecourt(frame,y);
}
