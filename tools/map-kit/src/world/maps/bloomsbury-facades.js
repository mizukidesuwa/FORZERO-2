// @ts-check
import { clamp, rgb, UP } from '../../core/math.js';
import { signSource } from '../../core/sign-source.js';
import { doorPaint, facades, londonLandmarks, shopfronts, shoppingStreet } from '../../data/bloomsbury-facades.js';
import { frontageMaterial as finish } from '../../data/map-assets.js';
import { emitCantedBay, emitFanlight, emitFrontageCourse, faceNormal, localModel } from '../assets/index.js';
import { facadeOf, finishSolidModels, indexStreets, inOutline, masonry, plate, streetCell } from '../geometry.js';
import { elevation } from './bloomsbury-terrain.js';
import { buildHospital } from './bloomsbury-hospital.js';
import { bernardParade, bookElevation, shelving, storefront, tenant } from './bloomsbury-shops.js';
import { drawApproach } from './bloomsbury-approaches.js';
import { colleges } from '../../data/bloomsbury-university.js';
import { buildChurch } from './bloomsbury-church.js';
import { campusRoof, senateArcade, streetDoor, universityWall } from './bloomsbury-university.js';
import { goughGallery, goughShop, goughUnit, signatureWindows } from './bloomsbury-gough.js';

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
      const bays=Math.round(2*r/2.6);
      // Each setback has its own rhythm of fluted, paired stone piers.
      for(let i=1;i<bays;i++){
        const u=-r+i*2*r/bays;
        for(const sign of [-1,1]){
          face.panel(u+sign*.13,(base+top)/2,.138,top-base,'#efe2c8',.13);
        }
      }
    }
    box([0,top-.18,0],[w+.48,.43,depth+.45],'#eadfca');
    for(const sign of [-1,1]) box([w/2*sign,(top+base)/2,0],[1.25,top-base,4.7],'#cebea2');
    base=top;
  }
  for(const s of [-1,1]){
    box([s*4.62,base+.44,0],[.59,.97,26.63],'#baad99');
    for(const v of [-11,0,11])box([s*4.62,base+1.04,v],[.84,2.28,1.18],'#e8dac0');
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
  // Centre the middle gable over the recessed doorway and tie the
  // turrets back into the brickwork with stepped corbels.
  for(const [u,recess,radius] of [[-29,.35,1.22],[5.5,1.36,1.48],[29,0,1.22]]) {
    const gable=(/** @type {number} */ dx,/** @type {number} */ y,/** @type {number} */ v=0)=>p(u+dx,y,v-recess);
    const eave=roof+2.65, ridge=eave+2.54;
    const a=gable(-4.9,eave), b=gable(4.9,eave), c=gable(0,ridge);
    const d=gable(-4.9,eave,-6), e=gable(4.9,eave,-6), f=gable(0,ridge,-6);
    masonry.triangle(a,b,c,wall,direction(0,0,1));
    masonry.triangle(d,f,e,wall,direction(0,0,-1));
    masonry.quad(a,c,f,d,'#47545c',faceNormal(a,c,f));
    masonry.quad(b,e,f,c,'#47545c',faceNormal(b,e,f));
    box([u,(roof+eave)*.5,-3-recess],[9.8,eave-roof,6],wall);
    emitFrontageCourse({face:{point:gable,normal:direction(0,0,1)},left:-3.75,right:3.75,
      base:roof+.22,top:eave,bays:3,floors:1,family:finish.roundHead,color:wall,offset:.054},{masonry});
    box([u,eave,.06-recess],[9.91,.23,.47],trim);
    for(const side of [-1,1]) {
      box([u+side*2.45,(eave+ridge)*.5,.08-recess],[5.64,.26,.45],trim,0,-side*.479);
      const at=(/** @type {number} */ h)=>gable(side*5,roof+h,-.86);
      masonry.tube(at(-12.2),at(-10),.22,radius,wall,8,false);
      masonry.tube(at(-10),at(2),radius,radius,wall,8,false);
      for(const h of [-9.96,-9.45,-5.43,-1.96,1.81])
        masonry.tube(at(h),at(h+.18),radius+.095,radius+.095,trim,8,false);
      masonry.tube(at(2),at(6),radius+.24,.08,'#4c5a60',8);
    }
    box([u,roof+.09,-1.08-recess],[11,.42,3.08],trim);
  }
}

// Matching door paint and lettering share a single small mask per design.
const paradeSigns=[...shopfronts,['W I N E','#622842'],['F R A M E S','#3a484b'],
  ['B I S T R O','#844433'],['A R T   S U P P L I E S','#475436']];
const shops=paradeSigns.map(([caption,paint])=>({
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

// Store Street survey: use the trade without the name of a real operator.
// Fill unnamed units with fictional neighbours distinct from either side.
const paradeTrades=new Map([
  [392671909,2],[392671910,3],[392671911,1],[392671913,6],[422540663,10],[422540670,10],
  [422540671,11],[422540675,9],[422540676,7],[422540677,4],[422540680,8],[422540682,0],
  [426232601,1],[426232604,5],
]);
const parades=new Set(['Store Street','Tottenham Court Road','Warren Street']);

/** Narrow timber shopfront with a splayed door. The display uses the
 * night interior material. All tall projections start above the glass.
 * @param {Wall} face @param {number} left @param {number} right
 * @param {number} y @param {number} top @param {number} trade @param {number} variation */
function paradeUnit(face,left,right,y,top,trade,variation) {
  const {panel,point,yaw}=face, {paint,sign}=shops[trade];
  const head=top-.78, span=right-left, brass='#d3ac70', trim='#efe2c3';
  const doorLeft=variation%2===0, mid=doorLeft?left+.97:right-.97;
  const l=doorLeft?left+1.74:left+.13, r=doorLeft?right-.13:right-1.74;
  const back=-.34, transom=y+2.09;
  const radius=reveal(point,mid,.75,y,head,back,.126,'#8e7966');
  panel(y,head,paint,mid-radius,mid+radius,back);
  panel(y+.56,transom-.09,'#405660',mid-.51,mid+.51,back+.024);
  panel(transom,head-.07,'#84928c',mid-.51,mid+.51,back+.024);
  const handle=mid+(doorLeft?.43:-.43);
  panel(y+.81,y+1.37,brass,handle-.035,handle+.035,back+.057);
  for(const [a,b] of [[left,l],[r,right]]) {
    if(a<mid-.75)panel(y,head,paint,a,Math.min(b,mid-.75));
    if(b>mid+.75)panel(y,head,paint,Math.max(a,mid+.75),b);
  }
  panel(y,y+.43,paint,l,r);
  panel(y+.38,y+.43,brass,l,r,.025);
  emitFrontageCourse({face,left:l,right:r,base:y+.43,top:head,
    bays:Math.max(1,Math.round((r-l)/2.28)),floors:1,family:finish.shop,color:paint,offset:0},{masonry});
  if(trade===0 || trade===7 || trade===8) {
    shelving(face,l,Math.min(r-l,2.5),y,variation);
  } else if(trade===9 || trade===11) {
    // Mount two differently proportioned prints inside the frame shop.
    for(const side of [-1,1]){
      const x=(l+r)/2+side*.53, w=side===1?.43:.35, base=y+(side===1?.78:.94);
      panel(base,base+.91,brass,x-w,x+w,.046);
      panel(base+.04,base+.87,trim,x-w+.04,x+w-.04,.068);
      panel(base+.13,base+.78,side===1?'#82969c':'#b75640',x-w+.12,x+w-.12,.081);
      panel(base+.13,base+.42,side===1?'#495859':'#c59467',x-w+.12,x+w-.12,.093);
    }
  } else {
    const x=doorLeft?r-.62:l+.62;
    panel(y+.74,y+1.72,trim,x-.38,x+.38,.052);
    panel(y+.81,y+1.65,paint,x-.32,x+.32,.072);
    for(let k=0;k<4;k++)panel(y+1.03+k*.12,y+1.06+k*.12,trim,x-.21,x+.21-k*.022,.091);
  }
  for(const x of [left+.068,right-.068,doorLeft?l:r]){
    panel(y,head,paint,x-.066,x+.066,.083);
    panel(head-.18,head,brass,x-.066,x+.066,.102);
  }
  panel(head,top,paint,left,right);
  plate(sign,point((left+right)/2,head+.34,.065),Math.min(5.22,span-.14),.57,yaw);
  if([1,2,3,6,10].includes(trade)) {
    const n=2*Math.round(span/.95)+1, fall=.31;
    const normal=[face.normal[0]*.296,.955,face.normal[2]*.296];
    for(let j=0;j<n;j++){
      const a=left+span*j/n,b=left+span*(j+1)/n,color=j%2?trim:paint;
      masonry.quad(point(a,head),point(a,head-fall,1),point(b,head-fall,1),point(b,head),color,normal);
      panel(head-fall-.11,head-fall,color,a,b,1);
    }
  } else if(variation%3===0){
    const x=mid+(doorLeft?-.43:.43);
    masonry.box(point(x,head+.25,.72),[.09,.45,1.46],paint,yaw);
    for(const side of [-1,1])plate(sign,point(x+side*.063,head+.25,.72),1.38,.31,yaw+side*Math.PI/2);
  }
}

/** @param {Wall} face @param {number} y @param {number} top @param {number} seed @param {number} id */
function shopFront(face,y,top,seed,id) {
  const {point,panel,width}=face;
  const units=clamp(Math.round(width/8.3),1,6), span=width/units;
  for(let i=0;i<units;i++) {
    const left=i*span, right=left+span, height=.62;
    if(parades.has(face.street) && face.z<500 && top-y>=3.3 && span>=4.5){
      const trade=paradeTrades.get(id) ?? ((seed>>>8)+3*i)%shops.length;
      paradeUnit(face,left,right,y,top,trade,(seed>>>4)+i);
      continue;
    }
    const {paint,sign}=shops[(seed+3*i)%shopfronts.length];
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

/** A splayed opening in the wall plane. Return the half-width at the back, where
 * the closed doors and glass sit. Nothing at rider height projects into the walk.
 * @param {(u:number,y:number,v:number)=>number[]} point
 * @param {number} mid @param {number} radius @param {number} floor @param {number} head
 * @param {number} back @param {number} splay @param {string} stone */
export function reveal(point,mid,radius,floor,head,back,splay,stone) {
  const r=radius-splay;
  const a=point(mid-radius,floor,0), b=point(mid-r,floor,back);
  const c=point(mid+r,floor,back), d=point(mid+radius,floor,0);
  const e=point(mid-radius,head,0), f=point(mid-r,head,back);
  const g=point(mid+r,head,back), h=point(mid+radius,head,0);
  masonry.quad(a,d,c,b,'#bfae96',UP);
  masonry.quad(e,f,g,h,'#534f49',[0,-1,0]);
  masonry.quad(a,b,f,e,stone,faceNormal(a,b,f));
  masonry.quad(c,d,h,g,stone,faceNormal(c,d,h));
  return r;
}

/** @param {Wall} face @param {number} u @param {number} y @param {number} high
 * @param {number} span @param {number} seed @param {{detail:boolean,arch?:boolean,plaster?:string}} options */
function doorway({point,panel,yaw},u,y,high,span,seed,{detail,arch,plaster}) {
  const opening=Math.min(plaster?.78:.75,span*.34), head=y+Math.min(plaster?2.33:2.48,high-y-.88);
  const paint=doorPaint[seed%doorPaint.length];
  let radius=opening, back=.089;
  if(plaster) {
    back=-.21;
    panel(y,head,plaster,u-span/2,u-opening);
    panel(y,head,plaster,u+opening,u+span/2);
    panel(head,high,plaster,u-span/2,u+span/2);
    radius=reveal(point,u,opening,y,head,back,.095,'#867c6c');
    for(const side of [-1,1]) {
      const mid=u+side*(opening+.08);
      panel(y,head,'#eadcc3',mid-.08,mid+.08,.031);
    }
    masonry.box(point(u,y-.16,.13),[opening*2+.42,.32,.26],'#b5a790',yaw);
    panel(head+.42,head+.68,'#efe1cb',u-.115,u+.115,.086);
  } else panel(y-.12,head+.13,'#e9ddc7',u-radius-.13,u+radius+.13,.042);
  panel(plaster?y:y-.1,head,paint,u-radius,u+radius,back);
  if(!detail) return;
  if(!arch) {
    panel(head-.56,head-.13,'#647677',u-radius*.8,u+radius*.8,.132);
    panel(y+1.04,y+1.29,'#dec397',u+radius*.63,u+radius*.75,.145);
    return;
  }
  const [x,,z]=point(u,head,plaster?.034:.112);
  emitFanlight({x,y:head,z,yaw,width:2*opening,height:.54,stone:'#f0e4cf'},{masonry});
  for(const offset of [-.45,.45]) {
    const mid=u+offset*radius;
    panel(y+.29,head-.26,'#1e2929',mid-radius*.34,mid+radius*.34,back+.033);
    panel(y+.35,head-.31,paint,mid-radius*.27,mid+radius*.27,back+.058);
  }
  panel(y+.90,y+.99,'#ddb777',u-.18,u+.18,back+.091);
}

/** A college porch or a shallower reading-room window, centred on a group
 * of existing bays. Retain the room material behind the door lights.
 * @param {Wall} face @param {number} u @param {number} span @param {number} floor @param {number} first
 * @param {Style} style @param {boolean} entry */
function collegeFront(face,u,span,floor,first,style,entry) {
  const {point,panel,yaw}=face;
  const court=style===facades.court, frame=court?'#284648':'#394952';
  const radius=Math.min(span*.43,entry?3.04:3.75);
  const head=first-.48, sill=entry?floor:floor+.47, back=entry?-.65:-.34;
  const r=reveal(point,u,radius,sill,head,back,entry?.39:.17,'#907e68');
  for(const side of [-1,1]) {
    const l=u+side*radius, end=u+side*span/2;
    panel(floor,first,style.base,Math.min(l,end),Math.max(l,end));
    const pier=l+side*.16, [x,,z]=point(pier,0,.082), foot=elevation(x,z)-.06;
    masonry.box(point(pier,(foot+first)/2,.082),[.32,first-foot,.22],style.cornice,yaw);
  }
  panel(head,first,style.base,u-radius,u+radius);
  if(!entry) panel(floor,sill,'#917c68',u-radius,u+radius);
  emitFrontageCourse({face,left:u-r,right:u+r,base:sill,top:head,bays:3,floors:1,
    family:entry?finish.shop:finish.steel,color:frame,offset:back},{masonry});
  masonry.box(point(u,sill-.085,.095),[2*radius,.17,.19],style.cornice,yaw);
  if(!entry) return;
  const transom=Math.min(floor+2.24,head-.37);
  panel(floor,transom,frame,u-1.02,u+1.02,back+.025);
  for(const side of [-1,1]) {
    const m=u+side*.5;
    panel(floor+.61,transom-.12,'#495f63',m-.39,m+.39,back+.055);
    panel(floor+.78,floor+1.42,'#d0ac6f',u+side*.17-.033,u+side*.17+.033,back+.082);
  }
  // A patinated metal hood on the brick courts, cut stone on the pale halls.
  const lip=court?1.36:.74;
  masonry.box(point(u,head+.095,lip*.47),[2*radius+.89,.21,lip*1.06],court?frame:style.cornice,yaw);
  masonry.box(point(u,head+.22,lip*.5),[2*radius+1.03,.085,lip+.095],court?'#67807a':'#bba78d',yaw);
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
    masonry.tube(point(u+offset,roof+h+.1,v),point(u+offset,roof+h+.61,v),.145,.118,'#b36445',4,false);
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
  const unit=goughUnit(block.id,face);
  if(!unit && goughGallery(face,lot,bays,floors,paint))return;
  const detailed=centre && main;
  const campusFront=centre && /^(Gower Street|Gordon Street|Gordon Square|Chenies Mews|University Street|Gower Place|Torrington Place|Malet Place)$/.test(street);
  const brand=tenant(block.id,face);
  if(block.id===90261098 && brand) {bookElevation(face,low,roof);return;}
  const northParade=block.id===-11105020 && face.normal[2]>.9 && width>46;
  const signature=block.id===1393105569 && street==='Gough Street';
  const college=centre && style.lower===finish.arcade && /^(university|college|civic|hospital|school)$/.test(block.kind);
  // Continue stonework around short returns. A full-height window course
  // starts below pavement level and cuts the lowest lights off at the ground.
  const narrow=college && !main && width<5;
  if(floors<2 || height<6 || (!brand && !unit && !northParade && !main && !narrow && (face.score>(centre?11:6) || width<5))) {
    emitFrontageCourse({face,left:0,right:width,base:low,top:roof,bays,floors,
      family:style.upper,color:paint,offset:0},{masonry});
    return;
  }
  const ground=Math.max(low,unit?.ground ?? elevation(face.x,face.z));
  // Leave headroom below the canvas valances on the downhill corner.
  const first=clamp(ground+(roof-ground)/floors+.14,ground+(unit?3.6:3.3),Math.min(ground+4.6,roof-2.4));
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
  else if(unit) goughShop(face,unit,plinth,first,bays,style);
  else if(retail) shopFront(face,plinth,first,seed,block.id);
  else {
    const pitch=width/bays;
    // Long terraces are surveyed as one outline for several houses.
    const row=campusFront && terrace && block.kind==='terrace' && bays>=12;
    /** @param {number} from @param {number} to */
    function course(from,to,color=style.base) {
      if(to<=from)return;
      emitFrontageCourse({face,left:from*pitch,right:to*pitch,base:plinth,top:first,bays:to-from,floors:1,
        family:style.lower,color,offset:0},{masonry});
      if(signature || (campusFront && (college || terrace))) {
        const h=plinth+(first-plinth)*(terrace?.13:.097);
        const u=(from+to)*pitch*.5, span=(to-from)*pitch;
        masonry.box(point(u,h-.08,.063),[span,.16,.195],style.cornice,yaw);
        panel(plinth,h-.16,'#988976',from*pitch,to*pitch,.018);
      }
    }
    if(campusFront && college && bays>=5) {
      const middle=2+bays%2, wing=(bays-middle)/2;
      for(const start of [0,bays-wing]) {
        if(wing<7) course(start,start+wing);
        else {
          const bay=start+Math.floor((wing-3)/2);
          course(start,bay);
          collegeFront(face,(bay+1.5)*pitch,3*pitch,plinth,first,style,false);
          course(bay+3,start+wing);
        }
      }
      collegeFront(face,width/2,middle*pitch,plinth,first,style,main || bays>=14 || face.score<=2);
    } else if(mews && seed%3!==0) {
      panel(plinth,first,paint);
      carriageDoor(face,ground,first,seed);
      doorway(face,width*.19,ground,first,pitch,seed,{detail:detailed});
    } else if(row || (main && bays>=2 && (centre || face.score<=8))) {
      const doors=row?Math.round(bays/4.5):1;
      let index=terrace?0:Math.floor(bays/2);
      course(0,index);
      for(let i=0;i<doors;i++) {
        const u=(index+.5)*pitch, next=Math.floor((i+1)*bays/doors);
        const plaster=row?[style.base,'#cdbfa9','#e2d4bd'][(seed+i)%3]:style.base;
        if((campusFront || signature) && terrace) doorway(face,u,plinth,first,pitch,seed+i,{detail:true,arch:true,plaster});
        else {
          panel(plinth,first,plaster,index*pitch,(index+1)*pitch);
          const [x,,z]=point(u,0);
          doorway(face,u,elevation(x,z),first,pitch,seed+i,{detail:detailed,arch:terrace});
        }
        course(index+1,next,plaster);
        index=next;
      }
      if(detailed && terrace && seed%4===0 && bays>=3) {
        const [cx,,cz]=point(width-1.5*pitch,0);
        emitCantedBay({x:cx,y:ground,z:cz,width:pitch*.91,height:first-ground-.13,
          projection:.51,yaw,frame:'#ebd9bb',glass:'#47616c',apron:'#cdbda5'},{masonry});
      }
    } else course(0,bays);
  }
  if(signature) signatureWindows(face,plinth,first,bays,main);
  if(detailed || retail || campusFront || brand || signature || unit) {
    // Extrude only the exposed lip. Close the ends with a mitre back to
    // the wall instead of emitting an entire box through the building.
    for(const [y,h,d] of [[first,.115,.268],[top+.11,.135,.4]]){
      // The cap already supplies the horizontal roof surface. A narrow
      // upper fascia on background terraces needs only its street face.
      if(y>top && !brand && !signature && !unit && !campusFront){
        panel(y-h,y+h,style.cornice,0,width,.07);
        continue;
      }
      const a=point(0,y,0), b=point(width,y,0);
      const left=point(0,y-h,d), right=point(width,y-h,d);
      masonry.quad(a,b,right,left,style.cornice,faceNormal(a,b,right));
      panel(y-h,y+h,style.cornice,0,width,d);
      const l=point(0,y+h,d),r=point(width,y+h,d);
      masonry.quad(l,r,b,a,style.cornice,faceNormal(l,r,b));
    }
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

/** Opposite, exactly coincident survey edges bound party walls. Only the
 * higher roof needs a visible face. Never merge near misses across an alley.
 * @param {Lot[]} lots */
function partyWalls(lots){
  /** @type {Map<string,number>} */
  const roofs=new Map();
  for(const {block,roof} of lots){
    if(colleges.has(block.id)||block.id===40205768||block.id===4960726)continue;
    const ring=block.walls[0];
    for(let i=0;i<ring.length;i++)roofs.set(ring[i]+'|'+ring[(i+1)%ring.length],roof);
  }
  return roofs;
}

/** Draw surveyed walls and roofs in local east/south metres. Rings may have
 * either winding. The first is the exterior and the rest bound open courts.
 * @param {Lot[]} lots @param {Street[]} lines */
export function* drawBlocks(lots,lines=[]) {
  const streets=streetIndex(lines);
  const party=partyWalls(lots);
  const {telecom,senate,museum:portico,cruciform:college}=londonLandmarks;
  for(const lot of lots) {
    if(finishSolidModels())yield;
    const {block,x,z}=lot;
    if(block.id===telecom.id) { telecomTower(lot); continue; }
    const centre=x>-400 && x<470 && z>-360 && z<495;
    const design=colleges.get(block.id);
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
        if(!i && !design && block.id!==4960726 && block.id!==40205768 && (party.get(b+'|'+a)??-Infinity)>=lot.roof)continue;
        const side=reverse?wallFrame(b,a,streets):wallFrame(a,b,streets);
        const cost=side.score-Math.min(side.width,26)*.21;
        if(!i && cost<best) { best=cost; primary=sides.length; }
        sides.push(side);
      }
    }
    if(block.id===40205768){
      cap(block,8.33,'#71655a');
      for(const side of sides)side.panel(lot.low,8.33,'#ceb289');
      buildChurch();
      continue;
    }
    if(design){
      const {roof}=lot;
      cap(block,roof,'#696961');
      const door=streetDoor(sides,design);
      for(const side of sides){
        if(side.width>=1.68 && drawApproach(side,lot))continue;
        universityWall(side,lot,design,side===door);
      }
      campusRoof(block.id,roof);
      if(block.id===college.id)cruciform(roof);
      if(block.id===senate.id && inOutline(senate.x,senate.z,block.walls[0])){
        senateHouse(roof);
        senateArcade(roof);
      }
      continue;
    }
    const seed=Math.imul(block.id,0x9e3779b1)>>>0;
    const style=architecture(lot,seed,sides[primary]?.street ?? '');
    cap(block,lot.roof,style.roof);
    if(block.id===4960726) {
      buildHospital(sides,lot.low,lot.roof);
      continue;
    }
    for(let i=0;i<sides.length;i++) facade(sides[i],lot,style,seed,i===primary,centre);
    if(block.id===portico.id) museum(lot.roof);
  }
}
