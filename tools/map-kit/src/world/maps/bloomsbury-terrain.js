// @ts-check
import { clamp, lerpPoint, mix, ROAD_Y } from '../../core/math.js';
import { terrainGrid, surveyGrid } from '../../data/bloomsbury-altitude.js';
import { places, rides, survey } from '../../data/bloomsbury.js';
import { faceNormal, localFrame } from '../assets/index.js';
import { emitTerrain, indexStreets, road, streetCell, streetGapSquared, travelTable } from '../geometry.js';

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

/** Cut on each terrain axis and diagonal. Kerb vertices also carry a small
 * height above the road which follows the same cuts as the surveyed sheets.
 * @param {string} color @param {number} lift */
export function drape(color,lift) {
  /** @param {number[][]} poly @param {number} [axis] @param {number} [step] */
  function cut(poly,axis=0,step=surveyGrid.pitch) {
    for (;axis<3;axis++) {
      const d=poly.map(([x,z])=>axis===0?x:axis===1?z:x-z);
      const lo=Math.min(...d),hi=Math.max(...d);
      const mid=Math.round((hi+lo)*.5/step)*step;
      if(mid<=lo+1e-6 || mid>=hi-1e-6) continue;
      const left=[],right=[];
      for(let i=0;i<poly.length;i++) {
        const j=(i+1)%poly.length,a=poly[i],b=poly[j];
        if(d[i]<=mid)left.push(a);
        if(d[i]>=mid)right.push(a);
        if((d[i]-mid)*(d[j]-mid)<0) {
          const t=(mid-d[i])/(d[j]-d[i]);
          const p=[mix(a[0],b[0],t),mix(a[1],b[1],t)];
          if(a.length>2)p.push(mix(a[2],b[2],t));
          left.push(p); right.push(p);
        }
      }
      cut(left,axis,step); cut(right,axis,step); return;
    }
    if(step>pitch && poly.some(([x,z])=>x>=250&&x<=400&&z>=50&&z<=200))
      return cut(poly,0,pitch);
    const p=poly.map(([x,z,rise=0])=>[x,elevation(x,z)+lift+rise,z]);
    for(let i=2;i<p.length;i++)road.triangle(p[0],p[i-1],p[i],color,faceNormal(p[0],p[i-1],p[i]));
  }
  return cut;
}

/** @param {import('../../data/bloomsbury.js').Sheet} sheet @param {string} color @param {number} lift */
function surface({points,faces},color,lift) {
  const cut=drape(color,lift);
  for(let i=0;i<faces.length;i+=3)cut([points[faces[i]],points[faces[i+1]],points[faces[i+2]]]);
}

function* streetOutlines() {
  // Opposite half-edges cancel inside the joined carriageway, including
  // junctions. Narrow streets can meet the base paving directly.
  const {points,faces}=survey.pavement, size=points.length;
  /** @type {Set<number>} */
  const edges=new Set();
  for(let i=0;i<faces.length;i+=3)for(let j=0;j<3;j++){
    const a=faces[i+j],b=faces[i+(j+1)%3];
    if(!edges.delete(b*size+a))edges.add(a*size+b);
  }
  const next=new Int32Array(size).fill(-1);
  for(const edge of edges)next[Math.floor(edge/size)]=edge%size;
  // The winding distinguishes city blocks from the outer boundary. Skip
  // narrow central reservations, where opposite footways would overlap.
  for(let start=0;start<size;start++) {
    if(next[start]<0)continue;
    const ring=[];
    let i=start,twiceArea=0,perimeter=0;
    while(next[i]>=0) {
      const j=next[i],[x,z]=points[i],[u,v]=points[j];
      twiceArea+=x*v-z*u;
      perimeter+=Math.hypot(u-x,v-z);
      ring.push(points[i]);
      next[i]=-1;
      i=j;
    }
    if(i!==start)throw Error('Open carriageway outline');
    if(twiceArea<=0||twiceArea>=5*perimeter)yield ring;
  }
}

/** Mitre the outward normals. Limit the return at short, acute corners.
 * @param {number[]} before @param {number[]} point @param {number[]} after */
function kerbSection([a,b],[x,z],[c,d]) {
  const u=Math.hypot(x-a,z-b),v=Math.hypot(c-x,d-z);
  const nx=(b-z)/u+(z-d)/v,nz=(x-a)/u+(c-x)/v;
  const length=Math.hypot(nx,nz),reach=.45*Math.min(u,v);
  const scale=Math.min(2/length,1.6,reach/.5);
  /** @param {number} width @param {number} rise */
  function at(width,rise) {
    const t=Math.min(width*scale,reach)/length;
    return [x+nx*t,z+nz*t,rise];
  }
  return {at,reach};
}

function kerbs() {
  // Keep complete returns beside the rides. Landmarks get a broader run of
  // low-contrast paving slabs.
  const routes=indexStreets(rides.map(({line})=>travelTable(line.map(([x,z])=>[x,0,z]))),12);
  /** @param {number} x @param {number} z @param {number} radius */
  const close=(x,z,radius)=>routes.get(streetCell(x,z))?.some(e=>streetGapSquared(e,x,z)<=radius*radius);
  const edge=drape('#696e70',ROAD_Y),cap=drape('#ded6c6',ROAD_Y);
  const slabs=['#c2b9a9','#cec4b2','#c7beaf','#bdb6a9','#c9bfae'].map(color=>drape(color,ROAD_Y));
  for(const ring of streetOutlines())for(let i=0;i<ring.length;i++) {
    const n=ring.length,j=(i+1)%n;
    const [x,z]=ring[i],[u,v]=ring[j],mx=(x+u)/2,mz=(z+v)/2;
    if(!close(mx,mz,12)&&!close(x,z,6)&&!close(u,v,6))continue;
    const first=kerbSection(ring[(i+n-1)%n],ring[i],ring[j]);
    const last=kerbSection(ring[i],ring[j],ring[(j+1)%n]);
    const length=Math.hypot(u-x,v-z),count=Math.max(1,Math.round(length/3));
    const wide=length>=3&&places.some(([,p,q])=>Math.min(Math.hypot(x-p,z-q),
      Math.hypot(u-p,v-q),Math.hypot(mx-p,mz-q))<80);
    // A short survey cut should taper only the last slab of a long street.
    const width=wide?1.78:.38;
    const cuts=[];
    if(count>2&&first.reach<width)cuts.push(1);
    if(count>2&&last.reach<width)cuts.push(count-1);
    cuts.push(count);
    let a=first.at,start=0;
    for(const end of cuts) {
      /** @type {typeof a} */
      const b=end===count?last.at:(offset,rise)=>[
        mix(x,u,end/count)+(z-v)*offset/length,mix(z,v,end/count)+(u-x)*offset/length,rise];
      // Keep the bevel below the existing tactile crossing pads.
      const lipA=a(.12,.018),lipB=b(.12,.018);
      edge([a(0,0),lipA,lipB,b(0,0)]);
      const left=a(.38,.012),right=b(.38,.012);
      cap([lipA,left,right,lipB]);
      if(wide) {
        const backA=a(width,.012),backB=b(width,.012);
        let front=left,back=backA;
        for(let k=start;k<end;k++) {
          const t=(k+1-start)/(end-start);
          const nextFront=lerpPoint(left,right,t),nextBack=lerpPoint(backA,backB,t);
          slabs[k%slabs.length]([front,back,nextBack,nextFront]);
          front=nextFront;
          back=nextBack;
        }
      }
      a=b;
      start=end;
    }
  }
}

export function buildGround() {
  emitTerrain(mesh=>{
    // Match the GPU writer on the first CPU pass too, so cached roadside
    // instances and rebuilt terrain use exactly the same triangle heights.
    /** @param {number} i @param {number} j */
    const pt=(i,j)=>[west+i*pitch,Math.fround(rows[j][i]),north+j*pitch];
    const n=surveyGrid.pitch/pitch;
    for(let j=0;j<lastZ;j+=n) for(let i=0;i<lastX;i+=n){
      const [x,,z]=pt(i,j),step=x>=250&&x<400&&z>=50&&z<200?1:n;
      for(let u=i;u<i+n;u+=step)for(let v=j;v<j+n;v+=step){
        const a=pt(u,v),b=pt(u,v+step),c=pt(u+step,v+step),d=pt(u+step,v);
        mesh.triangle(a,b,c,'#b5aea0',faceNormal(a,b,c));
        mesh.triangle(a,c,d,'#b5aea0',faceNormal(a,c,d));
      }
    }
  },road);
  road.visualPrefix(paving);
}

function paving() {
  surface(survey.grass,'#82a264',.019);
  surface(survey.pavement,'#58616a',ROAD_Y);
  surface(survey.walk,'#d3c8b3',ROAD_Y);
  kerbs();
  // Setts, joints and contrasting borders, clipped to the same sloping
  // triangles as the tyres. Leave the carriages and tree lawns clear.
  const {p}=localFrame({x:0,z:0,yaw:.596});
  /** @param {number} u @param {number} v @param {number} w @param {number} d @param {string} color */
  function course(u,v,w,d,color){
    drape(color,ROAD_Y+.013)([[u,v],[u,v+d],[u+w,v+d],[u+w,v]].map(([a,b])=>{
      const [x,,z]=p(a,0,b);
      return [x,z];
    }));
  }
  for(const u of [26,71]){
    for(const v of [424,447])course(u,v,22,.38,'#947f6d');
    for(let i=0;i<6;i++)course(u+i*4.1,424.38,.074,22.62,'#a99984');
    course(u,435.5,22,.7,'#eadbc2');
  }
  for(let i=0;i<9;i++)course(43+i*3.75,120,.049,13,'#ab9c86');
  for(const v of [124.3,129.4])course(43,v,31,.21,'#ab9379');
  for(let i=0;i<10;i++)course(178+3.3*i,267,.063,34,'#a69886');
  for(const v of [273,293.8,294.45])course(178,v,33,.19,'#e4d9c7');
  // Flush paving at the Torrington promenade and along the stair cores.
  for(const u of [49,56]){
    course(u,260,.27,73,'#998d79');
    course(u+.38,260,.074,73,'#e1d6bc');
  }
  for(let j=0;j<32;j++)course(49.35,260+j*2.32,6.6,.062,'#928879');
  for(const v of [211,259,307]){
    for(let i=-3;i<=3;i++)course(242.46,v+i*1.42,3.28,.064,'#a69b89');
    course(245.46,v-4.43,.21,8.86,'#84786c');
  }
}
