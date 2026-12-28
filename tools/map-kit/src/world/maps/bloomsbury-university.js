// @ts-check
import { frontageMaterial as finish } from '../../data/map-assets.js';
import { localModel, emitFrontageCourse } from '../assets/index.js';
import { addLampSite, masonry, plate, namedSign } from '../geometry.js';
import { elevation } from './bloomsbury-terrain.js';
import { signSource } from '../../core/sign-source.js';
import { rgb } from '../../core/math.js';
import { houseNames, universityFurniture } from '../../data/bloomsbury-university.js';

/** @typedef {import('./bloomsbury-facades.js').Wall} Wall
 * @typedef {import('./bloomsbury-facades.js').Lot} Lot
 * @typedef {import('../../data/bloomsbury-university.js').College} College */

const bronze='#564739',ink='#213339',cream='#eee1c9',glass='#395361',iron='#293235';
const yaw=.596, half=Math.PI/2;
const district=localModel({x:0,z:0,yaw},{scenery:masonry});

/** Masked labels at a resolution suited to 4 m fascias. Keep the width
 * bounded even on long department names. @param {string} title
 * @param {string} sub @param {string} paper */
function address(title,sub,paper){
  return signSource(512,100,(ctx,w,h,mask)=>{
    ctx.fillStyle=mask?'#000':paper;
    ctx.fillRect(0,0,w,h);
    ctx.fillStyle=mask?'#fff':'#fff8de';
    ctx.textAlign='center';
    ctx.font='bold 51px Arial';
    ctx.fillText(title,w/2,54,w-24);
    ctx.font='bold 21px Arial';
    ctx.fillText(sub,w/2,87,w-21);
  },new Float32Array([...rgb(paper),...rgb('#fff8de')]));
}

/** @param {Wall} face @param {number} x @param {number} y @param {number} span
 * @param {string} title @param {string} subtitle */
function entrance(face,x,y,span,title,subtitle,colour=ink){
  const {point,panel,yaw}=face;
  const w=Math.min(7.3,span), doors=w>4.7?4:2;
  panel(y,y+3.3,colour,x-w/2,x+w/2,.225);
  for(let i=0;i<doors;i++){
    const pitch=(w-.38)/doors,u=x+(i+.5-doors/2)*pitch;
    panel(y+.11,y+2.75,i%2?'#4c6a73':glass,u-pitch/2+.05,u+pitch/2-.05,.245);
    panel(y+1.34,y+1.41,cream,u-pitch/2+.05,u+pitch/2-.05,.255);
    masonry.box(point(u+(i%2?-1:1)*pitch*.31,y+1.14,.29),[.046,.81,.072],cream,yaw);
  }
  masonry.box(point(x,y+3.81,.53),[w+.49,.17,1.19],colour,yaw);
  masonry.box(point(x,y+3.27,.27),[w+.08,.89,.135],colour,yaw);
  plate(address(title,subtitle,colour),point(x,y+3.27,.35),Math.min(w,4.45),.842,yaw);
  for(const s of [-1,1]){
    masonry.box(point(x+s*w*.48,y+1.42,.237),[.17,2.92,.19],colour,yaw);
    masonry.box(point(x+s*w*.32,y+3.71,.84),[.76,.042,.11],'#ffe2a3',yaw);
  }
  addLampSite(point(x,y+3.64,.79));
}

/** @param {Wall} face @param {number} roof @param {number} low @param {College} design */
function courseFrame(face,roof,low,design){
  const {point,width,yaw}=face;
  const ground=elevation(face.x,face.z);
  const bays=Math.max(1,Math.round(width/design.pitch));
  const pitch=width/bays;
  /** @param {number} base @param {number} top @param {number} family
   * @param {number} floors @param {string} color */
  function course(base,top,family,floors,color,offset=0){
    emitFrontageCourse({face,left:0,right:width,base,top,bays,floors,family,color,offset},{masonry});
  }
  /** @param {number} u @param {number} y @param {number} w @param {number} h
   * @param {number} depth @param {string} col */
  function relief(u,y,w,h,depth,col){
    const a=u-w*.5,b=u+w*.5,lo=y-h*.5,hi=y+h*.5;
    face.panel(lo,hi,col,a,b,depth);
    if(depth<.19 || face.score>16)return;
    if(w>h){
      masonry.quad(point(a,lo,0),point(b,lo,0),point(b,lo,depth),point(a,lo,depth),col,[0,-1,0]);
    }else{
      for(const s of [-1,1]){
        const i=s<0?a:b;
        masonry.quad(point(i,lo,0),point(i,hi,0),point(i,hi,depth),point(i,lo,depth),col,
          [s*face.normal[2],0,-s*face.normal[0]]);
      }
    }
  }
  /** @param {number} y @param {number} h @param {number} depth @param {string} col */
  const band=(y,h,depth,col)=>relief(width/2,y,width,h,depth,col);
  const first=Math.min(roof-1.45,ground+4.14);
  if(ground+.31>low)face.panel(low,ground+.31,'#766b60');
  return {ground,first,bays,pitch,course,relief,band};
}
/** @typedef {ReturnType<typeof courseFrame>} Courses */

/** Side lights and a folded canopy. The ramp landing is higher than the
 * street, so use the same local datum as its pair of doors.
 * @param {Wall} f @param {number} x @param {number} y @param {number} w
 * @param {boolean} west */
function ioePorch(f,x,y,w,west){
  const {panel,point,yaw}=f;
  const fascia=west?'#733849':'#283840', metal='#b39f7a';
  for(const s of [-1,1]){
    const u=x+s*(w/2+.33);
    masonry.box(point(u,y+1.86,.29),[.59,3.82,.42],bronze,yaw);
    panel(y+.24,y+3.47,'#375264',u-.237,u+.237,.51);
    for(let j=1;j<=7;j++)panel(y+.41*j,y+.41*j+.043,metal,u-.24,u+.24,.532);
    masonry.box(point(u,y+2.14,.56),[.074,2.57,.08],'#ffe2a3',yaw);
    // Narrow bronze rails over the glazing and matching kick plates.
    for(const leaf of [1,3]){
      const a=x+s*leaf*(w-.38)/8,b=(w-.38)/8-.05;
      panel(y+.1,y+.33,bronze,a-b,a+b,.261);
      panel(y+2.36,y+2.44,metal,a-b,a+b,.263);
      panel(y+2.46,y+2.74,'#74929b',a-b,a+b,.26);
    }
  }
  masonry.box(point(x,y+3.98,.6),[w+1.44,.19,1.39],'#c9bcaa',yaw);
  masonry.box(point(x,y+3.82,1.17),[w+1.36,.17,.18],fascia,yaw);
  for(let i=-5;i<=5;i++)masonry.box(point(x+i*.64,y+3.714,.72),[.048,.055,.91],bronze,yaw);
}

/** Lasdun's long east spine has five projecting stair cores. The rear
 * Library wing and the return to the concourse have a lower roof line.
 * @param {Wall} f @param {Courses} c @param {number} roof @param {College} design */
function institute(f,c,roof,design){
  const {width,point,panel,yaw:angle}=f;
  const {ground:y,first,bays,pitch,band,relief}=c;
  const [x,,z]=point(width/2,0),u=x*Math.cos(yaw)-z*Math.sin(yaw),v=x*Math.sin(yaw)+z*Math.cos(yaw);
  const east=Math.sin(angle-yaw)>.93;
  const core=u>239 || (u>216 && u<219 && width>8);
  const library=u<196.5 && v<270;
  const height=library?roof-3.6:roof;
  const floors=library?2:5;
  const concrete=design.trim;
  if(core||width<3.8){
    panel(y+.31,roof+.48,core?concrete:'#a99f8e');
    if(width>1.25){
      relief(.52,(roof+y)/2,.12,roof-y,.031,bronze);
      if(width>5){
        relief(width-.52,(roof+y)/2,.12,roof-y,.031,bronze);
        // Precast stair towers. Formwork joints continue down to the
        // plinth and each landing has a recessed slit behind bronze fins.
        const panels=Math.ceil((width-2)/1.66);
        for(let j=1;j<panels;j++){
          const a=1.51+(width-2.03)*j/panels;
          relief(a,(roof+y)/2,.041,roof-y,.022,'#958c7c');
        }
        band(y+.47,.38,.12,'#877a6a');
        band(y+.77,.11,.14,concrete);
        for(let i=1;i<=5;i++){
          const bottom=first+(i-1)*(roof-first)/5;
          panel(bottom+.11,bottom+1.61,ink,.86,1.34,.06);
          panel(bottom,bottom+.046,'#918a7f',0,width,.025);
          panel(bottom+.19,bottom+1.53,'#5a6c71',.931,1.269,.074);
          panel(bottom+.51,bottom+.57,bronze,.86,1.34,.084);
          relief(1.1,bottom+.105,.72,.093,.18,concrete);
        }
        const mid=width/2;
        panel(y+1.12,y+2.45,ink,mid-1.17,mid+1.17,.056);
        for(let j=0;j<9;j++)relief(mid,y+1.23+.14*j,2.22,.079,.12,'#907f6b');
        relief(mid,y+2.51,2.49,.15,.22,concrete);
        band(roof+.5,.34,.29,concrete);
      }
    }
    return;
  }
  panel(y+.31,first,ink);
  // Matte bronze spandrels, paired panes, expressed slabs and precast fins.
  panel(first,height,bronze);
  if(library)panel(height,roof,'#9e9180');
  for(let i=0;i<floors;i++){
    const h=(height-first)/floors,b=first+h*i;
    panel(b+.22,b+h*.34,design.body,0,width,.062);
    panel(b+h*.35,b+h-.14,i%2?'#465b64':'#5a6c71',0,width,.071);
    band(b,.24,.42,concrete);
    band(b+h*.39,.11,.14,bronze);
  }
  for(let i=0;i<=bays;i++){
    const pos=pitch*i;
    relief(pos,(first+height)/2,i%3?.088:.23,height-first,i%3?.15:.41,i%3?bronze:concrete);
    if(i<bays)panel(y+.41,first-.22,i%2?'#40535a':'#323e47',pos+.06,pos+pitch-.06,.06);
    if(i%3===0)relief(pos,(y+first)/2,.43,first-y,.34,concrete);
    if(i<bays && design.title==='IOE' && width>8){
      // Closed blinds break up the long reflecting ribbon. Keep the main
      // mullions in front of each panel on both elevations.
      for(let j=0;j<floors;j++){
        const h=(height-first)/floors,top=first+h*(j+1)-.16;
        const shade=(i*7+j*3+Math.round(v))%13;
        if(shade<5)panel(top-(.19+.066*shade)*h,top,shade%2?'#9f998d':'#85877e',
          pos+.075,pos+pitch-.075,.091);
      }
      panel(y+2.86,first-.22,'#587278',pos+.06,pos+pitch-.06,.074);
      panel(y+2.79,y+2.86,bronze,pos+.06,pos+pitch-.06,.087);
    }
  }
  band(height,.41,.43,concrete);
  const ioe=design.title==='IOE';
  if(east && width>13 && (!ioe?v>164&&v<350:v>267&&v<300)){
    entrance(f,width*.5,y,6.55,ioe?'UCL    IOE':design.title,ioe?'20 BEDFORD WAY   /   LEVEL 3':
      design.title==='IALS'?'UNIVERSITY OF LONDON':'UCL    /    PSYCHOLOGY','#283840');
    if(ioe)ioePorch(f,width*.5,y,6.55,false);
    for(const s of [-1,1])relief(width*.5+3.94*s,y+2.12,.64,4.24,.36,concrete);
  }
  if(!east && ioe && u>210 && u<212 && v>280 && v<300 && width>12){
    const [dx,,dz]=point(3.9,0);
    entrance(f,3.9,elevation(dx,dz),6.2,'UCL    IOE','LEVEL 4    /    LOGAN HALL','#733849');
    ioePorch(f,3.9,elevation(dx,dz),6.2,true);
  }
  if(!east && ioe && width>8){
    // The library has deeper reading-room reveals. Above the concourse the
    // upper storeys appear to step forward over the sheltered ground floor.
    for(let i=0;i<floors;i++){
      const b=first+i*(height-first)/floors;
      const depth=library?.88:.54+.13*i;
      band(b+.15,.34,depth,concrete);
      band(b-.08,.098,depth-.06,bronze);
    }
    for(let i=1;i<bays;i+=3)relief(i*pitch,(height+first)/2,.26,height-first,.56,concrete);
  }
}

/** @param {Wall} f @param {Courses} c @param {number} roof @param {College} design */
function senateWing(f,c,roof,design){
  const {ground:y,first,course,bays,pitch,relief,band}=c;
  const {body,trim}=design;
  const {width,panel}=f;
  const spine=Math.abs(f.x-294.2)<10 && Math.abs(f.z-327.2)<10;
  course(y+.31,first,finish.steel,1,'#c0b09a');
  course(first,roof-.61,finish.stone,4,body);
  panel(roof-.61,roof,trim);
  band(y+.47,.47,.13,'#aa9c89');
  band(first,.24,.27,trim);
  band(roof-.13,.39,.28,trim);
  for(let i=0;i<=bays;i++){
    const w=i===0||i===bays?.42:.36;
    relief(i*pitch,(roof+y)/2,w,roof-y,i%3===0?.32:.19,trim);
    relief(i*pitch,y+2,w+.13,4,.25,body);
    if(i===bays)continue;
    const left=i*pitch+.28,right=(i+1)*pitch-.28;
    for(let j=1;j<=3;j++){
      const h=first+j*(roof-first-.61)/4;
      panel(h-.31,h+.32,'#9d9281',left,right,.04);
      panel(h-.23,h+.23,'#b8ad99',left+.065,right-.065,.06);
    }
    panel(y+.86,first-.47,'#31404a',left,right,.09);
    relief((i+.5)*pitch,y+2.14,.062,2.69,.12,bronze);
    panel(y+2.86,y+2.96,bronze,left,right,.126);
  }
  if(spine && width>5 && width<6 && Math.abs(Math.sin(f.yaw-yaw))>.94){
    entrance(f,width/2,y+.86,4.36,'SENATE HOUSE','UNIVERSITY OF LONDON','#413c33');
    const mid=width/2,brass='#c7a06a';
    for(const s of [-1,1]){
      const x=mid+s*2.21;
      relief(x,y+2.22,.27,2.94,.49,bronze);
      relief(x,y+2.45,.12,2.27,.52,brass);
      const u=mid+s*.995;
      relief(u,y+1.12,1.85,.32,.28,bronze);
      relief(u,y+1.33,1.85,.073,.28,brass);
      for(let i=-1;i<=1;i++)relief(u+i*.46,y+2.96,.051,1.21,.285,brass);
      for(const a of [2.47,3.41])relief(u,y+a,1.87,.052,.29,brass);
    }
    relief(mid,y+4.715,4.95,.12,1.16,brass);
  }
}

/** Bridges span only the two breaks in the *upper* spine. Leave both
 * surveyed through-passages open at street level.
 * @param {number} roof */
export function senateArcade(roof){
  const {p,box}=district, floor=elevation(294.2,327.2), lintel=floor+5.46;
  for(const v of [426.6,445.25]){
    box([59.9,(lintel+roof)/2,v],[12.76,roof-lintel,4.61],'#d3c5af');
    box([59.9,lintel,v],[13.52,.38,4.87],'#eee1cc');
    for(const sign of [-1,1]){
      const u=59.9+sign*6.42;
      for(let i=0;i<3;i++){
        const h=lintel+2.71+4.16*i;
        box([u,h,v],[.16,2.95,2.21],glass);
        box([u+sign*.1,h,v],[.11,2.97,.12],bronze);
        box([u+sign*.1,h-.65,v],[.11,.12,2.25],bronze);
      }
      box([u,lintel-.24,v],[.39,.14,3.72],bronze);
      box([59.9+sign*2.8,lintel-.23,v],[1.27,.09,.54],'#ffdc94');
      // Stone reveals around the through-route, with stepped caps and
      // fluted bronze grilles facing the two approach courts.
      for(const s of [-1,1]){
        const z=v+s*2.23;
        box([u,floor+2.47,z],[.58,5.23,.37],'#cdbda9');
        box([u,floor+.34,z],[.69,.84,.48],'#a99b89');
        box([u,floor+4.91,z],[.72,.34,.52],cream);
        box([u+sign*.32,floor+2.85,z],[.14,2.79,.31],bronze);
        box([u+sign*.41,floor+2.85,z],[.058,2.44,.21],'#efc684');
        for(let j=-2;j<=2;j++)box([u+sign*.463,floor+2.85+j*.43,z],[.051,.058,.27],bronze);
      }
    }
    addLampSite(p(59.9,lintel-.36,v));
    for(const u of [54.2,57.2,60,62.8,65.65]){
      box([u,lintel-.32,v],[.2,.28,4.42],'#b6aa97');
      for(const s of [-1,1])box([u,floor+2.55,v+s*2.22],[.26,5.27,.13],'#cabfaa');
    }
  }
  for(const sign of [-1,1]){
    const u=59.9+sign*8.88;
    for(const t of [-1,1]){
      box([u,floor+4.48,435.9+t*2.45],[.68,9.3,.64],'#efe3ca');
      box([u+sign*.36,floor+3.84,435.9+t*2.45],[.18,2.43,.27],'#efbd73');
    }
    box([u,floor+6.2,435.9],[.43,1.14,5.47],bronze);
    for(let j=-4;j<=4;j++){
      const h=1.79-Math.abs(j)*.245;
      box([u,floor+7.01+h/2,435.9+j*.43],[.21,h,.32],'#c6ae83');
    }
    plate(namedSign('UNIVERSITY','OF LONDON',bronze,cream),
      p(u+sign*.24,floor+6.2,435.9),5.18,1,yaw+sign*half);
  }
}

/** @param {Wall} face @param {Courses} c @param {number} roof @param {College} design
 * @param {string} [name] */
function terrace(face,c,roof,design,name){
  const {ground:y,first,bays,pitch,course,band,relief}=c;
  const {width,point,panel,yaw}=face;
  const {trim,body}=design;
  course(y+.31,first,finish.rusticated,1,trim);
  course(first,roof-.46,finish.sash,design.floors,body);
  panel(roof-.46,roof,trim);
  band(first,.26,.19,trim);
  band(roof-.49,.22,.23,trim);
  if(width<4.25||face.score>13)return;
  const houses=Math.max(1,Math.round(bays/3));
  const division=width/houses;
  for(let i=0;i<houses;i++){
    const left=i*division,door=left+Math.min(division*.28,pitch*.51);
    const paint=['#223c39','#683a33','#20384d','#363639'][Math.abs(Math.round(face.x)+i)%4];
    relief(door,y+1.47,1.66,2.94,.116,paint);
    for(const side of [-1,1]){
      relief(door+side*.91,y+1.57,.21,3.14,.23,trim);
      for(const h of [.64,1.93])panel(y+h-.43,y+h+.43,iron,door+side*.33-.22,door+side*.33+.22,.13);
    }
    relief(door,y+1.31,.43,.095,.16,'#bd9b61');
    relief(door,y+3.23,2.31,.21,.33,trim);
    if(!i && name){
      const pos=door+1.55;
      relief(pos,y+1.83,1.23,.47,.19,ink);
      plate(address(name,design.street.toUpperCase(),ink),point(pos,y+1.83,.212),1.2,.37,yaw);
    }
    relief(left+.06,(y+roof)/2,.09,roof-y,.116,iron);
    const start=door+1.19,end=left+division-.25;
    if(end-start<.72)continue;
    panel(y+.06,y+.65,'#413f3e',start,end,.05);
    for(const h of [.27,1.01])relief((start+end)/2,y+h,end-start,.055,.31,iron);
    const n=Math.ceil((end-start)/.24);
    for(let j=0;j<=n;j++){
      const u=start+(end-start)*j/n;
      panel(y+.025,y+1.16,iron,u-.025,u+.025,.286);
    }
  }
}

/** Red brick wards with pale string courses, recessed window heads and
 * a voussoir arch on the inset central bay facing Gower Street.
 * @param {Wall} f @param {Courses} c @param {number} roof @param {College} design */
function ward(f,c,roof,design){
  const {width,point,panel,normal,yaw:angle}=f;
  const {ground:y,bays,pitch,band,course,relief}=c;
  const {trim,body}=design, first=y+4.84, step=(roof-first-.75)/4;
  const entry=Math.sin(angle-yaw)>.97 && width>10 && width<11;
  course(y+.31,first,finish.roundHead,1,'#95432e');
  course(first,roof-.75,finish.sash,4,body);
  panel(roof-.75,roof,body);
  band(y+.32,.5,.18,'#685345');
  for(let j=0;j<=4;j++){
    const h=first+j*step;
    band(h,.23,.21,trim);
    band(h-.31,.085,.079,'#e1b28d');
  }
  band(roof-.15,.31,.32,'#803626');
  if(width<2.4)return;
  for(let i=0;i<bays;i++){
    const x=pitch*(i+.5);
    if(i%3===0){
      relief(i*pitch+.19,(y+roof)/2,.48,roof-y,.29,'#a2432b');
      for(let j=0;j<5;j++)relief(i*pitch+.19,first+j*step,.57,.28,.32,trim);
    }
    for(let j=0;j<4;j++){
      const base=first+j*step;
      relief(x,base+.35,pitch*.72,.14,.18,trim);
      relief(x,base+step-.39,pitch*.73,.22,.11,'#7b3127');
      relief(x,base+step-.4,.24,.31,.15,trim);
    }
  }
  if(!entry)return;
  const mid=width/2, spring=y+3.63;
  const arc=(/** @type {number} */ t,/** @type {number} */ r,/** @type {number} */ d)=>
    point(mid+Math.cos(t)*r,spring+Math.sin(t)*r,d);
  for(let i=0;i<19;i++){
    const a=i*Math.PI/19,b=(i+1)*Math.PI/19;
    masonry.triangle(point(mid,spring,.31),arc(a,2.57,.31),arc(b,2.57,.31),glass,normal);
    masonry.quad(arc(a,2.54,.41),arc(a,3.04,.41),arc(b,3.04,.41),arc(b,2.54,.41),i%2?trim:'#c99369',normal);
    if(i%2) masonry.tube(arc(a,.04,.33),arc(a,2.54,.33),.04,.04,bronze,4,false);
  }
  for(const s of [-1,1]){
    relief(mid+2.79*s,(y+spring)/2,.5,spring-y,.41,trim);
    relief(mid+2.79*s,spring,.83,.28,.45,cream);
    relief(mid+3.88*s,(y+roof)/2,.63,roof-y,.36,body);
  }
  entrance(f,mid,y,5.02,design.title,'UCL    /    GOWER STREET','#224b43');
  relief(mid,spring+2.86,.58,.93,.49,cream);
}

/** @param {Wall} f @param {Courses} c @param {number} roof @param {College} design */
function unionFront(f,c,roof,design){
  const {width,point,yaw:angle}=f;
  const {ground:y,first,course,band,bays,pitch,relief}=c;
  const publicSide=Math.sin(angle-yaw)<-.9 || Math.cos(angle-yaw)>.94;
  course(y+.31,first,publicSide?finish.shop:finish.steel,1,ink);
  course(first,roof-.49,finish.sash,3,design.body);
  band(first,.5,.33,design.trim);
  band(roof-.31,.67,.34,design.trim);
  if(!publicSide || width<7)return;
  for(let i=0;i<=bays;i++){
    relief(i*pitch,(first+y)/2,.31,first-y,.21,bronze);
    relief(i*pitch,(first+roof)/2,.29,roof-first,.22,design.trim);
  }
  const cafe=Math.cos(angle-yaw)>.94;
  const fascia=cafe?'#72412e':'#193e41';
  band(first-.71,.91,.27,fascia);
  if(cafe){
    for(let i=0;i<bays;i++)masonry.box(point((i+.5)*pitch,first-1.19,.56),[pitch,.12,1.13],
      i%2?'#e2c9a0':'#774335',angle);
    for(let i=0;i<bays;i++){
      const x=(i+.5)*pitch;
      relief(x,first-1.33,pitch,.26,1.084,i%2?'#f0d6ad':'#844736');
      if(Math.abs(x-width/2)>1.4){
        relief(x,y+.56,pitch-.24,.88,.086,'#664436');
        relief(x,y+1.04,pitch-.19,.115,.19,design.trim);
      }
    }
  }
  for(const s of [-1,1]){
    relief(width/2+3.24*s,first-.68,.33,.96,.33,design.trim);
    for(let i=1;i<=2;i++)relief(width/2+3.24*s,first+i*(roof-first)/3,.53,.46,.33,design.trim);
  }
  plate(address(cafe?'George Farha Café':'Lewis Building',cafe?'GOWER PLACE':'STUDENTS’ UNION UCL',fascia),
    point(width/2,first-.7,.32),5.38,.88,angle);
  for(const s of [-1,1]){
    relief(width/2+s*.59,y+1.43,1.15,2.93,.14,ink);
    relief(width/2+s*.59,y+1.68,.99,2.08,.18,glass);
    relief(width/2+s*.15,y+1.23,.054,.58,.23,cream);
  }
}

/** Pick the longest accessible wall on the named street, rather than
 * repeating the college name on each fragmented return.
 * @param {Wall[]} sides @param {College} design */
export function streetDoor(sides,design){
  let best=-Infinity,selected;
  for(const side of sides){
    if(side.width<5 || side.score>16)continue;
    const score=(side.street===design.street?34:0)+Math.min(side.width,35)-side.score;
    if(score>best){best=score;selected=side;}
  }
  return selected;
}

/** @param {Wall} f @param {Lot} lot @param {College} design @param {boolean} main */
export function universityWall(f,{roof,low,block},design,main){
  const {kind,body,trim,floors}=design;
  const u=f.x*Math.cos(yaw)-f.z*Math.sin(yaw),v=f.x*Math.sin(yaw)+f.z*Math.cos(yaw);
  const philips=kind==='soas' && v<311;
  const slade=design.title==='Warburg Institute' && v>174;
  const title=philips?'Philips Building':slade?'Slade Research Centre':design.title;
  const {width,panel,point,yaw:angle}=f;
  if(width<1.39){panel(low,roof,body);return;}
  if(!main && f.score>15 && (kind==='row'||width<4.6) && kind!=='senate' && kind!=='lasdun'){
    emitFrontageCourse({face:f,left:0,right:width,base:low,top:roof,bays:Math.max(1,Math.round(width/design.pitch)),
      floors:floors+1,family:kind==='brick'||kind==='row'?finish.sash:kind==='classic'?finish.stone:
        kind==='fins'?finish.curtainWall:finish.steel,color:body,offset:0},{masonry});
    return;
  }
  const c=courseFrame(f,roof,low,design);
  const {ground:y,first,bays,pitch,course,band,relief}=c;
  if(kind==='senate')return senateWing(f,c,roof,design);
  if(kind==='lasdun')return institute(f,c,roof,design);
  if(kind==='cruciform')return ward(f,c,roof,design);
  if(kind==='union')return unionFront(f,c,roof,design);
  if(kind==='row')return terrace(f,c,roof,design,main?houseNames.get(block.id):undefined);
  if(kind==='pavilion'){
    course(y+.31,roof-.51,finish.shop,1,body);
    band(roof-.24,.53,.68,body);
    if(main)entrance(f,width/2,y,4.75,title,'RUSSELL SQUARE',body);
    return;
  }
  const fins=kind==='fins', brick=kind==='brick', cloister=kind==='cloister';
  const grid=kind==='grid'||philips||slade;
  const family=cloister?finish.roundHead:fins?finish.curtainWall:grid?finish.steel:brick?finish.sash:finish.stone;
  const cap=roof-(fins?.23:.55);
  course(y+.31,first,cloister?finish.arcade:grid||fins?finish.steel:finish.rusticated,1,
    fins?ink:brick?'#bba688':trim);
  course(first,cap,family,floors,body);
  panel(cap,roof,trim);
  band(first,.24,.177,trim);
  if(width<3.21)return;
  band(roof-.1,.26,.21,trim);
  if(f.score>15 && !main && kind!=='soas' && design.title!=='Warburg Institute'){
    // Yard sides retain the same pitch and horizontal datum as the front.
    for(let j=1;j<floors;j++)band(first+(cap-first)*j/floors,grid?.22:.105,.08,trim);
    for(let i=1;i<bays;i+=3)relief(i*pitch,(y+cap)/2,.19,cap-y,.16,grid?ink:trim);
    return;
  }
  const step=(cap-first)/floors;
  if(grid||fins){
    if(!philips)for(let i=1;i<floors;i++)band(first+i*step,grid?.42:.12,grid?.23:.13,trim);
    for(let i=0;i<=bays;i++){
      const x=i*pitch;
      if(fins){
        masonry.box(point(x,(first+cap)/2,.18),[.126,cap-first,.53],i%3?trim:'#b78962',angle+.43);
      }else relief(x,(first+cap)/2,.225,cap-first,.23,trim);
      if(i%2===0)relief(x,(first+y)/2,.37,first-y,.26,trim);
    }
    if(philips){
      for(let i=0;i<4;i++)band(first+step*i,.62,.82,'#a69d8f');
      for(let i=0;i<=bays;i+=2){
        relief(i*pitch,(first+roof)/2,.61,roof-first,.95,'#b7ae9f');
        relief(i*pitch,first+.37,.96,.64,1.02,'#c4baaa');
      }
    }
  }else{
    band(y+.39,.31,.16,'#9d8f7e');
    band(cap-.21,.24,.26,trim);
    for(let i=0;i<=bays;i++){
      if(i%3===0 || i===bays){
        relief(i*pitch,(first+cap)/2,brick?.36:.46,cap-first,.173,cloister?trim:body);
        relief(i*pitch,cap-.46,.63,.27,.25,trim);
      }
      if(i===bays)break;
      const x=(i+.5)*pitch;
      for(let j=0;j<floors;j++){
        const base=first+j*step;
        panel(base+.31,base+.46,trim,x-pitch*.36,x+pitch*.36,.073);
        if(brick)panel(base+step-.53,base+step-.36,'#653d34',x-pitch*.34,x+pitch*.34,.064);
      }
      if(cloister)relief(i*pitch,(first+y)/2,.47,first-y,.33,trim);
    }
  }
  if(kind==='soas' || design.title==='Warburg Institute'){
    // The survey combines the library and the college, and likewise the
    // research centre and the institute. Select one entrance per range.
    const east=Math.sin(angle-yaw)>.94;
    if(philips)main=east && u>151 && width>30;
    else if(kind==='soas')main=Math.cos(angle-yaw)>.94 && v>339 && width>20;
    else main=east && u>121 && (slade?v<190&&width>14:v<162&&width>10);
  }
  if(!main||!title)return;
  const mid=(Math.floor((bays-1)/2)+.5)*pitch;
  const w=Math.min(5.46,2*mid-.78);
  const subtitle=philips?'SOAS LIBRARY':slade?'UCL    /    WOBURN SQUARE':
    kind==='soas'||title==='Birkbeck'||title==='Warburg Institute'?'UNIVERSITY OF LONDON':
    title==='Student Central'?'MALET STREET':design.street.toUpperCase()||'UNIVERSITY COLLEGE LONDON';
  entrance(f,mid,y,w,title,subtitle,brick?'#42302d':fins?'#16465b':'#243c40');
  if(!fins && width>10){
    for(const sign of [-1,1]){
      const x=mid+sign*(w/2+.31);
      relief(x,y+2.11,.46,4.22,.31,trim);
      relief(x,y+3.06,.22,.89,.38,bronze);
      relief(x,y+3.06,.145,.7,.4,'#ffdea7');
    }
    relief(mid,y+4.25,w+1.36,.33,.46,trim);
  }
}

/** @param {number} id @param {number} roof */
export function campusRoof(id,roof){
  const {box}=district;
  if(id===802236338 || id===40205764){
    const [u,v]=id===802236338?[-28,126]:[136,-99];
    box([u,roof+.94,v],[18,2,6.8],'#756f64');
    for(let i=-2;i<=2;i++){
      box([u+i*3.4,roof+2.22,v],[2.89,.61,4.85],'#989688');
      for(let j=-1;j<=1;j++)box([u+i*3.4,roof+2.54,v+j*1.31],[2.47,.09,.54],ink);
    }
  }
  if(id===875554592){
    // Four lanterns over the library, each with a shadowed concrete lip.
    for(const u of [114,136])for(const v of [270,291]){
      box([u,roof+1.01,v],[13.4,2.11,13.4],'#aa9e89');
      box([u,roof+2.56,v],[12.86,1,12.86],glass);
      box([u,roof+3.18,v],[14,.36,14],'#cac3b4');
      for(let i=-2;i<=2;i++)box([u+i*2.4,roof+3.39,v],[2.13,.15,11.78],'#8d9f9e');
    }
  }
  if(id!==51517608)return;
  for(const v of [212.3,260.1,307.9]){
    box([236.4,roof+1.29,v],[10.5,2.61,10.47],'#b4aca0');
    box([236.4,roof+2.62,v],[10.68,.33,10.74],'#cec5b6');
    box([239.5,roof+2.13,v],[4,.46,10.54],bronze);
  }
  for(const v of [214,234,254]){
    const [x,,z]=district.p(206,0,v);
    masonry.tube([x,roof-.02,z],[x,roof+2.55,z],6.15,.29,'#64818a',4,true);
  }
  for(const v of [269.4,297.5]){
    box([214,roof*.5+1.24,v],[5.25,roof+2.65,5.64],'#b6afa0');
    box([213.9,roof+2.57,v],[5.33,.34,5.83],'#d5cabc');
    for(let i=0;i<6;i++)
      box([211.26,2.8+i*3.65,v],[.17,1.58,.89],'#494844');
  }
}

/** Small racks on the edge of the plaza. @param {ReturnType<typeof localModel>} f */
function bicycles(f){
  const {p,box}=f;
  for(let i=-1;i<=1;i++){
    const u=i*1.42;
    for(const s of [-1,1])box([u,.36,s*.42],[.055,1.02,.055],iron);
    box([u,.87,0],[.055,.055,.89],iron);
    if(i===0)continue;
    const x=u+.14;
    const frame=i>0?'#b94b33':'#317381';
    for(const side of [-1,1]){
      const v=.58*side;
      for(let j=0;j<12;j++){
        const t=j*Math.PI/6,q=(j+1)*Math.PI/6;
        const pt=(/** @type {number} */ t,/** @type {number} */ r)=>p(x,.387+r*Math.sin(t),v+r*Math.cos(t));
        masonry.quad(pt(t,.35),pt(q,.35),pt(q,.303),pt(t,.303),iron,f.direction(1,0,0));
        if(j%3===0)masonry.tube(pt(t,0),pt(t,.32),.009,.009,cream,3,false);
      }
    }
    for(const [a,b,c,d] of [[-.58,.39,-.14,.78],[-.58,.39,-.06,.32],[-.06,.32,-.18,.94],
      [-.14,.78,.36,.77],[-.06,.32,.36,.77],[.58,.39,.29,1.04]])
      masonry.tube(p(x,b,a),p(x,d,c),.032,.032,frame,5,false);
    box([x,.94,-.18],[.16,.08,.25],iron);
    box([x,1.05,.28],[.51,.046,.051],iron);
  }
}

export function universityCourts(){
  for(const site of universityFurniture){
    const {kind,x,z,yaw,w,d,h}=site;
    const f=localModel({...site,y:elevation(x,z)},{scenery:masonry});
    const {box,p}=f;
    if(kind==='steps'){
      for(let i=0;i<6;i++){
        const a=h*(6-i)/6,v=d*((i+.5)/6-.5);
        box([0,(a-.18)/2,v],[w,a+.18,d/6+.009],i%2?'#baab97':'#c6b9a7');
        box([0,a,v+d/12-.037],[w,.043,.081],cream);
      }
      for(const s of [-1,1]){
        box([s*(w/2-.21),.63,0],[.38,1.49,d],'#d3c4aa');
        box([s*(w/2-.21),1.38,0],[.47,.12,d+.08],cream);
      }
    }else if(kind==='beds'){
      box([0,.22,0],[w,.91,d],'#af9f89');
      box([0,h,0],[w+.09,.14,d+.08],'#e2d4ba');
      box([0,h+.065,0],[w-.25,.042,d-.25],'#5c4c39');
      for(let i=-3;i<=3;i++){
        const a=i*w/8;
        masonry.ellipsoid(p(a,h+.13,0),[w*.094,.27+.055*(i%3),d*.42],i%2?'#657737':'#507141',5,3);
        box([a,h+.41,.07],[.17,.081,.14],i%2?'#cca6db':'#ecbf57');
      }
    }else if(kind==='cycles')bicycles(f);
    else if(kind==='notice'){
      const church=z<90,body=church?iron:'#163f52';
      box([0,h/2-.04,0],[w,h+.17,d],body);
      plate(address(church?'BYNG PLACE':'UCL     IOE',church?'CHRIST THE KING':'INSTITUTE OF EDUCATION',body),
        p(0,h-.26,d/2+.014),w*.97,w*.19,yaw);
      for(let i=0;i<3;i++)for(const side of [-1,1]){
        const u=side*w*.215;
        box([u,h-.77-i*.45,d*.51],[w*.37,.39,.02],['#e3a956','#8daaa5','#e7dabb'][i]);
        for(let j=0;j<3;j++)box([u,h-.68-i*.45-j*.057,d*.56],[w*(.22+.04*j),.019,.021],ink);
      }
    }
  }
}
