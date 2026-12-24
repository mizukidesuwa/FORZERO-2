// @ts-check
import { TAU, UP, tint } from '../../core/math.js';
import { frontageMaterial, teachingWing, lakesidePlanting } from '../../data/map-assets.js';
import { localModel } from './local-model.js';
import { emitFrontageCourse } from './frontage-course.js';

/** @typedef {Pick<import('../../core/shape.js').Shape, 'vertex'|'indices'|'box'|'quad'|'triangle'>} CampusMesh */
/**
 * @typedef {{x:number,z:number,w:number,depth:number,floors:number,yaw?:number,base?:number,
 *   storey?:number,bay?:number,wall:string,trim:string,glass?:boolean,shade?:number,residence?:boolean}} Wing
 * @typedef {import('./local-model.js').Footprint} Footprint
 */

/**
 * A rotated wing, optionally raised on a separate colonnade. Upper floors
 * carry no footprint. The caller supplies individual load-bearing piers.
 * @param {Wing} spec
 * @param {{masonry:CampusMesh,footprint:Footprint}} sinks
 */
export function emitAcademicWing(spec,{masonry,footprint}) {
  const {w,depth,storey=3.7,bay=3.2,floors,wall,trim,base=0,glass=false,shade=0}=spec;
  const {p,direction,box,solid}=localModel({...spec,collides:true},{scenery:masonry,footprint});
  const h=storey*floors, top=base+h;
  box([0,base+h/2,0],[w,h,depth],wall);
  if (!base) solid(0,0,w,depth,top);
  for (let side=0;side<4;side++) {
    const c=[1,0,-1,0][side], s=[0,1,0,-1][side];
    const width=side%2?depth:w, reach=(side%2?w:depth)/2;
    /** @param {number} u @param {number} y @param {number} v */
    const point=(u,y,v)=>p(u*c+(reach+v)*s,y,(reach+v)*c-u*s);
    const face={point,width,normal:direction(s,0,c)};
    const bays=Math.max(1,Math.round(width/bay));
    const family=spec.residence?frontageMaterial.residence:glass?frontageMaterial.curtainWall:frontageMaterial.classroom;
    const course={face,base:base+.24,top:top-.3,bays,floors,family,color:wall};
    if (shade && side%2===0) emitShadedCourse({...course,trim,projection:shade},{masonry});
    else emitFrontageCourse({...course,left:-width/2+.18,right:width/2-.18},{masonry});
  }
  box([0,top-.06,0],[w+.54,.32,depth+.54],trim);
  box([0,top+.12,0],[w-.68,.16,depth-.68],tint(wall,.73));
  return top;
}

/**
 * Twelve metres of freestanding sun gallery. The eaves meet on the
 * local X axis, seats and paths fit between the two rows of feet.
 * @param {import('./local-model.js').Site} spec
 * @param {{scenery:Pick<CampusMesh,'box'>,footprint?:Footprint}} sinks
 */
export function emitCampusArcade(spec,sinks) {
  const {box,solid}=localModel(spec,sinks);
  for(const side of [-1,1]) {
    const z=side*2.1;
    for (const x of [-5.6,0,5.6]) {
      box([x,2.32,z],[.35,4.64,.38],'#e0d7bb');
      box([x,.18,z],[.55,.36,.58],'#999882');
      solid(x,z,.55,.58,4.64);
    }
    box([0,4.5,z],[12,.38,.31],'#cabb9e');
    box([0,4.24,z],[12,.14,.22],'#5b7068');
  }
  for(let i=0;i<10;i++) box([i*1.2-5.4,4.8,0],[.22,.29,5.35],'#f4e7cd');
}

/** @typedef {{width:number, point:(u:number,y:number,v:number)=>number[], normal:number[]}} Face */

/**
 * One analytic pane grid, with real projecting heads to shade the windows below.
 * The blades share both ends with the building's corner piers or parapet.
 * @param {{face:Face,base:number,top:number,bays:number,floors:number,family:number,
 *   color:string,trim:string,projection:number,inset?:number}} spec
 * @param {{masonry:CampusMesh}} sinks
 */
export function emitShadedCourse({face,base,top,bays,floors,family,color,trim,projection,inset=0},{masonry}) {
  const right=face.width/2-inset, left=-right;
  if (right<=0 || top<=base || floors<1 || bays<1) return;
  emitFrontageCourse({face,left,right,base,top,bays,floors,family,color,offset:.028},{masonry});
  const pitch=(top-base)/floors, p=face.point, shade=tint(trim,.78);
  for(let i=1;i<=floors;i++) {
    const topY=base+i*pitch, lowY=topY-Math.min(.14,.055*pitch);
    const a=p(left,lowY,projection), b=p(right,lowY,projection);
    const c=p(right,topY,projection), d=p(left,topY,projection);
    masonry.quad(a,b,c,d,trim,face.normal);
    masonry.quad(d,c,p(right,topY,0),p(left,topY,0),trim,UP);
    masonry.quad(p(left,lowY,0),p(right,lowY,0),b,a,shade,[0,-1,0]);
  }
}

/**
 * Shenzhen teaching wing with a recessed arcade, fins, sunshades and roof lanterns.
 * @param {{x:number,z:number,w:number,depth:number,floors:number,palette:string[]}} spec
 * @param {{masonry:CampusMesh, faceAt:(side:number)=>Face}} sinks
 */
export function emitTeachingWing({x,z,w,depth,floors,palette},{masonry,faceAt}) {
  const [plaster,trim,dark,roof]=palette;
  const {ground,storey,bay,overhang}=teachingWing;
  const h=ground+floors*storey, bays=Math.floor(w/bay), front=z+depth/2;
  masonry.box([x,.16,z+.7],[w+1.6,.32,depth+2.9],'#b6b295');
  masonry.box([x,.34,z+.4],[w+.83,.23,depth+1.8],trim);
  masonry.box([x,1.38,z-.28],[w-.2,2.34,depth-.80],dark);
  masonry.box([x,(ground+h)/2,z],[w,h-ground,depth],plaster);
  masonry.box([x,ground,z+.18],[w+.38,.28,depth+.89],trim);
  // The recessed pane plane sits just ahead of the ground-floor core.
  emitFrontageCourse({face:faceAt(0),left:-w/2+.12,right:w/2-.12,base:.42,top:ground-.12,
    bays,floors:1,family:frontageMaterial.shop,color:dark,offset:-.62},{masonry});
  for(let i=0;i<=bays;i++) {
    const px=x-w/2+.12+(w-.24)*i/bays;
    masonry.box([px,1.37,front-.02],[.35,2.18,.50],trim);
    masonry.box([px,.37,front],[.45,.29,.61],tint(trim,.8));
    if(i%2===0 || i===bays) masonry.box([px,(h+ground)/2,front+.15],[.15,h-ground,.38],trim);
  }
  for(let side=0;side<4;side++) {
    const face=faceAt(side);
    emitShadedCourse({face,base:ground+.11,top:h,bays:Math.floor(face.width/bay),floors,
      family:frontageMaterial.classroom,color:plaster,trim,projection:side%2?.17:overhang},{masonry});
  }
  masonry.box([x,h+.12,z],[w+.78,.28,depth+.86],trim);
  masonry.box([x,h+.37,z],[w+.45,.27,depth+.36],roof);
  masonry.box([x,h+.54,z],[w+.73,.10,depth+.57],tint(roof,1.12));
  masonry.box([x,h+.74,z],[w-1.67,.35,depth-1.34],tint(plaster,.94));
  for(let i=0;i<Math.floor(w/8);i++) {
    const sx=x-w/2+3.6+i*7.3;
    masonry.box([sx,h+1.02,z-1.6],[2.15,.56,2.75],'#a6aaa0');
    masonry.box([sx,h+1.37,z-1.6],[2.34,.15,2.91],tint(roof,1.09));
  }
}

/**
 * Fixed clumps around sheltered reed beds. Pads are inside the water outline.
 * @param {{bank:(angle:number,inset:number)=>number[],angle:number,index:number}} spec
 * @param {{scenery:CampusMesh}} sinks
 */
export function emitLakeGarden({bank,angle,index},{scenery}) {
  const {pads,petals}=lakesidePlanting;
  for(let i=0;i<7;i++) {
    const [x,y,z]=bank(angle+.034*(i-3),.64+((i*5+index)%7)*.21);
    const radius=.16+.04*((index+i)%4), h=y+.019+.006*(i%3);
    /** @param {number} k */
    const leaf=k=>[x+radius*Math.cos(k*.81+i),h+.017,z+radius*Math.sin(k*.81+i)];
    for(let k=0;k<7;k++) scenery.triangle([x,h,z],leaf(k+1),leaf(k),pads[(index+i)%3],UP);
    if(i!==2 && i!==5) continue;
    /** @param {number} k */
    const tip=k=>[x+.105*Math.cos(k*TAU/6),h+(k%2?.165:.09),z+.105*Math.sin(k*TAU/6)];
    for(let k=0;k<6;k++) scenery.triangle([x,h+.035,z],tip(k+1),tip(k),petals[k%2],UP);
  }
}

/**
 * Bougainvillea baskets hang outside the straight span. Leave the stair turns clear.
 * @param {import('./cycle-footbridge.js').CycleFootbridge} bridge
 * @param {{scenery:CampusMesh}} sinks
 */
export function emitBridgePlanters({point,half,w,yaw,top},{scenery}) {
  const {bridge,foliage}=lakesidePlanting;
  const count=Math.floor((half-w)/2.4);
  for(const side of [-1,1]) for(let i=-count;i<count;i++) {
    const u=(i+.5)*2.4, v=side*(w+.165);
    scenery.box(point(u,top+.42,v),[2.26,.29,.36],'#425f52',yaw);
    for(let j=0;j<5;j++) {
      const a=u+(j-2)*.428, h=top+.60+.036*((i+j+count)%3);
      scenery.box(point(a,h,v),[.46,.21,.42],foliage[j%2],yaw);
      if((i+j+count)%4===0) continue;
      scenery.box(point(a,h+.03,v+side*.16),[.34,.21,.20],bridge[(i+j+count)%3],yaw+.18);
      if(j%2) scenery.box(point(a,h-.17,v+side*.21),[.18,.25,.13],bridge[j%3],yaw);
    }
  }
}

/**
 * An elevated square of the engineering concourse, cut around a palm court.
 * Use adjoining panels for the terrace. Supports and the palms are separate
 * so a building can bridge a lane without filling it with a collider.
 * @param {import('./local-model.js').Site & {span:number,level:number,phase:number}} spec
 * @param {{scenery:Pick<import('../../core/shape.js').Shape,'box'|'quad'|'tube'>}} sinks
 */
export function emitCourtyardDeck(spec,{scenery}) {
  const {span,level,phase}=spec;
  const {p}=localModel(spec,{scenery});
  const count=40;
  /** @param {number} i */
  function edge(i) {
    const a=i*TAU/count, x=Math.cos(a), z=Math.sin(a);
    const rim=span*(.265+.059*Math.sin(a*3+phase)+.037*Math.sin(a*2-phase));
    const reach=span*.5/Math.max(Math.abs(x),Math.abs(z));
    return {inside:(/** @type {number} */ h)=>p(x*rim,level+h,z*rim),
      outside:(/** @type {number} */ h)=>p(x*reach,level+h,z*reach)};
  }
  for(let i=0;i<count;i++) {
    const a=edge(i),b=edge(i+1);
    scenery.quad(a.inside(0),b.inside(0),b.outside(0),a.outside(0),'#b3aca2',UP);
    scenery.quad(a.inside(-.44),a.outside(-.44),b.outside(-.44),b.inside(-.44),'#837f75',[0,-1,0]);
    scenery.quad(a.inside(0),a.inside(-.44),b.inside(-.44),b.inside(0),'#e1d5c2');
    scenery.quad(a.outside(0),b.outside(0),b.outside(-.44),a.outside(-.44),'#c9c6b9');
    if(i%2===0)scenery.tube(a.inside(0),a.inside(1.05),.052,.052,'#8c8277',4,false);
    for(const h of [.29,.64,1.05])scenery.tube(a.inside(h),b.inside(h),.064,.064,'#f5e8d9',5,false);
  }
}

/**
 * Shallow raised ornamental basin, on a level forecourt. The granite kerb
 * protects the shallow water. Never register this as a fall into a lake.
 * @param {import('./local-model.js').Site & {w:number,depth:number,jets?:number}} spec
 * @param {{scenery:Pick<import('../../core/shape.js').Shape,'box'|'tube'>,footprint:Footprint}} sinks
 */
export function emitReflectingPool(spec,sinks) {
  const {w,depth,jets=0}=spec;
  const {p,box,solid}=localModel({...spec,collides:true},sinks);
  box([0,.16,0],[w,.32,depth],'#847971');
  box([0,.333,0],[w-.45,.045,depth-.45],'#568588');
  solid(0,0,w,depth,.48);
  for(const s of [-1,1]) {
    box([0,.405,s*(depth/2-.14)],[w,.15,.28],'#e3d8c5');
    box([s*(w/2-.14),.405,0],[.28,.15,depth-.56],'#e3d8c5');
  }
  for(let i=0;i<jets;i++) {
    const a=i*TAU/jets,r=Math.min(w,depth)*.22;
    const x=r*Math.cos(a),z=r*Math.sin(a);
    const height=i%2?2.8:4.8;
    sinks.scenery.tube(p(x,.34,z),p(x*.55,height,z*.55),.095,.33,'#cee5de',5);
    sinks.scenery.tube(p(x*.55,height,z*.55),p(x*.41,height+.55,z*.41),.32,.016,'#e5e8e0',5);
  }
}
