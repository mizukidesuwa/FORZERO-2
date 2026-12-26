// @ts-check
import { clamp, rgb, UP } from '../../core/math.js';
import { signSource } from '../../core/sign-source.js';
import { doorPaint, facades, londonLandmarks, shopfronts, shoppingStreet } from '../../data/bloomsbury-facades.js';
import { frontageMaterial as finish } from '../../data/map-assets.js';
import { emitCantedBay, emitFanlight, emitFrontageCourse, faceNormal, localModel } from '../assets/index.js';
import { facadeOf, finishSolidModels, indexStreets, inOutline, masonry, plate, streetCell } from '../geometry.js';
import { elevation } from './bloomsbury-terrain.js';
import { buildHospital } from './bloomsbury-hospital.js';
import { bernardParade, bookElevation, storefront, tenant } from './bloomsbury-shops.js';
import { drawApproach } from './bloomsbury-approaches.js';

/** @typedef {import('../../data/bloomsbury.js').Block} Block
 * @typedef {{x:number,z:number,low:number,roof:number,block:Block}} Lot
 * @typedef {{points:number[][],name?:string,kind?:string,half?:number}} Street
 * @typedef {ReturnType<typeof streetIndex>} Streets
 * @typedef {ReturnType<typeof wallFrame>} Wall
 * @typedef {typeof facades[keyof typeof facades]} Style */

/** @param {Street[]} lines */
function streetIndex(lines) {
  return indexStreets(lines.map(line=>({
    name:line.name || '', width:line.half ?? 2, foot:line.kind==='path',
    rows:line.points.map(([x,z])=>({p:[x,0,z]})),
  })),22);
}

/** Only count a street seen by the outward normal of an approximately
 * parallel wall. The nearest road to a building centre can be a side lane.
 * @param {number[]} a @param {number[]} b @param {Streets} streets */
function wallFrame(a,b,streets) {
  const width=Math.hypot(b[0]-a[0],b[1]-a[1]);
  const dx=(b[0]-a[0])/width, dz=(b[1]-a[1])/width;
  const x=(a[0]+b[0])/2, z=(a[1]+b[1])/2;
  const normal=[-dz,0,dx], yaw=Math.atan2(-dz,dx);
  /** @param {number} u @param {number} y @param {number} v */
  const point=(u,y,v=0)=>[a[0]+u*dx-v*dz,y,a[1]+u*dz+v*dx];
  /** @param {number} bottom @param {number} top @param {string} paint */
  function panel(bottom,top,paint,left=0,right=width,offset=0) {
    masonry.quad(point(left,bottom,offset),point(right,bottom,offset),
      point(right,top,offset),point(left,top,offset),paint,normal);
  }
  let score=Infinity, street='';
  if(width>=3.7) for(const segment of streets.get(streetCell(x,z)) ?? []) {
    const {path,ratio}=segment;
    const skew=Math.abs(dx*segment.dz-dz*segment.dx)*Math.sqrt(ratio);
    if(skew>.44) continue;
    const t=clamp(((x-segment.x)*segment.dx+(z-segment.z)*segment.dz)*ratio,0,1);
    const u=segment.x+segment.dx*t-x, v=segment.z+segment.dz*t-z;
    const ahead=dx*v-dz*u, side=Math.abs(dx*u+dz*v);
    if(ahead<1 || ahead>22 || side>ahead*.7) continue;
    // Gordon Square and Gordon Street are now pedestrian streets. Treat
    // them as addresses, ahead of narrow cut-throughs to rear yards.
    const cost=ahead-path.width+side+skew*10+(path.name && (!path.foot || path.width>=2.5)?0:path.foot?9:4);
    if(cost<score) { score=cost; street=path.name; }
  }
  return {point,panel,width,normal,yaw,x,z,score,street};
}

/** @param {Lot} lot @param {number} seed @param {string} street */
function architecture({block,roof,low},seed,street) {
  const {name,kind}=block;
  if(/British Museum|Senate House|Wilkins|St Pancras Chapel|County Hall|Church|St George's|The Wellcome Building/i.test(name)) return facades.stone;
  if(/British Library|St Pancras Renaissance|Cruciform|Russell Hotel|Kimpton|Birkbeck|Royal Free|University Hall|Darwin Building/i.test(name)) return facades.court;
  if(/University College Hospital|Engineering (Front )?Building|Grafton Way Building|Francis Crick|Student Centre|Andrew Huxley|Paul O'Gorman/i.test(name)) return facades.glass;
  if(/Roberts Building|Institute of Education|Institute of Archaeology|Centre Point Tower/i.test(name)) return facades.postwar;
  if(/Mews$/.test(street)) {
    if(kind==='university') return seed%2 ? facades.glass : facades.postwar;
    return facades.terrace;
  }
  if(/Anatomy Building|Elizabeth Garrett Anderson Wing/.test(name)) return facades.stone;
  if(roof-low>34) return (kind==='apartments'||seed%3===0)?facades.postwar:facades.glass;
  if(/^(university|college|school|hospital|civic|public|museum|church)$/.test(kind))
    return seed%3===0 ? facades.stone : facades.court;
  if(/^(office|commercial)$/.test(kind) && (roof-low>21 || /Euston Road/.test(street)))
    return seed%2 ? facades.glass : facades.postwar;
  if(/Square|Gower Street|Gower Place|Gordon Street/.test(street)) return facades.terrace;
  if(roof-low>20 || kind==='apartments') return seed%3 ? facades.court : facades.postwar;
  return seed%5 ? facades.terrace : facades.court;
}

/** The survey triangulation already excludes the courtyards.
 * @param {Block} block @param {number} y @param {string} paint */
function cap({points,faces},y,paint) {
  const normal=UP, color=rgb(paint);
  const start=masonry.vertices.length/11;
  for(const [x,z] of points) masonry.vertex([x,y,z],normal,color);
  const indices=masonry.indices;
  for(let i=0;i<faces.length;i+=3) {
    const a=faces[i], b=faces[i+1], c=faces[i+2];
    const [u,v]=points[a], [s,t]=points[b], [h,k]=points[c];
    if((s-u)*(k-v)>(t-v)*(h-u)) indices.push(start+a,start+c,start+b);
    else indices.push(start+a,start+b,start+c);
  }
}

/** Broad radio galleries separate the glazed shaft from the upper drum.
 * @param {Lot} lot */
function telecomTower({x,z,low,roof}) {
  const scale=(roof-low)/189;
  /** @param {number} base @param {number} top @param {number} r @param {string} paint */
  const band=(base,top,r,paint,r2=r,closed=false)=>
    masonry.tube([x,low+base*scale,z],[x,low+top*scale,z],r,r2,paint,20,closed);
  band(0,35,6.52,'#b7b1a1');
  band(35,111,6.56,'#73909b');
  for(let y=35;y<=111;y+=4) band(y,y+.46,6.73,'#c4cdd0');
  band(111,146,5.26,'#7b7977');
  for(let y=111;y<146;y+=4.2) band(y,y+.87,7.88,'#c0bdb4',7.88,true);
  band(145,148,6.9,'#c3c1b4',9.87);
  band(148,165,9.87,'#385664');
  for(const y of [148,151,154,158,162,165]) band(y,y+.54,10.12,'#e3dfd3');
  band(165,168,9.96,'#a3b1b5',6.11,true);
  band(168,177,5.96,'#c5bfb2',5.96,true);
  band(177,189,1.19,'#c0b7a4',.32,true);
}

/** @param {number} roof */
function senateHouse(roof) {
  const site=londonLandmarks.senate, ground=elevation(site.x,site.z);
  const {box}=localModel(site,{scenery:masonry});
  let base=roof;
  for(const [w,depth,h] of site.steps) {
    const top=ground+h;
    if(top<=base) continue;
    for(let side=0;side<4;side++) {
      const face=facadeOf({...site,w,depth},side), r=face.width/2;
      emitFrontageCourse({face,left:-r,right:r,base,top,bays:Math.round(2*r/2.6),
        floors:Math.round((top-base)/3.3),family:finish.stone,color:'#dbd0bb',offset:0},{masonry});
    }
    box([0,top-.18,0],[w+.48,.43,depth+.45],'#eadfca');
    for(const sign of [-1,1]) box([w/2*sign,(top+base)/2,0],[1.25,top-base,4.7],'#cebea2');
    base=top;
  }
}

/** The south portico sits on the line of the surveyed entrance steps.
 * @param {number} roof */
function museum(roof) {
  const site=londonLandmarks.museum;
  const {p,box,direction,ground}=localModel(site,{scenery:masonry});
  const stone='#e1d4bb', trim='#eee3ce', y=ground(0,0,elevation);
  for(const side of [-1,0,1]) {
    const u=side*43.56, v=side ? 16.36 : .44, w=side ? 28.1 : 36.5;
    const columns=side?6:8;
    box([u,y+.36,v-.22],[w,1.36,3.1],'#bfb39d');
    box([u,roof-1.64,v-.23],[w,2.44,3.12],stone);
    box([u,roof-.26,v-.18],[w+.76,.73,3.65],trim);
    for(let i=0;i<columns;i++) {
      const x=u+(i/(columns-1)-.5)*(w-3.52);
      masonry.tube(p(x,y+.98,v),p(x,roof-3.18,v),.93,.79,stone,10,false);
      box([x,y+1.22,v],[2.14,.54,2.14],trim);
      box([x,roof-3.14,v],[2.37,.68,2.04],trim);
      for(const sign of [-1,1]) masonry.tube(p(x+sign*.97,roof-3.37,v+.38),
        p(x+sign*.97,roof-3.37,v+1.12),.28,.28,'#d7c7ac',7);
    }
  }
  const apex=roof+4.47;
  masonry.triangle(p(-18.5,roof,1.81),p(18.5,roof,1.81),p(0,apex,1.81),'#b9a98f',direction(0,0,1));
  for(const side of [-1,1]) {
    box([9.22*side,(apex+roof)/2,0],[19.4,.58,4.25],trim,0,-side*.237);
    for(let i=1;i<=5;i++) {
      const h=(6-i)*.5;
      masonry.tube(p(side*i*2.72,roof,1.8),p(side*i*2.72,roof+h,1.8),.79,.41,stone,6,true);
    }
  }
}

/** @param {number} roof */
function cruciform(roof) {
  const site=londonLandmarks.cruciform, {p,box,direction}=localModel(site,{scenery:masonry});
  const wall='#a6523e', trim='#dab898';
  for(const u of [-30,0,30]) {
    const eave=roof+2.65, ridge=eave+2.54;
    const a=p(u-4.9,eave,0), b=p(u+4.9,eave,0), c=p(u,ridge,0);
    const d=p(u-4.9,eave,-6), e=p(u+4.9,eave,-6), f=p(u,ridge,-6);
    masonry.triangle(a,b,c,wall,direction(0,0,1));
    masonry.triangle(d,f,e,wall,direction(0,0,-1));
    masonry.quad(a,c,f,d,'#47545c',faceNormal(a,c,f));
    masonry.quad(b,e,f,c,'#47545c',faceNormal(b,e,f));
    box([u,(roof+eave)*.5,-3],[9.8,eave-roof,6],wall);
    emitFrontageCourse({face:{point:p,normal:direction(0,0,1)},left:u-3.75,right:u+3.75,
      base:roof+.22,top:eave,bays:3,floors:1,family:finish.roundHead,color:wall,offset:.054},{masonry});
    box([u,eave,.06],[9.91,.23,.47],trim);
    for(const side of [-1,1]) {
      const radius=u===0?1.65:1.22;
      box([u+side*2.45,(eave+ridge)*.5,.08],[5.64,.26,.45],trim,0,-side*.479);
      masonry.tube(p(u+side*5,roof-10,-.86),p(u+side*5,roof+2,-.86),radius,radius,wall,8,true);
      masonry.tube(p(u+side*5,roof+2,-.86),p(u+side*5,roof+6,-.86),radius+.24,.08,'#4c5a60',8);
    }
    box([u,roof+.09,-1.08],[11,.42,3.08],trim);
  }
}

// Matching door paint and lettering share a single small mask per design.
const shops=shopfronts.map(([caption,paint])=>({
  paint,
  sign:signSource(384,48,(ctx,w,h,mask)=>{
    ctx.fillStyle=mask?'#000':paint;
    ctx.fillRect(0,0,w,h);
    ctx.fillStyle=mask?'#fff':'#f6deb0';
    ctx.textAlign='center';
    ctx.font='bold 28px Georgia, serif';
    ctx.fillText(caption,w*.5,34,w*.83);
    for(const y of [3,43]) ctx.fillRect(9,y,366,1.5);
  },new Float32Array([...rgb(paint),...rgb('#f6deb0')])),
}));

/** @param {Wall} face @param {number} y @param {number} top @param {number} seed */
function shopFront(face,y,top,seed) {
  const {point,panel,width}=face;
  const units=clamp(Math.round(width/8.3),1,6), span=width/units;
  for(let i=0;i<units;i++) {
    const {paint,sign}=shops[(seed+3*i)%shops.length];
    const left=i*span, right=left+span, height=.62;
    emitFrontageCourse({face,left,right,base:y,top:top-height,bays:Math.max(2,Math.round(span/2.55)),
      floors:1,family:finish.shop,color:paint,offset:0},{masonry});
    panel(top-height,top,paint,left,right);
    plate(sign,point(left+span/2,top-height/2,.052),Math.min(5.35,span-.12),height,face.yaw);
    if((seed+i)%3===1) {
      const front=top-height-.44;
      masonry.quad(point(left,top-height),point(left,front,1.06),
        point(right,front,1.06),point(right,top-height),paint,[face.normal[0]*.38,.925,face.normal[2]*.38]);
      panel(front-.14,front,paint,left,right,1.06);
    }
  }
}

/** @param {Wall} face @param {number} u @param {number} y @param {number} high
 * @param {number} span @param {number} seed @param {boolean} detail @param {boolean} [arch] */
function doorway({point,panel,yaw},u,y,high,span,seed,detail,arch=false) {
  const radius=Math.min(.75,span*.34), head=y+Math.min(2.48,high-y-.88);
  const paint=doorPaint[seed%doorPaint.length];
  panel(y-.12,head+.13,'#e9ddc7',u-radius-.13,u+radius+.13,.042);
  panel(y-.1,head,paint,u-radius,u+radius,.089);
  if(!detail) return;
  if(!arch) {
    panel(head-.56,head-.13,'#647677',u-radius*.8,u+radius*.8,.132);
    panel(y+1.04,y+1.29,'#dec397',u+radius*.63,u+radius*.75,.145);
    return;
  }
  const [x,,z]=point(u,head,.112);
  emitFanlight({x,y:head,z,yaw,width:2*radius,height:.54,stone:'#f0e4cf'},{masonry});
  for(const offset of [-.45,.45]) {
    const mid=u+offset*radius;
    panel(y+.29,head-.26,'#1e2929',mid-radius*.34,mid+radius*.34,.122);
    panel(y+.35,head-.31,paint,mid-radius*.27,mid+radius*.27,.147);
  }
  panel(y+.90,y+.99,'#ddb777',u-.18,u+.18,.18);
}

/** Painted double gates with a row of small lights on former stable lanes.
 * @param {Wall} face @param {number} y @param {number} first @param {number} seed */
function carriageDoor({width,panel},y,first,seed) {
  const centre=width*.68, r=Math.min(1.55,width*.27), pitch=r/2;
  const head=Math.min(y+2.94,first-.32), paint=doorPaint[(seed+2)%doorPaint.length];
  panel(y-.03,head+.18,'#e5d6bb',centre-r-.16,centre+r+.16,.052);
  panel(y-.06,head,'#1f2d32',centre-r,centre+r,.084);
  for(let i=0;i<4;i++) {
    const x=centre-r+pitch*i;
    panel(y-.05,head-.06,paint,x+.025,x+pitch-.025,.114);
    panel(head-.8,head-.18,'#799096',x+.09,x+pitch-.09,.149);
  }
}

/** Check the roof behind the street wall before adding a ridge and pots.
 * @param {Wall} wall @param {Lot} lot @param {string} brick @param {boolean} detail */
function terraceRoof({point,yaw,width,normal},{block,roof},brick,detail) {
  const {walls}=block;
  /** @param {number} u @param {number} v */
  function inside(u,v) {
    const [x,,z]=point(u,0,v);
    return inOutline(x,z,walls[0]) && !walls.some((ring,i)=>i>0 && inOutline(x,z,ring));
  }
  const u=Math.min(width*.35,1.25), v=-1.96;
  if(![u-.74,u+.74].every(offset=>inside(offset,v-.49)&&inside(offset,v+.49))) return;
  const pitched=detail && width<27 && [.16,width/2,width-.16].every(offset=>inside(offset,-3.74));
  if(pitched) {
    const left=.13,right=width-.13;
    const a=point(left,roof,-.16), b=point(right,roof,-.16);
    const c=point(right,roof+1.78,v), d=point(left,roof+1.78,v);
    const e=point(left,roof,-3.74), f=point(right,roof,-3.74);
    masonry.quad(a,b,c,d,'#505c66',faceNormal(a,b,c));
    masonry.quad(d,c,f,e,'#58636c',faceNormal(d,c,f));
    masonry.triangle(a,d,e,brick,faceNormal(a,d,e));
    masonry.triangle(b,f,c,brick,faceNormal(b,f,c));
    const count=Math.max(1,Math.floor(width/4));
    for(let i=0;i<count;i++) {
      const mid=left+1.84+(width-2.1)*(i+.5)/count;
      const face={point,normal};
      emitFrontageCourse({face,left:mid-.7,right:mid+.7,base:roof+.14,top:roof+1.33,
        bays:1,floors:1,family:finish.sash,color:'#ccc4b5',offset:-.29},{masonry});
      for(const side of [-1,1]) {
        const x=mid+side*.7;
        const p=point(x,roof+.14,-.29), q=point(x,roof+1.35,-.29), r=point(x,roof+1.35,-1.57);
        const [l,h]=side>0?[r,q]:[q,r];
        masonry.triangle(p,l,h,'#72787a',faceNormal(p,l,h));
      }
      masonry.box(point(mid,roof+1.37,-.89),[1.58,.13,1.42],'#49565e',yaw);
    }
  }
  const h=pitched?2.45:1.6;
  masonry.box(point(u,roof+h/2,v),[1.28,h,.79],brick,yaw);
  if(!detail) return;
  masonry.box(point(u,roof+h+.04,v),[1.42,.13,.92],'#d1b89a',yaw);
  for(const offset of [-.4,0,.4])
    masonry.tube(point(u+offset,roof+h+.1,v),point(u+offset,roof+h+.61,v),.145,.118,'#b36445',6,false);
}

/** @param {Wall} face @param {Lot} lot @param {Style} style @param {number} seed
 * @param {boolean} main @param {boolean} centre */
function facade(face,lot,style,seed,main,centre) {
  const {low,roof,block}=lot;
  const {width,point,panel,street,yaw}=face;
  const paint=style.brick[seed%style.brick.length];
  const height=roof-low, glass=style===facades.glass, terrace=style===facades.terrace;
  const floors=clamp(Math.round(block.levels || height/3.56),1,80);
  const bays=clamp(Math.round(width/style.bay),1,finish.familyStride-1);
  if(width<1.68 || height<2.6) { panel(low,roof,paint); return; }
  if(drawApproach(face,lot))return;
  const detailed=centre && main;
  const campusFront=centre && /^(Gower Street|Gordon Street|Gordon Square|Chenies Mews|University Street|Gower Place|Torrington Place|Malet Place)$/.test(street);
  const brand=tenant(block.id,face);
  if(block.id===90261098 && brand) {bookElevation(face,low,roof);return;}
  const northParade=block.id===-11105020 && face.normal[2]>.9 && width>46;
  if(floors<2 || height<6 || (!brand && !northParade && !main && (face.score>(centre?11:6) || width<5))) {
    emitFrontageCourse({face,left:0,right:width,base:low,top:roof,bays,floors,
      family:style.upper,color:paint,offset:0},{masonry});
    return;
  }
  const ground=Math.max(low,elevation(face.x,face.z));
  const first=clamp(ground+(roof-ground)/floors+.14,ground+3.3,Math.min(ground+4.6,roof-2.4));
  const top=roof-(glass?.28:.53);
  const retail=main && width>4.5 && width<56 &&
    (/^(retail|supermarket|shop)$/.test(block.kind) ||
      (shoppingStreet.test(street) && !/^(university|hospital|school|church)$/.test(block.kind) && seed%5!==0));
  // One material plane above the string course serves every upper storey.
  emitFrontageCourse({face,left:0,right:width,base:first,top,bays,floors:floors-1,
    family:style.upper,color:paint,offset:0},{masonry});
  panel(top,roof,style.cornice);
  const mews=/Mews$/.test(street) && terrace && width>=5.2 && width<=10;
  const plinth=ground+.17;
  panel(low,plinth,retail?'#424d47':'#756e64');
  if(northParade) bernardParade(face,plinth,first);
  else if(brand) storefront(face,plinth,first,brand);
  else if(retail) shopFront(face,plinth,first,seed);
  else {
    const pitch=width/bays;
    /** @param {number} from @param {number} to */
    const course=(from,to)=>emitFrontageCourse({face,left:from*pitch,right:to*pitch,base:plinth,top:first,bays:to-from,floors:1,
      family:style.lower,color:style.base,offset:0},{masonry});
    if(mews && seed%3!==0) {
      panel(plinth,first,paint);
      carriageDoor(face,ground,first,seed);
      doorway(face,width*.19,ground,first,pitch,seed,detailed);
    } else if(main && bays>=2 && (centre || face.score<=8)) {
      const index=terrace?0:Math.floor(bays/2), u=(index+.5)*pitch;
      course(0,index);
      panel(plinth,first,style.base,index*pitch,(index+1)*pitch);
      course(index+1,bays);
      const [x,,z]=point(u,0);
      doorway(face,u,elevation(x,z),first,pitch,seed,detailed,terrace);
      if(detailed && terrace && seed%4===0 && bays>=3) {
        const [cx,,cz]=point(width-1.5*pitch,0);
        emitCantedBay({x:cx,y:ground,z:cz,width:pitch*.91,height:first-ground-.13,
          projection:.51,yaw,frame:'#ebd9bb',glass:'#47616c',apron:'#cdbda5'},{masonry});
      }
    } else course(0,bays);
  }
  if(detailed || retail || campusFront || brand) {
    masonry.box(point(width/2,first,.093),[width+.03,.23,.35],style.cornice,yaw);
    masonry.box(point(width/2,top+.11,.155),[width+.06,.27,.49],style.cornice,yaw);
  }
  if(campusFront && width>6) {
    const pitch=width/bays;
    if(style===facades.court) {
      for(let i=1;i<floors-1;i++) {
        const y=first+(top-first)*i/(floors-1);
        masonry.box(point(width/2,y,.065),[width,.21,.21],'#c67b55',yaw);
      }
      for(let i=1;i<bays;i+=2) masonry.box(point(i*pitch,(first+top)*.5,.12),[.37,top-first,.37],paint,yaw);
    } else if(glass || style===facades.postwar) {
      for(let i=1;i<bays;i+=2) masonry.box(point(i*pitch,(first+top)*.5,.13),[.2,top-first,.41],style.cornice,yaw);
    }
    // Rainwater downpipes mark the divisions between adjoining houses.
    if(terrace) masonry.box(point(width-.16,(ground+top)/2,.14),[.108,top-ground,.14],'#2f393b',yaw);
  }
  if(main && terrace && (detailed || seed%5===0)) terraceRoof(face,lot,paint,campusFront || (detailed && seed%3===1));
}

/** Draw surveyed walls and roofs in local east/south metres. Rings may have
 * either winding. The first is the exterior and the rest bound open courts.
 * @param {Lot[]} lots @param {Street[]} lines */
export function* drawBlocks(lots,lines=[]) {
  const streets=streetIndex(lines);
  const {telecom,senate,museum:portico,cruciform:college}=londonLandmarks;
  for(const lot of lots) {
    if(finishSolidModels())yield;
    const {block,x,z}=lot;
    if(block.id===telecom.id) { telecomTower(lot); continue; }
    const centre=x>-400 && x<470 && z>-360 && z<495;
    /** @type {Wall[]} */
    const sides=[];
    let best=Infinity, primary=-1;
    for(const [i,ring] of block.walls.entries()) {
      let area=0;
      for(let k=0;k<ring.length;k++) {
        const a=ring[k], b=ring[(k+1)%ring.length];
        area+=a[0]*b[1]-a[1]*b[0];
      }
      const reverse=(area>0)===(i===0);
      for(let k=0;k<ring.length;k++) {
        const a=ring[k], b=ring[(k+1)%ring.length];
        if(a[0]===b[0] && a[1]===b[1]) continue;
        const side=reverse?wallFrame(b,a,streets):wallFrame(a,b,streets);
        const cost=side.score-Math.min(side.width,26)*.21;
        if(!i && cost<best) { best=cost; primary=sides.length; }
        sides.push(side);
      }
    }
    const seed=Math.imul(block.id,0x9e3779b1)>>>0;
    const style=architecture(lot,seed,sides[primary]?.street ?? '');
    cap(block,lot.roof,style.roof);
    if(block.id===4960726) {
      buildHospital(sides,lot.low,lot.roof);
      continue;
    }
    for(let i=0;i<sides.length;i++) facade(sides[i],lot,style,seed,i===primary,centre);
    // Paths split the Senate House survey into several pieces. Only the
    // spine under the library stacks carries the upper floors.
    if(block.id===senate.id && inOutline(senate.x,senate.z,block.walls[0])) senateHouse(lot.roof);
    if(block.id===portico.id) museum(lot.roof);
    if(block.id===college.id) cruciform(lot.roof);
  }
}
