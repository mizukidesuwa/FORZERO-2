// @ts-check
import { signSource } from '../../core/sign-source.js';
import {
  archaeology, campusIds, campusRoofs, gordon, gordonBanners, gordonBeds,
  gordonCycleStands, gordonTables, ingold, mewsHouses, mewsWest, rogerWilliams, studentCentre, theatre,
} from '../../data/bloomsbury-campus.js';
import { frontageMaterial as finish } from '../../data/map-assets.js';
import { emitFanlight, emitFrontageCourse, emitSashWindow, localModel } from '../assets/index.js';
import { addLampSite, foliage, masonry, pavement, plate, scenery, treeSites } from '../geometry.js';

/** @typedef {import('./bloomsbury-layout.js').Layout} Layout
 * @typedef {Layout['lots'][number]} Lot
 * @typedef {ReturnType<typeof elevationFace>} Face */

const brick='#ddceb5',trim='#f1e7d1',iron='#28333c',light='#dddccf';
const bronze='#63544b',cement='#beb7a5',burnt='#765145';
const panes=['#52717a','#46636f','#65868a','#354f5d','#577780'];

/** The outer rings used here are clockwise on the north-up survey.
 * In a face frame u runs to the viewer's right and v points outwards.
 * @param {number[][]} ring @param {number} edge */
function elevationFace(ring,edge) {
  const [ax,az]=ring[(edge+1)%ring.length],[bx,bz]=ring[edge];
  const yaw=Math.atan2(az-bz,bx-ax), width=Math.hypot(bx-ax,bz-az);
  const frame=localModel({x:ax,z:az,yaw},{scenery:masonry});
  const face={point:frame.p,normal:frame.direction(0,0,1)};
  /** @param {number} bottom @param {number} top @param {number} floors
   * @param {number} family @param {string} color @param {number} pitch */
  function windows(bottom,top,floors,family,color,pitch){
    emitFrontageCourse({face,left:0,right:width,base:bottom,top,
      bays:Math.max(1,Math.round(width/pitch)),floors,family,color,offset:.026},{masonry});
  }
  return {...frame,yaw,width,windows};
}

/** Retain the full polygon including the small returns between adjacent
 * buildings. Use the prepared roof triangles, never a bounding rectangle.
 * @param {Lot} lot @param {number} roof @param {string} paint */
function shell({block,low},roof,paint) {
  const {points,faces,walls}=block;
  /** @param {number} i */
  const at=i=>[points[i][0],roof,points[i][1]];
  for(let k=0;k<faces.length;k+=3) {
    const a=at(faces[k]),b=at(faces[k+1]),d=at(faces[k+2]);
    if((b[0]-a[0])*(d[2]-a[2])>(d[0]-a[0])*(b[2]-a[2]))
      masonry.triangle(a,d,b,'#696c6a');
    else masonry.triangle(a,b,d,'#696c6a');
  }
  return walls[0].map((_,edge)=>{
    const side=elevationFace(walls[0],edge),{p,direction,width:w}=side;
    masonry.quad(p(0,low,0),p(w,low,0),p(w,roof,0),p(0,roof,0),paint,direction(0,0,1));
    return side;
  });
}

/** @param {string} title @param {string} paper @param {string} ink */
function lettering(title,paper,ink) {
  return signSource(1024,128,(ctx,w,h)=>{
    ctx.fillStyle=paper;ctx.fillRect(0,0,w,h);
    ctx.fillStyle=ink;ctx.font='bold 84px Arial';ctx.textAlign='center';
    ctx.fillText(title,w/2,91,w-62);
  });
}

/** @param {Face} side @param {number} centre @param {number} count
 * @param {number} span @param {number} offset */
function glazedDoors({box},centre,count,span,offset){
  const step=span/count;
  box([centre,1.54,offset/2],[span+.22,3.08,offset+.17],iron);
  for(let i=0;i<count;i++){
    const u=centre+step*(i+.5-count/2),grip=u+(i%2?-.37:.37)*step;
    box([u,1.6,offset+.095],[step-.085,2.75,.052],i%2?'#385461':'#3c5b69');
    box([u,1.42,offset+.13],[step-.09,.132,.026],'#d0d8c6');
    box([grip,1.28,offset+.16],[.047,.94,.083],light);
  }
}

/** Three floors of tall reveals and angled bronze ventilation fins
 * over the two-storey glazed base. One bay sits on the southern return.
 * @param {Face} side @param {number} bays @param {number} roof */
function studyWindows(side,bays,roof){
  const {box,p,yaw,width}=side, pitch=width/bays;
  const height=(roof-8.65)/3;
  for(let k=0;k<bays;k++){
    const u=(k+.5)*pitch;
    box([u,4,.093],[pitch-.45,8,.19],iron);
    for(let i=0;i<5;i++){
      const q=u+(i-2)*(pitch-.77)/5;
      for(let j=0;j<2;j++)box([q,2+j*3.91,.2],[(pitch-.77)/5-.052,3.75,.055],
        panes[(i+j*2+k)%5]);
      box([q,3.81,.242],[(pitch-.77)/5-.055,.32,.065],bronze);
    }
    for(const sign of [-1,1])box([u+sign*(pitch/2-.22),4.07,.264],[.435,8.26,.58],trim);
    for(let i=-1;i<=1;i++){
      const x=u+i*(pitch-.55)/3,w=(pitch-.55)/3-.44;
      box([x,(8.28+roof)/2,.073],[w+.2,roof-8.32,.148],bronze);
      for(let j=0;j<3;j++){
        const y=8.34+(j+.5)*height;
        box([x-.15,y,.155],[w-.24,height-.46,.063],panes[(3*k+i+6+j)%5]);
        box([x,y+height*.5-.08,.185],[w+.25,.32,.16],cement);
        box([x+w*.5-.12,y,.29],[.41,height-.29,.155],bronze,.6);
        box([x-w*.5-.14,y,.24],[.29,height,.52],brick);
      }
    }
    box([u-pitch*.5+.17,(roof+8.23)/2,.216],[.355,roof-8.18,.48],brick);
    if(bays===1 || k!==1)continue;
    glazedDoors(side,u,4,5.68,.332);
    box([u,3.34,.75],[7.23,.55,1.55],iron);
    plate(lettering('Student Centre',iron,'#fcf6e6'),p(u,3.34,1.544),5.54,.548,yaw);
    for(const s of [-1,1]){
      box([u+s*2.48,3.047,.95],[1.37,.055,.18],'#ffe9a6');
      addLampSite(p(u+s*2.48,3,.95));
    }
  }
  box([width*.5,8.16,.31],[width,.48,.72],trim);
  box([width*.5,roof-.15,.26],[width,.34,.57],trim);
  box([width-.19,(roof+8.22)/2,.245],[.38,roof-8.2,.51],brick);
}

/** @param {Face[]} sides @param {number} roof */
function studentBuilding(sides,roof){
  studyWindows(sides[1],3,roof);
  studyWindows(sides[3],1,roof);
  // Narrower windows on the garden elevation. The upper storey is set back.
  const garden=sides[13];
  garden.windows(.45,7.6,2,finish.curtainWall,bronze,2.9);
  garden.windows(8.16,roof-.42,3,finish.steel,brick,2.68);
  for(let i=0;i<=12;i++)
    garden.box([i*garden.width/12,14.27,.19],[.32,12.52,.48],brick);
  const {box,width}=sides[1];
  box([width/2,roof+1,-7.8],[width-4.9,2.07,9.3],bronze);
  box([width/2,roof+1,-3.11],[width-5.1,1.73,.09],panes[3]);
  for(let i=-5;i<=5;i++) box([width/2+i*1.84,roof+1,-3],[.075,1.93,.19],cement);
  box([width/2,roof+2.08,-7.8],[width-4.68,.17,9.55],light);
}

/** A flared, board-marked concrete arcade. The front, soffit and back of
 * each segment are closed over the glazed face.
 * @param {Face} side @param {number} u @param {number} pitch */
function arch({p,direction},u,pitch){
  const r=pitch/2-.24;
  for(let i=0;i<10;i++){
    const a=Math.PI*(1-i/10), b=a-Math.PI/10;
    const x0=u+r*Math.cos(a),x1=u+r*Math.cos(b);
    const h0=11.08+1.78*Math.sin(a),h1=11.08+1.78*Math.sin(b);
    masonry.quad(p(x0,h0,.94),p(x1,h1,.94),p(x1,13.21,.94),p(x0,13.21,.94),cement,direction(0,0,1));
    const da=Math.sin((a+b)/2),db=Math.cos((a+b)/2);
    masonry.quad(p(x0,h0,.21),p(x1,h1,.21),p(x1,h1,.94),p(x0,h0,.94),'#938a7a',direction(-db,-da,0));
    masonry.quad(p(x1,h1,.21),p(x0,h0,.21),p(x0,13.21,.21),p(x1,13.21,.21),cement,direction(0,0,-1));
  }
}

/** @param {Face} side @param {number} roof */
function playhouse(side,roof){
  const {box,p,width,yaw}=side,bays=9,pitch=width/bays;
  box([width/2,6.54,.117],[width,13.12,.25],iron);
  for(let i=0;i<=bays;i++){
    box([i*pitch,6.52,.51],[.48,13.36,.86],cement);
    if(i===bays)break;
    const u=(i+.5)*pitch;
    for(let j=-1;j<=1;j++){
      const x=u+j*(pitch-.48)/3;
      for(let k=0;k<3;k++)
        box([x,2.12+k*4.22,.245],[(pitch-.48)/3-.072,4.09,.071],panes[(i+j+k+1)%5]);
    }
    arch(side,u,pitch);
    for(const y of [4.22,8.49])box([u,y,.371],[pitch-.48,1.06,.35],burnt);
  }
  box([width/2,13.29,.7],[width+.68,.46,1.54],cement);
  box([width/2,(13.42+roof)/2,.62],[width+.55,roof-13.42,1.41],burnt);
  box([width/2,roof,.48],[width+.81,.24,1.91],cement);
  for(let i=1;i<5;i++)box([i*width/5,(13.78+roof)/2,1.33],[.06,roof-13.8,.067],'#583f36');
  const u=pitch*2;
  for(const s of [-1,1]){
    glazedDoors(side,u+s*pitch*.5,2,3.61,.39);
    masonry.tube(p(u+s*3.85,5.3,.92),p(u+s*3.85,3.63,2.31),.051,.051,iron,6);
    addLampSite(p(u+s*2.22,3.39,1.6));
  }
  box([u,3.54,1.31],[pitch*2+.42,.15,2.56],'#769099');
  for(let i=-3;i<=3;i++)box([u+1.5*i,3.47,1.31],[.082,.18,2.57],iron);
  box([u,4.02,2.47],[pitch*2+.45,.94,.23],'#1a325c');
  plate(lettering('Bloomsbury Theatre','#1a325c','#6ecaff'),p(u,4.02,2.601),pitch*2+.44,.928,yaw);
  const posters=['#c14c37','#318a89','#7e5c98'];
  for(let i=0;i<3;i++){
    const x=(i+4.5)*pitch;
    box([x,1.98,.36],[1.62,2.34,.19],iron);
    box([x,1.98,.474],[1.45,2.16,.05],posters[i]);
    box([x,2.25,.507],[.67,.67,.026],'#f9cc89',0,.36+i*.61);
    for(let j=0;j<3;j++)box([x,1.28+j*.129,.51],[.85+j*.12,.055,.03],trim);
  }
}

/** @param {Face} side */
function instituteEntrance(side){
  const {width,box,p,yaw}=side,u=width/2;
  glazedDoors(side,u,4,5.6,.14);
  for(const s of [-1,1])box([u+s*3.13,1.96,.25],[.58,4,.58],trim);
  box([u,3.48,.71],[7.57,.76,1.48],iron);
  plate(lettering('UCL Institute of Archaeology',iron,trim),p(u,3.48,1.464),7.55,.75,yaw);
  addLampSite(p(u,3.04,.86));
}

/** Closed coach doors on the two-storey houses. The brick arch spans a
 * fanlight, without cutting a rider-sized opening into the footprint.
 * @param {Face} side @param {number} seed @param {number} roof */
function carriageFront({box,p,yaw,width},seed,roof){
  const doorPaint=['#295657','#344a62','#854737','#606b49','#38474b'][seed%5];
  const r=Math.min(1.57,(width-2.66)/2), u=width-r-.51;
  const arched=seed%2===0;
  const top=arched?2.42:2.71;
  box([u,top/2,.066],[2*r+.23,top,.15],iron);
  for(let i=0;i<4;i++){
    const x=u+(i-1.5)*r/2;
    box([x,top/2,.135],[r*.5-.026,top-.1,.094],doorPaint);
    box([x,top-.45,.193],[r*.5-.11,.47,.045],panes[(i+seed)%5]);
    box([x,top-.45,.226],[.035,.47,.035],trim);
    for(let j=0;j<2;j++){
      box([x,.55+j*.8,.193],[r*.5-.11,.674,.046],i%2?'#243435':'#303b3a');
      box([x,.55+j*.8,.218],[r*.5-.16,.61,.031],doorPaint);
    }
  }
  for(const s of [-1,1]){
    box([u+s*(r+.107),top*.5,.119],[.21,top,.289],brick);
    box([u+s*.115,1.22,.248],[.05,.36,.062],'#d6ac66');
  }
  if(arched){
    const [x,y,z]=p(u,top,.152);
    emitFanlight({x,y,z,yaw,width:r*2,height:.54,stone:trim},{masonry});
    box([u,top+.59,.178],[.24,.312,.206],brick);
  }else box([u,top+.093,.12],[2*r+.5,.23,.31],trim);

  const door=(u-r-.24)*.5;
  box([door,1.29,.078],[1.29,2.63,.168],trim);
  box([door,1.25,.16],[1.067,2.51,.094],doorPaint);
  box([door,1.78,.223],[.76,.947,.055],panes[(seed+2)%5]);
  box([door,1.08,.232],[.34,.081,.08],'#cca05c');
  box([door,2.65,.143],[1.51,.162,.39],brick);
  for(const frac of [.261,.723]){
    const [x,y,z]=p(width*frac,4.38,.052);
    emitSashWindow({x,y,z,yaw,width:Math.min(1.74,width*.31),height:2.08,
      frame:trim,glass:panes[(seed+1)%5],sill:brick},{masonry});
    box([width*frac,6.63,.083],[Math.min(2.01,width*.36),.23,.244],'#b6815e');
  }
  box([width*.5,roof-.36,.083],[width,.14,.23],brick);
  box([width*.5,roof-.141,.116],[width,.218,.32],trim);
  masonry.tube(p(.109,.06,.137),p(.109,roof-.37,.137),.068,.068,iron,6);
  if(seed%3===0){
    box([door,3.39,.184],[.1,.088,.411],iron);
    masonry.tube(p(door,3.32,.362),p(door,3.05,.362),.149,.103,'#f8d895',5,true);
    masonry.tube(p(door,3.29,.362),p(door,3.43,.362),.195,.049,iron,5,true);
    addLampSite(p(door,3.16,.41));
  }
}

/** Survey of London, Monograph 19, pp. 404–407. The seven main bays
 * of 51–67 are split across two surveyed lots. The yellow-brick frontage
 * at 69–75 has a separate grey upper floor.
 * @param {Lot} lot */
function mewsBuilding(lot){
  const id=lot.block.id,house=mewsHouses.get(id),research=mewsWest.has(id);
  const paint=research?'#435460':id===rogerWilliams?'#caaa73':
    ['#b19776','#c4a080','#c4b08d','#bd946e'][id%4];
  const roof=lot.roof,sides=shell(lot,roof,paint);
  const front=house??(id===rogerWilliams?2:0);
  const {p,box,yaw,width}=sides[front];
  if(house!==undefined)carriageFront(sides[front],id,roof);
  else if(research){
    const bays=id===748992328?3:4,pitch=width/bays;
    sides[front].windows(.17,roof-.35,4,finish.curtainWall,'#466474',pitch/3);
    for(let i=0;i<bays;i++){
      box([i*pitch+.153,roof*.5,.117],[.305,roof,.297],iron);
      box([(i+.5)*pitch,roof-.224,.117],[pitch,.448,.307],light);
    }
    for(let i=1;i<=3;i++)box([width*.5,i*3.54,.078],[width,.331,.201],iron);
    if(bays===3){
      glazedDoors(sides[front],width/2,2,3.42,.131);
      box([width/2,3.39,.215],[5.81,.637,.457],iron);
      plate(lettering('51–67 Chenies Mews',iron,light),p(width/2,3.39,.458),5.79,.625,yaw);
    }
  }else{
    sides[front].windows(.088,10.11,3,finish.classroom,paint,3.1);
    sides[front].windows(10.11,roof-.21,1,finish.steel,'#959fa1',2.4);
    box([width/2,10.11,.086],[width,.24,.277],cement);
    glazedDoors(sides[front],width/2,2,2.94,.142);
    box([width/2,3.376,.182],[6.46,.68,.436],iron);
    plate(lettering('Roger Williams Building',iron,light),p(width/2,3.376,.415),6.428,.66,yaw);
    addLampSite(p(width/2,2.975,.45));
  }
  for(const [i,side] of sides.entries()){
    if(i===front||side.width<3.2)continue;
    side.windows(.31,roof-.426,research||id===rogerWilliams?4:2,
      research?finish.steel:finish.sash,paint,2.75);
    side.box([side.width/2,roof-.138,.057],[side.width,.27,.186],cement);
  }
}

/** @param {Lot} lot */
function buildings(lot){
  const id=lot.block.id,roof=campusRoofs.get(id)??lot.roof;
  if(mewsHouses.has(id)||mewsWest.has(id)||id===rogerWilliams){
    mewsBuilding(lot);
    return;
  }
  const sides=shell(lot,roof,id===studentCentre?brick:id===theatre?burnt:'#997363');
  if(id===studentCentre)studentBuilding(sides,roof);
  if(id===theatre)playhouse(sides[5],roof);
  if(id===archaeology)instituteEntrance(sides[16]);
  for(const [i,side] of sides.entries()){
    if(id===studentCentre&&[1,3,13].includes(i) || id===theatre&&i===5 || side.width<3)continue;
    const {width,box}=side;
    if(id===archaeology){
      side.windows(i===16?4.11:.32,roof-.52,i===16?6:7,finish.classroom,'#997363',2.6);
      for(let j=1;j<=6;j++)box([width/2,j*3.37+.36,.067],[width,.12,.16],cement);
    } else if(id===studentCentre){
      if(i===4||i===7)side.windows(4.31,roof-.51,4,finish.steel,brick,3);
    } else if(i===3||i===15||i===11)side.windows(.6,12.21,3,finish.steel,burnt,3.4);
    box([width/2,roof-.15,.03],[width,.28,.17],cement);
  }
}

/** The garden and canopy sit outside the existing chemistry building.
 * @param {Lot} lot */
function livingWall(lot){
  const {box,p,yaw,width}=elevationFace(lot.block.walls[0],27);
  const greens=['#598052','#496b44','#72924e','#84a658','#4b7961','#92a954'];
  for(const side of [-1,1]){
    const u=width/2+side*9.73;
    box([u,5.53,.41],[11.04,8.26,.97],'#334c39');
    for(let i=0;i<13;i++)for(let j=0;j<6;j++){
      const wave=Math.sin(i*.59+j*.35+side);
      const index=Math.floor(3.8+1.3*wave-j*.47);
      const x=u+(i-6)*.822,y=5.53+(j-2.5)*1.32;
      foliage.ellipsoid(p(x,y,.923),[.79,.97,.33],greens[index],6,4,wave*.4,yaw);
      if((i*3+j)%8===0)for(let k=-1;k<=1;k++)
        box([x+k*.14,y+.17*Math.cos(i+k),1.254],[.094,.089,.065],j%2?'#e9db97':'#bcc3dc',0,k*.42);
    }
    box([u,9.74,.46],[11.2,.15,1.16],iron);
  }
  const mid=width/2;
  box([mid,3.91,1.26],[8.86,.23,2.67],iron);
  box([mid,4.47,.47],[8.68,1.01,.32],iron);
  plate(lettering('Christopher Ingold Building',iron,light),p(mid,4.48,.65),8.65,.99,yaw);
  for(const sign of [-1,1]){
    masonry.tube(p(mid+sign*3.76,5.74,.37),p(mid+sign*3.76,4,2.5),.04,.04,iron,6);
    box([mid+sign*2.31,3.784,1.57],[2.62,.043,.14],'#ffebbc');
    addLampSite(p(mid+sign*2.31,3.69,1.57));
  }
}

const street=localModel(gordon,{scenery});
const bicentenary=signSource(192,480,(ctx,w,h)=>{
  ctx.fillStyle='#652e83';ctx.fillRect(0,0,w,h);
  ctx.fillStyle='#57d0c5';ctx.beginPath();ctx.moveTo(0,264);ctx.lineTo(w,196);
  ctx.lineTo(w,272);ctx.lineTo(0,345);ctx.fill();
  ctx.fillStyle='#ffc262';ctx.beginPath();ctx.arc(144,243,31,0,2*Math.PI);ctx.fill();
  ctx.fillStyle='#ffffff';ctx.textAlign='center';ctx.font='bold 70px Arial';
  ctx.fillText('UCL',w/2,79);ctx.font='bold 88px Arial';ctx.fillText('200',w/2,164);
  ctx.font='bold 33px Arial';ctx.fillText('1826',w/2,388);ctx.fillText('2026',w/2,435);
});

/** @param {number} u @param {number} v */
function banner(u,v){
  const {p,box}=street, arm=u<0?1:-1;
  const [x,,z]=p(u,0,v);
  treeSites.push({x,z});
  scenery.tube(p(u,-.04,v),p(u,5.98,v),.081,.062,iron,7,true);
  scenery.tube(p(u,0,v),p(u,.61,v),.17,.116,iron,7,true);
  for(const y of [3.14,5.68])box([u+.58*arm,y,v],[1.29,.068,.069],iron);
  for(const s of [-1,1])
    plate(bicentenary,p(u+.61*arm,4.41,v+s*.031),1,2.51,gordon.yaw+(s<0?Math.PI:0));
}

/** @param {number} u @param {number} v @param {number} i */
function planter(u,v,i){
  const {p,box}=street,side=u<0?-1:1;
  const body=i%3===0?'#406864':i%3===1?'#6f8593':'#a4553c';
  box([u+side*.14,.288,v],[1.15,.57,3.69],body);
  box([u+side*.14,.573,v],[1.2,.054,3.77],'#344b43');
  for(let k=-3;k<=3;k++){
    const h=.31+.15*Math.sin(i*11+k*3);
    foliage.ellipsoid(p(u+.15*side,.58+h*.47,v+k*.505),[.47,h,.46],
      ['#71984c','#8caa51','#457457','#659368'][(k+i+3)%4],5,4,.2,gordon.yaw);
    if((i+k)%3===0)for(let l=-1;l<2;l++)
      box([u+.08*l,.62+h*1.34,v+k*.505+l*.133],[.12,.13,.11],i%2?'#e1b756':'#b99bd6');
  }
  // The seat is cantilevered from the metal planter rather than separate legs.
  for(let k=0;k<4;k++)box([u-side*(.46+k*.098),.48,v],[.086,.075,2.55],'#bd8451');
  for(const s of [-1,1])box([u-side*.54,.397,v+s*.92],[.56,.104,.11],iron);
}

/** @param {number} u @param {number} v */
function picnic(u,v){
  const {p,box}=street, orange='#dc612d', edge='#ed873b';
  scenery.tube(p(u,.028,v),p(u,.77,v),.074,.065,orange,6);
  scenery.tube(p(u,.69,v),p(u,.78,v),.531,.531,edge,12,true);
  scenery.tube(p(u,.026,v),p(u,.092,v),.295,.273,orange,10,true);
  for(const side of [-1,1]){
    const x=u+side*.796;
    box([x,.483,v],[.51,.077,.558],edge);
    box([x+side*.232,.743,v],[.068,.502,.558],orange,0,-side*.105);
    for(const z of [-.218,.218])for(const s of [-1,1])
      box([x+s*.191,.261,v+z],[.046,.482,.045],orange);
  }
}

/** @param {number} u @param {number} v */
function stands(u,v){
  const {p}=street;
  for(let i=-1;i<=1;i++){
    const a=v+i*1.21;
    for(const s of [-1,1])scenery.tube(p(u+s*.43,.018,a),p(u+s*.43,.859,a),.033,.033,iron,6);
    scenery.tube(p(u-.46,.838,a),p(u+.46,.838,a),.034,.034,iron,6,true);
  }
}

/** Short runs of stone setts at the lane edges leave the wheel tracks
 * smooth. The centre of each drain follows the surveyed bend.
 * @param {number[][]} points @param {number} half */
function mewsSetts(points,half){
  const colors=['#837d72','#8d887f','#807c74','#918d82','#8b8578'];
  for(let j=1;j<points.length;j++){
    const [x,z]=points[j-1],dx=points[j][0]-x,dz=points[j][1]-z;
    const length=Math.hypot(dx,dz);
    if(length<4)continue;
    const {p}=localModel({x,z,yaw:Math.atan2(-dz,dx)},{scenery});
    const count=Math.max(1,Math.round(length/.64));
    for(const s of [-1,1]){
      const left=s*half-.36,right=s*half+.36;
      for(let i=0;i<count;i++){
        const a=length*i/count,b=length*(i+1)/count;
        const color=colors[(i*3+j)%colors.length];
        pavement.quad(p(a,.059,left),p(a,.059,right),p(b,.059,right),p(b,.059,left),color);
      }
      const k=s*half;
      for(let u=7;u<length-2;u+=16){
        pavement.quad(p(u,.065,k-.26),p(u,.065,k+.26),p(u+.67,.065,k+.26),p(u+.67,.065,k-.26),iron);
        for(let n=1;n<=5;n++){
          const x=u+n*.106;
          pavement.quad(p(x,.072,k-.25),p(x,.072,k+.25),p(x+.04,.072,k+.25),p(x+.04,.072,k-.25),'#63635c');
        }
      }
    }
  }
}

/** The paving follows the two existing pedestrian ways.
 * @param {Layout} layout */
function sharedStreet(layout){
  const {p}=street;
  for(const line of layout.lines){
    if(line.id===131666899||line.id===131666898)mewsSetts(line.points,line.half);
    if(line.id!==4059306&&line.id!==18309858)continue;
    const local=line.points.map(([x,z])=>{
      const c=Math.cos(gordon.yaw),s=Math.sin(gordon.yaw);
      return [(x-gordon.x)*c-(z-gordon.z)*s,(x-gordon.x)*s+(z-gordon.z)*c];
    });
    for(let i=1;i<local.length;i++){
      const [u0,v0]=local[i-1],[u1,v1]=local[i], n=Math.ceil(Math.abs(v1-v0)/4.6);
      /** @param {number} t @param {number} x */
      const corner=(t,x)=>p(u0+(u1-u0)*t+x,.059,v0+(v1-v0)*t);
      for(let j=0;j<n;j++){
        const t0=(j+1)/n,t1=j/n;
        const breaks=[-3.15,-2.93,-2.72,2.72,2.93,3.15];
        for(let k=0;k<5;k++){
          const a=breaks[k],b=breaks[k+1];
          pavement.quad(corner(t0,a),corner(t1,a),corner(t1,b),corner(t0,b),
            k===2?(j%2?'#c7bcaa':'#cbc1ae'):k%2?'#a79e8e':'#e0d4bf');
        }
      }
    }
  }
  /** @param {number[][]} candidates @param {number} w @param {number} d
   * @param {(u:number,v:number,index:number)=>void} emit */
  function place(candidates,w,d,emit){
    for(const [index,[u,v]] of candidates.entries()){
      let clear=true;
      for(const a of [-w,0,w])for(const b of [-d,0,d]){
        const [x,,z]=p(u+a,0,v+b);
        if(layout.paved(x,z,.26)||layout.buildingAt(x,z,.43)||
          treeSites.some(site=>(x-site.x)**2+(z-site.z)**2<.92**2))clear=false;
      }
      if(clear)emit(u,v,index);
    }
  }
  place(gordonBanners,.18,.18,banner);
  place(gordonBeds,.83,1.89,planter);
  place(gordonTables,1.07,.56,picnic);
  place(gordonCycleStands,.47,1.26,stands);
}

/** @param {Layout} layout */
export function buildCampus(layout){
  for(const lot of layout.lots){
    if(campusIds.has(lot.block.id))buildings(lot);
    if(lot.block.id===ingold)livingWall(lot);
  }
  sharedStreet(layout);
}
