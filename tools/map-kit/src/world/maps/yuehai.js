// @ts-check
import { onCityPaving } from '../../data/yuehai-city.js';
import { campusId, lakeCanopy, revision } from '../../data/yuehai.js';
import { registerCampus, stagedScene } from '../registry.js';
import { createYuehaiRoutes } from './yuehai-network.js';
import { buildYuehaiTraffic, yuehaiShuttle } from './yuehai-life.js';
import { makeLayout, firstRide, lakeRide } from './yuehai-layout.js';
import { buildYuehai } from './yuehai-scene.js';
import { elevation, getReflectionBounds, onPlaza, terrainGrid } from './yuehai-terrain.js';
import { onLibraryPaving } from './yuehai-library.js';
import { onLakePaving } from './yuehai-lakes.js';

const layout=makeLayout();
/** @type {ReturnType<typeof createYuehaiRoutes>|undefined} */
let routes;
const getRoutes=()=>routes??=createYuehaiRoutes(layout);
const {crossings,buildingAt,safeToRide,inBounds,waterHazardAt,nearestSafeRoad}=layout;
/** Surface type drives both grip and placement of procedural roadside plants.
 * @param {number} x @param {number} z */
function surfaceAt(x,z) {
  return layout.paved(x,z,.15) || onPlaza(x,z) || onLibraryPaving(x,z) || onCityPaving(x,z) ||
    (x>=-320 && x<=-90 && z>=85 && z<=155 && onLakePaving(x,z));
}
registerCampus(campusId,{
  // The 12.5 m grid uses exact half-metre coordinates and Float32 heights.
  immutableLayout:true,visualSolids:true,visualRoads:true,floatTerrain:true,terrainGrid,groundCover:lakeCanopy,
  shuttle:yuehaiShuttle(layout),buildTraffic:()=>buildYuehaiTraffic(layout),
  buildNetwork:()=>getRoutes().buildNetwork(), getSeedRoutes:()=>getRoutes().getSeedRoutes(),
  /** @param {unknown} _frame @param {boolean} _city @param {number} width @param {number} [min] */
  timingSpan:(_frame,_city,width,min=0)=>({half:Math.max(min,Math.min(4.1,width-.1))}),
  getCourses:()=>courses,getBuildings:()=>layout.lots,getReplayPaths:()=>layout.replay,
  getRejoinPaths:()=>layout.safePaths,
  getRoads:()=>layout.paths,getCampusPlan:()=>layout.plan,
  ...stagedScene(()=>buildYuehai(layout)),getReflectionBounds,
  rideElevation:elevation, safeToRide, inBounds, buildingAt, nearestSafeRoad, waterHazardAt,
  crossings, flyoverAt:crossings.flyoverAt, riderGrade:crossings.riderGrade, deckAligned:crossings.deckAligned,
  surfaceAt,
  /** @param {number} x @param {number} z */
  surfaceKindAt:(x,z)=>surfaceAt(x,z)?'paved':'grass',
  /** @param {{vertices: number[] | Float64Array}} mesh */
  raiseMesh({vertices}) {
    for(let i=0;i<vertices.length;i+=11) vertices[i+1]+=elevation(vertices[i],vertices[i+2]);
  },
},revision);
const courses=[lakeRide(layout,campusId,revision),firstRide(layout,campusId,revision),...getRoutes().fixed];
