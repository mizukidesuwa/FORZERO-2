import { emitEastTeachingFour, emitBoxueHall, emitNanhuLibrary, emitJianhuHall, emitPegasusSquare, emitBaigangMall, emitCampusStation, emitMafangshanGate, emitWhutCanteenFrontage, emitWhutServiceFrontage, emitWhutDormFrontage } from '../../assets/index.js';
import { entrance } from './entrances.js';
import { frontDetails } from './campus-approaches.js';
import { engineeringWell } from './gdut-courtyards.js';
import { sports } from './sports.js';
import { frontageMaterial } from '../../../data/map-assets.js';
import { TAU } from '../../../core/math.js';
import { campusGeometry as c } from '../../../data/campus-survey.js';
import { emitFrontageCourse, emitAcademicWing, emitCampusArcade, emitCoastalPalm, emitLowHedgeBorder, emitReflectingPool, localModel } from '../../assets/index.js';
import { addLampSite, foliage, masonry, namedSign, plate, scenery } from '../../geometry.js';

const ivory=c.limestone, sand=c.concrete, glass=c.glazing, brick=c.brick;

// Keep architectural combinations in local metres. The footprint collector is
// the sole source of collision for both the mesh and independently held worlds.
function architecture(site,footprint) {
  const {yaw=0}=site;
  const {box,solid,p,direction}=localModel({...site,collides:true},{scenery:masonry,footprint});
  function wing(u,v,w,depth,floors,wall,options={}) {
    const [x,,z]=p(u,0,v);
    return emitAcademicWing({x,z,w,depth,floors,yaw,wall,trim:ivory,...options},{masonry,footprint});
  }
  function volume(x,z,w,h,d,paint) {
    box([x,h/2,z],[w,h,d],paint);
    solid(x,z,w,d,h);
  }
  function endWall(side,x,z,span,h,color,style=frontageMaterial.classroom) {
    const face={point:(u,y,v)=>p(x+side*v,y,z-side*u),normal:direction(side,0,0)};
    const inset=Math.min(span*.14,.84);
    emitFrontageCourse({face,left:-span*.5+inset,right:span*.5-inset,
      base:.45,top:h-.54,bays:Math.max(1,Math.floor(span/3.1)),floors:site.floors,
      family:style,color},{masonry});
    box([x,h-.12,z],[.52,.26,span+.36],ivory);
  }
  function inscription(title,subtitle,width,u,h,v,turn=0) {
    plate(namedSign(title,subtitle,'#454f51','#ffefca'),p(u,h,v),width,width/5.12,yaw+turn);
  }
  function pool(u,v,width,depth,jets=0) {
    const [x,,z]=p(u,0,v);
    emitReflectingPool({x,z,w:width,depth,yaw,jets},{scenery,footprint});
  }
  function palm(u,v,height,angle) {
    const [x,,z]=p(u,0,v);
    emitCoastalPalm({x,z,height,yaw:angle},{scenery,foliage,footprint});
  }
  function hedge(u,v,length,turn=0) {
    const [x,,z]=p(u,0,v);
    emitLowHedgeBorder({x,z,yaw:yaw+turn,length},{scenery});
    solid(u,v,length,.4,.71,turn);
  }
  return {box,solid,p,volume,endWall,wing,inscription,pool,palm,hedge};
}

function engineering(site,a) {
  const {w,depth,floors,zone}=site, {box,solid,wing,inscription,p}=a;
  const first=zone==='G03', span=w*.5, sideWidth=span-7;
  const top=5.6+(floors-1)*3.85;
  // Deep colonnade and a sheltered passage under the link between wings.
  for(const s of [-1,1]) {
    const centre=s*(span/2+2.5);
    wing(centre,-1.6,sideWidth-2,depth-11,1,glass,{glass:true,storey:5.6});
    wing(centre,0,sideWidth,depth-6,floors-1,sand,{base:5.6,storey:3.85,shade:1.35,bay:3.75});
    for (const edge of [-1,1]) {
      const z=edge*(depth/2-1.2);
      for(let i=0;i<=6;i++) {
        const x=centre+sideWidth*(i/6-.5);
        masonry.tube(p(x,0,z),p(x,top+.35,z),.54,.48,ivory,8,false);
        solid(x,z,1,1,top);
        box([x,.27,z],[1.26,.54,1.26],'#9f9c91');
        if (first) for(let k=1;k<floors;k++) box([x,5.52+(k-1)*3.85,z],[1.16,.2,1.16],sand);
      }
    }
    box([centre,top+.3,0],[sideWidth+2,.57,depth+1.35],ivory);
    box([centre,top+.65,0],[sideWidth-1.9,.21,depth-2.6],'#818a86');
    box([centre,top+1.05,0],[sideWidth*.25,1.1,6],sand);
  }
  wing(0,-1,10,depth-12,floors-1,glass,{base:5.6,storey:3.85,glass:true});
  box([0,5.44,0],[w-.4,.43,depth+.5],ivory);
  box([0,top+.34,0],[10,.58,depth+1.35],ivory);
  box([0,5.05,depth/2+1.4],[17,.44,4.8],'#686f69');
  inscription(site.name,first?'计算机学院   SCHOOL OF COMPUTER SCIENCE':'ENGINEERING',9.1,0,5.54,depth/2+3.86);
  addLampSite(p(0,4.65,depth/2+2));
  if (!first) return;
  // Open roof lattice over the west apron, as seen from the forecourt in GS7.
  // The south-facing teaching wing overlooks two staggered palms and the
  // west concourse. Keep the forecourt road and the central passage open.
  for(const s of [-1,1]) {
    for(const step of [0,1,2]) {
      const u=s*(18+18*step);
      a.hedge(u,23.65,12.8);
      if(step!==1) a.palm(u,21.6,8.6+step,-s*1.18);
    }
    for(let floor=0;floor<5;floor++) {
      const y=6.51+3.85*floor;
      box([s*35.6,y,depth/2-.42],[61.8,.14,.17],'#f0e9d5');
      box([s*35.6,y-.52,depth/2-.42],[61.8,.59,.12],'#8f9489');
    }
  }
  const wingEnd=-span+2;
  for(const v of [-9,7]) {
    box([wingEnd-6,top,v],[18,.7,.62],ivory);
    box([wingEnd-6,6,v],[18,.65,.58],ivory);
  }
  for (const u of [wingEnd-14,wingEnd-7]) {
    for (const v of [-9,7]) {
      masonry.tube(p(u,0,v),p(u,top,v),.52,.48,ivory,8);
      solid(u,v,1,1,top);
    }
  }
  for(let i=0;i<=10;i++) box([wingEnd-i*1.5,top+.33,-1],[.27,.42,17],ivory);
  // GS7. Light wells are genuine openings in the slab above the rider.
  const level=5.64;
  for(let i=0;i<4;i++) {
    const v=6-i*22;
    const [x,,z]=p(-95,0,v);
    engineeringWell(x,z,22,level,.4+i*1.27);
    if(i!==2)a.palm(-95,v,11.72+i*.52,i*1.47);
  }
  box([-76,level-.22,-27],[16,.44,88],ivory);
  box([-109,level-.22,-27],[6,.44,88],ivory);
  for(const x of [-111,-83]) {
    box([x,top,-27],[.72,.72,91],ivory);
    box([x,level-.51,-27],[.52,.4,88],sand);
    for(const z of [15,-6,-26,-55,-69]) {
      masonry.tube(p(x,0,z),p(x,top,z),.51,.47,ivory,8,false);
      solid(x,z,1.02,1.02,top);
    }
    for(let i=0;i<38;i++)box([x,top+.46,16-i*2.34],[9,.42,.27],ivory);
  }
  for(const z of [15,-26,-55,-69])box([-97,top,z],[29,.69,.56],ivory);
  for(const h of [.26,.68,1.04])box([-111.83,level+h,-27],[.12,.12,88],ivory);
  for(let j=0;j<45;j++)box([-111.83,level+.5,-71+j*2],[.09,1.06,.09],sand);
  for(let j=1;j<=6;j++)addLampSite(p(-77,4.89,20-j*13));
}

function cubeLibrary(site,{box,volume,p,solid,inscription}) {
  const {w,depth}=site;
  volume(0,0,w*.58,33,depth*.58,'#4b5656');
  for(let side=0;side<4;side++) {
    const r=side*Math.PI/2, sn=Math.sin(r), cs=Math.cos(r);
    const edge=side%2?w:depth,length=side%2?depth:w;
    const pos=(u,y,v)=>[u*cs+v*sn,y,v*cs-u*sn];
    const at=(u,y,v,dims,color)=>box(pos(u,y,v),dims,color,r);
    for(let k=0;k<6;k++) {
      const u=(k-2.5)*length/6;
      const [x,,z]=pos(u,0,edge/2-5);
      volume(x,z,1.65,31,1.65,ivory);
      for(let slot=0;slot<6;slot++) {
        const posX=u+length/6*(slot/6-.415);
        at(posX,19.68,edge/2+.515,[.17,23.56,.14],slot%2?'#525459':'#686964');
      }
      for(let j=0;j<4;j++) {
        const recess=(k*5+j*3+side)%7<2;
        const y=10.8+j*5.9;
        at(u,y,edge/2-3.8,[length/6,5.95,6],glass);
        at(u,y+1.1,edge/2,[length/6-.18,3.65,.95],'#46474b');
        at(u,y-1.78,edge/2-.1,[length/6-.18,2.02,.92],recess?'#829899':'#3d3e44');
        if (recess) at(u,y-2.7,edge/2+.66,[length/6-.42,.44,2.27],ivory);
      }
    }
    for(let k=0;k<7;k++) at(0,32+k*.48,edge/2-1,[length,.21,.34],k===0?ivory:'#a8aca6');
    for(const s of [-1,1]) {
      for(let k=0;k<30;k++) at(s*length*.24,.13+k*.25,edge/2+8-k*.366,[6,.26,.38],sand);
      for(const rail of [-3,3]) {
        const u=s*length*.24+rail;
        masonry.tube(p(...pos(u,1,edge/2+8)),p(...pos(u,8.37,edge/2-2.7)),.083,.083,ivory,5);
        for(let j=0;j<6;j++) at(u,.68+j*1.45,edge/2+8-j*2.12,[.1,1,.1],ivory);
      }
      const [x,,z]=pos(s*length*.24,0,edge/2+2.9);
      solid(x,z,6,11.1,7.51,r);
    }
  }
  box([0,7.64,0],[w,.74,depth],ivory);
  box([0,31.68,0],[w,.43,depth],sand);
  inscription('图书馆','LIBRARY',10,w/2+.8,9,0,Math.PI/2);
  addLampSite(p(w/2,7,0));
}

function clockTower(site,{box,volume,p,solid}) {
  const w=site.w, top=c.clockHeight, red=c.towerFace;
  volume(0,0,w,top-9,w,red);
  box([0,3.7,0],[w+.4,7.4,w+.4],ivory);
  box([0,.38,0],[w+1.5,.76,w+1.5],'#b0a99b');
  solid(0,0,w+1.5,w+1.5,.76);
  for(let side=0;side<4;side++) {
    const yaw=side*Math.PI/2, sn=Math.sin(yaw), cs=Math.cos(yaw);
    const pos=(u,y,v)=>[u*cs+v*sn,y,v*cs-u*sn];
    const at=(u,y,v,dims,color)=>box(pos(u,y,v),dims,color,yaw);
    const front=w/2;
    for(let k=0;k<(side%2?6:3);k++) {
      const h=11+k*5.05;
      at(0,h,front+.03,[3.32,3.37,.12],'#69463c');
      for(let j=-3;j<=3;j++) {
        at(.48*j,h,front+.12,[.14,3.3,.16],c.brickTrim);
        at(0,h+.48*j,front+.13,[3.3,.14,.17],c.brickTrim);
      }
      at(0,h+2.51,front+.04,[w-.5,.21,.18],'#ae523b');
    }
    at(0,3.45,front+.23,[2.94,4.99,.16],'#847e73');
    at(0,3.44,front+.33,[2.55,4.67,.16],'#decfb9');
    if(side%2) {
      at(0,51,front-.28,[w,10,.6],red);
      at(0,55.87,front-.25,[w+.15,.26,.76],c.brickTrim);
      const dial=v=>p(...pos(0,42,v));
      masonry.tube(dial(front),dial(front+.17),1.69,1.69,'#363f40',24);
      for(let i=0;i<12;i++){
        const t=TAU*i/12;
        const mark=r=>p(...pos(Math.sin(t)*r,42+Math.cos(t)*r,front+.21));
        masonry.tube(mark(1.13),mark(1.47),.064,.064,ivory,4);
      }
      for(const [u,h] of [[.92,.53],[-.56,.43]])
        masonry.tube(dial(front+.25),p(...pos(u,42+h,front+.25)),.091,.07,ivory,6);
    } else {
      at(0,32,front+.08,[1.5,21,.26],'#493d38');
      for(let i=0;i<23;i++) at(0,21.89+i*.92,front+.24,[1.23,.62,.09],'#a5977b');
      for (const h of [43,49]) {
        at(0,h,front+.61,[w+.95,.59,2.9],sand);
        at(0,h-.5,front+.33,[w-.43,.53,2.2],'#875844');
      }
      for(const u of [-3.64,3.64]) at(u,46,front+1.32,[.56,5.9,.64],ivory);
      for(let i=-7;i<=7;i++) at(i*.48,44.2,front+1.73,[.12,1.84,.13],ivory);
      at(0,45.05,front+1.73,[7.5,.16,.17],ivory);
    }
  }
  box([0,51,0],[w-1,1.1,w-1],'#6e4532');
  masonry.tube(p(0,46.8,0),p(0,50.7,0),2.45,1.56,'#ad8043',12);
  addLampSite(p(0,6,5.6));
}

function zzuLibrary({w,depth},{box,volume,wing,solid,inscription,pool,hedge,p}) {
  const edge=w/2;
  wing(0,0,w*.76,depth*.82,5,glass,{glass:true,storey:4.4});
  for(const s of [-1,1]) {
    const z=s*depth*.422;
    wing(0,z,w*.96,depth*.16,5,c.granite,{storey:4.44,bay:3.7,shade:.45});
    for(const face of [-1,1]) {
      const x=face*(edge-4.6);
      const angle=s*face*.169,length=depth*.24;
      const plate=(u,h,v,w,b,d,paint)=>box([x+u*Math.cos(angle)+v*Math.sin(angle),h,
        s*depth*.369+v*Math.cos(angle)-u*Math.sin(angle)],[w,b,d],paint,angle);
      plate(0,11.8,0,8.6,23.6,length,'#c7a78c');
      solid(x,s*depth*.369,8.6,length,23.6,angle);
      for(let k=1;k<15;k++) plate(face*4.31,k*1.6,0,.09,.034,length,'#a58773');
      for(let k=0;k<10;k++) plate(face*4.33,11.8,length*(k/10-.45),.08,23.5,.036,'#b4957e');
      wing(face*(edge-10),s*depth*.245,9,8,6,glass,{glass:true,storey:4.12});
    }
  }
  for (const side of [-1,1]) {
    const x=side*(edge-6);
    for(const s of [-1,1]) volume(x,s*14,10,23,5,'#d0b59c');
    box([x,19.8,0],[10,6.4,27.9],'#d0b59c');
    box([x,16.1,0],[13,.83,32],ivory);
    box([x,5.4,0],[12,.46,29],sand);
    for(let j=0;j<21;j++) box([side*(edge+9.6-j*.47),.13+j*.25,0],[.5,.26,21.5],'#b6aba2');
    solid(side*(edge+5),0,10,21.5,5.3);
    for(const s of [-1,1]) box([side*(edge+5),3.02,s*10.7],[11.45,.54,.71],ivory,0,-side*.492);
  }
  for(const s of [-1,1]){
    pool(-edge-17,s*21,10,34);
    hedge(-edge-11,s*29,29,Math.PI/2);
    pool(edge+43,s*18,11,27);
    hedge(edge+16,s*30,30,Math.PI/2);
    for(const side of [-1,1]) {
      box([side*(edge-.8),13,s*12.57],[.43,17.38,2.11],glass);
      for(let i=0;i<8;i++) box([side*(edge-.5),5.43+i*2.2,s*12.57],[.24,.11,2.2],ivory);
      for(let i=1;i<=7;i++)box([side*(edge+.29),i*.69,s*(7+i*.36)],[.23,1.25,.35],sand);
    }
  }
  // ZS3. A stone inscription and reflecting pools frame the east approach.
  box([edge+49,1.92,0],[1.34,3.88,24.5],'#b28e78');
  box([edge+49,.31,0],[3.55,.64,27.1],'#9a836e');
  solid(edge+49,0,3.55,27.1,3.87);
  inscription('郑 州 大 学','ZHENGZHOU UNIVERSITY',13.74,edge+49.73,2.27,0,Math.PI/2);
  for(const z of [-12,12]) addLampSite(p(edge+2,4.6,z));
  for(let i=-5;i<=5;i++) box([edge-11.6,10.81,i*2.15],[3.74,10.42,.21],'#837e74');
  for(let i=0;i<4;i++) box([edge-10.02,6.86+i*2.32,0],[.35,.22,23],ivory);
  inscription('图书馆','ZHENGZHOU UNIVERSITY LIBRARY',10.65,edge-.92,19.6,0,Math.PI/2);
}

function residences(site,{wing,box,volume}) {
  const {w,depth,floors,zone}=site, south=zone[0]==='G', high=site.form==='tower';
  const wainscot=south?'#b9b4a2':'#b9a596';
  const wall=high?'#dfc6ac':south?zone==='G08'?'#b98067':'#c3bfa4':zone==='Z08'?'#a35847':'#c1795e';
  const h=wing(0,-.6,w-1,depth-2.5,floors,wall,{residence:zone.startsWith('W')&&site.name.endsWith('舍'),storey:3.15,bay:3.1,shade:south ? .95:.55,trim:wainscot});
  const stair=w*.34;
  for(const s of [-1,1]) {
    volume(s*stair,depth*.4,3.65,h+1.35,depth*.18,high?glass:wainscot);
    box([s*stair,h+1.5,depth*.4],[4.1,.33,depth*.2],ivory);
    box([s*stair,h*.52,depth*.49+.04],[1.57,h*.88,.23],glass);
  }
  for(let i=1;i<floors;i++) {
    const y=3.15*i;
    box([0,y+.44,depth/2-.21],[w-.54,.85,.29],south?ivory:'#9d5c4b');
    box([0,y+1,depth/2-.21],[w-.42,.12,.19],'#6e6b64');
  }
  box([0,3.1,depth*.44],[7,.34,3.7],ivory);
  box([0,1.48,depth*.449],[4.6,2.87,.16],glass);
  for(const s of [-1,1]) {
    box([s*2.45,1.55,depth*.451],[.36,3.08,.36],wainscot);
    box([s*.72,1.54,depth*.46],[.12,2.93,.14],ivory);
  }
  if(!south) for(let i=1;i<floors;i++){
    const y=i*3.15+1.68;
    box([w*.206,y,depth*.451],[1.05,.64,.49],'#eee5d7');
    box([w*.206,y,depth*.451+.26],[.77,.43,.06],'#858c85');
  }
  if (high) for(const s of [-1,1]) box([s*w*.48,h*.5,0],[1.7,h+1,depth*.76],wall);
}

function faculty(site,{box,wing,volume,endWall}) {
  const {w,depth,floors,form}=site;
  const arts=form==='faculty',arc=form==='arc',glassHall=form==='research';
  const paint=arts?'#a95746':glassHall?'#c9c3ae':form==='class'?'#c8654d':'#b16b50';
  const h=wing(0,0,w*.89,depth*.83,floors,paint,{storey:3.85,shade:arc ? .83:.42,bay:3.14});
  for(const s of [-1,1]){
    const x=w*.447*s;
    volume(x,0,w*.102,h+.34,depth*.97,arts?ivory:brick);
    endWall(s,s*w*.498,0,depth*.97,h+.34,arts?ivory:brick,glassHall?frontageMaterial.louvre:frontageMaterial.classroom);
    box([x,h/2,depth*.49],[w*.054,h-.61,.21],glass);
    if(arc) box([x,h+.8,0],[w*.08,1.42,depth],ivory);
  }
  if(arts) {
    box([0,h-1.84,0],[w*.98,3.13,depth*.88],ivory);
    box([0,h-1.85,depth*.445],[w*.76,1.85,.23],glass);
  }
  if(form==='science' && site.zone==='Z07') {
    for(const s of [-1,1]){
      box([s*.29*w,h*.56,depth*.42],[w*.076,h*.87,.75],ivory);
      box([s*.29*w,h*.53,depth*.42+.46],[w*.044,h*.68,.27],glass);
    }
    box([0,h-.4,depth*.42],[.83*w,.69,1.34],ivory);
  }
  if(form==='science' && site.zone==='Z06') {
    for(const s of [-1,1]){
      box([s*.16*w,h*.55,depth*.43],[.91,h*.85,.78],ivory);
      box([s*.33*w,h+.96,-depth*.15],[w*.07,1.8,depth*.18],sand);
    }
    box([0,h-1.21,depth*.437],[.36*w,1.07,.55],ivory);
  }
  if(glassHall) {
    for (const s of [-1,1]) box([0,h*.6,depth*.42*s],[w*.27,h*.82,.8],glass);
    box([0,h+.8,0],[w*.44,1.4,depth*.55],'#938878');
  }
  box([0,3.5,depth*.42],[Math.min(13,w*.39),.43,3.4],ivory);
}

function teaching(site,{box,wing,solid,p}) {
  const {w,depth,floors}=site;
  const span=w*.36;
  for(const s of [-1,1]) {
    wing(s*w*.281,0,span,depth*.67,1,glass,{storey:5.25,glass:true});
    wing(s*w*.281,0,span,depth*.75,floors-1,sand,{storey:4,base:5.25,shade:1.1});
  }
  const h=5.25+4*(floors-1);
  for(const s of [-1,1]) {
    const z=s*depth*.44;
    for(let j=0;j<10;j++) {
      const x=w*(j/10-.45);
      masonry.tube(p(x,0,z),p(x,h,z),.39,.36,ivory,7,false);
      solid(x,z,.77,.77,h);
    }
    for(let k=0;k<floors-1;k++) box([0,5.2+k*4,z],[w,.56,2.8],ivory);
  }
  for(let j=0;j<2;j++) box([0,h+.2,depth*(j-.5)*.48],[w+.4,.49,depth*.44],ivory);
  for(let j=0;j<6;j++) box([0,5.8,depth*(j/6-.42)],[w*.22,.1,.12],sand);
}

function administration(site,{wing,box,volume,inscription,pool,p,solid,hedge,endWall}) {
  const {w,depth,floors}=site, zzu=site.zone==='Z01';
  const wall=zzu?'#cab498':'#c1c4b9';
  const h=wing(0,-depth*.1,w*.96,depth*.76,floors,wall,{shade:zzu ? .4:1.4,bay:3.23});
  wing(0,depth*.255,w*.204,depth*.35,floors,glass,{glass:true});
  box([0,h+.15,0],[w,.69,depth*.96],ivory);
  for(const s of [-1,1]) {
    volume(s*w*.47,depth*.24,w*.055,h+2.37,depth*.49,wall);
    endWall(s,s*w*.4975,depth*.24,depth*.49,h+2.37,wall,frontageMaterial.curtainWall);
    volume(s*w*.115,depth*.378,1.4,h+1.15,depth*.18,ivory);
    if(zzu) {
      box([s*w*.47,h+3.6,depth*.24],[w*.056,3.8,depth*.38],glass);
      box([s*w*.47,h+5.6,depth*.24],[w*.064,.29,depth*.43],ivory);
      for(let k=0;k<5;k++) volume(s*w*(.16+.066*k),depth*.327,1.56,h*.79,depth*.12,sand);
    }
  }
  box([0,h+.46,depth*.36],[w*.27,1.14,depth*.3],ivory);
  box([0,5,depth*.42],[w*.35,.58,depth*.2],ivory);
  // Keep the lower edge of the sign clear of the canopy face.
  inscription(site.name,'ADMINISTRATION',11,0,5.85,depth*.52+.04);
  if(zzu) {
    pool(0,63,23,13,21);
    for(const s of [-1,0,1]) {
      masonry.tube(p(s*6,0,52),p(s*6,18-Math.abs(s),52),.113,.065,ivory,6);
      solid(s*6,52,.23,.23,18);
      box([s*6+1.26,17-Math.abs(s),52],[2.5,1.7,.07],'#c93b2f');
    }
    for(const s of [-1,1]){
      hedge(23*s,63,26,Math.PI/2);
      hedge(38*s,50,30);
    }
  }
}

function publicHall(site,{box,volume,wing,solid,endWall}) {
  const {w,depth,floors,form,zone}=site;
  const dining=form==='dining',shop=form==='shops',south=zone[0]==='G';
  const h=wing(0,0,w*.87,depth*.86,floors,south?'#c7c1b3':'#b67857',{shade:.83,glass:form==='hall'});
  if(dining && zone==='G08') {
    // The rounded canteen wing in the east residence group, seen in GS3.
    const r=depth*.45;
    for(let i=0;i<14;i++) {
      const yaw=(i+.5)*Math.PI/14;
      const at=d=>[w*.27+Math.sin(yaw)*d,Math.cos(yaw)*d];
      const [x,z]=at(r-.65),span=r*.232;
      box([x,h*.5,z],[span,h,1.3],sand,yaw);
      solid(x,z,span,1.3,h,yaw);
      for(let k=0;k<3;k++) {
        const [u,v]=at(r);
        box([u,k*3.7+2.13,v],[span-.34,1.91,.25],glass,yaw);
        box([u,k*3.7+3.6,v],[span+.35,.27,1.85],ivory,yaw);
      }
    }
  }
  if(shop) {
    if(zone==='Z08') return; // street-facing bays are built by frontDetails
    for(let i=-4;i<=4;i++) {
      const v=i*depth*.097;
      box([w*.43,3.65,v],[2.8,.6,depth*.094],i%2?'#679e89':'#a04432');
      box([w*.44,1.65,v],[.31,2.89,depth*.084],glass);
    }
    return;
  }
  for(const s of [-1,1]) {
    volume(w*.428*s,0,w*.13,h+.54,depth*.93,dining?'#bb8258':sand);
    endWall(s,s*w*.493,0,depth*.93,h+.54,dining?'#bf9778':sand,dining?frontageMaterial.curtainWall:frontageMaterial.classroom);
    if(dining) {
      const x=s*w*.493;
      for(let k=1;k<=floors;k++)box([x,k*h/floors,0],[1.59,.31,depth*.95],ivory);
      box([x+s*.65,3.43,0],[3.6,.38,depth*.41],'#69685b');
      for(const t of [-1,1])box([x+s*.11,1.62,t*2.1],[.23,3.22,3.6],'#42615e');
    }
    for(let i=0;i<4;i++) volume(s*(.11+.09*i)*w,depth*.473,.52,4.6,.5,ivory);
  }
  box([0,4.55,depth*.423],[w,.64,depth*.21],ivory);
  box([0,h+.47,0],[w+1,.68,depth+1],dining?'#a55c44':ivory);
  box([0,h+1.23,0],[w*.44,1.27,depth*.6],glass);
}

function neighbourhood(site,{wing,box}) {
  const {w,depth,floors,zone}=site, village=site.form==='village';
  const street=zone==='Z11' && depth>w;
  const trim=village?'#cec1ac':street?'#b9b7b1':ivory;
  const wall=['#c7ab98','#cac6ae','#c4b8aa','#c2a184'][floors%4];
  const h=wing(0,0,w*.94,depth*.89,floors,wall,{shade:village ? .4:.74,trim,bay:3});
  const side=street?-1:1;
  for(const s of [-1,1]) {
    box([s*w*.28,h+.85,depth*.15],[w*.15,1.76,depth*.29],trim);
    if(street)box([side*w*.473,h*.44,s*depth*.24],[.54,h*.82,depth*.13],glass);
    else box([s*w*.35,h*.43,depth*.454],[w*.05,h*.86,.62],trim);
  }
  for(let i=0;i<(village?3:5);i++) {
    const segment=(street?depth:w)/(village?3:5);
    const d=(i+.5)*segment-(street?depth:w)/2;
    const awning=['#568583','#ac5b45','#ab8d51','#895b49','#627178'][i];
    box(street?[-w*.47,3.1,d]:[d,3.1,depth*.431],street?[1.3,.41,segment*.86]:[segment*.86,.41,1.35],awning);
  }
}

function redCore(site,{wing,volume,box,inscription}) {
  const {w,depth,floors}=site;
  const main=floors===8, h=floors*3.7;
  wing(0,0,w*.84,depth*.8,floors,brick,{shade:.38,bay:3.3});
  for(const s of [-1,1]) {
    wing(s*w*.43,0,w*.14,depth,floors,glass,{glass:true});
    volume(s*w*.472,0,w*.044,h+2.3,depth+1.2,'#b64931');
    box([s*w*.38,h+.85,0],[w*.06,1.72,depth],brick);
    if(main) {
      volume(s*w*.25,-depth*.37,7,h+1.85,depth*.15,'#ac4835');
      wing(s*w*.25,depth*.41,15,depth*.17,6,brick,{shade:.45});
    }
  }
  if (main) {
    for(const s of [-1,1]){
      volume(w*.496,s*depth*.445,1.45,h+1.15,5.2,'#914232');
      for(let j=0;j<=2;j++) volume(w*.505,s*(depth*.14+j*6),.78,h,1.2,'#a74330');
    }
    for(let j=1;j<=8;j++) box([w*.5+.4,3.7*j,0],[1.6,.31,depth],ivory);
    box([w*.5+2.4,4.35,0],[7,.51,depth*.38],ivory);
    for(const s of [-1,1]) volume(w*.5+4.7,s*depth*.16,.57,4.35,.57,sand);
  }
  box([0,4.42,depth*.4],[w*.3,.64,5],ivory);
  inscription(site.name,'ZHENGZHOU UNIVERSITY',Math.min(w*.29,11),0,5.36,depth*.4+2.6);
}

/** @param {import('../../../data/campus-survey.js').CampusLot} site @param {import('../../assets/local-model.js').Footprint} footprint */
export function buildLandmark(site,footprint,lintels) {
  const a=architecture(site,footprint);
  frontDetails(site,a);
  if (site.zone==='W01') {
    const whutSinks={footprint,masonry,scenery,lamp:addLampSite};
    if (site.name==='智苑食堂') return emitWhutCanteenFrontage(site,whutSinks);
    if (site.name==='智园服务站') return emitWhutServiceFrontage(site,whutSinks);
    if (site.form==='dorm' && site.name.startsWith('智园')) return emitWhutDormFrontage(site,whutSinks);
  }
  const custom={eastFour:emitEastTeachingFour,boxue:emitBoxueHall,nanhu:emitNanhuLibrary,jianhu:emitJianhuHall,pegasus:emitPegasusSquare,
    mall:emitBaigangMall,station:emitCampusStation,whutGate:emitMafangshanGate}[site.form];
  if(custom)return custom(site,{footprint,masonry,scenery,inscription:a.inscription,lamp:addLampSite});
  switch(site.form) {
    case 'southGate':
    case 'sideGate': return entrance(site,a,lintels);
    case 'track':
    case 'ball':
    case 'cricket':
    case 'stadium':
    case 'courts':
    case 'pool':
    case 'arena': return sports(site,a,footprint);
    case 'city':
    case 'village': return neighbourhood(site,a);
    case 'dorm':
    case 'tower': return residences(site,a);
    case 'office': return administration(site,a);
    case 'class':
    case 'arc':
    case 'research':
    case 'science':
    case 'faculty': return faculty(site,a);
    case 'dining':
    case 'shops':
    case 'clinic':
    case 'hall': return publicHall(site,a);
    case 'teaching': return teaching(site,a);
    case 'clock': return clockTower(site,a);
    case 'library': return zzuLibrary(site,a);
    case 'core': return redCore(site,a);
    case 'cube': return cubeLibrary(site,a);
    case 'engineering': return engineering(site,a);
    default: {
      const {w,depth,floors}=site;
      const wall=site.zone[0]==='G'?sand:brick;
      a.wing(0,0,w,depth,floors,wall,{shade:.7});
      if (site.form==='lab') {
        const [x,,z]=a.p(0,0,depth/2+3.1);
        emitCampusArcade({x,z,collides:true},{scenery:masonry,footprint});
      }
    }
  }
}
