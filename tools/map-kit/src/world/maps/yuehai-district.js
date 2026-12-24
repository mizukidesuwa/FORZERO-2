// @ts-check
import { frontageMaterial } from '../../data/map-assets.js';
import { southwestResidences, southDorms } from '../../data/yuehai-campus.js';
import { emitFrontageCourse } from '../assets/index.js';
import { inOutline, masonry, namedSign, plate, urban } from '../geometry.js';
import { elevation } from './yuehai-terrain.js';
import { campusBuilding } from './yuehai-fronts.js';

/** @typedef {import('./yuehai-layout.js').Layout['lots'][number]} Lot */
const campusPaint=['#e0d6c3','#dfdfcf','#eadbc3','#cfcabd','#e3d6be'];
const cityPaint=['#85a19f','#7f939d','#a2b5b8','#b4b9b1','#8a9ca4'];
const waterside=new Set([3106309,3106310,231436813,230847536,3104263,3104286,3095541,230847106,230847107]);

/** Surrounding façades follow the surveyed polygons. Outer and inner
 * rings have opposite winding so their shades face the street or courtyard.
 * @param {Lot} lot */
export function emitDistrictBlock(lot) {
  const {block,city,low,roof,x,z}=lot;
  const {points,faces,walls,id}=block;
  const mesh=city?urban:masonry;
  const priority=waterside.has(id), dining=id===231436813;
  if(!priority&&(!city||southwestResidences.has(id)||southDorms.has(id))) {
    campusBuilding(lot);
    return;
  }
  const close=priority || (x>=-520 && x<216 && z>=-110 && z<378);
  const residence=(z>193 && !dining && x<155) || (x>=155 && z<0 && z>-280);
  const family=city?frontageMaterial.curtainWall:residence?frontageMaterial.residence:frontageMaterial.classroom;
  const tint=city?cityPaint[id%cityPaint.length]:dining?'#c98a65':campusPaint[id%campusPaint.length];
  const floors=Math.max(1,Math.min(78,block.levels||Math.round((roof-low-3)/3.6)));
  const pitch=Math.min(4.6,Math.max(2.99,(roof-elevation(x,z)-1)/floors));
  const top=roof-.84, start=top-pitch*floors;
  const cap=points.map(([u,v])=>[u,roof,v]);
  for(let i=0;i<faces.length;i+=3) mesh.triangle(cap[faces[i]],cap[faces[i+1]],cap[faces[i+2]],city?'#98a3aa':'#b8b4a6');
  for(const ring of walls) for(let i=0;i<ring.length;i++) {
    const [a,b]=ring[i], [c,d]=ring[(i+1)%ring.length], len=Math.hypot(c-a,d-b);
    if(len<.001) continue;
    const dx=(c-a)/len,dz=(d-b)/len,normal=[dz,0,-dx],yaw=Math.atan2(dz,-dx);
    /** @param {number} u @param {number} y @param {number} v */
    const point=(u,y,v)=>[c-u*dx+v*dz,y,d-u*dz-v*dx];
    /** @param {number} y0 @param {number} y1 @param {string} color */
    function panel(y0,y1,color) {
      mesh.quad(point(0,y0,0),point(len,y0,0),point(len,y1,0),point(0,y1,0),color,normal);
    }
    if(len<2.35) { panel(low,roof,tint);continue; }
    const bevel=close?.32:.12;
    const base=Math.max(start,low+.2);
    panel(low,base,city?'#485c68':'#a89f8f');
    const bays=Math.max(1,Math.min(125,Math.round((len-bevel)/(city?2.25:3.3))));
    emitFrontageCourse({face:{point,normal},left:bevel/2,right:len-bevel/2,base,top,
      bays,floors,family,color:tint,offset:0},{masonry:mesh});
    for (const u of [0,len-bevel/2])
      mesh.quad(point(u,base,0),point(u+bevel/2,base,0),point(u+bevel/2,top,0),point(u,top,0),tint,normal);
    panel(top,roof,city?'#aebdc2':'#eee9da');
    if(!close || len<4) continue;
    // Recessed glazing, shade bands and cast shadows remain visible when viewed obliquely.
    const trim=priority?'#f3ebd9':'#dbded2', n=priority?1:2;
    for(let level=0;level<floors;level+=n) {
      const y=top-(top-base)*level/floors, depth=level===0?.73:residence?.49:.32;
      mesh.box(point(len/2,y,.5*depth),[len+.06,level===0?.31:.19,depth+.06],trim,yaw);
      if(residence && priority && level>0) {
        mesh.quad(point(.17,y+.12,depth),point(len-.17,y+.12,depth),point(len-.17,y+.78,depth),
          point(.17,y+.78,depth),'#728e8b',normal);
        mesh.box(point(len/2,y+.85,depth),[len-.29,.06,.085],'#445254',yaw);
      }
    }
    if(priority && len>8) {
      for(let j=0;j<=bays;j+=dining?1:2)
        mesh.box(point(.16+(len-.32)*j/bays,(base+top)/2,.18),[.23,top-base,.46],trim,yaw);
      mesh.box(point(len/2,top+.59,.16),[len+.2,.16,.47],'#6b7c77',yaw);
    }
    if(dining && len>42 && normal[2]>.68) {
      const y=elevation(x,z)+4.5;
      mesh.box(point(len/2,y,.45),[13.5,1.88,.94],'#633d37',yaw);
      plate(namedSign('文山湖餐厅','WENSHAN LAKE DINING HALL','#633d37','#fff2cc'),point(len/2,y,.99),12.5,1.8,yaw);
      mesh.box(point(len/2,y-1.1,1.47),[20,.23,3.1],trim,yaw);
    }
  }
  // Only place rooftop plant on a solid patch, away from any courtyard.
  if(!close || lot.w<16 || lot.depth<14) return;
  for(const u of [x-4,x+4]) {
    if(![u-2,u+2].every(a=>[z-1.5,z+1.5].every(b=>inOutline(a,b,walls[0])&&!walls.slice(1).some(r=>inOutline(a,b,r))))) continue;
    mesh.box([u,roof+.79,z],[3.9,1.58,2.8],'#bbc2bb');
    mesh.box([u,roof+1.64,z],[4.15,.17,3.04],'#e4e3d9');
    for(const v of [-1,1]) mesh.box([u,roof+.86,z+1.41*v],[3.43,.83,.07],'#768988');
  }
}
