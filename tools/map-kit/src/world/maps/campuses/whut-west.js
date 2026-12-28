import { ROAD_Y, TAU, UP, lerpPoint, rgb } from '../../../core/math.js';
import { campusEdges, campusGeometry } from '../../../data/campus-survey.js';
import { localFrame, localModel } from '../../assets/local-model.js';
import { foliage, pavement, scenery, transitSites } from '../../geometry.js';
import { nightGlass } from '../../night-glass.js';

// Flat-topped sprays with a darker, scalloped underside. Share the two
// rings so even the smaller sprays can catch the light across the branch.
function blossoms([x,y,z],r,yaw,rose) {
  const {p,direction}=localFrame({x,y,z,yaw,scale:r});
  const sides=rose?8:6;
  const top=foliage.vertex(p(.14,.57,-.08),UP,rgb('#fff3e8'));
  const base=foliage.vertex(p(-.14,-.53,.06),[0,-1,0],rgb(rose?'#c98291':'#d69da1'));
  for(let j=0;j<sides;j++) {
    const a=j*TAU/sides, u=Math.cos(a), v=Math.sin(a), l=j%2?.93:1.04;
    foliage.vertex(p(u*l,.24+.08*v,.8*v*l),direction(.8*u,.6,.8*v),
      rgb(j%2?'#ffe0da':rose?'#fabecc':'#ffe8e3'));
    foliage.vertex(p(u*.88,-.22-.1*u,.74*v),direction(.8*u,-.6,.8*v),
      rgb(j%2?'#f3c4c9':rose?'#e098a5':'#ecafb4'));
    const a0=base+1+j*2, a1=base+1+((j+1)%sides)*2;
    foliage.indices.push(top,a1,a0, a0,a1,a0+1, a1,a1+1,a0+1, base,a0+1,a1+1);
  }
}

// Lower than the avenue's limewashed planes. The forks carry a long
// horizontal spray on one side and a short, rising leader on the other.
function cherry(site) {
  const {p,k}=localFrame(site);
  const fork=p(.14,1.55,0), leader=p(-.24,2.72,.15);
  function limb(a,b,r,tip) {
    scenery.tube(lerpPoint(a,b,-.045),lerpPoint(a,b,1.035),r*k,tip*k,'#65504a',r>.14?6:4,false);
  }
  limb(p(0,0,0),fork,.20,.145);
  limb(fork,leader,.15,.11);
  for(const [root,u,h,v,reach,turn] of [
    [fork,2.49,3.08,.56,1.42,-.28], [fork,.49,3.37,-2.18,1.28,1.35],
    [leader,-2.06,3.64,-.71,1.51,2.69], [leader,-.87,3.7,2.09,1.32,-1.84],
    [leader,.48,4.78,.32,1.68,.36],
  ]) {
    const elbow=p(u*.52,h-.65,v*.58), tip=p(u,h,v);
    const spur=p(u+.84*Math.sin(turn),h+.52,v+.84*Math.cos(turn));
    const spray=p(.7*u-.87*Math.sin(turn),h-.53,.7*v-.87*Math.cos(turn));
    limb(root,elbow,.107,.074);
    limb(elbow,tip,.078,.033);
    limb(elbow,spur,.054,.026);
    limb(elbow,spray,.049,.018);
    blossoms(tip,reach*k,site.yaw+turn,true);
    blossoms(spur,reach*k*.72,site.yaw+turn+.85,false);
    blossoms(spray,reach*k*.42,site.yaw+turn-.31,false);
  }
}

// A small enamel campus plan on the near end of the shelter. The large
// red oval marks the track next to the three parallel residence halls.
function campusPlan({p,direction,box}) {
  const frame='#223f4b', paper='#f6e9cc', n=direction(-1,0,0);
  // Tuck the case behind the timetable along the platform depth, flush
  // with its outboard edge so the two faces read separately on approach.
  const board=(v,y,d)=>p(-3.83-d,y,.36+v*.86);
  box([-3.75,.25,.36],[.37,.14,1.78],'#bfb7a7');
  box([-3.75,1.54,.36],[.16,2.48,1.69],frame);
  box([-3.75,2.78,.36],[.24,.085,1.8],'#cbab79');
  const rect=(u,h,w,b,d,color)=>{
    const pt=(s,t)=>board(u+s*w,h+t*b,d);
    scenery.quad(pt(0,0),pt(1,0),pt(1,1),pt(0,1),color,n);
  };
  rect(-.87,.43,1.74,1.98,.015,paper);
  rect(-.78,.52,1.56,1.8,.03,'#87ab87');
  rect(-.49,.52,.11,1.8,.045,paper);
  rect(-.78,1.38,1.56,.09,.055,paper);
  rect(.46,.52,.09,1.8,.045,paper);
  for(let j=0;j<3;j++)rect(-.26,1.58+.24*j,.57,.13,.045,'#bc674c');
  for(const [r,d,color] of [[.36,.045,'#bd5036'],[.238,.06,'#84a65f']]) {
    const point=a=>board(.04+r*.78*Math.cos(a),.95+r*Math.sin(a),d);
    for(let j=0;j<12;j++)scenery.triangle(board(.04,.95,d),point(j*TAU/12),point((j+1)*TAU/12),color,n);
  }
}

// Hand-painted lane curves sweeping towards a rising sun. The same print
// wraps the two stops and the existing rail outside the athletics field.
function trackPrint({p,direction},width,height,bottom,depth) {
  const n=direction(0,0,-1);
  const at=(u,v,layer=0)=>p(width*(.5-u),bottom+height*v,depth-.014*layer);
  scenery.quad(at(0,0),at(1,0),at(1,1),at(0,1),'#165861',n);
  const sun=a=>at(.68+.3*height/width*Math.cos(a),.57+.3*Math.sin(a),1);
  for(let j=0;j<14;j++)scenery.triangle(at(.68,.57,1),sun(j*TAU/14),sun((j+1)*TAU/14),'#ffbf57',n);
  // Subdivide only across the bend. The lane edges share vertices in plan.
  const edge=(u,v)=>at(u,.04+.5*u*u+v*(.81-.69*u),2);
  for(let i=0;i<8;i++) {
    const a=i/8,b=(i+1)/8;
    for(const [lo,hi,color] of [[0,.32,'#c55840'],[.32,.37,'#ffefd4'],[.37,.64,'#d96340'],
      [.64,.69,'#ffefd4'],[.69,1,'#ed8052']]) {
      scenery.quad(edge(a,lo),edge(b,lo),edge(b,hi),edge(a,hi),color,n);
    }
  }
}

function shelter(site) {
  const model=localModel(site,{scenery}), {p,box}=model;
  // The end return, timber slats and planting pocket all sit within
  // the existing eight metre platform, including the base of the tree.
  campusPlan(model);
  nightGlass(scenery,.23,()=>trackPrint(model,5.18,1.62,.77,.79));
  box([0,3.14,0],[6.65,.12,2.59],'#e7d9b9');
  box([0,2.85,0],[6.52,.10,2.27],'#aa744f');
  nightGlass(scenery,.81,()=>box([0,2.786,-.87],[5.23,.047,.095],'#f8dfaa'));
  for(const u of [-2.97,2.97])box([u,2.94,0],[.15,.54,2.58],'#20565b');
  for(const u of [2.66,2.91,3.16])box([u,1.5,.81],[.12,2.7,.15],'#a97552');
  box([3.62,.4,.35],[.69,.48,1.79],'#c6b89f');
  box([3.62,.645,.35],[.61,.026,1.71],'#705244');
  const [x,y,z]=p(3.62,.64,.33);
  cherry({x,y,z,yaw:site.yaw,scale:1.21});
  // Follow the actual setback to the back of the public sidewalk. Keep
  // the pavement below the road skin, as on the south campus approach.
  const edge=campusGeometry.walk-campusEdges.setback;
  const tile=(u,v)=>p(u,ROAD_Y-.009,v);
  for(const [a,b,color] of [[edge-.04,edge+.41,'#d3ad61'],[edge+.41,-1.78,'#c2b8a5'],[-1.78,-1.25,'#a39380']]) {
    pavement.quad(tile(-4,a),tile(-4,b),tile(4,b),tile(4,a),color,UP);
  }
}

export function whutWestApproach({nodes}) {
  // Gongda Road, from the library junction to the turn beside the track.
  // Dress existing bays only, after street placement and its reservations.
  const [x,z]=nodes.sportW, [a,b]=nodes.back;
  const span=Math.hypot(a-x,b-z), dx=(a-x)/span, dz=(b-z)/span;
  for(const site of transitSites) {
    const u=(site.x-x)*dx+(site.z-z)*dz, v=(site.z-z)*dx-(site.x-x)*dz;
    if(u>span||u< -48||Math.abs(v)>30)continue;
    // One early glimpse of pink beneath the avenue leads to the stop.
    if(site.mode==='parterre' && u<48) {
      cherry({x:site.x,y:.28,z:site.z,yaw:site.yaw+site.index*.63,scale:1.34});
    } else if(site.mode==='stop') {
      shelter(site);
    } else if(site.mode==='fence'&&u<0) {
      trackPrint(localFrame(site),10.2,1.11,.24,-.14);
    }
  }
}
