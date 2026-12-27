// @ts-check
import { ROAD_Y } from '../../core/math.js';
import { bridgeSpecs, heights, lakeCircuit, places, survey, trial } from '../../data/yuehai.js';
import { treeBlocks } from '../collision-index.js';
import {
  campusFootprint, closeToBlock, indexFootprint, indexStreets, inOutline,
  joinTrack, makeCourse, nearestPathSpot, pointDistance, streetCell, streetGapSquared, travelTable,
} from '../geometry.js';
import { createCrossings } from './yuehai-bridge.js';
import { campusFixtures } from './yuehai-gates.js';
import { cityObstacles } from '../../data/yuehai-city.js';
import { elevation, submerged } from './yuehai-terrain.js';

/** @param {import('../../data/yuehai.js').Block} block */
function volume(block) {
  const xs=block.points.map(p=>p[0]), zs=block.points.map(p=>p[1]);
  const x0=Math.min(...xs),z0=Math.min(...zs),x1=Math.max(...xs),z1=Math.max(...zs);
  const x=(x0+x1)/2,z=(z0+z1)/2;
  const base=block.points.map(([u,v])=>elevation(u,v));
  const city=x>660 || x< -440 || z< -835 || z>770;
  const h=heights[block.id] ?? (block.height || (block.levels ? 3.5*block.levels+1.2 : city?29:18));
  const roof=Math.max(...base)+h;
  return {...campusFootprint(x,z,x1-x0,z1-z0,0,roof),block,city,roof,low:Math.min(...base)-2,
    name:'',form:'block',outline:block.walls[0].map(([a,b])=>[a-x,b-z])};
}

/** Non-rectangular buildings use the same cutouts as their roof and courtyard.
 * @param {number} x @param {number} z @param {number} padding @param {number[][]} ring */
function nearEdge(x,z,padding,ring) {
  for(let i=0;i<ring.length;i++) {
    const [a,b]=ring[i], [c,d]=ring[(i+1)%ring.length],dx=c-a,dz=d-b;
    const t=Math.min(1,Math.max(0,((x-a)*dx+(z-b)*dz)/Math.max(.0001,dx*dx+dz*dz)));
    if ((x-a-dx*t)**2+(z-b-dz*t)**2 <= padding**2) return true;
  }
  return false;
}

/** Set up independent, immutable queries before the first scene upload. */
export function makeLayout() {
  const lots=survey.blocks.map(volume);
  const fixtures=campusFixtures();
  for(const {x,z,w,depth,yaw,height} of cityObstacles)
    fixtures.push(campusFootprint(x,z,w,depth,yaw,elevation(x,z)+height));
  /** @type {Map<number,ReturnType<typeof campusFootprint>[]>} */
  const furniture=new Map();
  for(const lot of fixtures) indexFootprint(furniture,lot,lot,3);
  /** @type {Map<number, ReturnType<typeof volume>[]>} */
  const blocks=new Map();
  for(const lot of lots) indexFootprint(blocks,lot,lot,3);
  /** @param {number} x @param {number} z @param {number} [margin] */
  function lotAt(x,z,margin=.38) {
    const list=margin<=3?blocks.get(streetCell(x,z)):lots;
    if(list) for(const lot of list) {
      if(!closeToBlock(x,z,lot,margin)) continue;
      const {walls}=lot.block;
      if (walls.some(r=>nearEdge(x,z,margin,r)) ||
          (inOutline(x,z,walls[0]) && !walls.slice(1).some(r=>inOutline(x,z,r)))) return lot;
    }
    return null;
  }
  const lines=survey.lines.map(([id,kind,half,points])=>({
    id,kind,half,points,path:travelTable(points.map(([x,z])=>[x,ROAD_Y,z]),half),
  }));
  const paths=lines.map(l=>l.path);
  const streets=indexStreets(paths,undefined,true);
  /** @param {number} x @param {number} z @param {number} [extra] */
  function paved(x,z,extra=0) {
    return streets.get(streetCell(x,z))?.some(s=>streetGapSquared(s,x,z)<=(s.path.width+extra)**2) ?? false;
  }
  // The map exporter needs this same pre-bridge test. buildingAt also
  // contains the finished piers, so it would reject each pier as occupied.
  /** @param {number} x @param {number} z @param {number} m */
  const pierOccupied=(x,z,m)=>paved(x,z,m+1.5)||Boolean(lotAt(x,z,m));
  const crossings=createCrossings(bridgeSpecs,elevation,pierOccupied);
  /** @param {number} x @param {number} z @param {number} [margin] @param {number} [y] */
  function buildingAt(x,z,margin=.38,y=elevation(x,z)) {
    const near=margin>3?fixtures:furniture.get(streetCell(x,z));
    return lotAt(x,z,margin) ?? crossings.buildingAt(x,z,margin,y) ??
      near?.find(lot=>y<=(lot.height??Infinity) && closeToBlock(x,z,lot,margin)) ?? null;
  }
  const {minX,minZ,maxX,maxZ}=survey.bounds;
  /** @param {number} x @param {number} z */
  const inBounds=(x,z)=>x>=minX && x<=maxX && z>=minZ && z<=maxZ;
  /** @param {number} x @param {number} z */
  const waterHazardAt=(x,z)=>submerged(x,z) && !paved(x,z,.05);
  /** @param {number} x @param {number} z @param {boolean} [_exploring] @param {boolean} [skipHazard]
   * @param {Parameters<typeof treeBlocks>[3]} [scene] */
  function safeToRide(x,z,_exploring=false,skipHazard=false,scene) {
    return inBounds(x,z) && (skipHazard || !waterHazardAt(x,z)) && !buildingAt(x,z)
      && !treeBlocks(x,z,.31,scene);
  }
  const safePaths=lines.filter(l=>l.kind!=='path').map(l=>{
    const samples=[];
    for(let i=1;i<l.points.length;i++) {
      const [x,z]=l.points[i-1], [a,b]=l.points[i];
      const n=Math.ceil(Math.hypot(a-x,b-z)/8);
      for(let j=0;j<n;j++) {
        const u=x+(a-x)*j/n,v=z+(b-z)*j/n;
        if(inBounds(u,v) && !waterHazardAt(u,v) && !buildingAt(u,v)) samples.push([u,ROAD_Y,v]);
      }
    }
    return samples;
  }).filter(s=>s.length>1).map(p=>travelTable(p));
  const replay=[...paths,...crossings.paths];
  /** @type {number[][]} */
  const nodes=[];
  const roads=replay.map((path,i)=>({
    name:'',kind:lines[i]?.kind??'deck',half:path.width,
    nodes:path.rows.map(/** @param {{p:number[]}} row */ ({p})=>nodes.push([p[0],p[2]])-1),
  }));
  // The chart fills a single ring per lake. Join opposite windings with
  // a retraced edge to leave the island in lower Wenshan Lake visible.
  const lakes=survey.lakes.map(ring=>{
    const holes=survey.islands.filter(([[x,z]])=>inOutline(x,z,ring));
    return holes.length ? [...ring,ring[0],...holes.flatMap(h=>[...h,h[0],ring[0]])] : ring;
  });
  const plan={roads,nodes,lots,labels:places,venueLabelsFirst:true,lakes,hills:[],stream:[],trails:[],
    /** @param {number} x @param {number} z */
    point:(x,z)=>[x,z]};
  return {lines,paths,lots,crossings,pierOccupied,plan,replay,safePaths,paved,buildingAt,inBounds,waterHazardAt,safeToRide,
    /** @param {number} x @param {number} z @param {typeof paths[number]} own @param {number} padding */
    junctionAt:(x,z,own,padding)=>streets.get(streetCell(x,z))?.some(s=>
      s.path!==own && streetGapSquared(s,x,z)<(s.path.width+padding)**2) ?? false,
    /** @param {number} x @param {number} z */
    nearestSafeRoad:(x,z)=>nearestPathSpot(safePaths,x,z,elevation)};
}

/** @typedef {ReturnType<typeof makeLayout>} Layout */

/** @param {Layout} layout @param {string} campus @param {string} mapRevision */
export function firstRide({lines},campus,mapRevision) {
  /** @param {number} id @param {number[]} point */
  function section(id,point) {
    const line=lines.find(s=>s.id===id);
    const anchor=line?.path.rows.find(/** @param {{p:number[]}} row */ ({p})=>p[0]===point[0] && p[2]===point[1]);
    if(!line || !anchor) throw new Error('Missing survey anchor '+id);
    return {path:line.path,distance:anchor.distance};
  }
  const a=section(trial.west,trial.start), b=section(trial.north,trial.finish);
  const path=joinTrack([{path:a.path,start:a.distance,end:a.path.length},
    {path:b.path,start:0,end:b.distance}],[]);
  const gates=[0,145,272,445,560,path.length].map((at,i)=>[at,trial.gates[i],3.55]);
  return makeCourse(trial.id,trial.name,trial.description,path,gates,path.length,
    {campus,mapRevision,absolute:true});
}

/** Keep the approaches outside the gate line so reverse starts also have room.
 * @param {Layout} layout @param {string} campus @param {string} mapRevision */
export function lakeRide({lines},campus,mapRevision) {
  const race=lakeCircuit;
  /** @param {number} id */
  const find=id=>{
    const line=lines.find(l=>l.id===id);
    if(!line) throw Error('Missing road '+id);
    return line.path;
  };
  const north=find(race.north),hill=find(race.hill),south=find(race.south),west=find(race.west);
  const path=joinTrack([
    {path:north,start:pointDistance(north,race.start),end:pointDistance(north,[-61.9,33.7])},
    {path:hill,start:0,end:pointDistance(hill,[-120.7,280.8])},
    {path:south,start:south.length,end:0},
    {path:west,start:pointDistance(west,[-355.9,319.3]),end:pointDistance(west,[-355.3,23])},
    {path:north,start:north.length,end:pointDistance(north,race.end)},
  ],[]);
  const gates=[race.start,[-9,24],[-58,71],[-113,171],[-132,235],[-214,309],
    [-355,258],[-388,119],[-286,59],race.end].map((p,i)=>[pointDistance(path,p),race.gates[i],3.55]);
  return makeCourse(race.id,race.name,race.description,path,gates,path.length,{campus,mapRevision,absolute:true});
}
