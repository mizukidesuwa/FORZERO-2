// @ts-check
import { clamp, mix, ROAD_Y } from '../../core/math.js';
import { terrainGrid } from '../../data/bloomsbury-altitude.js';
import { survey } from '../../data/bloomsbury.js';
import { faceNormal } from '../assets/index.js';
import { emitTerrain, road } from '../geometry.js';

const {west, north, pitch, rows} = terrainGrid;
const lastX = rows[0].length-1, lastZ = rows.length-1;

/** The two halves of every cell share the rendered NW–SE diagonal.
 * @param {number} x @param {number} z */
export function elevation(x,z) {
  const u=clamp((x-west)/pitch,0,lastX),v=clamp((z-north)/pitch,0,lastZ);
  const i=Math.min(lastX-1,Math.floor(u)), j=Math.min(lastZ-1,Math.floor(v));
  const s=u-i,t=v-j;
  return rows[j][i]*(1-Math.max(s,t)) + rows[j+1][i+1]*Math.min(s,t)
    + (s>t ? rows[j][i+1]*(s-t) : rows[j+1][i]*(t-s));
}

/** Cut triangles on each grid axis and the diagonal to avoid burying roads on slopes.
 * @param {import('../../data/bloomsbury.js').Sheet} sheet @param {string} color @param {number} lift */
function surface({points,faces},color,lift) {
  /** @param {number[][]} poly @param {number} axis */
  function cut(poly,axis) {
    for (;axis<3;axis++) {
      const d=poly.map(([x,z])=>axis===0?x:axis===1?z:x-z);
      const lo=Math.min(...d),hi=Math.max(...d);
      const mid=Math.round((hi+lo)*.5/pitch)*pitch;
      if(mid<=lo+1e-6 || mid>=hi-1e-6) continue;
      const left=[],right=[];
      for(let i=0;i<poly.length;i++) {
        const j=(i+1)%poly.length,a=poly[i],b=poly[j];
        if(d[i]<=mid)left.push(a);
        if(d[i]>=mid)right.push(a);
        if((d[i]-mid)*(d[j]-mid)<0) {
          const t=(mid-d[i])/(d[j]-d[i]);
          const p=[mix(a[0],b[0],t),mix(a[1],b[1],t)];
          left.push(p); right.push(p);
        }
      }
      cut(left,axis); cut(right,axis); return;
    }
    const p=poly.map(([x,z])=>[x,elevation(x,z)+lift,z]);
    for(let i=2;i<p.length;i++)road.triangle(p[0],p[i-1],p[i],color,faceNormal(p[0],p[i-1],p[i]));
  }
  for(let i=0;i<faces.length;i+=3)cut([points[faces[i]],points[faces[i+1]],points[faces[i+2]]],0);
}

export function buildGround() {
  emitTerrain(mesh=>{
    // Match the GPU writer on the first CPU pass too, so cached roadside
    // instances and rebuilt terrain use exactly the same triangle heights.
    /** @param {number} i @param {number} j */
    const pt=(i,j)=>[west+i*pitch,Math.fround(rows[j][i]),north+j*pitch];
    for(let j=0;j<lastZ;j++) for(let i=0;i<lastX;i++){
      const a=pt(i,j),b=pt(i,j+1),c=pt(i+1,j+1),d=pt(i+1,j);
      mesh.triangle(a,b,c,'#b5aea0',faceNormal(a,b,c));
      mesh.triangle(a,c,d,'#b5aea0',faceNormal(a,c,d));
    }
  },road);
  road.visualPrefix(paving);
}

function paving() {
  surface(survey.grass,'#82a264',.019);
  surface(survey.pavement,'#58616a',ROAD_Y);
  surface(survey.walk,'#d3c8b3',ROAD_Y);
}
