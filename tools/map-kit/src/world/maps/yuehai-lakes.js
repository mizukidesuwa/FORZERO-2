// @ts-check
import { mix, randomSource, tint } from '../../core/math.js';
import { places, survey } from '../../data/yuehai.js';
import {
  emitLakeGarden, emitReedClump, emitSedgeBank, emitWoodlandFloor, faceNormal, localFrame,
} from '../assets/index.js';
import { addLampSite, foliage, inOutline, scenery } from '../geometry.js';
import { elevation, submerged, waterLift } from './yuehai-terrain.js';

/** @typedef {import('./yuehai-layout.js').Layout} Layout */
/** @typedef {ReturnType<typeof reach>} Reach */
/** @typedef {(depth:number,h:number)=>number[]} Section */
/** @typedef {[number,number,string][]} Profile */

/** The lower lake label is over its island. Test the outer ring alone.
 * @param {string} name */
function lake(name) {
  const label=places.find(([title])=>title===name);
  const ring=label && survey.lakes.find(r=>inOutline(label[1],label[2],r));
  if(!ring) throw new Error('Missing lake outline '+name);
  return ring;
}

// Survey rings run clockwise in east/south metres, with the island wound
// oppositely. In both cases local +Z points into the water. D is landward.
/** @param {number[]} a @param {number[]} b */
function reach([x,z],[bx,bz]) {
  const length=Math.hypot(bx-x,bz-z), yaw=-Math.atan2(bz-z,bx-x);
  const {p}=localFrame({x,z,y:elevation(x,z),yaw});
  /** @param {number} u @param {number} d @param {number} h */
  const at=(u,d,h)=>p(u,h,-d);
  return {at,yaw,length};
}

/** @param {Layout} layout @param {number[]} p @param {number} space */
function free(layout,[x,,z],space) {
  return !submerged(x,z) && !layout.paved(x,z,space) && !layout.buildingAt(x,z,space);
}

/** Each row specifies landward distance, height and the material up to
 * the next row. The waterline stays exactly on the survey chord.
 * @param {Section} a @param {Section} b @param {Profile} profile */
function sweep(a,b,profile,first=false,last=false) {
  for(let i=1;i<profile.length;i++) {
    const [d,h,color]=profile[i-1], [e,k]=profile[i];
    const p=a(d,h),q=b(d,h),r=b(e,k);
    scenery.quad(p,q,r,a(e,k),color,faceNormal(p,q,r));
    if(e<=d) continue;
    if(first) {
      const m=a(e,-.06),n=a(d,-.06);
      scenery.quad(p,a(e,k),m,n,'#afa590',faceNormal(p,m,n));
    }
    if(last) {
      const m=b(d,-.06),n=b(e,-.06);
      scenery.quad(r,q,m,n,'#afa590',faceNormal(r,m,n));
    }
  }
}

// Centre fitted to the circular part of the north-west shore. The palms
// stand in the grass behind the last stone seat, on the 9 m radius.
const palmX=-294.1,palmZ=123.9,palmSeatBack=5.92;
/** @param {number[]} p */
const onCircle=([x,z])=>Math.abs(Math.hypot(x-palmX,z-palmZ)-16.64)<.18;

/** @param {Reach} edge */
function palmRows({at,length}) {
  /** @param {number} u @returns {Section} */
  function section(u) {
    const [x,y,z]=at(u,0,0), r=Math.hypot(x-palmX,z-palmZ);
    return (d,h)=>[x+(palmX-x)*d/r,y+h,z+(palmZ-z)*d/r];
  }
  const count=Math.ceil(length/1.6);
  return Array.from({length:count+1},(_,i)=>section(i*length/count));
}

/** @param {Section[]} rows @param {boolean} first @param {boolean} last */
function palmSteps(rows,first,last) {
  for(let i=0;i<rows.length-1;i++) {
    const stone=i%2?'#dfd7c5':'#e4dccb';
    sweep(rows[i],rows[i+1],[
      [0,-.05,'#877e68'],[0,.14,stone],[1.64,.14,'#b9aa93'],
      [1.64,.29,stone],[2.07,.29,'#819450'],[2.85,.29,'#a79c88'],
      [2.85,.44,stone],[3.24,.44,'#869d53'],[4.08,.44,'#b0a48e'],
      [4.08,.59,stone],[5.4,.59,'#b2a791'],[5.4,.91,'#ebe3d1'],
      [palmSeatBack,.91,'#948e79'],[palmSeatBack,.36,'#92aa62'],[7.12,-.03,''],
    ],first && i===0,last && i===rows.length-2);
  }
}

/** @param {Reach} edge @param {number} u @param {number} d @param {number} w @param {boolean} timber */
function seat({at,yaw},u,d,w,timber) {
  if(w<3) {
    scenery.box(at(u,d,.014),[w+.62,.085,1.07],'#b0a58d',yaw);
    for(const side of [-1,1]) scenery.box(at(u+side*.69,d,.16),[.25,.225,.45],'#776e5f',yaw);
  } else scenery.box(at(u,d,.10),[w-.22,.24,.39],'#7d7768',yaw);
  scenery.box(at(u,d,.354),[w,.25,.54],'#d9cfb9',yaw);
  scenery.box(at(u,d,.226),[w-.11,.058,.47],'#968670',yaw);
  if(timber) for(const off of [-.16,0,.16]) {
    scenery.box(at(u,d+off,.499),[w*.79,.052,.142],off?'#986349':'#ab7248',yaw);
  }
}

/** @param {number[]} base @param {number} yaw @param {boolean} twin */
function lantern([x,y,z],yaw,twin) {
  const {p}=localFrame({x,y,z,yaw});
  scenery.tube(p(0,-.09,0),p(0,.28,0),.155,.11,'#65706b',6,false);
  if(!twin) {
    scenery.box(p(0,1.56,0),[.108,3.12,.108],'#374845',yaw);
    scenery.box(p(0,3.08,.22),[.14,.10,.55],'#42504c',yaw);
    scenery.box(p(0,3.01,.3),[.117,.044,.35],'#ffedbd',yaw);
    addLampSite(p(0,2.98,.3));
    return;
  }
  const white='#eeecdc';
  scenery.tube(p(0,.18,0),p(0,5.56,0),.097,.05,white,7);
  scenery.tube(p(0,.26,0),p(0,.39,0),.127,.101,'#b7986b',6,false);
  scenery.tube(p(-1.36,5.25,0),p(1.36,5.25,0),.055,.055,white,6);
  scenery.tube(p(0,5.5,0),p(0,5.72,0),.086,.045,'#d2c6a5',5);
  for(const side of [-1,1]) {
    const u=side*1.27;
    scenery.tube(p(u,5.25,0),p(u,4.98,0),.034,.034,white,5,false);
    scenery.tube(p(u,5.04,0),p(u,4.88,0),.075,.205,white,7,false);
    scenery.ellipsoid(p(u,4.79,0),[.157,.205,.157],'#fff1ca',7,4);
    addLampSite(p(u,4.66,0));
  }
}

/** Low, broad dishes with a recessed foot and a clipped mound of leaves.
 * @param {number[]} center */
function bowl([x,y,z]) {
  const p=(/** @type {number} */ h)=>[x,y+h,z];
  scenery.tube(p(-.03),p(.09),.47,.49,'#847969',10,false);
  scenery.tube(p(.07),p(.32),.44,.8,'#dad1be',12,false);
  scenery.tube(p(.32),p(.41),.8,.83,'#f1e7d2',12);
  foliage.ellipsoid(p(.43),[.86,.31,.86],'#658439',9,4);
  for(let i=0;i<6;i++) {
    const a=i*Math.PI/3;
    foliage.ellipsoid([x+.48*Math.cos(a),y+.54,z+.48*Math.sin(a)],
      [.4,.28+.04*(i%3),.36],i%3?'#819944':'#9bad55',6,3);
  }
}

const firstStep=5,lastStep=21,stepBack=1.28,slabJoint=.056;
/** @param {Reach} edge */
function landingRows({at,length}) {
  /** @param {number} u */
  const back=u=>4.85+.053*u+.29*Math.cos(.48*u)+1.92*Math.max(0,1-Math.abs(u-5)/4);
  /** @param {number} u @returns {Section} */
  const row=u=>(d,h)=>at(u,back(u)+d,h);
  return Array.from({length:30},(_,i)=>{
    const u=i*length/30, v=(i+1)*length/30;
    return {u,v,left:row(u),right:row(v),joint:row(u+slabJoint),steps:i>=firstStep && i<=lastStep};
  });
}

/** A paved landing links the long straight embankment to the library fork.
 * The surveyed path passes through the open middle at a slight angle.
 * @param {Reach} edge @param {ReturnType<typeof landingRows>} rows */
function landing(edge,rows) {
  const {at}=edge;
  for(const [i,{u,v,left,right,joint,steps}] of rows.entries()) {
    const a=at(u,0,.079), b=at(v,0,.079);
    const c=right(0,.079),d=left(0,.079),e=joint(0,.079),f=at(u+slabJoint,0,.079);
    scenery.quad(a,f,e,d,i%2?'#808c55':'#978c76');
    scenery.quad(f,b,c,e,i%2?'#b8bab2':'#c2c2b8');
    scenery.quad(at(u,0,-.04),at(v,0,-.04),b,a,'#776f59',[Math.sin(edge.yaw),0,Math.cos(edge.yaw)]);
    if(i===0) scenery.quad(a,d,left(0,-.03),at(u,0,-.03),'#958d7b',faceNormal(a,d,at(u,0,-.03)));
    if(i===rows.length-1) scenery.quad(c,b,at(v,0,-.03),right(0,-.03),'#958d7b',faceNormal(c,b,at(v,0,-.03)));
    if(steps) {
      sweep(left,right,[
        [0,.075,'#ac9d88'],[0,.21,'#ede1cb'],[.37,.21,'#b6a58e'],
        [.37,.34,'#e8deca'],[.64,.34,'#8fa55c'],[.9,.34,'#b3a48c'],
        [.9,.47,'#eae2d2'],[stepBack,.47,'#94a962'],[1.58,-.025,''],
      ],i===firstStep,i===lastStep);
    } else scenery.quad(d,c,right(0,-.03),left(0,-.03),'#958d7b',faceNormal(d,c,right(0,-.03)));
  }
  for(let j=0;j<10;j++) seat(edge,2.12+4.28*j,.345,3.89,j%3!==1);
  for(const [u,d] of [[5,5.62],[29.9,1.38],[35.7,1.36]]) bowl(at(u,d,.079));
  for(const [u,d] of [[1.65,4.94],[38.5,2.2]]) lantern(at(u,d,.079),edge.yaw,true);
  for(const [u,d] of [[1.4,6.64],[3,7.48],[33,7.25],[34.5,7.25],[40,7.58]]) {
    const [x,y,z]=at(u,d,0);
    emitWoodlandFloor({x,y,z,size:1.05,yaw:edge.yaw},{foliage});
    flowers(at(u-.51,d-.25,0),edge.yaw,1.23);
    flowers(at(u+.53,d-.19,0),edge.yaw-.53,.92);
  }
}

// Build the footprints from the same sections used to draw the landings.
// Keep the turf behind the top stair and the palm bed outside the paving.
const upperLake=lake('文山湖');
/** @param {number[][]} points */
function footprint(points) {
  const xs=points.map(p=>p[0]),zs=points.map(p=>p[2]);
  const x0=Math.min(...xs),x1=Math.max(...xs),z0=Math.min(...zs),z1=Math.max(...zs);
  const ring=points.map(([x,,z])=>[x,z]);
  /** @param {number} x @param {number} z */
  return (x,z)=>x>=x0 && x<=x1 && z>=z0 && z<=z1 && inOutline(x,z,ring);
}

const terraces=upperLake.map((a,i,ring)=>{
  const b=ring[(i+1)%ring.length];
  if(onCircle(a) && onCircle(b)) {
    const rows=palmRows(reach(a,b));
    const first=!onCircle(ring[(i+ring.length-1)%ring.length]),last=!onCircle(ring[(i+2)%ring.length]);
    return {
      draw:()=>palmSteps(rows,first,last),
      contains:footprint([...rows.map(s=>s(0,0)),...rows.map(s=>s(palmSeatBack,0)).reverse()]),
    };
  }
  if(Math.hypot((a[0]+b[0])/2+123.2,(a[1]+b[1])/2-122.4)<1) {
    const edge=reach(a,b),rows=landingRows(edge);
    const back=rows.flatMap(({left,right,joint,steps})=>steps?
      [left(stepBack,0),right(stepBack,0)]:[left(0,0),joint(0,0),right(0,0)]);
    return {
      draw:()=>landing(edge,rows),
      contains:footprint([edge.at(0,0,0),edge.at(edge.length,0,0),...back.reverse()]),
    };
  }
  return null;
});
const paving=terraces.flatMap(t=>t?[t.contains]:[]);

/** Test the stone landings and stair treads in map metres before or after scene creation.
 * @param {number} x @param {number} z @returns {boolean} */
export function onLakePaving(x,z) {
  for(const contains of paving) if(contains(x,z)) return true;
  return false;
}

/** Fans of lance-shaped leaves and short spikes of orange-red blooms.
 * @param {number[]} base @param {number} yaw @param {number} size */
function flowers([x,y,z],yaw,size) {
  const {p}=localFrame({x,y,z,yaw,scale:size});
  const foot=p(0,-.03,0);
  for(let i=0;i<9;i++) {
    const a=i*2.4,u=Math.cos(a),v=Math.sin(a),h=.29+.08*(i%4);
    const front=p(.28*u-.12*v,h,.28*v+.12*u);
    const back=p(.28*u+.12*v,h-.08,.28*v-.12*u);
    foliage.triangle(foot,front,back,'#3b673e',[u*.6,.8,v*.6]);
    foliage.triangle(back,front,p(.53*u,h*1.3,.53*v),i%2?'#739749':'#4f8244',[u*.6,.8,v*.6]);
  }
  for(let i=0;i<3;i++) {
    const u=.25*(i-1),v=Math.cos(4*i)*.14,h=.73+.23*(i%2);
    const tip=p(u,h,v);
    foliage.triangle(foot,p(u-.035,h,v),p(u+.035,h,v),'#55753c');
    for(const side of [-1,1]) {
      const fold=p(u+.065*side,h+.085,v-.055*side);
      foliage.triangle(tip,fold,p(u+.097*side,h+.21,v+.09*side),'#d34e32');
      foliage.triangle(tip,fold,p(u-.019*side,h+.235,v+.025*side),'#f68739');
    }
  }
}

/** A few sections of handrail on the exposed lower promenade.
 * @param {Reach} edge @param {number} u */
function railing({at,yaw},u) {
  for(let i=0;i<=6;i++) {
    const s=u+i*2;
    scenery.box(at(s,.51,.51),[.08,1.08,.08],'#394e4b',yaw);
    scenery.box(at(s,.51,.145),[.2,.29,.2],'#7d8178',yaw);
  }
  for(const h of [.38,.68]) scenery.box(at(u+6,.51,h),[12,.039,.045],'#53685f',yaw);
  scenery.box(at(u+6,.51,1.04),[12.16,.079,.108],'#906346',yaw);
}

/** Asymmetrical granite with a slanted crown and a darker wet base.
 * @param {number[]} base @param {number} size @param {()=>number} rand */
function stone([x,y,z],size,rand) {
  const color=['#a6917a','#aa9e84','#978d7c','#b3a995'][Math.floor(rand()*4)];
  const angle=rand()*6.28,h=size*(.43+.44*rand());
  const crown=[x+.11*size,y+h,z-.16*size], skirt=[], rim=[];
  for(let i=0;i<5;i++) {
    const a=angle+i*Math.PI*.4, r=size*(.79+.24*rand());
    const dx=Math.cos(a)*r,dz=Math.sin(a)*r*.78;
    skirt.push([x+dx,y-.11,z+dz]);
    rim.push([x+dx*.75,y+h*(.5+.34*rand()),z+dz*.72]);
  }
  for(let i=0;i<5;i++) {
    const j=(i+1)%5, a=skirt[i], b=rim[i], c=rim[j];
    scenery.quad(a,b,c,skirt[j],tint(color,.8),faceNormal(a,b,c));
    scenery.triangle(b,crown,c,color,faceNormal(b,crown,c));
  }
}

/** Compact stands at the inlets, leaving the long sight lines open.
 * @param {Layout} layout @param {Reach} edge @param {number} u
 * @param {number} strength @param {()=>number} rand */
function wetland(layout,{at,yaw},u,strength,rand) {
  const [x,y,z]=at(u,-.34-rand()*.75,waterLift-.017);
  if(!submerged(x,z) || layout.paved(x,z,1.02)) return;
  const size=(.52+.52*strength)*(.74+rand()*.45);
  for(const end of [-1,1]) {
    if(layout.paved(x+end*size*1.9*Math.cos(yaw),z-end*size*1.9*Math.sin(yaw),size*.6)) return;
  }
  if(rand()<.17) flowers([x,y,z],yaw,size*1.2);
  else emitSedgeBank({x,y,z,yaw:-yaw,size},{foliage});
  if(rand()<.082) emitReedClump({x,y,z,yaw},{foliage});
  if(rand()<.29) {
    const root=at(u,.85+rand()*.52,0);
    if(free(layout,root,size+.22)) emitWoodlandFloor({
      x:root[0],y:root[1],z:root[2],size,yaw,
    },{foliage});
  }
  if(rand()<.21) {
    const offset=1.2+rand()*1.4;
    if(![u-1.65,u,u+1.65].every(s=>{
      const [a,,b]=at(s,-offset-2,0);
      return submerged(a,b) && !layout.paved(a,b,.45);
    })) return;
    emitLakeGarden({
      angle:0,index:Math.floor(rand()*24),
      bank:(a,d)=>at(u+a*16,-offset-d,waterLift),
    },{scenery});
  }
}

/** @param {Layout} layout @param {number[][]} ring @param {number[][]} beds
 * @param {'upper'|'lower'|'island'|'pool'} kind @param {()=>number} rand */
function banks(layout,ring,beds,kind,rand) {
  const upper=kind==='upper', lower=kind==='lower', island=kind==='island';
  const edges=ring.map((a,i)=>reach(a,ring[(i+1)%ring.length]));
  for(const [i,edge] of edges.entries()) {
    const {at,length,yaw}=edge;
    const terrace=upper && terraces[i];
    if(terrace) {
      terrace.draw();
      continue;
    }
    const promenade=lower && length>140;
    if(promenade) for(const u of [9,81]) railing(edge,u);
    // A miter at each corner keeps adjacent stones joined, including the
    // narrow strip of ground between the two pools and the open lake.
    /** @param {number} u @param {number} other */
    function joint(u,other) {
      const [x,,z]=at(u,0,0);
      const cover=Math.max(0,...beds.map(([a,b,r])=>1-Math.hypot(x-a,z-b)/r));
      const rough=island?1:promenade?0:Math.min(1,cover*3);
      const close=layout.paved(x,z,.89);
      const turn=edges[(i+other+edges.length)%edges.length].yaw-yaw;
      const shift=Math.max(-1,Math.min(1,-Math.tan(turn/2)));
      /** @type {Section} */
      const section=(d,h)=>{
        const w=d*(close?.33:1+rough*(h<0?2.3:.6)+cover*.51);
        return at(u+shift*w,w,h>0 && close?waterLift+.018:h);
      };
      return {section,cover};
    }
    const count=Math.ceil(length/1.85);
    let start=joint(0,-1);
    for(let j=1;j<=count;j++) {
      const endU=length*j/count,u=length*(j-.5)/count;
      const end=joint(endU,j===count?1:0);
      const cover=mix(start.cover,end.cover,.5);
      const natural=island || (cover>.1 && !promenade);
      const cap=natural?'#a49070':j%5===1?'#b6ad99':'#c3bba6';
      sweep(start.section,end.section,[
        [0,-.045,'#716b59'],[0,.125,cap],[.27,.125,natural?'#8c9c5b':'#8d826b'],[.27,-.03,''],
      ]);
      start=end;
      if(cover>.06 && rand()<.46+.5*cover) wetland(layout,edge,u,cover,rand);
      if((island || cover>.04) && rand()<.22+.63*cover) {
        const size=.26+rand()*(.53+.32*cover);
        const cluster=size>.82?3:2;
        for(let k=0;k<cluster;k++) {
          const r=k?size*(.18+rand()*.46):size;
          const base=at(u+(k===1?1:k===2?-1:0)*size,-rand()*.66,.043);
          if(!layout.paved(base[0],base[2],r)) stone(base,r,rand);
        }
      }
    }
    if((upper||lower) && length>14) {
      for(let u=length*.28;u<length-2;u+=27) {
        const d=promenade?1.3:.92;
        if(promenade && (u>7&&u<23 || u>79&&u<95)) continue;
        const site=at(u,d,0);
        if(free(layout,site,.52)) {
          lantern(site,yaw,(i+Math.floor(u/27))%3===0);
          const foot=at(u-1.23,d+.05,0);
          if(u>2.5 && free(layout,foot,1.04)) {
            emitWoodlandFloor({x:foot[0],y:foot[1],z:foot[2],size:.8,yaw},{foliage});
            if(i%3) flowers(at(u-1.65,d,0),yaw,.76);
          }
        }
        if([u+1.8,u+3,u+4.2].every(s=>s<length-.6 && free(layout,at(s,d,0),.63))) {
          seat(edge,u+3,d,2.05,true);
        }
      }
    }
  }
}

/** Draw the two lakes, the small pools at the library fork and the island
 * banks. The existing terrain owns water surfaces and the fall-in query.
 * @param {Layout} layout */
export function emitWenshan(layout) {
  const upper=upperLake,lower=lake('下文山湖');
  const rand=randomSource(61723);
  banks(layout,upper,[
    [-333,163,13],[-307,142,7],[-265,106,9],[-223,88,12],[-178,79,9],
    [-132,75,10],[-108,89,9],[-177,158,8],[-223,178,10],[-181,179,10],
    [-151,166,12],[-224,204,7],[-242,212,6],[-266,213,11],[-296,210,8],[-316,206,9],
  ],'upper',rand);
  const [east,south]=upper.reduce((a,b)=>a[0]>b[0]?a:b);
  for(const ring of survey.lakes) {
    if(ring!==upper && ring.some(([x,z])=>Math.hypot(x-east,z-south)<12)) {
      banks(layout,ring,[[-81,83,11],[-110,74,7],[-96,103,6]],'pool',rand);
    }
  }
  banks(layout,lower,[
    [-374,223,17],[-386,268,14],[-428,299,9],[-447,316,6],[-470,335,11],
    [-501,362,10],[-528,364,21],[-516,301,14],
    [-458,225,12],[-427,197,14],[-406,216,14],
  ],'lower',rand);
  for(const ring of survey.islands) {
    if(inOutline(ring[0][0],ring[0][1],lower)) {
      banks(layout,ring,[[-451,265,14],[-467,314,13],[-437,291,13],[-401,251,15]],'island',rand);
    }
  }
  // The two ornamental pools across the road from the library sit on their
  // own terrace. Keep low planting so both wings read from the north walk.
  for(const ring of survey.lakes) {
    if(ring.some(([x,z])=>x>-80 && x< -20 && z>=-46 && z<20))
      banks(layout,ring,[[-23,1,5],[-30,18,7],[-47,8,5],[-62,11,6],[-40,-14,6],
        [-51,-11,5],[-64,-16,8],[-56,-36,5]],'pool',rand);
  }
}
