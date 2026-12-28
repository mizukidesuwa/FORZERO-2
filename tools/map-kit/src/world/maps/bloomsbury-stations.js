// @ts-check
import { rgb, UP } from '../../core/math.js';
import { signSource } from '../../core/sign-source.js';
import { stations, stationBlocks } from '../../data/bloomsbury-stations.js';
import { frontageMaterial as finish } from '../../data/map-assets.js';
import { emitFanlight, emitFrontageCourse, faceNormal, localModel } from '../assets/index.js';
import { addLampSite, masonry, namedSign, plate, treeSites } from '../geometry.js';
import { reveal } from './bloomsbury-facades.js';
import { elevation } from './bloomsbury-terrain.js';

/** @typedef {import('./bloomsbury-layout.js').Layout} Layout
 * @typedef {ReturnType<typeof frame>} Frame */
const blue='#123978', red='#d73536', white='#fcf7e9', metal='#aab8b9', dark='#233139',
  glass='#456474', cream='#e2d5b7', tile='#85362e', slate='#43515d', brick='#a4523c';

/** @param {number} x @param {number} z @param {number} yaw */
function frame(x,z,yaw) {
  return {...localModel({x,z,yaw,y:elevation(x,z)},{scenery:masonry}),yaw};
}

/** @param {string} caption */
function lettering(caption) {
  return signSource(512,64,(ctx,w,h,mask)=>{
    ctx.fillStyle=mask?'#000':blue;
    ctx.fillRect(0,0,w,h);
    ctx.fillStyle=mask?'#fff':white;
    ctx.textAlign='center';
    ctx.font='bold 43px Arial, sans-serif';
    ctx.fillText(caption,w/2,48,w-24);
  },new Float32Array([...rgb(blue),...rgb(white)]));
}
const bar=lettering('UNDERGROUND');
const titles=new Map(stations.map(({id,enName})=>[id,lettering(enName.toUpperCase())]));

/** Red open ring with a double-sided projecting name bar.
 * @param {Frame} f @param {number} u @param {number} y @param {number} v */
function roundel(f,u,y,v,r=.72) {
  const {p,direction,box,yaw}=f;
  /** @param {number} i @param {number} radius @param {number} d */
  const pt=(i,radius,d)=>p(u+Math.cos(i*Math.PI/12)*radius,y+Math.sin(i*Math.PI/12)*radius,v+d);
  for(let i=0;i<24;i++){
    const a=pt(i,r,.05), b=pt(i+1,r,.05), c=pt(i+1,r,-.05), d=pt(i,r,-.05);
    const q=pt(i,r*.72,.05), s=pt(i+1,r*.72,.05), t=pt(i+1,r*.72,-.05), w=pt(i,r*.72,-.05);
    masonry.quad(a,b,s,q,red,direction(0,0,1));
    masonry.quad(d,w,t,c,red,direction(0,0,-1));
    masonry.quad(a,d,c,b,red,faceNormal(a,d,c));
    masonry.quad(q,s,t,w,red,faceNormal(q,s,t));
  }
  box([u,y,v],[r*2.59,r*.51,.135],blue);
  for(const side of [-1,1])plate(bar,p(u,y,v+side*.081),r*2.54,r*.48,yaw+(side<0?Math.PI:0));
}

/** Closed glass frontage, with hardware and a lit soffit above the pavement.
 * @param {Frame} f @param {string} id @param {number} width */
function entrance({box,p,yaw},id,width,projection=1.25,trim=metal,raise=0) {
  const count=2*Math.max(1,Math.round(width/2.5)), pitch=(width-.24)/count;
  box([0,1.45,.063],[width,3.48,.16],dark);
  for(let i=0;i<count;i++){
    const u=(i-(count-1)/2)*pitch;
    box([u,1.44,.159],[pitch-.035,3.21,.054],trim);
    box([u,1.39,.195],[pitch-.121,2.51,.04],i%2?glass:'#3e5966');
    box([u,2.86,.195],[pitch-.121,.27,.04],'#698694');
    box([u,1.48,.224],[pitch-.11,.059,.022],'#d1d8cc');
    box([u+(i%2?-1:1)*(pitch/2-.15),1.13,.254],[.047,.61,.069],white);
  }
  for(const side of [-1,1])box([side*(width/2-.07),1.49,.12],[.21,3.56,.32],trim);
  if(raise>0){
    box([0,3.15+raise/2,.068],[width,raise,.14],metal);
    for(let i=0;i<count;i++)
      box([(i-(count-1)/2)*pitch,3.15+raise/2,.158],[pitch-.078,raise-.1,.086],glass);
  }
  box([0,3.29+raise,projection*.5],[width+.45,.26,projection+.08],dark);
  box([0,3.53+raise,projection],[width+.42,.62,.14],blue);
  box([0,3.88+raise,projection*.49],[width+.55,.11,projection+.29],trim);
  const sign=titles.get(id);
  if(sign)plate(sign,p(0,3.53+raise,projection+.089),Math.min(width+.3,6.25),.57,yaw);
  box([0,3.138+raise,projection*.51],[width*.78,.05,.21],'#ffebbe');
  addLampSite(p(0,3.05+raise,projection*.51));
}

// Heights below describe the street-facing eaves. The train shed and
// pavilion do not share the storey count of the adjacent offices.
/** @param {number} id @param {number} fallback */
function skin(id,fallback) {
  switch(id){
    case 310882263:return {paint:'#7e9daa',family:finish.curtainWall,top:31};
    case 95023723:return {paint:cream,family:finish.stone,top:17};
    case 227879539:return {paint:'#94634a',family:finish.gallery,top:16};
    case 230341556:return {paint:'#985039',family:finish.sash,top:21};
    case 232225105:return {paint:tile,family:finish.brickwork,top:10.6};
    case 4960746:return {paint:'#718794',family:finish.steel,top:14};
    case 4256246:return {paint:'#905338',family:finish.arcade,top:23};
    case 15694166:return {paint:brick,family:finish.roundHead,top:24};
    case 260720558:return {paint:'#c4a064',family:finish.arcade,top:10};
    case 303377742:return {paint:'#73959e',family:finish.curtainWall,top:4.7};
    case 80888198:return {paint:cream,family:finish.stone,top:8.1};
    case 628699078:return {paint:'#719199',family:finish.curtainWall,top:4.65};
    default:return {paint:'#d6cdb7',family:finish.stone,top:fallback};
  }
}

/** Long office elevations above the station. Keep the street-level glazing
 * inside the survey, grouped between brushed metal piers and a stone base.
 * @param {ReturnType<typeof localModel>} model @param {number} w @param {number} low
 * @param {number} bays @param {number} first */
function officeBase({p,box,direction},w,low,bays,first) {
  const pitch=w/bays, face={point:p,normal:direction(0,0,1)};
  const floor=low+.69, head=first-.41, centre=w/2;
  const doors=bays>=15 ? 4-bays%2 : 0;
  const wing=(bays-doors)/2;
  masonry.quad(p(0,low,0),p(w,low,0),p(w,floor,0),p(0,floor,0),dark,face.normal);
  masonry.quad(p(0,head,0),p(w,head,0),p(w,first,0),p(0,first,0),slate,face.normal);
  box([centre,first,.083],[w,.135,.21],metal);
  /** @param {number} from @param {number} count */
  function windows(from,count) {
    const groups=Math.max(1,Math.round(count/4));
    for(let i=0;i<groups;i++) {
      const a=Math.round(count*i/groups), b=Math.round(count*(i+1)/groups);
      const span=(b-a)*pitch, mid=(from+(a+b)/2)*pitch, sill=floor+.39;
      const r=reveal(p,mid,span/2-.23,sill,head,-.38,.13,'#6f7977');
      emitFrontageCourse({face,left:mid-r,right:mid+r,base:sill,top:head,bays:b-a,
        floors:1,family:finish.curtainWall,color:'#517383',offset:-.38},{masonry});
      const l=mid-span/2, h=mid+span/2;
      masonry.quad(p(l,floor,0),p(h,floor,0),p(h,sill,0),p(l,sill,0),'#817b71',face.normal);
      box([mid,sill,.07],[span,.085,.16],'#ada99e');
      for(const s of [-1,1])box([mid+s*(span/2-.115),(head+sill)/2,.043],
        [.23,head-sill,.144],metal);
    }
  }
  if(!doors) { windows(0,bays); return; }
  windows(0,wing);
  windows(wing+doors,wing);
  const radius=doors*pitch/2, back=-1.12;
  const r=reveal(p,centre,radius,floor,head,back,.59,'#a17c5e');
  emitFrontageCourse({face,left:centre-r,right:centre+r,base:floor,top:head,bays:3,
    floors:1,family:finish.shop,color:dark,offset:back},{masonry});
  for(const s of [-1,1]) {
    const u=centre+s*.59;
    box([u,floor+1.23,back+.04],[1.18,2.46,.066],dark);
    box([u,floor+1.23,back+.09],[1.04,2.23,.042],glass);
    box([u,floor+1.3,back+.12],[1.05,.084,.04],metal);
    box([centre+s*.125,floor+1.21,back+.17],[.047,.75,.09],cream);
  }
  box([centre,head-.11,.8],[2*radius+.88,.23,1.72],dark);
  box([centre,head+.04,.85],[2*radius+1,.1,1.84],'#c29566');
}

/** Survey triangles preserve holes and the same footprint as buildingAt.
 * @param {Layout['lots'][number]} lot */
function envelope({block,low,roof}) {
  const {paint,top,family}=skin(block.id,roof-low);
  const y=low+.55+top;
  const {points,faces,walls}=block;
  for(let i=0;i<faces.length;i+=3){
    const [a,b,c]=faces.slice(i,i+3).map(k=>[points[k][0],y,points[k][1]]);
    if((b[0]-a[0])*(c[2]-a[2])>(c[0]-a[0])*(b[2]-a[2]))masonry.triangle(a,c,b,slate,UP);
    else masonry.triangle(a,b,c,slate,UP);
  }
  for(const [index,ring] of walls.entries()){
    const area=ring.reduce((s,[x,z],i)=>{
      const [u,v]=ring[(i+1)%ring.length];
      return s+x*v-z*u;
    },0);
    for(let i=0;i<ring.length;i++){
      const a=ring[i],b=ring[(i+1)%ring.length];
      const [[x,z],[u,v]]=(area>0)===(index===0)?[b,a]:[a,b];
      const w=Math.hypot(u-x,v-z);
      if(!w)continue;
      const yaw=Math.atan2(z-v,u-x);
      const model=localModel({x,z,yaw},{scenery:masonry});
      const {p,direction}=model;
      const normal=direction(0,0,1);
      if(w<1.7 || family===finish.brickwork){
        masonry.quad(p(0,low,0),p(w,low,0),p(w,y,0),p(0,y,0),paint,normal);
      } else {
        const bays=Math.max(1,Math.round(w/2.8)),floors=Math.max(1,Math.round(top/3.8));
        const office=block.kind==='office' && family===finish.curtainWall && bays>=9 && floors>1;
        const base=office?low+4.77:low;
        if(office)officeBase(model,w,low,bays,base);
        emitFrontageCourse({face:{point:p,normal},left:0,right:w,base,top:y,offset:0,
          bays,floors:office?floors-1:floors,family,color:paint},{masonry});
      }
    }
  }
}

/** A blade projecting at right angles to the façade, readable from both directions.
 * @param {Frame} f @param {number} u */
function blade({box,p,yaw},u,h=4.9) {
  box([u,h,.59],[.13,.14,1.2],dark);
  const [x,y,z]=p(u,h,1.22);
  const f=frame(x,z,yaw+Math.PI/2);
  roundel(f,0,y-elevation(x,z),0);
}

function eustonSquare() {
  // Gower Street: two glazed faces meet at the return over entrance A.
  const gate=frame(-170.94,-149.59,.52);
  entrance(gate,'euston-square',4.38,2.89);
  const f=frame(-177.4,-155.15,-1.036);
  const {p,box}=f;
  for(let i=0;i<6;i++){
    const u=(i-2.5)*3.23;
    box([u,4.3,.042],[3.19,9.24,.15],i%2?'#5c7c8c':'#628492');
    box([u,4.3,.15],[.071,9.16,.12],metal);
    masonry.tube(p(u-1.58,-.23,.15),p(u-1.58,9.28,.15),.16,.16,'#d1dad7',8);
    for(const h of [1.2,2.87,5.18,7.3,8.92])box([u,h,.171],[3.23,.066,.105],metal);
    if(!(i%2))for(const side of [-1,1])
      masonry.tube(p(u-side*1.51,5.2,.24),p(u+side*1.51,8.91,.24),.069,.069,metal,6,false);
  }
  for(const y of [4.98,9.13,15.55,22.2,28.85])box([0,y,.18],[19.65,.29,.56],'#becbcd');
  // The roundel is carried by the steel frontage above the pavement.
  blade(f,8.83,5.34);
  roundel(f,6.18,6.55,.47,.95);
  const title=titles.get('euston-square');
  if(title)plate(title,p(5.19,3.73,.422),6.52,.68,f.yaw);
  box([5.19,3.73,.31],[6.74,.78,.16],blue);
  box([5.19,4.27,.76],[7.1,.16,1.62],metal);
  for(const u of [2.1,4.12,6.14,8.16])box([u,1.58,.29],[.105,3.28,.14],metal);
  for(const u of [3.11,5.13,7.15]){
    box([u,1.61,.266],[1.88,3.31,.091],glass);
    box([u,1.33,.345],[1.87,.058,.044],white);
  }
  const north=frame(-192,-203.8,-.994);
  entrance(north,'euston-square',4.6,1.24,cream);
  blade(north,1.5);
}

/** Leslie Green's oxblood tiles, projecting cornice and fanlights.
 * @param {Frame} f @param {number} width @param {number} bays */
function faience({p,box,yaw},width,bays) {
  const pitch=bays===4?5.08:width/bays;
  box([0,5.12,.006],[width,10.91,.11],tile);
  for(let i=1;i<23;i++)box([0,i*.456,.07],[width,.025,.034],'#a54736');
  for(let i=0;i<bays;i++){
    const u=(i-(bays-1)/2)*pitch+(bays===4&&i%3===0?(i?1.85:-1.85):0);
    const [x,y,z]=p(u,6.26,.154);
    emitFanlight({x,y,z,yaw,width:pitch-.95,height:2.55,stone:'#b4513c'},{masonry});
    box([u,5.59,.124],[pitch-.95,1.38,.106],glass);
    for(let j=-2;j<=2;j++)box([u+j*(pitch-.95)/5,5.57,.202],[.071,1.4,.059],metal);
    box([u,8.87,.128],[.49,.76,.28],'#a54434');
  }
  const divisions=bays===4?[-13.69,-12,-6.93,-5.08,0,5.08,6.93,12,13.69]:
    Array.from({length:bays+1},(_,i)=>(i/bays-.5)*(width-.42));
  for(const u of divisions){
    box([u,6.94,.087],[.45,5.53,.27],'#792e28');
    for(const y of [4.54,6.1,9.42])box([u,y,.168],[.62,.24,.36],'#a74a39');
  }
  if(bays===4)for(const u of [-12.86,-6,6,12.86]){
    masonry.tube(p(u,7.02,.11),p(u,7.02,.39),.72,.67,'#a54b38',12);
    masonry.tube(p(u,7.02,.36),p(u,7.02,.412),.49,.49,glass,12);
    box([u,7.02,.438],[.068,.92,.044],metal);
  }
  for(let i=0;i<width;i+=.52)box([i+.17-width/2,10.24,.11],[.16,.21,.31],tile);
  for(const y of [4.45,4.79,6.22,9.52,9.88,10.53])box([0,y,.225],[width+.24,.19,.54],'#9d4135');
}

function tubeHouses(){
  const russell=frame(598.3,96.1,-2.774);
  faience(russell,27.86,4);
  entrance(frame(604.85,93.56,-2.774),'russell-square',10.4,1.37,dark);
  blade(russell,-12.67);
  russell.box([2.58,3.43,.28],[3.72,.82,.14],dark);
  plate(namedSign('BERNARD STREET','CAMDEN     WC1',white,dark),russell.p(2.58,3.43,.377),3.62,.72,russell.yaw);
  for(const u of [2.54,9.47]){
    russell.box([u,1.93,.111],[4.32,3.84,.093],dark);
    for(let i=-1;i<=1;i++)russell.box([u+i*1.35,2.04,.174],[1.26,3.23,.052],glass);
  }
  const goodge=frame(-100.05,383,2.157);
  faience(goodge,16.8,3);
  entrance(frame(-102.59,379.17,2.157),'goodge-street',6.61,1.56,dark);
  blade(goodge,7.53);
  for(const u of [-5.43,-2.67,.09]){
    goodge.box([u,2,.117],[2.62,4,.108],dark);
    goodge.box([u,2.14,.19],[2.46,3.19,.073],glass);
  }
  const warren=frame(-352.6,-69.85,1.951);
  for(const [x,z,yaw,w] of [[-352.6,-69.85,1.951,13.5],[-351.55,-60.15,1.173,7.55],[-356.9,-55.4,.322,8.27]]){
    const {box}=frame(x,z,yaw);
    box([0,2.1,.046],[w,4.78,.14],cream);
    for(const h of [4.2,4.62,8.38,12.13,15.82])box([0,h,.154],[w+.14,.29,.39],cream);
    for(let i=-1;i<=1;i++)box([w*i*.326,2,.116],[w*.28,3.47,.06],dark);
  }
  entrance(warren,'warren-street',10.3,1.38,cream);
  entrance(frame(-357.9,-55.05,.322),'warren-street',4.91,.96,cream);
  for(const side of [-1,1])blade(warren,side*5.3,4.98);
  roundel(frame(-351.55,-60.15,1.173),0,5.93,.48,1.15);
  const holborn=frame(898.35,737.78,-1.225);
  entrance(frame(899.89,737.26,-1.225),'holborn',10.3,2.64,cream);
  for(const u of [-3.6,3.6])shopGlass(holborn,u,3.45);
  entrance(frame(903.8,711.7,-3.04),'holborn',7.82,1.16,cream);
  for(const u of [-5.46,5.46])blade(holborn,u,4.92);
  for(const u of [-15,-10,-5.58,5.58,10,15]){
    holborn.box([u,10.38,.084],[.84,21.1,.29],cream);
    holborn.box([u,5.07,.3],[1.03,.4,.48],cream);
  }
}

/** Flanking exterior windows at the sides of recessed doorways.
 * @param {Frame} f @param {number} u @param {number} width */
function shopGlass({box},u,width){
  box([u,1.41,.08],[width,3.47,.191],dark);
  for(const side of [-1,1])box([u+side*width/4,1.58,.189],[width*.46,2.84,.074],glass);
  box([u,2.35,.247],[width,.077,.062],metal);
}

function pavilions(){
  // Great Portland Street stands on a traffic island. Its slate mansard
  // follows the curved perimeter above the cream tiled upper storey.
  const portland=frame(-757.35,29.1,0);
  const {p}=portland;
  /** @param {number} k @param {number} r @param {number} y */
  const hip=(k,r,y)=>p(Math.sin(k*Math.PI/12)*10.18*r,y,Math.cos(k*Math.PI/12)*12.7*r);
  for(let i=0;i<24;i++){
    const a=hip(i,1.025,7.87),b=hip(i+1,1.025,7.87),c=hip(i+1,.78,10.65),d=hip(i,.78,10.65);
    masonry.quad(a,b,c,d,slate,faceNormal(a,b,c));
    masonry.triangle(p(0,10.65,0),d,c,slate,UP);
    masonry.tube(a,b,.19,.19,cream,6,false);
  }
  entrance(frame(-748.56,29.4,1.57),'great-portland-street',6.8,2.65,cream);
  entrance(frame(-757.3,18.33,Math.PI),'great-portland-street',6.9,2.65,cream);
  for(const u of [-2.91,2.91]){
    shopGlass(frame(-757.3,16.51,Math.PI),u,2.1);
    shopGlass(frame(-746.94,29.4,1.57),u,2.1);
  }
  roundel(frame(-757.3,16.5,Math.PI),0,5.54,.27,.96);
  roundel(frame(-747,29.4,1.57),0,5.6,.38,.96);

  const kings=frame(641.85,-714.45,2.156);
  entrance(kings,'kings-cross-st-pancras',8.42,1.09);
  kings.box([0,4.71,-6.75],[10.8,.33,14.4],metal);
  for(const side of [-1,1]){
    for(let i=0;i<7;i++)kings.box([side*5,2.2,-i*2.24],[.1,4.89,.18],metal);
    roundel(kings,side*3.91,5.49,-.26);
  }
  // Faceted glazed roofs at the two ends of the Centre Point plaza.
  for(const [x,z,yaw] of [[204.46,856.09,-2.94],[215.47,901.55,.202]]){
    const f=frame(x,z,yaw);
    entrance(f,'tottenham-court-road',6.25,2.11);
    const a=f.p(-4.41,6.72,1.55),b=f.p(4.41,5.71,1.55),c=f.p(4.39,4.56,-13.51),d=f.p(-4.4,4.56,-13.51);
    const base=f.p(-4.41,4.03,1.55),end=f.p(4.41,4.03,1.55);
    masonry.triangle(a,b,c,'#9ab8bd',faceNormal(a,b,c));
    masonry.triangle(a,c,d,'#67909f',faceNormal(a,c,d));
    masonry.quad(base,end,b,a,'#7698a5',f.direction(0,0,1));
    masonry.triangle(a,d,base,glass,f.direction(-1,0,0));
    masonry.triangle(b,end,c,glass,f.direction(1,0,0));
    for(const [m,n] of [[a,b],[b,c],[d,a],[a,c],[base,a],[end,b]])
      masonry.tube(m,n,.077,.077,metal,5,false);
    roundel(f,0,5.12,1.74,.87);
  }
}

/** Exterior railings at the head of an open-air stair. The closed gate
 * stops at street level. Never cut a hole in the terrain or add a tunnel.
 * @param {Layout} layout @param {string} id @param {number} yaw @param {number} length */
function stairHead(layout,id,yaw,length) {
  const site=stations.find(s=>s.id===id);
  if(!site)return;
  // Leave the full road buffer around the end of the approach footway.
  const setback=id==='chancery-lane'?1.7:0;
  const f=frame(site.doorX-setback*Math.sin(yaw),site.doorZ-setback*Math.cos(yaw),yaw);
  length-=setback;
  const {p,box}=f;
  const half=1.19;
  /** @param {number} u @param {number} v */
  function contact(u,v){
    const [x,,z]=p(u,0,v);
    if(!layout.inBounds(x,z)||layout.paved(x,z,.08))return;
    treeSites.push({x,z,kind:'station'});
  }
  for(const side of [-1,1]){
    const u=side*half;
    box([u,.15,-length/2],[.105,.51,length],dark);
    box([u,1.15,-length/2],[.14,.1,length+.08],metal);
    for(let j=0;j<=12;j++){
      const v=-length*j/12;
      box([u,.52,v],[.153,1.26,.098],dark);
      contact(u,v);
    }
    box([u,1.65,0],[.145,3.73,.145],dark);
    box([u,.16,0],[.25,.53,.25],slate);
  }
  for(const v of [-length,-.52]){
    for(const y of [.25,1.13])box([0,y,v],[half*2,.105,.095],dark);
    for(let i=-5;i<=5;i++){
      box([i*.2,.65,v],[.053,1.23,.056],dark);
      if(i%2===0)contact(i*.2,v);
    }
  }
  box([0,2.87,0],[half*2+.11,.41,.13],blue);
  const title=titles.get(id);
  if(title)plate(title,p(0,2.87,.083),half*2,.39,yaw);
  roundel(f,0,3.79,0,.73);
}

/** Clock face on a vertical wall. @param {Frame} f @param {number} h @param {number} r */
function clock({p,box},h,r) {
  masonry.tube(p(0,h,0),p(0,h,.22),r*1.12,r*1.12,dark,24);
  masonry.tube(p(0,h,.21),p(0,h,.26),r,r,white,24);
  for(let i=0;i<12;i++){
    const a=i*Math.PI/6;
    box([Math.sin(a)*r*.83,h+Math.cos(a)*r*.83,.28],[r*.051,r*.16,.05],dark,0,-a);
  }
  for(const [u,v] of [[.53,.45],[-.42,.22]])masonry.tube(p(0,h,.35),p(u*r,h+v*r,.35),r*.055,r*.036,dark,6);
}

function kingsCross(){
  const f=frame(671.5,-769.55,-.044);
  const {p,box,yaw}=f;
  const buff='#cfaa70';
  // Cubitt's two shed arches. The central clock is the axis of symmetry.
  box([0,16.26,-4.4],[67.35,16.13,8.85],buff);
  box([0,24.43,-4.42],[68,.54,9.21],cream);
  box([0,4.14,.82],[66.9,.46,1.86],slate);
  box([0,4.39,1.75],[67.04,.12,.12],metal);
  box([0,3.74,.075],[5.31,8.24,.34],buff);
  for(const h of [.22,3.84,7.71])box([0,h,.218],[5.68,.38,.4],cream);
  for(const side of [-1,1]){
    const u=side*16.59;
    box([u,1.69,.026],[28.48,4.48,.174],dark);
    for(let i=-5;i<=5;i++){
      const k=u+i*2.53;
      if(side>0&&Math.abs(k-14.2)<7.44)continue;
      box([k,1.87,.13],[2.34,3.62,.115],glass);
      box([k,2.81,.204],[2.34,.11,.088],metal);
      box([k+1.26,1.77,.13],[.14,4.17,.27],metal);
    }
    const [x,y,z]=p(u,9.08,.26);
    emitFanlight({x,y,z,yaw,width:28.14,height:13.35,stone:cream},{masonry});
    box([u,6.72,.12],[28.13,4.74,.22],glass);
    for(let j=-8;j<=8;j++){
      const h=4.74+13.35*Math.sqrt(1-(j/9)**2);
      box([u+j*1.56,4.35+h/2,.362],[.16,h,.17],dark);
    }
    for(let j=0;j<6;j++)box([u,9.07+2.1*j,.364],[28.12*Math.sqrt(1-(j*2.1/13.35)**2),.13,.15],dark);
    box([side*32.65,12,.094],[1.75,24,.32],buff);
    box([side*32.65,24.64,.09],[2.05,.67,.54],cream);
    // The upper part of each barrel roof emerges behind the brick wall.
    for(let j=0;j<16;j++){
      const a=j*Math.PI/16,b=(j+1)*Math.PI/16;
      const m=p(u+14*Math.cos(a),9+14*Math.sin(a),-8.6);
      const n=p(u+14*Math.cos(b),9+14*Math.sin(b),-8.6);
      const q=p(u+14*Math.cos(b),9+14*Math.sin(b),-123);
      const r=p(u+14*Math.cos(a),9+14*Math.sin(a),-123);
      masonry.quad(m,r,q,n,j%2?slate:'#66828d',faceNormal(m,r,q));
    }
  }
  box([0,20,-3.32],[5.55,25,7.26],buff);
  for(const h of [22.47,25.42,31.29,32.58])box([0,h,-3.34],[6.27,.64,7.92],cream);
  box([0,33.25,-3.34],[5.95,.88,7.56],slate);
  masonry.tube(p(0,33.54,-3.32),p(0,37.71,-3.32),.14,.075,dark,7);
  const [cx,,cz]=p(0,0,.39);
  clock(frame(cx,cz,yaw),28.51,2.14);
  entrance(frame(685.7,-769,-.044),'kings-cross',12.67,1.79);
}

function pancras(){
  // Red brick hotel and the pointed roof of its clock tower on Pancras Road.
  const f=frame(584.5,-676.15,.453);
  const {box,p,yaw}=f;
  box([0,30,0],[9.53,32,8.72],brick);
  for(const h of [24.6,27.68,34.61,36.46,44.62,46.15])box([0,h,0],[10.23,.68,9.44],cream);
  for(let i=0;i<4;i++){
    const a=i*Math.PI/2;
    const [x,,z]=p(4.8*Math.sin(a),0,4.41*Math.cos(a));
    const face=frame(x,z,yaw+a);
    clock(face,40.48,2.73);
    for(const u of [-2.39,0,2.39]){
      face.box([u,31.22,.17],[1.18,5.25,.43],dark);
      face.box([u,33.97,.28],[1.44,.27,.45],cream);
    }
  }
  for(const u of [-4.72,4.72])for(const v of [-4.34,4.34]){
    box([u,34.81,v],[1.49,29.41,1.52],brick);
    masonry.tube(p(u,49.4,v),p(u,55.62,v),1.23,.04,slate,8);
  }
  masonry.tube(p(0,46.3,0),p(0,62.12,0),6.78,.22,slate,8);
  masonry.tube(p(0,61.8,0),p(0,65.13,0),.16,.04,cream,6);
  for(const [x,z,turn,width] of [[565.7,-666.85,.453,66.4],[517.1,-646.4,.306,39.2],[458.65,-634.7,-1.41,68.2]]){
    const wing=frame(x,z,turn);
    for(const h of [5.7,10.1,14.68,19.2,23.6])wing.box([0,h,.15],[width,.36,.47],cream);
    for(let i=1;i<width;i+=5.3){
      const u=i-width/2;
      wing.box([u,13,.081],[.66,24.2,.36],brick);
      wing.box([u,24.98,.05],[.88,.44,.57],cream);
      masonry.tube(wing.p(u,25.16,.05),wing.p(u,27.02,.05),.51,.038,slate,5);
    }
    wing.box([0,24.82,-4.95],[width,2.43,10.44],slate);
  }
  const front=frame(535.8,-652.3,.384);
  entrance(front,'st-pancras',7.09,1.73,cream);
  const [x,y,z]=front.p(0,4,.48);
  emitFanlight({x,y,z,yaw:front.yaw,width:7.18,height:3.97,stone:cream},{masonry});
}

function euston(){
  const f=frame(-11.9,-422.74,.579);
  for(let i=-12;i<=12;i++){
    const u=i*3.01;
    const door=(i>=-9&&i<=-5)||(i>=2&&i<=5);
    const h=door?9.78:13.74;
    f.box([u,13.55-h/2,.096],[2.92,h,.217],i%2?glass:'#526e7c');
    f.box([u+1.46,13.55-h/2,.19],[.097,h,.22],metal);
  }
  for(const y of [3.6,6.52,9.61,12.57])f.box([0,y,.27],[75.48,.19,.31],metal);
  f.box([0,13.89,-.12],[76.2,1.81,1.56],'#d7d6cb');
  f.box([0,4.07,1.16],[75.89,.49,2.6],slate);
  // The third-person camera starts under this span at 3.21 m above the
  // threshold. Keep the soffit above the view and the signage on the plaza.
  entrance(frame(-29.89,-412.96,.579),'euston',12.15,5.2,metal,1.66);
  for(const u of [-4.05,4.05])shopGlass(frame(-29,-411.6,.579),u,4.26);
  entrance(frame(-3.1,-428.4,.579),'euston',6.84,2.6);
  roundel(f,10.32,5.41,.66,1.09);
}

/** Street elevations only. No station mesh opens a route below ground.
 * @param {Layout} layout */
export function buildStations(layout) {
  for(const lot of layout.lots)if(stationBlocks.has(lot.block.id))envelope(lot);
  eustonSquare();
  tubeHouses();
  pavilions();
  stairHead(layout,'oxford-circus',-2.085,5.16);
  stairHead(layout,'chancery-lane',-1.764,5.32);
  euston();
  kingsCross();
  pancras();
}
