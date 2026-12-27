// @ts-check
import { randomSource, TAU } from '../../core/math.js';
import { signSource } from '../../core/sign-source.js';
import {
  quadBeds, quadCafe, quadGates, quadLetters, quadPaving, southFlight, streetRails, wilkinsSite,
} from '../../data/bloomsbury-wilkins.js';
import { frontageMaterial } from '../../data/map-assets.js';
import {
  emitAzaleaBed, emitDeciduous, emitFanlight, emitFrontageCourse, emitLondonLantern,
  emitSashWindow, faceNormal, localModel,
} from '../assets/index.js';
import { addLampSite, foliage, masonry, namedSign, pavement, plate, scenery, treeSites } from '../geometry.js';

// West elevation and roof proportions from Survey of London, Monograph 19,
// ch. 1–2. The stair flights, lawn edges and banners follow the 2026 views:
// https://neilcott.co.uk/project-completion-ucl-main-quad-wilkins/
// https://www.ucl.ac.uk/news/sites/news/files/2_0.png
const {p,box,direction}=localModel(wilkinsSite,{scenery:masonry});
const {yaw}=wilkinsSite;
const stone='#ddd2bf', edge='#f0e4cf', base='#c8bcaa', shade='#a69886';
const lead='#55585a', copper='#6d998b', iron='#273037', glass='#47626a';
const halfPi=Math.PI/2, walk=.059;

/** Local vertical lathe. Exposed horizontal rings are formed by changes
 * of radius in the profile. @param {number} u @param {number} v
 * @param {number} sides @param {number} y @param {number} radius
 * @param {[number,number,string][]} profile */
function turn(u,v,sides,y,radius,profile) {
  for (const [h,r,color] of profile) {
    masonry.tube(p(u,y,v),p(u,h,v),radius,r,color,sides,false);
    y=h; radius=r;
  }
}

/** @param {number} u @param {number} v @param {number} angle */
function facade(u,v,angle) {
  const [x,,z]=p(u,0,v);
  const frame=localModel({x,z,yaw:yaw+angle},{scenery:masonry});
  const face={point:frame.p,normal:frame.direction(0,0,1)};
  /** @param {number} w @param {number} bottom @param {number} top
   * @param {number} bays @param {number} floors @param {number} family @param {string} color */
  function course(w,bottom,top,bays,floors,family,color) {
    emitFrontageCourse({face,left:-w/2,right:w/2,base:bottom,top,bays,floors,family,color,offset:.052},{masonry});
  }
  return {...frame,course};
}

/** Windows use the same pitch as the relief, so the sash lines remain
 * aligned with the stone hoods when the viewer moves along the facade.
 * @param {number} u @param {number} v @param {number} angle
 * @param {number} w @param {number} bays @param {number} [door] */
function elevation(u,v,angle,w,bays,door=-1) {
  const {box,course,p}=facade(u,v,angle);
  const pitch=w/bays;
  course(w,.32,4.76,bays,1,frontageMaterial.rusticated,base);
  course(w,5.72,12.48,bays,1,frontageMaterial.sash,stone);
  /** @type {[number,number,number,string][]} */
  const bands=[
    [.22,.47,.18,shade],[.55,.19,.24,stone],[4.8,.19,.21,edge],
    [5.46,.18,.24,shade],[5.65,.27,.37,edge],[6.78,.14,.17,base],
    [12.48,.25,.27,edge],[13.55,.22,.39,shade],[13.79,.31,.57,edge],
  ];
  for(const [y,h,d,tint] of bands) box([0,y,.06],[w,h,d],tint);
  for(let i=0;i<bays;i++) {
    const x=(i+.5)*pitch-w/2;
    if(i===door) {
      box([x,2.05,.13],[2.28,4.14,.22],shade);
      box([x,1.89,.25],[1.89,3.71,.10],'#41372c');
      for(const s of [-1,1]) {
        box([x+s*.47,2.45,.33],[.67,2.22,.07],glass);
        box([x+s*.11,1.36,.41],[.052,.5,.10],'#c6a36b');
      }
      box([x,4.23,.19],[2.78,.28,.62],edge);
      box([x,3.95,.39],[1.86,.092,.16],'#ffe4ad');
      box([x,.24,.35],[1.89,.31,.04],'#966c41');
      for(const s of [-1,1]){
        box([x+s*1.14,2.13,.29],[.22,4.14,.32],base);
        box([x+s*1.14,3.91,.33],[.38,.26,.41],stone);
        box([x+s*.47,1.01,.38],[.67,.37,.04],'#61412b');
      }
      addLampSite(p(x,3.86,.49));
    }
    box([x,11.45,.112],[pitch*.635,.26,.24],base);
    box([x,11.63,.17],[pitch*.7,.14,.43],edge);
    box([x-pitch*.5+.08,9.14,.103],[.54,6.6,.25],stone);
    box([x-pitch*.5+.08,12.26,.13],[.74,.22,.34],edge);
  }
}

/** @param {number} u @param {number} v @param {number} angle
 * @param {number} w @param {number} h @param {string} [tint] */
function rear(u,v,angle,w,h,tint='#a6886b') {
  const {box,course,p,direction}=facade(u,v,angle);
  const bays=Math.round(w/3.8),floors=Math.round(h/4.8);
  course(w,.4,h-.58,bays,floors,frontageMaterial.sash,tint);
  const normal=direction(0,0,1),step=(h-.98)/floors;
  for(let j=0;j<floors;j++){
    const y=.78+j*step;
    for(let i=0;i<bays;i++){
      const x=(i+.5)*w/bays-w/2;
      masonry.quad(p(x-1.29,y,.12),p(x+1.29,y,.12),p(x+1.29,y+.16,.12),p(x-1.29,y+.16,.12),edge,normal);
      // Segmental brick lintels and pale keys over the courtyard sashes.
      const head=y+.73*step;
      masonry.quad(p(x-1.22,head,.092),p(x+1.22,head,.092),p(x+1.32,head+.23,.092),
        p(x-1.32,head+.23,.092),tint===base?shade:'#85553f',normal);
      masonry.quad(p(x-.12,head-.055,.125),p(x+.12,head-.055,.125),
        p(x+.19,head+.31,.125),p(x-.19,head+.31,.125),stone,normal);
    }
  }
  for(let i=1;i<bays;i+=3){
    const x=i*w/bays-w/2;
    box([x,h/2,.08],[.28,h,.24],base);
    if(i%2===0)continue;
    box([x,h/2,.24],[.11,h-.6,.12],lead);
    box([x,h-.81,.24],[.32,.34,.25],copper);
    for(let j=0;j<floors;j++)box([x,.92+j*step,.25],[.19,.1,.15],iron);
  }
  box([0,h-.4,.06],[w,.34,.49],base);
  box([0,.29,.06],[w,.48,.19],shade);
}

/** The two parallel ridges above each library range are separated by
 * an inset strip of roof lights. @param {number} side */
function cloister(side) {
  const u=side*33.3, v=-16.65, deep=side>0 ? 17.12 : 16.38;
  box([u,6.8,v-deep/2],[34.6,14.38,deep],stone);
  box([side*14.04,6.83,v-deep/2+.07],[4.02,14.41,deep+.17],stone);
  elevation(u,v,0,34.6,8,side>0 ? 3 : 4);
  rear(u,v-deep,Math.PI,34.6,14);
  box([u,14.05,v-8],[34.8,.22,16.2],lead);
  for(const at of [-20.6,-28.75]) {
    box([u,14.62,at],[34.48,.95,4.86],copper);
    facade(u,at+2.43,0).course(34.48,14.18,15.09,19,1,frontageMaterial.steel,glass);
    box([u,15.14,at],[34.68,.16,5.17],'#95b4a0');
    for(let i=-3;i<=3;i++) box([u+4.4*i,15.29,at],[.09,.19,5.18],copper);
  }
  // Projecting end bays and the two back stairs.
  const end=side*59.1, back=side>0?-33.91:-33.04;
  box([end,7.78,(back+v)/2],[17,16.26,v-back],base);
  box([end,16.01,(back+v)/2],[17.14,.23,v-back+.2],lead);
  rear(side*67.6,(back+v)/2,side*halfPi,v-back,15.91);
  box([side*55.28,6.84,back-2.3],[12.47,14.38,5.15],'#a28c73');
  rear(side*55.28,back-4.875,Math.PI,12.47,14);
}

/** @param {number} side */
function courtyardWing(side) {
  const wall=side<0?-50.65:51.82, far=side<0?-73.36:67.28;
  const front=side<0?38.78:38.2, u=(wall+far)/2, v=(front-16.65)/2;
  const span=front+16.65, width=Math.abs(far-wall);
  box([u,6.78,v],[width,14.36,span],stone);
  box([u,14.1,v],[width+.21,.34,span+.13],lead);
  elevation(wall,v,-side*halfPi,span,13,2);
  const entry=facade(wall,v,-side*halfPi);
  const door=(2.5/13-.5)*span;
  plate(namedSign(side<0?'NORTH WING':'SOUTH WING','UNIVERSITY COLLEGE LONDON',iron,edge),
    entry.p(door+2,2.08,.19),1.47,.65,yaw-side*halfPi);
  rear(far,v,side*halfPi,span,14);
  if(side<0) {
    // The northern service court turns away from the orthogonal quad.
    box([-73,6.4,16.8],[6.02,13.5,43.7],shade,-.138);
    rear(-75.96,16.39,-halfPi-.138,43.7,13.13);
  }
  // Bowed stair bays interrupt each long facade. A shallow copper roof
  // and glazed lantern rise above the cornice at the centre of the bow.
  const centre=wall-side*(side<0 ? .10 : .46);
  turn(centre,10.72,24,-.1,4.69,[
    [.48,4.69,shade],[.67,4.51,edge],[5.32,4.51,base],[5.58,4.78,edge],
    [5.8,4.52,shade],[13.51,4.52,stone],[13.91,4.76,edge],[14.08,4.76,shade],
  ]);
  for(let i=-2;i<=2;i++) {
    const angle=-side*halfPi+i*.565;
    const x=centre+4.54*Math.sin(angle), z=10.72+4.54*Math.cos(angle);
    const {box:detail,course}=facade(x,z,angle);
    course(2.06,.68,4.84,1,1,frontageMaterial.sash,base);
    course(2.06,5.95,12.42,1,1,frontageMaterial.sash,stone);
    detail([0,11.53,0],[1.92,.24,.47],edge);
  }
  const roofU=wall+side*4.93;
  turn(roofU,10.72,24,13.91,9.32,[
    [14.65,9.31,copper],[15.75,8.2,'#87a695'],[16.83,4.02,'#9cb6a3'],
    [16.95,3.47,copper],[18.28,3.47,glass],[18.43,3.77,copper],[18.82,.55,copper],
  ]);
  masonry.tube(p(roofU,18.8,10.72),p(roofU,18.96,10.72),.66,.66,lead,12);
  for(let i=0;i<16;i++) {
    const a=i*TAU/16;
    box([roofU+3.48*Math.sin(a),17.64,10.72+3.48*Math.cos(a)],[.12,1.46,.15],copper,a);
  }
}

/** @param {number} side */
function streetWing(side) {
  const left=side<0?-80.4:10.9, right=side<0?-11.65:76.12;
  const back=side<0?38.78:38.2, front=55.34;
  const u=(left+right)/2, w=right-left, depth=front-back, v=(front+back)/2;
  const bays=side<0 ? 16 : 15;
  box([u,6.79,v],[w,14.38,depth],stone);
  elevation(u,front,0,w,bays,side<0?7:8);
  elevation(side*31.24,back,Math.PI,38.9,9,4);
  const inner=side<0?right:left;
  elevation(inner,v,-side*halfPi,depth,4,1);
  rear(side<0?left:right,v,side*halfPi,depth,14,base);
  box([u,14.04,v],[w+.2,.29,depth+.31],lead);
  // Recessed attic above the public elevation.
  box([u,15.41,v-.18],[w-1.2,2.54,depth-2.2],stone);
  facade(u,front-1.28,0).course(w-1.2,14.41,16.41,bays,1,frontageMaterial.stone,stone);
  facade(u,back+.92,Math.PI).course(w-1.2,14.41,16.41,bays,1,frontageMaterial.stone,base);
  for(const s of [-1,1]){
    const end=facade(u+s*(w/2-.6),v-.18,s*halfPi);
    end.course(depth-2.2,14.41,16.41,4,1,frontageMaterial.stone,base);
    end.box([0,14.34,.06],[depth-2.2,.15,.24],edge);
  }
  box([u,16.73,v-.18],[w-.94,.28,depth-1.96],edge);
  const corner=inner+side*3.91;
  box([corner,7.32,front+.39],[7.79,15.24,1.22],stone);
  elevation(corner,front+1,0,7.79,2);
  box([corner,7.53,back-.55],[7.74,15.62,1.19],base);
  elevation(corner,back-1.145,Math.PI,7.74,2);
  box([corner,16.25,v],[7.83,3.24,depth+2.19],stone);
  box([corner,17.98,v],[8.12,.31,depth+2.56],edge);
  for(const sign of [-1,1]) {
    const face=facade(corner,v+sign*(depth+2.19)/2,sign>0?0:Math.PI);
    face.course(7.8,15.26,17.52,2,1,frontageMaterial.stone,stone);
  }
}

function library() {
  // The rear reading room projects beyond the Octagon into the east court.
  box([0,7.24,-41],[24.1,15.16,48.8],'#a88769');
  rear(0,-65.4,Math.PI,24.1,14.82);
  for(const side of [-1,1]) {
    const {course,box:trim}=facade(side*12.05,-49.62,side*halfPi);
    course(31.55,.35,9.42,8,2,frontageMaterial.roundHead,'#ab8866');
    course(31.55,9.42,14.57,8,1,frontageMaterial.roundHead,'#aa8764');
    trim([0,9.4,0],[31.6,.31,.59],base);
    trim([0,14.74,0],[31.6,.35,.54],stone);
    for(let i=-3;i<=3;i++){
      trim([i*31.55/8,7.43,.095],[.39,14.9,.31],shade);
      trim([i*31.55/8,9.4,.18],[.7,.42,.53],edge);
    }
    box([side*6,18.05,-49.18],[13.77,.31,32.73],copper,0,-side*.5);
  }
  masonry.triangle(p(12.05,14.82,-65.4),p(-12.05,14.82,-65.4),
    p(0,21.3,-65.4),shade,direction(0,0,-1));
  // Circular light set into the copper-edged reading-room gable.
  for(const s of [-1,1])box([s*6,17.97,-65.48],[13.68,.32,.41],base,0,-s*.5);
  masonry.tube(p(0,17.28,-65.43),p(0,17.28,-65.71),1.75,1.75,stone,16);
  masonry.tube(p(0,17.28,-65.72),p(0,17.28,-65.78),1.45,1.45,glass,16);
  for(let i=0;i<4;i++)box([0,17.28,-65.8],[2.92,.094,.08],base,0,i*Math.PI/4);
}

/** Recessed ground-floor doors beneath the return colonnades.
 * @param {number} side */
function sideDoor(side) {
  const {box:trim}=facade(side*15.77,-12.09,side*halfPi);
  trim([0,2.12,.035],[2.43,4.21,.17],shade);
  trim([0,2.05,.156],[2.04,4,.13],'#41382c');
  trim([0,3.61,.24],[1.79,.61,.07],glass);
  for(const s of [-1,1]) {
    trim([s*.48,2.05,.24],[.77,1.97,.09],glass);
    trim([s*.17,1.56,.32],[.068,.58,.1],'#bf994e');
    trim([s*1.15,2.12,.16],[.22,4.21,.27],stone);
  }
  trim([0,4.24,.16],[2.76,.19,.55],edge);
  trim([2,1.66,.084],[.88,.4,.17],iron);
  trim([2,1.7,.18],[.58,.071,.042],base);
  trim([0,.4,.03],[6.11,.66,.12],base);
}

/** @param {number} u @param {number} v @param {number} y @param {boolean} lit */
function baluster(u,v,y,lit=false) {
  const h=y+(lit?2.52:1.05);
  turn(u,v,7,y-.03,.113,[
    [y+.23,.08,iron],[y+.29,.053,iron],[h-.17,.052,iron],[h-.046,.133,iron],[h,.12,iron],
  ]);
  if(lit) {
    const centre=p(u,h+.15,v);
    masonry.ellipsoid(centre,[.17,.19,.17],'#ffe6b5',8,5);
    addLampSite(centre);
  }
}

function terrace() {
  /** @param {number} u @param {number} v @param {number} w
   * @param {number} depth @param {number} h */
  function parapet(u,v,w,depth,h) {
    box([u,h*.5-.065,v],[w,h+.12,depth],base);
    box([u,h-.08,v],[w+.13,.19,depth+.14],edge);
    box([u,.37,v],[w+.064,.44,depth+.087],shade);
    box([u,.65,v],[w+.15,.14,depth+.16],stone);
  }
  /** @param {number} u @param {number} back @param {number} front
   * @param {number} w @param {number} bottom @param {number} top @param {number} n */
  function flight(u,back,front,w,bottom,top,n) {
    const d=(front-back)/n;
    for(let i=0;i<n;i++) {
      const h=top-(top-bottom)*(i+1)/(n+1), v=back+d*(i+.5);
      box([u,h/2-.11,v],[w,h+.19,d],base);
      box([u,h-.03,v+.013],[w+.014,.06,d+.024],edge);
    }
  }
  box([0,2.25,-12],[31.54,4.94,6.13],stone);
  box([0,4.71,-12.09],[31.73,.19,6.38],edge);
  box([0,1.12,-6.81],[27.48,2.52,4.36],base);
  flight(0,-8.9,-4.66,15.2,2.39,4.805,13);
  box([0,1.08,-3.01],[15.12,2.59,3.36],stone);
  parapet(0,-1.08,13.53,.59,2.68);
  flight(0,-.78,-.01,13.6,walk,.58,3);
  for(let i=-4;i<=4;i++) baluster(i*1.46,-1.09,2.69);
  box([0,3.68,-1.09],[13.27,.048,.054],iron);
  for(const side of [-1,1]) {
    sideDoor(side);
    const toe=side>0 ? southFlight.v+southFlight.depth/2 : -.05;
    flight(side*southFlight.u,-4.63,toe,southFlight.w,walk,2.39,13);
    parapet(side*7.09,-1.16,1.61,2.12,2.88);
    parapet(side*12.69,-1.37,3.09,2.54,2.92);
    parapet(side*13.19,-5.79,1.12,6.56,3.51);
    parapet(side*10.14,-5.05,5.13,.62,3.44);
    parapet(side*7.83,-6.97,.49,3.65,3.95);
    box([side*7.83,4.36,-7],[4.23,.24,.64],edge,halfPi,.39);
    for(let j=0;j<4;j++) box([side*13.76,.99+.55*j,-5.87],[.048,.041,6.24],'#b7aa98');
    box([side*10.18,2.75,-7.58],[3.93,.44,1.98],'#97a8a8');
    baluster(side*7.08,-1.12,2.89,true);
    baluster(side*9.76,-8.97,4.81,true);
    // Twin stone plinths and small standing bronze figures flank the flight.
    const x=side*8.12, z=-8.22;
    box([x,4.68,z],[1.04,.81,1.53],edge);
    masonry.tube(p(x,5.07,z),p(x-side*.03,6.54,z),.32,.21,'#776f63',8);
    masonry.ellipsoid(p(x-side*.04,6.68,z),[.16,.21,.17],'#766f63',8,5);
    for(const a of [-1,1]) masonry.tube(p(x+a*.23,6.36,z),p(x+a*.34,5.77,z+.06),.1,.08,lead,6);
  }
}

// Block lettering in front of the war memorial is modelled in the round.
// Negative space between strokes reveals the stone steps on approach.
function bicentenary() {
  const {u,v,w,depth}=quadLetters;
  box([u,.1,v],[w,.097,depth],iron);
  /** @param {number[][]} xy @param {string} tint @param {number} weight */
  function stroke(xy,tint,weight) {
    for(let i=1;i<xy.length;i++) {
      const [x,y]=xy[i-1], [b,h]=xy[i], rise=h-y, run=b-x;
      const angle=Math.atan2(rise,run);
      box([(x+b)/2,(y+h)/2,v],[Math.hypot(rise,run)+.043,weight,.36],tint,0,angle);
    }
  }
  /** @param {number} x @param {number} y @param {number} rx @param {number} ry
   * @param {number} start @param {number} extent */
  const arc=(x,y,rx,ry,start,extent)=>Array.from({length:15},(_,i)=>{
    const a=start+i*extent/14;
    return [x+rx*Math.cos(a),y+ry*Math.sin(a)];
  });
  const purple='#67317d', lilac='#ba88c5';
  stroke([[-3.48,1.31],...arc(-3.05,.68,.43,.37,Math.PI,Math.PI),[-2.62,1.31]],purple,.32);
  stroke(arc(-1.85,.76,.48,.46,.72,TAU-1.44),purple,.31);
  stroke([[-1.18,1.31],[-1.18,.32],[-.49,.32]],purple,.33);
  box([.015,.754,v],[.97,1.21,.45],'#894996');
  box([.015,.77,v+.25],[.92,.25,.052],edge);
  masonry.ellipsoid(p(.015,.91,v+.23),[.21,.29,.055],edge,10,6);
  for(let i=-2;i<=2;i++) box([.015+i*.17,.41,v+.25],[.086,.48,.05],edge);
  stroke([...arc(.97,1.01,.38,.28,2.92,-3.53),[.57,.225],[1.43,.225]],lilac,.134);
  for(const x of [1.99,3.12]) stroke(arc(x,.755,.46,.54,0,TAU),lilac,.147);
}

function dome() {
  const v=-24.91;
  box([0,9.27,v],[24.45,19.31,17.26],stone);
  turn(0,v,40,18.72,8.03,[
    [19.3,8.18,lead],[19.51,8.21,shade],[19.72,7.92,base],
    [21.19,7.92,stone],[21.42,8.21,shade],[21.67,8.28,edge],[22.09,8.08,lead],
  ]);
  // Glazed panels and raised lead ribs follow one set of meridians.
  const radius=8.11, panels=24, step=TAU/panels;
  /** @param {number} a @param {number} level @param {number} offset */
  function shell(a,level,offset) {
    const t=1.32*level/8, r=(radius+offset)*Math.cos(t);
    return p(r*Math.sin(a),22.06+(8.27+offset)*Math.sin(t),v+r*Math.cos(a));
  }
  for(let i=0;i<panels;i++) {
    const angle=i*step;
    for(let j=0;j<8;j++) {
      for(let k=0;k<3;k++) {
        const start=angle+[0,.03,.23][k], end=angle+[.03,.23,step][k];
        const a=shell(start,j,k===0?.18:0), b=shell(end,j,k===2?.18:0);
        const d=shell(start,j+1,k===0?.18:0), c=shell(end,j+1,k===2?.18:0);
        const tint=k!==1 ? lead : i%2 ? '#74858c' : '#95a9ad';
        masonry.quad(a,b,c,d,tint,faceNormal(a,b,c));
      }
    }
  }
  turn(0,v,24,29.91,2.33,[
    [30.37,2.1,lead],[30.59,1.68,iron],[30.77,1.8,lead],[31.06,1.52,shade],
    [33.23,1.52,base],[33.36,1.71,edge],[33.59,1.62,shade],[34.04,.7,stone],
    [34.38,.57,edge],[34.59,.2,base],
  ]);
  for(let i=0;i<10;i++) {
    const a=i*TAU/10;
    box([1.48*Math.sin(a),32.18,v+1.48*Math.cos(a)],[.22,2.32,.25],edge,a);
  }
  masonry.ellipsoid(p(0,34.62,v),[.25,.33,.25],base,10,5);
  masonry.tube(p(-5.92,20.35,-10.41),p(-5.92,26.85,-10.41),.063,.051,lead,7);
  box([-6.41,26.11,-10.53],[1.08,1.05,.05],'#60387d',-.23,.09);
  box([-7.35,26.05,-10.51],[.96,1.05,.05],'#754a98',.28,.04);
}

/** The shafts are genuinely fluted. Each alternating ridge runs to the
 * smaller top radius, capped by two bands of stylised acanthus leaves.
 * @param {number} u @param {number} v */
function column(u,v) {
  box([u,4.93,v],[1.6,.27,1.6],edge);
  turn(u,v,16,5.05,.75,[
    [5.24,.72,stone],[5.33,.56,shade],[5.45,.65,base],[5.61,.59,edge],
  ]);
  for(let j=0;j<32;j++) {
    const a=j*TAU/32, b=(j+1)*TAU/32;
    const start=j%2 ? .943 : 1, end=j%2 ? 1 : .943;
    const lo=p(u+Math.sin(a)*start*.583,5.61,v+Math.cos(a)*start*.583);
    const ro=p(u+Math.sin(b)*end*.583,5.61,v+Math.cos(b)*end*.583);
    const hi=p(u+Math.sin(a)*start*.467,14.94,v+Math.cos(a)*start*.467);
    const ri=p(u+Math.sin(b)*end*.467,14.94,v+Math.cos(b)*end*.467);
    masonry.quad(lo,ro,ri,hi,edge,faceNormal(lo,ro,ri));
  }
  turn(u,v,12,14.91,.47,[
    [15.04,.58,stone],[15.17,.52,shade],[16.04,.77,base],[16.13,.85,edge],
  ]);
  for(let j=0;j<8;j++) {
    const a=j*TAU/8;
    const point=(/** @type {number} */ t,/** @type {number} */ h,/** @type {number} */ r)=>
      p(u+Math.sin(a+t)*r,h,v+Math.cos(a+t)*r);
    const A=point(0,15.04,.585), B=point(.34,15.64,.75);
    const C=point(0,15.92,.91), D=point(-.34,15.64,.75);
    masonry.triangle(A,B,C,stone,faceNormal(A,B,C));
    masonry.triangle(A,C,D,edge,faceNormal(A,C,D));
  }
  box([u,16.2,v],[1.69,.21,1.69],stone);
  box([u,16.35,v],[1.84,.14,1.84],edge);
  for(const side of [-1,1]) {
    masonry.tube(p(u+side*.63,15.97,v+.5),p(u+side*.63,15.97,v+.8),.19,.16,edge,7);
    box([u+side*.38,5.41,v+.53],[.24,.17,.21],iron);
  }
}

// One small shared canvas for the alternating bicentenary pennants.
const banner=signSource(192,548,(ctx,w,h)=>{
  ctx.fillStyle='#632e83'; ctx.fillRect(0,0,w,h);
  ctx.translate(w*.25,h*.048); ctx.rotate(halfPi);
  ctx.fillStyle='#fff8f0'; ctx.font='900 114px Arial'; ctx.fillText('UCL',0,0);
  ctx.fillStyle='#cb9fda'; ctx.font='104px Arial'; ctx.fillText('200',242,0);
  ctx.fillRect(0,-107,490,4);
});

function portico() {
  box([0,8.17,-15.69],[31.39,16.62,2.17],base);
  box([0,6.68,-14.52],[3.84,4.23,.23],shade);
  box([0,6.53,-14.34],[3.39,3.96,.18],'#392f29');
  box([0,8.94,-14.45],[4.35,.18,.62],edge);
  for(const side of [-1,1]) {
    box([side*.8,6.46,-14.19],[1.42,3.28,.14],'#543929');
    box([side*.8,6.83,-14.1],[1.12,1.97,.08],glass);
    box([side*.16,6.09,-13.99],[.058,.69,.07],'#be9b60');
    // A warm wall lantern and paired mouldings in the shadow of the portico.
    const u=side*2.71;
    box([u,7.19,-14.46],[.48,1.14,.34],iron);
    box([u,7.19,-14.16],[.35,.83,.32],'#ffe3ab');
    for(const s of [-1,1])box([u,7.19+s*.46,-14.15],[.54,.089,.52],lead);
    addLampSite(p(u,7.19,-13.93));
    for(const q of [1.94,2.14])box([side*q,6.78,-14.46],[.155,4.18,.46],edge);
  }
  const pitch=3.02;
  for(let i=-4.5;i<=4.5;i++) column(i*pitch,-10.42);
  for(const side of [-1,1]) column(side*4.5*pitch,-13.46);
  for(let i=-4;i<=4;i++) {
    const x=i*pitch, v=-10.43;
    box([x,11.9,v],[1.77,5.04,.057],i%2?'#632e83':'#795299');
    if(i%2) plate(banner,p(x,11.9,v+.06),1.76,5.03,yaw);
    else {
      box([x,13.54,v+.04],[1.77,1.74,.04],['#71acaa','#489784','#ddb77f','#5598a6','#a694c7'][i/2+2]);
      box([x,13.48,v+.09],[1.68,.48,.035],'#9bcee1',0,i>0?-.28:.28);
      box([x,12.24,v+.05],[1.77,.27,.046],'#b499cc');
      for(let j=0;j<3;j++) box([x-.18,11.44-j*.24,v+.047],[1.06-j*.1,.075,.035],edge);
    }
    box([x,14.45,v],[1.97,.059,.074],iron);
  }
  box([0,16.73,-13.18],[30.14,.71,7.51],stone);
  box([0,17.46,-13.16],[30.5,.78,7.72],base);
  box([0,17.92,-13.15],[30.92,.19,8.09],edge);
  box([0,18.12,-13.12],[30.66,.23,7.86],shade);
  for(let i=-42;i<=42;i++) box([i*.36,18.14,-9.12],[.2,.24,.29],edge);
  box([0,18.39,-13.15],[31.27,.31,8.54],edge);
  const apex=21.71;
  masonry.triangle(p(-15.49,18.51,-9.29),p(15.49,18.51,-9.29),p(0,apex,-9.29),stone,direction(0,0,1));
  for(const s of [-1,1]) {
    box([s*7.78,20.11,-13.29],[16.02,.32,8.85],copper,0,-s*.203);
    box([s*7.76,20.01,-9.16],[15.91,.36,.43],shade,0,-s*.203);
    box([s*7.83,20.21,-9.04],[16.16,.29,.58],edge,0,-s*.203);
  }
}

const plaque=signSource(270,114,(ctx,w,h)=>{
  ctx.fillStyle='#302635'; ctx.fillRect(0,0,w,h);
  ctx.font='900 91px Arial'; ctx.fillStyle='#fff5ee';
  ctx.textAlign='right'; ctx.fillText('UCL',w-10,h-10);
});

/** @param {number} side */
function lodge(side) {
  const u=side<0?-5.63:5.09, v=side<0?52.5:52.77, w=side<0?5.73:5.95;
  const brick='#966c54';
  box([u,2.07,v],[w,4.32,5.92],brick);
  box([u,.17,v],[w+.1,.32,6.05],shade);
  box([u,4.18,v],[w+.39,.27,6.36],shade);
  // Brick reveals and pale stone dressings on the street and gate faces.
  for(const s of [-1,1]){
    const x=u+s*(w/2-.155);
    box([x,2.15,v+2.99],[.32,3.81,.18],'#825744');
    for(let j=0;j<9;j++)
      box([x,.51+j*.399,v+3.047],[j%2?.42:.28,.174,.108],'#bc8b67');
  }
  for(const h of [.45,3.72,3.94])
    box([u,h,v+3.025],[w+.09,.096,.205],h===3.94?stone:base);
  for(let j=-6;j<=6;j++)box([u+j*.403,4.024,v+3.082],[.153,.126,.18],stone);
  const peak=p(u,5.66,v);
  for(let i=0;i<4;i++) {
    const a=i*halfPi, du=Math.sin(a), dv=Math.cos(a);
    const r=i%2?w*.5:2.96;
    const {box:trim,course,p:at}=facade(u+du*r,v+dv*r,a);
    course(i%2?5.92:w,.32,4.05,2,1,frontageMaterial.brickwork,brick);
    const [x,,z]=at(0,0,.078);
    emitSashWindow({x,y:1.55,z,yaw:yaw+a,width:1.83,height:.95,frame:edge,glass,sill:base},{masonry});
    emitFanlight({x,y:2.5,z,yaw:yaw+a,width:1.83,height:.93,stone:base},{masonry});
    trim([0,1.5,.186],[2.14,.16,.28],stone);
    const A=at(-3.47,4.21,3.47-r), B=at(3.47,4.21,3.47-r);
    masonry.triangle(A,B,peak,lead,faceNormal(A,B,peak));
    trim([0,4.19,3.47-r],[6.99,.14,.14],lead);
    if(i===2 || (i===0 && side<0))
      plate(plaque,at((i===0?-1:1)*side*1.87,2.52,.115),1.38,.58,yaw+a);
  }
  box([u,5.89,v],[1.36,1.37,1.36],stone);
  box([u,6.64,v],[1.52,.16,1.52],lead);
  for(const sign of [-1,1]) {
    for(let i=0;i<5;i++) {
      box([u,5.62+i*.17,v+sign*.688],[1.02,.113,.06],lead);
      box([u+sign*.688,5.62+i*.17,v],[.06,.113,1.02],lead);
    }
  }
  const [x,,z]=p(u-side*(w/2-.32),0,v+3.12);
  // One street-facing plaque on the north lodge, one two-way blade on the south.
  if(side>0){
    const outer=u+w/2-.58;
    box([outer,3.88,v+3.81],[.12,.1,1.8],iron);
    box([outer,3.38,v+3.91],[.105,.89,1.53],'#302635');
    for(const direction of [-1,1])
      plate(plaque,p(outer+direction*.069,3.38,v+3.91),1.43,.66,yaw+direction*halfPi);
  }
  treeSites.push({x,z,kind:'quadlamp'});
  emitLondonLantern({x,z},{scenery,lamp:addLampSite});
}

function gates() {
  for(const {u,v,w,depth,height} of streetRails) {
    box([u,.103,v],[w,.24,depth],shade);
    for(const y of [.32,1.03,1.19])box([u,y,v],[w,.055,.069],iron);
    const spans=Math.round(w/2.05), pitch=(w-.1)/spans;
    for(let k=0;k<=spans;k++) {
      const x=u+(k-spans*.5)*pitch;
      box([x,.72,v],[.096,1.12,.096],iron);
      if(k===spans)continue;
      // Narrow rods share a flat profile on both sides of the frame.
      for(let j=1;j<9;j++) {
        const a=x+j*pitch/9;
        const A=p(a-.018,.21,v),B=p(a+.018,.21,v),C=p(a+.018,height-.05,v),D=p(a-.018,height-.05,v);
        masonry.quad(A,B,C,D,iron,direction(0,0,1));
        masonry.quad(D,C,B,A,iron,direction(0,0,-1));
      }
    }
  }
  for(const {u,v,w,depth,height} of quadGates) {
    for(const y of [.26,.49,1.99]) box([u,y,v],[.088,.065,depth],iron);
    for(const d of [-1,1]) box([u,1.14,v+d*(depth/2-.075)],[w,2.23,.15],iron);
    for(let j=-3;j<=3;j++) {
      const at=v+j*.178;
      box([u,1.12,at],[.048,1.97,.048],iron);
      masonry.tube(p(u,2.08,at),p(u,height,at),.082,.009,iron,4,false);
    }
  }
}

/** @param {number} side */
function observatory(side) {
  const u=side<0?-17.03:16.73, v=side<0?14.1:13.83, r=side<0?2.52:2.4;
  const roof='#516656';
  turn(u,v,16,0,r,[
    [.33,r,shade],[.5,r-.07,stone],[2.82,r-.07,'#c4ad8b'],
    [3.02,r+.07,edge],[3.17,r+.15,iron],[3.25,r,roof],
  ]);
  for(let i=0;i<8;i++) {
    const a=TAU*i/8, s=Math.sin(a), c=Math.cos(a);
    const {box:trim,p:at}=facade(u+s*(r-.08),v+c*(r-.08),a);
    trim([0,1.67,-.03],[.21,2.54,.21],edge);
    if(i%2) {
      const [x,,z]=at(.71,0,-.038);
      emitSashWindow({x,y:1.01,z,yaw:yaw+a+.29,width:.79,height:1.27,glass,frame:edge,sill:stone},{masonry});
    }
  }
  /** @param {number} a @param {number} j @param {number} off */
  function roofPoint(a,j,off) {
    const t=1.5*j/6;
    return p(u+Math.sin(a)*Math.cos(t)*(r+off),3.23+Math.sin(t)*(2.11+off),v+Math.cos(a)*Math.cos(t)*(r+off));
  }
  for(let i=0;i<16;i++) for(let j=0;j<6;j++) {
    const a=i*TAU/16, b=(i+1)*TAU/16;
    const A=roofPoint(a,j,0), B=roofPoint(b,j,0);
    const C=roofPoint(b,j+1,0), D=roofPoint(a,j+1,0);
    masonry.quad(A,B,C,D,i%2?roof:'#607664',faceNormal(A,B,C));
    if(i%2===0) masonry.tube(A,D,.059,.052,'#384a3e',5,false);
  }
  masonry.tube(p(u,5.29,v),p(u,5.44,v),.31,.19,iron,10);
}

// Cut the fan of inset paving bands into the tiles. All pieces share one
// level and meet edge to edge, including the rectangular corners of the fan.
function paving() {
  const [court,entry]=quadPaving, half=18, centre=20;
  const sand='#d9c8b1', pale='#e1d1bb', line='#b7ab9d';
  /** @param {number} left @param {number} right @param {number} back
   * @param {number} front @param {string} color */
  function slab(left,right,back,front,color) {
    pavement.quad(p(left,walk,back),p(left,walk,front),p(right,walk,front),p(right,walk,back),color);
  }
  slab(court.left,court.right,court.back,centre-half,sand);
  slab(court.left,-half,centre-half,court.front,'#cfc2ac');
  slab(half,court.right,centre-half,court.front,'#cfc2ac');
  for(const {left,right,back,front} of [{left:-half,right:half,back:centre,front:court.front},entry]) {
    const edges=[left,-5.1,-4.83,-2.75,-2.54,2.54,2.75,4.83,5.1,right];
    for(let i=1;i<edges.length;i++) slab(edges[i-1],edges[i],back,front,i%2?i===5?pale:sand:line);
  }
  // Continue the central walk to the kerb without changing the road height.
  // Interlock joints across the threshold, clear of the two lamp bases.
  for(let i=-4;i<=4;i++)for(let j=0;j<5;j++){
    const u=i*.552-.25, v=entry.front+.02+j*.598;
    slab(u-.276,u+.276,v-.011,v+.587,(i+j)%2?pale:sand);
  }
  for(const s of [-1,1]){
    const u=s*2.63-.25;
    slab(u-.084,u+.084,entry.front,entry.front+3.01,line);
    slab(u-.084,u+.084,entry.front+3.04,entry.front+3.12,base);
  }
  /** @param {number} i @param {number} r */
  function at(i,r) {
    const angle=i*Math.PI/32, x=-Math.cos(angle), z=-Math.sin(angle);
    const radius=r||half/Math.max(Math.abs(x),Math.abs(z));
    return p(radius*x,walk,centre+radius*z);
  }
  const bands=[.87,1.73,2.02,4.92,5.24,8.11,8.43,11.28,11.6,14.48,14.82,17.43,17.76,0];
  for(let i=0;i<32;i++) {
    pavement.triangle(p(0,walk,centre),at(i+1,bands[0]),at(i,bands[0]),line);
    for(let j=1;j<bands.length;j++) {
      const a=bands[j-1], b=bands[j], tint=j%2?(j%4===1?sand:pale):line;
      pavement.quad(at(i,a),at(i+1,a),at(i+1,b),at(i,b),tint);
    }
  }
}

/** Keep the inset ring and timber mulch within the collision rectangle.
 * @param {number} u @param {number} v @param {number} side */
function treeWell(u,v,side) {
  masonry.tube(p(u,.554,v),p(u,.623,v),1.47,1.47,'#795944',20);
  for(let i=0;i<14;i++) {
    const a=TAU*i/14;
    const x=u+1.12*Math.cos(a), z=v+1.12*Math.sin(a);
    masonry.tube(p(x,.61,z),p(x,.668,z),.235,.235,i%2?'#b79c71':'#c8ae80',8);
  }
  for(let i=-4;i<=4;i++) {
    const a=i*.32;
    const x=u+side*1.83*Math.sin(a), z=v-1.83*Math.cos(a);
    box([x,.638,z],[.562,.19,.41],shade,-side*a);
    box([x,.777,z],[.58,.154,.53],edge,-side*a);
  }
}

function gardens() {
  const random=randomSource(1826);
  const range=(/** @type {number} */ lo,/** @type {number} */ hi)=>lo+(hi-lo)*random();
  for(const {u,v,w,depth,height} of quadBeds) {
    box([u,.24,v],[w-.15,.42,depth-.15],shade);
    box([u,height-.093,v],[w,.186,depth],edge);
    box([u,height-.017,v],[w-.97,.15,depth-.97],v>15?'#80974f':'#758d4d');
    const size=Math.abs(u)>31?2.81:v>19?1.83:1.58;
    const side=Math.sign(u), trunkU=u+.17*w*side, trunkV=v+depth*.22;
    const [x,,z]=p(trunkU,0,trunkV);
    const foreground=v>19 && Math.abs(u)<20;
    emitDeciduous({x,z,size,variant:size>2?0:2,light:!foreground},{scenery,foliage,treeSites,range});
    if(foreground) {
      treeWell(trunkU,trunkV,side);
      for(let j=0;j<3;j++) {
        const [a,y,b]=p(u-side*3.93,height+.068,v-2.23+j*1.88);
        emitAzaleaBed({x:a,y,z:b,size:.61,yaw:halfPi-yaw,flowering:j===1},{foliage});
      }
      continue;
    }
    for(let i=-1;i<=1;i++) {
      const [a,y,b]=p(u+1.97*i,height+.084,v-depth*.29);
      emitAzaleaBed({x:a,y,z:b,size:.68,yaw:-yaw,flowering:i===0},{foliage});
    }
    const [a,,b]=p(u-w/2+.35,0,v+depth/2-.35);
    treeSites.push({x:a,z:b,kind:'quadlamp'});
    emitLondonLantern({x:a,z:b},{scenery,lamp:addLampSite});
  }
  // Cafe tables next to the small domed observatories.
  for(const {u,v} of quadCafe) for(const d of [-1,1]) {
    const z=v+d*1.1;
    masonry.tube(p(u,walk,z),p(u,.81,z),.069,.045,iron,7,false);
    masonry.tube(p(u,.8,z),p(u,.864,z),.55,.55,iron,12);
    for(const s of [-1,1]) {
      const x=u+s*.82;
      box([x,.506,z],[.51,.06,.49],iron);
      box([x+s*.24,.78,z],[.052,.24,.49],iron);
      for(const a of [-1,1]) for(const b of [-1,1]) {
        const h=s===a?.89:.48;
        box([x+a*.221,(h+walk)/2,z+b*.206],[.04,h-walk,.04],iron);
      }
    }
  }
}

/** Emit the survey-aligned Wilkins precinct on the level Main Quad.
 * Survey lots still own the building collisions. The scene adds the
 * smaller freestanding obstacles from the same local plan as the paving. */
export function buildWilkins() {
  paving();
  gates();
  gardens();
  library();
  terrace();
  bicentenary();
  dome();
  portico();
  for(const side of [-1,1]) {
    observatory(side);
    lodge(side);
    cloister(side);
    courtyardWing(side);
    streetWing(side);
  }
}
