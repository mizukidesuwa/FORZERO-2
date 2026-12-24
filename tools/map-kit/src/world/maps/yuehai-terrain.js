// @ts-check
import { ROAD_Y, clamp, mix } from '../../core/math.js';
import { heightSampleStep, survey, terrainStep as step } from '../../data/yuehai.js';
import { faceNormal } from '../assets/index.js';
import { emitTerrain, inOutline, putObstacle, road, streetCell, terrain, water } from '../geometry.js';

/** @typedef {import('../../data/yuehai.js').Sheet} Sheet */
/** @typedef {(x:number,z:number)=>number} Elevation */
const { minX, maxX, minZ, maxZ } = survey.bounds;
const trackCentre=[506,-458];
// Sidewalks and plazas extend beyond the road centreline buffers.
// Use the actual paving triangles for both tyres and plant placement.
/** @type {Map<number,number[][][]>} */
let plazas;
function indexPlazas() {
  const index=new Map();
  const {points,faces}=survey.walk;
  for(let i=0;i<faces.length;i+=3) {
    const ring=[points[faces[i]],points[faces[i+1]],points[faces[i+2]]];
    const xs=ring.map(p=>p[0]),zs=ring.map(p=>p[1]);
    const l=Math.min(...xs),r=Math.max(...xs),t=Math.min(...zs),b=Math.max(...zs);
    putObstacle(index,ring,(r+l)/2,(t+b)/2,(r-l)/2,(b-t)/2);
  }
  return index;
}

/** @param {number} x @param {number} z */
export const onPlaza=(x,z)=>(plazas??=indexPlazas()).get(streetCell(x,z))?.some(ring=>inOutline(x,z,ring)) ?? false;

const cols = (maxX-minX)/step, rows = (maxZ-minZ)/step;
const banks = survey.lakes.map(ring => {
  const xs = ring.map(p=>p[0]), zs = ring.map(p=>p[1]);
  return {ring, x0:Math.min(...xs), x1:Math.max(...xs), z0:Math.min(...zs), z1:Math.max(...zs)};
});

/** @param {number} x @param {number} z @param {number[][]} ring */
function edgeDistance(x,z,ring) {
  let best=Infinity;
  for(let i=0;i<ring.length;i++) {
    const [ax,az]=ring[i], [bx,bz]=ring[(i+1)%ring.length];
    const dx=bx-ax,dz=bz-az,t=clamp(((x-ax)*dx+(z-az)*dz)/Math.max(.0001,dx*dx+dz*dz),0,1);
    best=Math.min(best,(x-ax-t*dx)**2+(z-az-t*dz)**2);
  }
  return Math.sqrt(best);
}

/** Map the last few metres to the renderer's shallow-water gradient.
 * @param {number[]} p @returns {[number,number]} */
function littoral([x,,z]) {
  let distance=10;
  for(const b of banks) {
    if(x>=b.x0-10 && x<=b.x1+10 && z>=b.z0-10 && z<=b.z1+10)
      distance=Math.min(distance,edgeDistance(x,z,b.ring));
  }
  for(const ring of survey.islands) distance=Math.min(distance,edgeDistance(x,z,ring));
  return [.915*(1-distance/10),0];
}

/** @param {number} x @param {number} z */
export function submerged(x,z) {
  return banks.some(b=>x>=b.x0 && x<=b.x1 && z>=b.z0 && z<=b.z1 && inOutline(x,z,b.ring))
    && !survey.islands.some(ring=>inOutline(x,z,ring));
}

/** @param {number} x @param {number} z */
function rawHeight(x,z) {
  const u = (x-minX)/heightSampleStep, v = (z-minZ)/heightSampleStep;
  const col = Math.min(Math.floor(u),survey.heights[0].length-2), row = Math.min(Math.floor(v),survey.heights.length-2);
  const a = survey.heights[row], b = survey.heights[row+1];
  return mix(mix(a[col],a[col+1],u-col),mix(b[col],b[col+1],u-col),v-row);
}

/** A radar sample may include the tree canopy or roof. Smooth across
 * adjacent samples and hold lake edges level, without flattening streets.
 * @param {number} x @param {number} z */
function grade(x,z) {
  let y = 0;
  for (const dx of [-25,0,25]) for (const dz of [-25,0,25])
    y += rawHeight(clamp(x+dx,minX,maxX),clamp(z+dz,minZ,maxZ)) * (dx?1:2)*(dz?1:2)/16;
  let nearest=Infinity, level=y;
  for (const b of banks) {
    if (x<b.x0-84 || z<b.z0-84 || x>b.x1+84 || z>b.z1+84) continue;
    const best=inOutline(x,z,b.ring)?0:edgeDistance(x,z,b.ring);
    if(best>=nearest) continue;
    nearest=best;
    level = b.z0>=70 && b.z1<220 && b.x0>-400 ? 14 :
      b.x0< -500 && b.z1>300 ? 11.5 :
      b.x0> -100 && b.z0> -50 && b.z1<25 ? 18.5 : rawHeight((b.x0+b.x1)/2,(b.z0+b.z1)/2);
  }
  // A triangle touching a shoreline must have all three vertices at water level.
  const f=clamp((nearest-step*Math.SQRT2)/65,0,1);
  const natural=mix(level,y,f*f*(3-2*f));
  const [cx,cz]=trackCentre;
  const track=Math.hypot(x-cx,Math.max(0,Math.abs(z-cz)-42));
  if(track>=61) return natural;
  // Radar returns on the surrounding stands should not tilt the infield.
  const w=clamp((track-49)/12,0,1);
  return mix(rawHeight(cx,cz),natural,w*w*(3-2*w));
}

/** @param {number} u @param {number} v */
const key=(u,v)=>v*(cols+1)+u;
const grid=new Float32Array((cols+1)*(rows+1));
for(let v=0;v<=rows;v++) for(let u=0;u<=cols;u++) grid[key(u,v)]=grade(minX+u*step,minZ+v*step);
// Cap spikes in coarse geodata, particularly along the former coastline.
for (const dir of [1,-1]) {
  for(let v=dir>0?0:rows; v>=0 && v<=rows; v+=dir) for(let u=dir>0?0:cols;u>=0 && u<=cols;u+=dir) {
    const i=key(u,v);
    if(u-dir>=0 && u-dir<=cols) grid[i]=Math.min(grid[i],grid[key(u-dir,v)]+step*.122);
    if(v-dir>=0 && v-dir<=rows) grid[i]=Math.min(grid[i],grid[key(u,v-dir)]+step*.122);
  }
}

/** Use precisely the NW-SE diagonal emitted below, including at grid edges.
 * @type {Elevation} */
export function elevation(x,z) {
  const u=clamp((x-minX)/step,0,cols), v=clamp((z-minZ)/step,0,rows);
  const i=Math.min(Math.floor(u),cols-1), j=Math.min(Math.floor(v),rows-1);
  const s=u-i,t=v-j, a=grid[key(i,j)],c=grid[key(i+1,j+1)];
  return s<t ? a*(1-t)+grid[key(i,j+1)]*(t-s)+c*s : a*(1-s)+grid[key(i+1,j)]*(s-t)+c*t;
}

export const waterLift=.062;
// Small rectangles let the mirror follow the camera around the long banks.
const reflections=banks.flatMap(b=>{
  const y=elevation(b.ring[0][0],b.ring[0][1])+waterLift;
  const cells=[];
  for(let x=b.x0;x<b.x1;x+=48) for(let z=b.z0;z<b.z1;z+=48) {
    const u=Math.min(x+48,b.x1),v=Math.min(z+48,b.z1);
    const cx=(x+u)/2,cz=(z+v)/2;
    if(!inOutline(cx,cz,b.ring) && edgeDistance(cx,cz,b.ring)>34) continue;
    cells.push({x:cx,z:cz,low:[x,y,z],high:[u,y+.01,v],mirrorY:Math.round(y*1000)/1000});
  }
  return cells;
});
export const getReflectionBounds=()=>reflections;

/** Subdivide a surface at grid lines and cell diagonals. A long sidewalk
 * and its road then share the exact same slope at every seam.
 * @param {Sheet} sheet @param {typeof road | typeof water} mesh @param {string} color @param {number} lift */
export function drape({points,faces},mesh,color,lift) {
  /** @param {number[][]} poly @param {number} axis */
  function split(poly,axis) {
    for(;axis<3;axis++) {
      const ds=poly.map(([x,z])=>axis===0?x:axis===1?z:x-z);
      const lo=Math.min(...ds),hi=Math.max(...ds);
      const mid=step*Math.round((lo+hi)/(step*2));
      if (mid<=lo+.00001 || mid>=hi-.00001) continue;
      const left=[],right=[];
      for (let j=0;j<poly.length;j++) {
        const k=(j+1)%poly.length, a=poly[j], b=poly[k];
        if (ds[j]<=mid) left.push(a);
        if (ds[j]>=mid) right.push(a);
        if ((ds[j]-mid)*(ds[k]-mid)<0) {
          const t=(mid-ds[j])/(ds[k]-ds[j]);
          const p=[mix(a[0],b[0],t),mix(a[1],b[1],t)];
          left.push(p);right.push(p);
        }
      }
      split(left,axis);split(right,axis);return;
    }
    const vertices=poly.map(([x,z])=>[x,elevation(x,z)+lift,z]);
    for(let i=2;i<poly.length;i++) {
      const a=vertices[0],b=vertices[i-1],c=vertices[i];
      mesh.triangle(a,b,c,color,faceNormal(a,b,c),mesh===water?[littoral(a),littoral(b),littoral(c)]:null);
    }
  }
  for(let i=0;i<faces.length;i+=3) split([points[faces[i]],points[faces[i+1]],points[faces[i+2]]],0);
}

// The exact same Float32 samples and NW-SE diagonal feed both consumers.
// Keep the immutable height samples available before visual upload.
export const terrainGrid = {west:minX,north:minZ,dx:step,dz:step,cols,rows,heights:grid};

export function emitLandscape() {
  terrain.visualPrefix(drawTerrain);
  road.visualPrefix(paving);
  drape(survey.water,water,'#559caa',waterLift);
}

function drawTerrain() {
  emitTerrain(mesh=>{
    /** @param {number} u @param {number} v */
    const point=(u,v)=>[minX+u*step,grid[key(u,v)],minZ+v*step];
    for(let j=0;j<rows;j++) for(let i=0;i<cols;i++) {
      const a=point(i,j),b=point(i,j+1),c=point(i+1,j+1),d=point(i+1,j);
      const x=a[0],z=a[2];
      const park = (x>-880&&x<-435&&z<-198&&z>-850) || Math.hypot(x,z-218)<111;
      const tint=park?'#8ba986':(x>672||x<-460||z<-817||z>760)?'#bfbea9':'#adbe91';
      mesh.triangle(a,b,c,tint,faceNormal(a,b,c));
      mesh.triangle(a,c,d,tint,faceNormal(a,c,d));
    }
  });
}

function paving() {
  drape(survey.pavement,road,'#526168',ROAD_Y);
  drape(survey.walk,road,'#d6c9ad',ROAD_Y);
  drape(survey.fields,road,'#70a487',.025);
}
