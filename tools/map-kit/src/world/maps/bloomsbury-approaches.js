// @ts-check
import { signSource } from '../../core/sign-source.js';
import { frontageMaterial as finish } from '../../data/map-assets.js';
import { emitCantedBay, emitFanlight, emitFrontageCourse } from '../assets/index.js';
import { addLampSite, masonry, namedSign, plate } from '../geometry.js';
import { elevation } from './bloomsbury-terrain.js';

/** @typedef {import('./bloomsbury-facades.js').Wall} Wall
 * @typedef {import('./bloomsbury-facades.js').Lot} Lot */

const pale='#e1d9c5', stone='#bcaf99', metal='#334650', dark='#243039', glass='#415d67';

/** @param {Wall} face @param {number} u @param {number} y @param {number} span
 * @param {string} title @param {string} sub */
function plaque({point,yaw},u,y,span,title,sub,offset=.28,paint=dark) {
  masonry.box(point(u,y,offset),[span+.13,span*.2+.09,.10],paint,yaw);
  plate(namedSign(title,sub,paint,'#fff9eb'),point(u,y,offset+.072),span,span*.2,yaw);
}

/** @param {Wall} face @param {number} u @param {number} y @param {number} w */
function pair({point,panel,yaw},u,y,w) {
  panel(y-.07,y+2.99,metal,u-w*.5,u+w*.5,.116);
  for(const s of [-1,1]){
    const mid=u+s*w*.25;
    panel(y+.09,y+2.77,glass,mid-w*.227,mid+w*.227,.144);
    panel(y+1.27,y+1.37,pale,mid-w*.227,mid+w*.227,.159);
    masonry.box(point(u+s*.137,y+1.12,.216),[.04,.84,.091],'#c1c2b4',yaw);
  }
}

const exitGuide=signSource(768,144,(ctx,w,h)=>{
  ctx.fillStyle='#1f3646';ctx.fillRect(0,0,w,h);
  ctx.fillStyle='#efd88c';ctx.fillRect(0,0,w,8);
  ctx.beginPath();ctx.moveTo(24,76);ctx.lineTo(79,25);ctx.lineTo(79,58);
  ctx.lineTo(149,58);ctx.lineTo(149,94);ctx.lineTo(79,94);ctx.lineTo(79,127);ctx.fill();
  ctx.fillStyle='#fff5de';ctx.font='bold 64px Arial';ctx.fillText('EUSTON ROAD',181,72,560);
  ctx.font='bold 39px Arial';ctx.fillText('GORDON STREET   /   UCL',182,122,562);
});

// The one-storey survey block opposite the concourse has no confirmed tenant.
// The street names on its north face are in-game wayfinding to the east path.
/** @param {Wall} face @param {Lot} lot */
function forecourt(face,{roof,low}) {
  const {point,panel,width,yaw}=face;
  const mid=width/2,head=roof-.48,base=elevation(face.x,face.z);
  panel(low,roof,metal);
  masonry.box(point(mid,base+.17,.075),[width,.57,.16],stone,yaw);
  for(let i=0;i<6;i++){
    const left=i*width/6,right=(i+1)*width/6;
    if(yaw<-2 && (i===2||i===3)){
      pair(face,(left+right)/2,base,right-left-.077);
      continue;
    }
    const c=(left+right)/2;
    panel(base+.42,head,['#425a68','#4e6770','#5c7177'][i%3],left+.059,right-.059,.045);
    panel(base+2.36,head-.14,'#87a2ac',left+.082,right-.082,.067);
    for(const y of [base+.77,base+2.29])
      masonry.box(point(c,y,.097),[right-left,.095,.097],dark,yaw);
    masonry.box(point(c,base+1.52,.09),[.052,1.51,.095],metal,yaw);
    masonry.box(point(left+.028,(low+head)/2,.131),[.093,head-low,.19],dark,yaw);
    if(i===0 || i===5){
      for(let j=0;j<5;j++)masonry.box(point(c+(j-2)*.24,base+1.39,.167),
        [.129,1.99,.123],j%2?'#a67953':'#bc946a',yaw);
    }
  }
  masonry.box(point(mid,roof,.19),[width+.77,.22,.81],pale,yaw);
  masonry.box(point(mid,head,.55),[width+2.24,.16,1.17],metal,yaw);
  if(yaw<-2) {
    masonry.box(point(mid,head-.38,1.146),[6.49,1.27,.164],dark,yaw);
    plate(exitGuide,point(mid,head-.38,1.25),6.38,1.19,yaw);
    for(const s of [-1,1]){
      masonry.box(point(mid+s*3.84,head-.12,.75),[1.21,.087,.25],'#ffe2a2',yaw);
      addLampSite(point(mid+s*3.84,head-.22,.75));
    }
  }
}

/** Small architectural study models and drawings behind the corner glazing.
 * @param {Wall} face @param {number} u @param {number} y @param {number} span @param {number} index */
function studioWindow({point,panel,yaw},u,y,span,index){
  const r=span*.43;
  panel(y+.52,y+2.96,index%2?'#475d65':'#5f716e',u-r,u+r,.11);
  for(const height of [.5,2.98]){
    masonry.box(point(u,y+height,.124),[span*.95,.115,.168],metal,yaw);
  }
  if(index%3===0){
    // Pins, a neutral mounting board and a drawn elevation.
    panel(y+.91,y+2.68,pale,u-.78,u+.78,.139);
    panel(y+1.23,y+2.41,'#799698',u-.68,u+.68,.155);
    for(let j=-3;j<=3;j++){
      const x=u+j*.177;
      panel(y+1.23,y+(j<0?1.78:2.11),'#e0b078',x-.073,x+.073,.17);
    }
    panel(y+1.07,y+1.14,metal,u-.68,u+.22,.16);
  }else if(index%3===1){
    masonry.box(point(u,y+.86,.164),[span*.77,.53,.148],'#aa8968',yaw);
    for(let j=0;j<6;j++){
      const h=.37+.158*((j*7+index)%6);
      masonry.box(point(u+(j-2.5)*span*.104,y+1.12+h/2,.172),[span*.095,h,.097],j%3===0?'#b96946':pale,yaw);
    }
  }else{
    for(const side of [-1,1])
      masonry.box(point(u+side*.32,y+1.74,.14),[.071,2.4,.12],'#789196',yaw);
  }
}

// East and West lodges, Portland stone piers facing into Euston Grove.
// Door axes from OSM nodes 10762048778 / 10762048783. No pub names.
/** @param {Wall} face @param {Lot} lot */
function lodge(face,{roof,low,block}) {
  const {point,panel,width,yaw,normal}=face;
  const mid=width*.5, y=elevation(face.x,face.z);
  const door=block.id===93710880?normal[0]>.78:normal[0]<-.78;
  panel(low,roof,pale);
  for(const h of [y+.29,y+4.33,roof-1.53,roof-.57,roof-.15])
    masonry.box(point(mid,h,.093),[width+.51,.26,.33],stone,yaw);
  for(const s of [-1,1]){
    const u=mid+s*(mid-.63);
    masonry.box(point(u,(roof-1.5+low)/2,.063),[.78,roof-1.5-low,.31],pale,yaw);
    for(const h of [y+.5,roof-1.77])masonry.box(point(u,h,.13),[1.05,.31,.41],stone,yaw);
  }
  if(door)pair(face,mid,y,2.55);
  else {
    panel(y+.94,y+3.62,stone,mid-1.55,mid+1.55,.031);
    panel(y+1.08,y+3.51,dark,mid-1.39,mid+1.39,.067);
    for(let j=-2;j<=2;j++)panel(y+1.23,y+3.39,glass,mid+j*.54-.24,mid+j*.54+.24,.093);
  }
  const [x,,z]=point(mid,0,.145);
  emitFanlight({x,z,y:y+(door?2.99:3.49),width:door?2.54:2.8,height:1.16,yaw,stone},{masonry});
  masonry.box(point(mid,roof-.98,.09),[width*.46,.51,.15],'#aa9c84',yaw);
}

// https://www.ucl.ac.uk/bartlett/news/2018/oct/bartlett-kiosk-relaunches
// Main entrance at node 7884222404, sculpture display beside the doors.
/** @param {Wall} face @param {Lot} lot */
function bartlett(face,{low,roof}) {
  const {point,panel,width,yaw}=face;
  const bays=Math.max(1,Math.round(width/2.63)), pitch=width/bays;
  const y=elevation(face.x,face.z), first=y+4.22;
  panel(low,roof,'#a9a397');
  for(let i=0;i<bays;i++){
    const u=(i+.5)*pitch;
    for(let j=0;j<3;j++){
      const base=first+j*(roof-first)/3;
      const w=pitch*.337;
      panel(base+.21,base+(roof-first)/3-.31,i%3?glass:metal,u-w,u+w,.025);
      panel(base+.85,base+.93,'#7e8680',u-w,u+w,.05);
      masonry.box(point(u,base+.16,.13),[w*2+.2,.12,.38],stone,yaw);
    }
    masonry.box(point(i*pitch+.09,(first+roof)/2,.139),[.22,roof-first,.43],'#ccc7b7',yaw);
    panel(low+.49,first-.28,metal,u-pitch*.5+.023,u+pitch*.5-.023,.04);
    panel(y+.18,first-.66,i%2?'#49626c':'#546e74',u-pitch*.5+.103,u+pitch*.5-.103,.075);
    if((yaw<-2 && i>bays-8) || (yaw<0 && yaw>-2 && width>20))
      studioWindow(face,u,y,pitch,i);
  }
  masonry.box(point(width/2,first,.185),[width+.04,.4,.47],pale,yaw);
  if(Math.abs(face.x-10.5)<.08 && width>6){
    pair(face,2.65,y,3.13);
    plaque(face,2.65,y+3.41,4.75,'THE BARTLETT','22  GORDON STREET',.34);
    panel(y+.31,y+2.85,'#e8c698',4.38,6.19,.127);
    for(let j=0;j<6;j++){
      const h=.48+(j*3%7)*.23;
      masonry.box(point(4.6+j*.25,y+.48+h/2,.194),[.22,h,.115],['#b64d3a','#d09442','#497369'][j%3],yaw);
    }
    masonry.box(point(5.29,y+.39,.14),[1.91,.22,.26],pale,yaw);
    addLampSite(point(5.29,y+2.66,.31));
  }
}

// https://www.ucl.ac.uk/social-historical-sciences/economics/contact-us
/** @param {Wall} face @param {Lot} lot */
function drayton(face,{low,roof}) {
  const {point,width,yaw}=face, y=elevation(face.x,face.z),mid=width*.5;
  const bays=Math.max(2,Math.round(width/2.93));
  emitFrontageCourse({face,left:0,right:width,base:low,top:roof,floors:4,bays,
    family:finish.sash,color:'#835345',offset:0},{masonry});
  for(const h of [y+.29,y+3.97,roof-.36])masonry.box(point(mid,h,.09),[width,.27,.29],stone,yaw);
  if(Math.abs(face.x+12.45)<.08){
    pair(face,mid,y,2.87);
    for(const s of [-1,1])masonry.box(point(mid+s*1.71,y+1.7,.148),[.41,3.66,.33],pale,yaw);
    masonry.box(point(mid,y+3.91,.46),[4.92,.23,1.01],pale,yaw);
    plaque(face,mid,y+3.36,4.39,'DRAYTON HOUSE','30 GORDON STREET   /   UCL',.39);
  }
}

// https://historicengland.org.uk/images-books/photos/item/UXC01/01/01/0970/04
// Russell Square return and Bernard Street elevation. Decorative work is
// above the pedestrian level on the surveyed brick shell.
/** @param {Wall} face @param {Lot} lot */
function hotel(face,{low,roof}) {
  const {point,width,yaw}=face;
  const bays=Math.max(1,Math.round(width/3.36)), pitch=width/bays;
  const y=elevation(face.x,face.z), brick='#ac5944', terra='#d9845d';
  emitFrontageCourse({face,left:0,right:width,base:low,top:y+4.08,floors:1,bays,
    family:finish.arcade,color:'#ad6248',offset:0},{masonry});
  emitFrontageCourse({face,left:0,right:width,base:y+4.08,top:roof,floors:5,bays,
    family:finish.roundHead,color:brick,offset:0},{masonry});
  for(const h of [y+4.05,y+4.35,roof-3.55,roof-.24])
    masonry.box(point(width/2,h,.126),[width+.07,.23,.36],terra,yaw);
  for(let i=1;i<bays;i+=3){
    const u=(i+.5)*pitch;
    const [x,,z]=point(u,0,.095);
    for(let k=0;k<4;k++){
      const h=(roof-y-4.44)/5;
      emitCantedBay({x,z,y:y+4.44+k*h,width:pitch*.91,height:h,yaw,
        frame:'#d89e70',glass:'#394b57',apron:terra,projection:.65},{masonry});
    }
    masonry.box(point(u,roof+.94,-.82),[pitch*.75,1.91,2.15],terra,yaw);
    masonry.box(point(u,roof+1.01,.30),[pitch*.52,1.19,.14],metal,yaw);
    masonry.box(point(u,roof+1.96,-.82),[pitch*.89,.23,2.43],'#547668',yaw);
  }
  if(width>60){
    const u=width*.5;
    pair(face,u,y,4.16);
    masonry.box(point(u,y+3.74,1.17),[8.34,.29,2.54],'#476358',yaw);
    for(const s of [-1,1]){
      masonry.box(point(u+s*2.57,y+1.81,.22),[.66,3.63,.52],terra,yaw);
      masonry.box(point(u+s*2.57,y+3.56,1.19),[.39,.11,1.94],'#f6d99c',yaw);
      addLampSite(point(u+s*2.57,y+3.48,1.62));
    }
    for(const [x,z] of [[514.3,132.8],[552.7,180.8],[554.8,114.7]]){
      const band=(/** @type {number} */ base,/** @type {number} */ end,/** @type {number} */ r,
        /** @type {number} */ top,/** @type {string} */ paint)=>masonry.tube([x,base,z],[x,end,z],r,top,paint,8,true);
      band(y+4.12,roof+2.32,2.64,2.64,brick);
      for(let k=0;k<6;k++)band(y+4.26+k*3.19,y+4.56+k*3.19,2.81,2.81,terra);
      band(roof+2.3,roof+2.9,2.87,3.05,terra);
      band(roof+2.9,roof+4.3,3.14,2.59,'#587b6b');
      band(roof+4.3,roof+6,2.59,.86,'#406357');
      band(roof+6,roof+8.5,.86,.15,'#4b7368');
      band(roof+8.5,roof+9.26,.14,.09,stone);
    }
  }
}

// DMS Watson, the Petrie Museum and Malet Place Engineering Building.
// Doors projected from OSM nodes 1448848525, 1448848430 and 1448847767.
// https://www.ucl.ac.uk/library/using-library/libraries-and-study-spaces/science-library
const maletDoors=new Map([
  [849005554,{x:29.22,z:61.34,name:'SCIENCE LIBRARY',line:'UCL    /    DMS WATSON BUILDING',paint:'#243d53'}],
  [27703085,{x:16.04,z:41.5,name:'PETRIE MUSEUM',line:'UCL    /    MALET PLACE',paint:'#734834'}],
  [27703019,{x:48.27,z:85.23,name:'UCL ENGINEERING',line:'MALET PLACE',paint:'#38373c'}],
]);

/** @param {Wall} face @param {Lot} lot */
function maletEntrance(face,{block,low,roof}) {
  const entry=maletDoors.get(block.id);
  if(!entry)return false;
  const {point,width,x,z,normal,yaw}=face;
  const dx=entry.x-x,dz=entry.z-z;
  const mid=width/2+dx*normal[2]-dz*normal[0];
  // The engineering door node sits behind the projecting bay in the
  // simplified ring. Project it onto that bay, not the adjoining returns.
  const tolerance=block.id===27703019?1.12:.18;
  if(Math.abs(dx*normal[0]+dz*normal[2])>tolerance || mid<2.3 || mid>width-2.3)return false;
  const y=elevation(entry.x,entry.z),h=y+4.13;
  const glassFront=block.id===27703019;
  const bays=Math.round(width/2.54);
  emitFrontageCourse({face,left:0,right:width,base:low,top:h,
    family:finish.steel,color:metal,bays,floors:1,offset:0},{masonry});
  emitFrontageCourse({face,left:0,right:width,base:h,top:roof,
    family:glassFront?finish.curtainWall:finish.sash,color:glassFront?'#607b8a':'#965642',
    bays,floors:Math.max(1,Math.round((roof-h)/3.48)),offset:0},{masonry});
  masonry.box(point(width*.5,h,.082),[width,.25,.3],stone,yaw);
  pair(face,mid,y,3.26);
  for(const s of [-1,1])masonry.box(point(mid+1.74*s,y+1.76,.108),[.21,3.59,.29],pale,yaw);
  masonry.box(point(mid,y+3.95,.78),[4.66,.18,1.64],metal,yaw);
  plaque(face,mid,y+3.44,4.52,entry.name,entry.line,1.53,entry.paint);
  addLampSite(point(mid,y+3.68,.78));
  // Projecting fascia facing the approach from the Torrington Place gate.
  const side=mid>width/2?-1:1;
  masonry.box(point(mid+side*2.21,y+3.43,.76),[.09,.83,1.45],entry.paint,yaw);
  plate(namedSign(entry.name,'UCL',entry.paint,'#fff6dd'),
    point(mid+side*2.21-.071,y+3.43,.76),1.37,.46,yaw-Math.PI/2);
  return true;
}

/** @param {Wall} face @param {Lot} lot */
export function drawApproach(face,lot) {
  switch(lot.block.id) {
    case 138545793:forecourt(face,lot);break;
    case 93710879:case 93710880:lodge(face,lot);break;
    case 483804431:bartlett(face,lot);break;
    case 15703989:drayton(face,lot);break;
    case -1524557:hotel(face,lot);break;
    case 849005554:case 27703085:case 27703019:return maletEntrance(face,lot);
    default:return false;
  }
  return true;
}
