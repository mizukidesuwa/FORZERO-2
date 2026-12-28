// @ts-check
import { ROAD_Y } from '../../core/math.js';
import { ambulance, campusId, engineering, entranceFixtures, places, revision, rides, survey } from '../../data/bloomsbury.js';
import { quadObstacles, wilkinsSite } from '../../data/bloomsbury-wilkins.js';
import { campusRoofs } from '../../data/bloomsbury-campus.js';
import { campusLabels, universityFurniture, colleges } from '../../data/bloomsbury-university.js';
import { localFrame } from '../assets/local-model.js';
import { treeBlocks } from '../collision-index.js';
import { campusFootprint, closeToBlock, indexFootprint, indexStreets, inOutline, makeCourse,
  nearestPathSpot, streetCell, streetGapSquared, travelTable } from '../geometry.js';
import { elevation } from './bloomsbury-terrain.js';

/** @param {import('../../data/bloomsbury.js').Block} block */
function volume(block) {
  const xs=block.points.map(p=>p[0]), zs=block.points.map(p=>p[1]);
  const x0=Math.min(...xs),x1=Math.max(...xs),z0=Math.min(...zs),z1=Math.max(...zs);
  const x=(x0+x1)/2,z=(z0+z1)/2;
  const base=block.points.map(([u,v])=>elevation(u,v));
  const h=block.id===-11948662?20:block.id===-177044?19:block.id===802236338?38:
    block.id===engineering.front?engineering.roof:campusRoofs.get(block.id) ||
    block.height || (block.levels?block.levels*3.35+1:14+Math.abs(block.id)%5);
  const prescribed=colleges.get(block.id)?.roof;
  const roof=prescribed===undefined?Math.max(...base)+Math.max(h,4):elevation(x,z)+prescribed;
  const low=Math.min(...base)-.55;
  return {...campusFootprint(x,z,x1-x0,z1-z0,0,roof),block,roof,low,
    name:'',form:'block',outline:block.walls[0].map(([u,v])=>[u-x,v-z])};
}

/** @param {number} x @param {number} z @param {number} margin @param {number[][]} ring */
function atEdge(x,z,margin,ring) {
  for(let i=0,j=ring.length-1;i<ring.length;j=i++) {
    const [a,b]=ring[i],dx=ring[j][0]-a,dz=ring[j][1]-b;
    const t=Math.min(1,Math.max(0,((x-a)*dx+(z-b)*dz)/Math.max(1e-6,dx*dx+dz*dz)));
    if((a+t*dx-x)**2+(b+t*dz-z)**2<=margin*margin)return true;
  }
  return false;
}

/** Convert the surveyed plates and the custom ground-floor pieces into
 * one set of spatial queries, before the player or scene are created. */
export function makeLayout() {
  const lots=survey.blocks.map(volume);
  const entrance=localFrame(engineering);
  const furniture=entranceFixtures.map(([u,v,w,d,h])=>{
    const [x,,z]=entrance.p(u,0,v);
    return campusFootprint(x,z,w,d,engineering.yaw,h);
  });
  const {x:cx,z:cz,yaw}=wilkinsSite;
  for(const {u,v,w,depth,height} of quadObstacles)
    furniture.push(campusFootprint(cx+u*Math.cos(yaw)+v*Math.sin(yaw),
      cz-u*Math.sin(yaw)+v*Math.cos(yaw),w,depth,yaw,height));
  furniture.push(campusFootprint(ambulance.x,ambulance.z,ambulance.w,ambulance.depth,ambulance.yaw,ambulance.height));
  for(const {x,z,w,d,yaw,h} of universityFurniture)furniture.push(campusFootprint(x,z,w,d,yaw,elevation(x,z)+h));
  /** @type {Map<number,typeof lots>} */
  const buildings=new Map();
  for(const lot of lots)indexFootprint(buildings,lot,lot,3);
  /** @type {Map<number,typeof furniture>} */
  const barriers=new Map();
  for(const part of furniture)indexFootprint(barriers,part,part,3);

  /** @param {number} x @param {number} z @param {number} [margin] @param {number} [_y] */
  function buildingAt(x,z,margin=.38,_y) {
    const key=streetCell(x,z);
    const obstacles=margin<=3?barriers.get(key):furniture;
    if(obstacles)for(const part of obstacles)if(closeToBlock(x,z,part,margin))return part;
    const list=margin<=3?buildings.get(key):lots;
    if(list)for(const lot of list) {
      if(!closeToBlock(x,z,lot,margin))continue;
      const rings=lot.block.walls;
      if(rings.some(r=>atEdge(x,z,margin,r)) ||
         (inOutline(x,z,rings[0]) && !rings.slice(1).some(r=>inOutline(x,z,r))))return lot;
    }
    return null;
  }
  const lines=survey.lines.map(([id,kind,half,points,name])=>({
    id,kind,half,points,name,path:travelTable(points.map(([x,z])=>[x,ROAD_Y,z]),half),
  }));
  const paths=lines.map(line=>line.path);
  const grid=indexStreets(paths,undefined,true);
  /** @param {number} x @param {number} z @param {number} [extra] */
  function paved(x,z,extra=0){
    return grid.get(streetCell(x,z))?.some(e=>streetGapSquared(e,x,z)<=(e.path.width+extra)**2)??false;
  }
  const parks=survey.parks.map(ring=>{
    const xs=ring.map(p=>p[0]),zs=ring.map(p=>p[1]);
    return {ring,x0:Math.min(...xs),x1:Math.max(...xs),z0:Math.min(...zs),z1:Math.max(...zs)};
  });
  /** @param {number} x @param {number} z */
  const grass=(x,z)=>parks.some(p=>x>=p.x0 && x<=p.x1 && z>=p.z0 && z<=p.z1 && inOutline(x,z,p.ring)) && !paved(x,z,.15);
  const {minX,minZ,maxX,maxZ}=survey.bounds;
  /** @param {number} x @param {number} z */
  const inBounds=(x,z)=>x>=minX && x<=maxX && z>=minZ && z<=maxZ;
  /** @param {number} x @param {number} z @param {boolean} [_exploring] @param {boolean} [_skipHazard]
   * @param {Parameters<typeof treeBlocks>[3]} [scene] */
  function safeToRide(x,z,_exploring=false,_skipHazard=false,scene) {
    return inBounds(x,z) && !buildingAt(x,z) && !treeBlocks(x,z,.31,scene);
  }
  /** @type {ReturnType<typeof travelTable>[]} */
  const respawns=[];
  for(const line of lines) {
    if(line.kind==='path') continue;
    const good=line.points.filter(([x,z])=>inBounds(x,z)&&!buildingAt(x,z,1));
    if(good.length>1)respawns.push(travelTable(good.map(([x,z])=>[x,ROAD_Y,z])));
  }
  /** @type {number[][]} */
  const nodes=[];
  const roads=lines.map(({name,kind,half,points})=>({name,kind,half,nodes:points.map(p=>nodes.push(p)-1)}));
  const plan={roads,nodes,lots,labels:campusLabels(places),lakes:[],trails:[],stream:[],hills:[],
    /** @param {ReturnType<typeof volume>} lot */
    buildingRings:lot=>lot.block.walls,
    /** @param {number} x @param {number} z */
    point:(x,z)=>[x,z]};
  return {lots,furniture,paths,lines,plan,respawns,paved,grass,buildingAt,inBounds,safeToRide,
    /** @param {number} x @param {number} z */
    nearestSafeRoad:(x,z)=>nearestPathSpot(respawns,x,z,elevation)};
}

/** @typedef {ReturnType<typeof makeLayout>} Layout */

/** Round each surveyed corner within the two adjoining road widths.
 * @param {number[][]} line */
function rounded(line) {
  const points=[[line[0][0],ROAD_Y,line[0][1]]];
  for(let i=1;i<line.length-1;i++) {
    const [x,z]=line[i];
    /** @param {number[]} q */
    const edge=([a,b])=>{
      const t=Math.min(.4,4.8/Math.hypot(a-x,b-z));
      return [x+(a-x)*t,z+(b-z)*t];
    };
    const [a,b]=edge(line[i-1]),[c,d]=edge(line[i+1]);
    for(let j=0;j<=8;j++) {
      const u=j/8,v=1-u;
      points.push([v*v*a+2*v*u*x+u*u*c,ROAD_Y,v*v*b+2*v*u*z+u*u*d]);
    }
  }
  const [x,z]=line[line.length-1];
  points.push([x,ROAD_Y,z]);
  const dense=[points[0]];
  for(let i=1;i<points.length;i++){
    const [u,,v]=points[i-1],[a,,b]=points[i];
    const count=Math.ceil(Math.hypot(a-u,b-v)/1.2);
    for(let j=1;j<=count;j++)dense.push([u+(a-u)*j/count,ROAD_Y,v+(b-v)*j/count]);
  }
  return travelTable(dense);
}

export function makeRides(){
  return rides.map(ride=>{
    const path=rounded(ride.line);
    const gates=ride.gates.map((name,i)=>[path.length*ride.stations[i],name,ride.id==='malet'?2:2.9]);
    return makeCourse(ride.id,ride.name,ride.description,path,gates,path.length,{campus:campusId,mapRevision:revision,absolute:true});
  });
}
