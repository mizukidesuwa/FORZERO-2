// @ts-check
import { localModel } from './local-model.js';
import { emitAcademicWing } from './campus-architecture.js';
import { emitTransitBay } from './street-furniture.js';

/** @typedef {import('../../data/campus-survey.js').CampusLot} Lot */
/** @typedef {import('../../core/shape.js').Shape} Mesh */
/** @typedef {{masonry:Mesh,scenery:Mesh,footprint:import('./local-model.js').Footprint,
 * inscription:(text:string,en:string,width:number,u:number,h:number,v:number,angle?:number)=>void,
 * lamp:(xyz:number[])=>void}} Sinks */
const white='#efe9d8',bronze='#835234',red='#9c432e',limestone='#d2bca1',glass='#385965',silver='#a9bbb9';

/** @param {Lot} site @param {Sinks} sinks */
function house(site,sinks) {
  const {masonry,footprint}=sinks;
  const {p,box,solid}=localModel({...site,collides:true},{scenery:masonry,footprint});
  /** @param {number} u @param {number} v @param {number} w @param {number} depth
   * @param {number} floors @param {string} wall @param {Partial<import('./campus-architecture.js').Wing>} [options] */
  function wing(u,v,w,depth,floors,wall,options={}) {
    const [x,,z]=p(u,0,v);
    return emitAcademicWing({x,z,w,depth,floors,wall,trim:white,yaw:site.yaw,...options},sinks);
  }
  /** @param {number} v @param {number} w @param {number} n */
  function stairs(v,w,n) {
    for(let i=0;i<n;i++)box([0,.09*(n-i),v+i*.5],[w+.23*i,.18*(n-i),.53],i%4?'#c2b9ab':white);
    solid(0,v+n*.25,w,n*.5,n*.18);
  }
  return {...sinks,p,box,solid,wing,stairs};
}

/** Curved, deeply recessed colonnade between the two square end towers.
 * @param {Lot} site @param {Sinks} sinks */
export function emitBoxueHall(site,sinks) {
  const {box,solid,wing,inscription,p,masonry,lamp}=house(site,sinks);
  const {w,depth}=site;
  const h=wing(0,-depth*.22,w*.96,depth*.48,7,white,{shade:.9});
  for(const s of [-1,1]) {
    const x=s*w*.42;
    wing(x,depth*.18,w*.135,depth*.44,7,limestone,{bay:4});
    box([x,h*.5,depth*.406],[w*.14,h+3,.8],limestone);
    box([x,h*.47,depth*.411],[1.2,h*.58,.3],glass);
    box([x,h*.83,depth*.411],[1.9,1.9,.4],glass);
    box([x,h+1.6,depth*.22],[w*.14,1,depth*.4],limestone);
    inscription('博学楼','BOXUE HALL',10,x,h-1,depth*.412+.24);
    for(let j=-2;j<=2;j++)masonry.tube(p(x+2*j,h+2,12),p(x+2*j,h+5+Math.cos(j*1.8)*1.7,12),.096,.06,'#566464',5);
  }
  for(let i=-8;i<=8;i++) {
    const x=i*w*.0415, v=depth*(.143+.235*(i/8)**2);
    const turn=-Math.atan(2*.235*depth*(i/8)/(w*.332));
    const width=Math.hypot(w*.0415,depth*.059*(i/8))+.28;
    box([x,h*.5,v-1.6],[width,h,2.4],glass,turn);
    box([x,h+.34,v],[width+.28,.94,5],white,turn);
    box([x,h*.51,v+1.26],[.94,h+1.2,3.4],limestone,turn);
    solid(x,v,width,4,h,turn);
    for(let j=0;j<18;j++)box([x,5.9+j*1.08,v+.2],[width+.12,j%3?.18:.42,1.36],j%3?silver:white,turn);
  }
  box([0,h*.76,depth*.177],[14,10,.9],'#283540');
  box([0,4.85,depth*.225],[17,.49,9],white);
  for(const s of [-1,1]) {
    box([s*6,2.4,depth*.24],[.6,4.8,.6],limestone);
    solid(s*6,depth*.24,.6,.6,4.8);
    lamp(p(5*s,4.4,depth*.25));
  }
}

/** Alternating fields of vertical fins and long recessed reading rooms.
 * @param {Lot} site @param {Sinks} sinks */
export function emitNanhuLibrary(site,sinks) {
  const {box,wing,solid,stairs,inscription,lamp,p}=house(site,sinks);
  const {w,depth}=site;
  const front=depth*.38;
  const h=wing(0,-depth*.06,w*.94,depth*.87,8,glass,{glass:true,storey:4.3,bay:2.45});
  for(let i=0;i<8;i++) {
    box([0,4.3*(i+1),front+.78],[w,1,3.6],white);
    for(let j=-25;j<=25;j++) {
      const x=j*w/52;
      if(Math.abs(j)<=7&&i<4 || (i*11+j+8)%26<9)continue;
      box([x,i*4.3+2.15,front+.65],[.77,3.46,2.96],white);
    }
  }
  for(const s of [-1,1]) {
    box([s*w*.477,h*.5,0],[w*.041,h+.6,depth*.81],white);
    for(let j=-12;j<=12;j++)box([s*w*.5,h*.5,j*depth*.031],[1.06,h,.66],j%7===0?red:limestone);
    for(let j=0;j<4;j++) {
      const x=s*(13+j*.94);
      box([x,7.2,front+2.96],[.73,14.4,2.2],red);
      solid(x,front+2.96,.73,2.2,14.4);
    }
    for(let j=0;j<4;j++)box([s*12,3.47,front+3.4+j*1.3],[.34,6.94,.36],bronze);
    lamp(p(8*s,5.8,front+4));
  }
  for(let i=-8;i<=8;i++)box([i*1.77,11.9,front+2.8],[.84,9.44,2.9],red);
  box([0,6.8,front+2.22],[33,.56,5.5],red);
  stairs(front+.15,24,15);
  box([0,3.23,front+5.1],[12,1.1,1.42],'#79756c');
  inscription('图书馆','NANHU LIBRARY',12,0,4.74,front+5.88);
}

/** @param {Lot} site @param {Sinks} sinks */
export function emitJianhuHall(site,sinks) {
  const {box,solid,wing,stairs,p,inscription,lamp}=house(site,sinks);
  const {w,depth}=site;
  const front=depth*.274;
  // Aite Building. Two splayed stacks rise above a common podium.
  const h=wing(0,-depth*.15,w*.94,depth*.48,6,'#b68c70',{shade:.74});
  const stone='#d6d3c6',top=h+14*3.66;
  for(const s of [-1,1]) {
    const x=s*w*.222;
    wing(x,-depth*.076,w*.28,depth*.38,14,stone,{base:h,storey:3.66,bay:3.86});
    wing(x,-depth*.076,w*.238,depth*.33,4,glass,{base:top,glass:true});
    for(let j=0;j<4;j++) {
      const off=s*(w*.35+3.8-j*1.42);
      box([off,h+7.9+j*15.52,-depth*.09],[4.4,16.2,depth*.434],stone);
    }
    for(let j=-3;j<=3;j++)box([x+3.7*j,top+5.68,depth*.098],[.4,11.36,1.2],white);
    for(let j=-9;j<=9;j++) {
      const u=j/9;
      box([x+s*2.26*j,top+15.35+u*u*2.95+u*1.28,-depth*.063],[2.46,1.55,depth*.53],white,0,s*(5.9*u+1.28)/20);
    }
    box([x+8*s,top+16,0],[3,4.1,4.2],stone);
    box([x+8*s,top+22,0],[.13,9,.13],silver);
  }
  wing(0,-depth*.056,w*.168,depth*.213,3,glass,{base:top-19,glass:true});
  for(let j=0;j<9;j++)box([0,top-18.8+j*.57,depth*.056],[w*.167,.2,.86],silver);
  inscription('武汉理工大学','WUHAN UNIVERSITY OF TECHNOLOGY',18,0,top-6.2,depth*.058);
  for(const s of [-1,1]) {
    const x=s*w*.361;
    wing(x,depth*.13,w*.239,depth*.363,6,'#b9876e',{shade:.7});
    box([x,h+.3,depth*.12],[w*.257,.62,depth*.4],white);
    for(let i=-2;i<=2;i++)box([x+i*5.2,h*.5,depth*.32],[.64,h,2.4],white);
    wing(s*w*.183,depth*.15,w*.089,depth*.37,7,white,{storey:3.51});
    box([s*w*.183,12.6,depth*.337],[w*.057,21,.43],glass);
  }
  wing(0,depth*.17,w*.28,depth*.192,6,glass,{glass:true,bay:2.81});
  for(let k=-4;k<=4;k++) {
    const x=k*w*.034;
    box([x,h*.5,front+1.7],[.91,h+1.15,2.3],white);
    solid(x,front+1.7,.9,2.2,h);
  }
  stairs(front+2.9,w*.32,18);
  box([0,8,front+2.55],[w*.34,1.25,7.5],limestone);
  box([0,h+.57,front],[w*.37,1,8],white);
  inscription('鉴湖主楼','AITE  /  JIANHU MAIN HALL',16,0,9.02,front+6.36);
  for(const s of [-1,1])lamp(p(9*s,7.2,front+4));
}

/** @param {Lot} site @param {Sinks} sinks */
export function emitPegasusSquare(site,sinks) {
  const {p,solid,masonry,inscription}=house(site,sinks);
  const metal='#527366',dark='#38594e',patina='#7b9783';
  masonry.tube(p(0,0,0),p(0,.47,0),8.8,8.8,'#d2c2a7',32);
  masonry.tube(p(0,.47,0),p(0,.54,0),8,8,'#5b9b9e',32);
  masonry.tube(p(0,.54,0),p(0,1.1,0),3.8,3.2,'#97836c',16);
  masonry.tube(p(0,1.1,0),p(0,2.38,0),2.3,1.95,'#b3a587',12);
  solid(0,0,14,14,2.4);
  inscription('飞马广场','PEGASUS PLAZA',3.6,0,1.66,2.4);
  const yaw=site.yaw;
  masonry.ellipsoid(p(0,4.8,0),[2.12,.87,.74],metal,12,6,.3,yaw);
  masonry.tube(p(1.14,5.24,0),p(1.6,6.89,0),.75,.38,metal,9);
  masonry.tube(p(1.56,6.99,0),p(2.63,6.46,0),.44,.29,patina,8);
  masonry.tube(p(-1.63,4.63,0),p(-3.34,3.48,.1),.36,.14,dark,6);
  for(const s of [-1,1]) {
    masonry.tube(p(1.56,7.24,s*.2),p(1.36,7.74,s*.26),.14,.03,metal,5);
    masonry.tube(p(-1.22,4.47,s*.39),p(-1.74,3.5,s*.49),.39,.19,metal,7);
    masonry.tube(p(-1.74,3.5,s*.49),p(-.97+s*.38,2.38,s*.54),.19,.13,dark,7);
    masonry.tube(p(1.25,5,s*.41),p(2.19+s*.37,4.64,s*.54),.24,.16,metal,7);
    masonry.tube(p(2.19+s*.37,4.64,s*.54),p(2.12+s*.48,3.96+s*.29,s*.66),.16,.11,dark,7);
    for(let i=0;i<9;i++) {
      const q=i/8;
      const end=p(-1.8-q*3,9.8-3.9*q,s*(3.4+q));
      masonry.tube(p(.77-q*1.53,5.04,s*.48),end,.52,.053,i%3===0?patina:metal,6);
    }
  }
}

/** @param {Lot} site @param {Sinks} sinks */
export function emitEastTeachingFour(site,sinks) {
  const {p,wing,box,solid,inscription,lamp,masonry}=house(site,sinks);
  const h=wing(-3,-9,62,21,11,'#cdc9bc',{storey:3.64,shade:.57,bay:4.8});
  wing(9,8,20,18,11,'#e0dacc',{storey:3.77,bay:3.1});
  wing(28,-9,14,19,7,limestone,{shade:.9});
  for(let col=-5;col<=0;col++) {
    box([col*6,h*.5,1.86],[.42,h+1.3,.71],white);
    for(let floor=2;floor<11;floor++)if((col+floor)%3)
      box([col*6+1.15,floor*3.64,2.35],[1.12,.62,.58],silver);
  }
  // The shallow bow is divided into turquoise curtain wall bays.
  for(let i=-5;i<=5;i++) {
    const a=i*.175,x=9+8*Math.sin(a),v=12.4+8*Math.cos(a);
    box([x,23,v],[1.47,37,1.4],i%3?'#46a5b9':'#53b8c4',a);
    box([x-.68*Math.cos(a),23,v+.719+.68*Math.sin(a)],[.073,37,.15],glass,a);
    for(let j=0;j<11;j++)box([x,5+j*3.6,v+.72],[1.58,.094,.2],glass,a);
  }
  box([9,2.4,18.61],[13.6,4.8,4.4],glass);
  box([9,4.76,20.5],[18.4,.51,6.4],white);
  solid(9,18.9,14,5,h);
  inscription('东院教四楼','TEACHING   04',9,9,5.64,21.24);
  for(const s of [-1,1])lamp(p(9+s*5,4.38,22.5));
  // Red arc and a small bronze ring on the forecourt plinth.
  box([-2,.94,35],[2.05,1.88,2.05],white);
  solid(-2,35,2.05,2.05,5.8);
  for(let i=0;i<18;i++) {
    const a=i*Math.PI/9;
    /** @param {number} t @param {number} r */
    const ring=(t,r)=>p(-2+r*Math.cos(t),3.87+r*Math.sin(t),35);
    if(i<4||i>=11)masonry.tube(ring(a,1.74),ring(a+Math.PI/9,1.74),.38,.49,'#c22539',7);
    masonry.tube(ring(a,.95),ring(a+Math.PI/9,.95),.107,.107,'#dfa646',5,false);
  }
}

/** @param {Lot} site @param {Sinks} sinks */
export function emitBaigangMall(site,sinks) {
  const {p,wing,box,stairs,solid,inscription,lamp}=house(site,sinks);
  const {w,depth}=site,front=depth*.39;
  const pink='#b95765';
  wing(0,0,w*.83,depth*.76,6,'#596d77',{glass:true,storey:5.3});
  wing(w*.19,-depth*.19,w*.27,depth*.41,24,'#9e9894',{shade:.66,bay:2.46});
  for(let i=0;i<7;i++)box([0,5.3*i+.28,front],[w*.88,1.6,5],i%2?silver:limestone);
  solid(0,front,w*.88,5,1.1);
  for(let i=-6;i<=6;i++){
    const x=i*w*.064;
    box([x,17,front+2.76],[.63,30,1.6],white);
    if(i%2&&Math.abs(i)>1)box([x,16,front+3.5],[8,12,.81],['#287978',pink,'#d89b48'][Math.abs(i)%3]);
    lamp(p(x,4.2,front+5));
  }
  const x=-w*.39;
  for(let i=0;i<=12;i++){
    const a=Math.PI*i/24,s=Math.sin(a),c=Math.cos(a);
    box([x-14*s,16,front-12+14*c],[2.18,32,3],i%4?'#758894':glass,-a);
    for(let j=1;j<=6;j++) box([x-16*s,5.3*j,front-12+16*c],[2.31,.76,2.4],j===1?pink:silver,-a);
  }
  solid(x-5,front-10,18,25,32);
  box([0,5.31,front+3.91],[w*.84,1.07,6.87],pink);
  box([0,12.4,front+3.4],[29,13,2],glass);
  box([0,19.4,front+4.1],[31,1.04,4.2],white);
  inscription('维佳佰港城','WEIJIA BAIGANG CITY',27,0,14,front+4.46);
  stairs(front+2.5,25,6);
  for(const s of [-1,1]){
    for(let j=0;j<4;j++){
      const u=s*(17+j*9.2),v=front+4.6;
      const color=['#138789','#d26244','#d8a547','#546694'][j];
      box([u,2.1,v],[8.9,4.2,.94],glass);
      for(const dx of [-4,-1.33,1.33,4])box([u+dx,1.92,v+.5],[.17,3.78,.16],silver);
      box([u,3.95,v+.81],[9.14,1.05,1.89],color);
      box([u,3.4,v+1.53],[9,.12,.13],'#fff0b3');
      const shop=(s===1?['茶饮','影院','电玩','书店']:['面馆','咖啡','花店','烘焙'])[j];
      inscription(shop,['B1','4F','3F','2F'][j],4.82,u,4.01,v+1.78);
      lamp(p(u,3.25,v+1.85));
      solid(u,v,8.9,.94,4.2);
    }
    const u=s*16;
    box([u,2.4,front+14],[2.6,4.8,.75],glass);
    box([u,4.5,front+14.4],[2.38,.38,.07],pink);
    inscription(s>0?'电玩  3F':'美食  B1','WEIJIA',2.54,u,3.18,front+14.39);
    solid(u,front+14,2.6,.75,4.8);
    lamp(p(u,3.55,front+15));
  }
  emitBaigangPlazaProps(site,sinks);
}

/** Small forecourt bollards, planters, seating, bins and bike racks off the street.
 * @param {Lot} site @param {Sinks} sinks */
function emitBaigangPlazaProps(site,sinks) {
  const {box,solid,p,scenery}=house(site,sinks);
  const stone='#cfc5b4',dark='#2f3942',wood='#9e6b43',steel='#7c8a94',shrub='#4c7648';
  // Stone/steel anti-vehicle bollards along the forecourt edge, keeping stairs & entrances clear.
  for(const u of [-48,-42,-36,-21,-14,14,24,34,42]) {
    box([u,.45,78.5],[.38,.9,.38],stone);
    box([u,.92,78.5],[.4,.08,.4],steel);
    solid(u,78.5,.55,.55,1.0);
  }
  // Raised plaza planter boxes.
  for(const [u,v] of [[-24,64],[24,64],[-44,67],[44,67]]) {
    box([u,.36,v],[3.2,.72,1.4],stone);
    box([u,.73,v],[2.8,.08,1.05],dark);
    box([u,.92,v],[2.6,.4,.9],shrub);
    solid(u,v,3.2,1.4,1.12);
  }
  // Outdoor cafe table & bench clusters.
  for(const [u,v] of [[-35,65],[-35,72],[34,65]]) {
    box([u,.72,v],[1.1,.08,1.1],wood);
    box([u,.36,v],[.18,.72,.18],dark);
    for(const s of [-1,1]) {
      box([u+s*.88,.42,v],[.42,.08,1.15],wood);
      box([u+s*.88,.21,v],[.36,.42,.9],dark);
    }
    solid(u,v,2.2,1.5,.9);
  }
  // Dual-bin plaza waste stations.
  for(const [u,v] of [[-21,58.5],[21,58.5],[-48,73],[45,73]]) {
    box([u,.52,v],[.9,1.04,.55],dark);
    box([u-.22,1.06,v],[.38,.08,.5],steel);
    box([u+.22,1.06,v],[.38,.08,.5],'#2d7d63');
    solid(u,v,.95,.6,1.1);
  }
  // Compact forecourt bike racks.
  for(const u of [-50,50]) {
    box([u,.05,62],[4.4,.08,.7],dark);
    for(let k=-2;k<=2;k++) {
      const rx=u+k*.9;
      scenery.tube(p(rx,.08,61.65),p(rx,.72,61.65),.045,.045,steel,6);
      scenery.tube(p(rx,.72,61.65),p(rx,.72,62.35),.045,.045,steel,6);
      scenery.tube(p(rx,.72,62.35),p(rx,.08,62.35),.045,.045,steel,6);
    }
    solid(u,62,4.5,1.6,1.0);
  }
}

/** Upgraded WHUT shuttle shelter preserving the exact 8.2x2.7 footprint,
 * solid collider, and two station sign inscriptions. Local -Z faces the road.
 * @param {Lot} site @param {Sinks} sinks */
export function emitCampusStation(site,sinks) {
  const {box,solid,p,inscription,lamp}=house(site,sinks);
  const dark='#2c3c44',steel='#4c5d62',teal='#12685e',wood='#a67245',cream='#f4ecda',glassTint='#5c8f99',tactile='#d9ae45';
  solid(0,0,8.0,2.6,3.5);
  // Chamfered stone waiting plinth + roadside yellow tactile edge strip
  box([0,.09,0],[8.0,.18,2.6],'#b8b1a3');
  box([0,.185,-1.18],[7.6,.02,.24],tactile);
  // 4 dark steel columns anchored on stone shoes
  for(const x of [-3.05,-1.05,1.05,3.05]){
    box([x,.24,.88],[.24,.12,.26],'#7b7a72');
    box([x,1.58,.88],[.13,2.80,.15],steel);
    box([x,2.92,.06],[.10,.12,1.95],steel);
  }
  // Light double-layer steel & warm timber canopy roof + teal fascia
  box([0,3.02,.04],[6.95,.18,2.62],dark);
  box([0,2.90,.04],[6.72,.05,2.42],wood);
  box([0,2.98,-1.24],[6.95,.24,.10],teal);
  box([0,2.84,-1.24],[6.90,.06,.12],cream);
  // Rear framed windbreak glass panels
  box([0,1.56,.90],[6.15,1.86,.06],glassTint);
  box([0,2.50,.90],[6.22,.10,.12],dark);
  box([0,.62,.90],[6.22,.10,.12],dark);
  // Integrated shuttle route-map & timetable showcase box (geometric, no extra textures)
  box([-1.95,1.60,.82],[1.55,1.35,.10],dark);
  box([-1.95,1.60,.76],[1.38,1.18,.04],cream);
  box([-1.95,2.04,.73],[1.26,.20,.03],teal);
  // Colored route diagram line + station dots inside showcase
  box([-1.95,1.56,.73],[1.10,.05,.02],'#1c7c7d');
  for(let i=-2;i<=2;i++)box([-1.95+i*.25,1.56,.72],[.07,.07,.025],i===0?'#d95f3c':'#f4ecda');
  for(let r=0;r<2;r++)box([-1.95,1.26-r*.16,.73],[1.05,.06,.02],'#5a686e');
  // Warm slatted timber bench with dark steel supports & armrest
  for(const lx of [-1.25,.85,2.15])box([lx,.39,.40],[.10,.42,.44],dark);
  for(let i=0;i<3;i++)box([.45,.62,.26+i*.14],[3.65,.06,.11],i===1?'#b88351':wood);
  box([.45,.62,.40],[.06,.09,.44],steel);
  // Side stainless waiting guardrails
  for(const sx of [-3.32,3.32]){
    box([sx,.70,.85],[.06,1.02,.06],steel);
    box([sx,.70,-.35],[.06,1.02,.06],steel);
    box([sx,1.06,.25],[.06,.06,1.26],steel);
    box([sx,.58,.25],[.04,.04,1.22],steel);
  }
  // Dual-bin campus recycling station on the east side
  box([3.62,.58,.52],[.58,.82,.42],dark);
  box([3.48,1.01,.52],[.26,.08,.40],'#2e7d63');
  box([3.76,1.01,.52],[.26,.08,.40],'#5b7382');
  // Standalone west shuttle pole & lightbox marker
  box([-3.68,1.72,-.78],[.12,3.12,.12],steel);
  box([-3.68,2.92,-.78],[.20,.96,.82],teal);
  box([-3.68,2.98,-.78],[.22,.36,.58],cream);
  box([-3.68,1.76,-.78],[.14,.92,.62],cream);
  for(let i=0;i<3;i++)box([-3.68,1.48+.20*i,-.78],[.16,.06,.48],i%2?dark:teal);
  // Rooftop lightbox mount for the two station roof sign inscriptions (no extra sign layers!)
  box([0,3.54,-1.07],[5.92,1.16,.08],dark);
  box([0,3.11,-1.07],[4.6,.10,.16],steel);
  inscription(site.name,'WHUT  /  SHUTTLE',5.7,0,3.54,-1.12,Math.PI);
  inscription(site.name,'WHUT  /  SHUTTLE',5.7,0,3.54,-1.02);
  // Flush canopy ceiling light strip housing + warm diffuser directly above lamp site (no floating light)
  box([0,2.86,0],[1.65,.06,.24],dark);
  box([0,2.825,0],[1.50,.03,.16],'#fff3cf');
  lamp(p(0,2.78,0));
}

/** @param {Lot} site @param {Sinks} sinks */
export function emitMafangshanGate(site,sinks) {
  const {box,solid,inscription,p,lamp}=house(site,sinks);
  for(const s of [-1,1]) {
    box([s*18,1.54,0],[16,3.08,1.7],white);
    box([s*18,.25,0],[16.25,.5,2.06],'#967d6a');
    box([s*11,2.3,0],[1.7,4.6,2.3],limestone);
    box([s*11,4.57,0],[2.4,.23,2.91],white);
    box([s*12,1.57,-3.2],[3.8,3.14,3.5],glass);
    box([s*12,3.18,-3.2],[4.32,.34,4.26],white);
    solid(s*18,0,16,2,4.6);
    solid(s*12,-3.2,3.8,3.5,3.4);
    lamp(p(s*11,4,1));
    const label=s<0?site.name:'武汉理工大学';
    inscription(label,'WUHAN UNIVERSITY OF TECHNOLOGY',11.6,18.8*s,1.8,.89);
    inscription(label,'WUHAN UNIVERSITY OF TECHNOLOGY',11.6,18.8*s,1.8,-.89,Math.PI);
  }
}
