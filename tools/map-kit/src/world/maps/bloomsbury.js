// @ts-check
import { campusId, revision } from '../../data/bloomsbury.js';
import { stations } from '../../data/bloomsbury-stations.js';
import { quadContains } from '../../data/bloomsbury-wilkins.js';
import { registerCampus, stagedScene } from '../registry.js';
import { makeLayout, makeRides } from './bloomsbury-layout.js';
import { prepareLondonLine } from './bloomsbury-line.js';
import { createBloomsburyRoutes } from './bloomsbury-network.js';
import { buildLondon } from './bloomsbury-scene.js';
import { elevation } from './bloomsbury-terrain.js';
import { buildLondonTraffic } from './bloomsbury-traffic.js';

// The collision snapshot holds the lots for its whole lifetime, including
// rollback. An open chart or a caller borrowing the paths also pins the city.
// Once all those owners have gone, allow the derived grids to be reclaimed.
/** @typedef {ReturnType<typeof makeLayout> & {network?:ReturnType<typeof createBloomsburyRoutes>}} City */
/** @type {WeakMap<object,City>} */
const owners=new WeakMap();
/** @type {{deref():City|undefined} | undefined} */
let city;
/** @returns {City} */
function layout() {
  const cached=city?.deref();
  if (cached) return cached;
  const next=makeLayout();
  for(const key of [next.lots,next.paths,next.plan]) owners.set(key,next);
  city=typeof WeakRef==='undefined' ? {deref:()=>next} : new WeakRef(next);
  return next;
}
function routes() {
  const current=layout();
  return current.network??=createBloomsburyRoutes(current);
}
/** @type {import('./bloomsbury-layout.js').Layout['paved']} */
const paved=(x,z,extra)=>layout().paved(x,z,extra);
registerCampus(campusId,{
  travelStops:stations,pitchRemoteRiders:true,
  prepareRivalLine:prepareLondonLine.bind(null,paved),
  buildNetwork:()=>routes().buildNetwork(),getSeedRoutes:()=>routes().getSeedRoutes(),
  /** @param {unknown} _frame @param {boolean} _city @param {number} width @param {number} [min] */
  timingSpan:(_frame,_city,width,min=0)=>({half:Math.max(min,Math.min(4.1,width-.1))}),
  immutableLayout:true,visualSolids:true,visualRoads:true,
  getCourses:()=>courses,getBuildings:()=>layout().lots,getRoads:()=>layout().paths,
  getReplayPaths:()=>layout().paths,getCampusPlan:()=>layout().plan,
  ...stagedScene(()=>buildLondon(layout())),buildTraffic:()=>buildLondonTraffic(routes().buildNetwork()),
  rideElevation:elevation,
  /** @param {Parameters<import('./bloomsbury-layout.js').Layout['buildingAt']>} args */
  buildingAt:(...args)=>layout().buildingAt(...args),
  /** @param {Parameters<import('./bloomsbury-layout.js').Layout['safeToRide']>} args */
  safeToRide:(...args)=>layout().safeToRide(...args),
  inBounds:(x,z)=>layout().inBounds(x,z),
  /** @param {number} x @param {number} z */
  nearestSafeRoad:(x,z)=>layout().nearestSafeRoad(x,z),
  /** @param {number} x @param {number} z */
  surfaceAt:(x,z)=>!layout().grass(x,z),
  /** @param {number} x @param {number} z */
  surfaceKindAt:(x,z)=>layout().grass(x,z)?'grass':'paved',
  detailAt:(x,z,kind)=>kind==='paved' && (quadContains(x,z)||!paved(x,z))?'tiles':undefined,
  /** @param {number[]} p @param {number} yaw */
  riderGrade([u,,v],yaw) {
    const dx=Math.cos(yaw),dz=Math.sin(yaw);
    return (elevation(u+dx,v+dz)-elevation(u-dx,v-dz))*.5;
  },
  /** @param {{vertices: number[]|Float64Array}} mesh */
  raiseMesh({vertices}) {
    for(let i=0;i<vertices.length;i+=11)vertices[i+1]+=elevation(vertices[i],vertices[i+2]);
  },
},revision);
const courses=makeRides();
