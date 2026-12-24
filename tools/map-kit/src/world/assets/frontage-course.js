// @ts-check
import { rgb } from '../../core/math.js';
import { frontageMaterial } from '../../data/map-assets.js';

/** A wall plane mapped in window bays and storeys. Negative V selects the
 * architectural finish in the opaque shader. Normal decal UVs remain in 0..1.
 * @typedef {{point:(u:number,y:number,v:number)=>number[],normal:number[]}} Face
 * @param {{face:Face, left:number, right:number, base:number, top:number,
 *   bays:number, floors:number, family:number, color:string, offset?:number}} spec
 * @param {{masonry:Pick<import('../../core/shape.js').Shape,'vertex'|'indices'>}} sinks */
export function emitFrontageCourse({face,left,right,base,top,bays,floors,family,color,offset=.044},{masonry}) {
  if (right<=left || top<=base) return;
  const tint=rgb(color), u=frontageMaterial.familyStride*family, v=-frontageMaterial.origin;
  const first=masonry.vertex(face.point(left,base,offset),face.normal,tint,u,v);
  masonry.vertex(face.point(right,base,offset),face.normal,tint,u+bays,v);
  masonry.vertex(face.point(right,top,offset),face.normal,tint,u+bays,v-floors);
  masonry.vertex(face.point(left,top,offset),face.normal,tint,u,v-floors);
  masonry.indices.push(first,first+1,first+2,first,first+2,first+3);
}
