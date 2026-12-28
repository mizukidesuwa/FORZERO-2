import { ROAD_Y } from '../../../core/math.js';
import { worldState } from '../../../core/state.js';
import { campusGeometry } from '../../../data/campus-survey.js';
import { mapDefinition } from '../../../data/maps.js';
import { OBSTACLE_MARGIN, treeBlocks } from '../../collision-index.js';
import { closeToBlock, streetCell } from '../../geometry.js';
import { registerCampus, stagedScene } from '../../registry.js';
import { campusLayout, fixedCourses } from './layout.js';
import { buildCampusTraffic } from './grounds.js';
import { buildCampusScene } from './scene.js';

/** @param {string} id @param {import('../../../data/campus-survey.js').Survey} survey
 * @param {(layout:import('./layout.js').CampusLayout)=>void} [dress] */
export function installCampus(id,survey,dress) {
  const {display:{bounds},mapRevision}=mapDefinition(id);
  const layout=campusLayout(survey);
  const {paved,wet,deckAt,paths,nearest}=layout;
  let solids=[];
  const waterHazardAt=(x,z)=>wet(x,z) && !paved(x,z);
  const firm=(x,z)=>(paved(x,z,campusGeometry.walk) || layout.plaza(x,z)) && !waterHazardAt(x,z);
  const plan={...survey,trails:layout.trails,stream:layout.stream};
  function buildingAt(x,z,margin=.38,y=0,scene=worldState) {
    const obs=scene.ridingObstacles;
    if (obs?.region===id && obs.mapRevision===mapRevision && margin<=OBSTACLE_MARGIN) {
      const bucket=obs.buildings.get(streetCell(x,z));
      if (!bucket) return;
      for (let i=0;i<bucket.length;i++) {
        const {part,lot}=bucket[i];
        if (y>=(part.low??-Infinity) && y<(part.height??Infinity) && closeToBlock(x,z,part,margin)) return lot;
      }
      return;
    }
    for (const part of solids) if (y>=(part.low??-Infinity) && y<(part.height??Infinity) && closeToBlock(x,z,part,margin)) return part;
  }
  function safeToRide(x,z,exploring=false,skipHazard=false,scene=worldState) {
    return x>=bounds.minX && x<=bounds.maxX && z>=bounds.minZ && z<=bounds.maxZ &&
      !layout.tunnels.some(t=>t.deck(x,z)===null&&t.contains(x,z,.5)&&Math.abs(t.offset(x,z))>t.width-.36) &&
      (skipHazard || !waterHazardAt(x,z)) && !buildingAt(x,z,.38,layout.tunnels.length?layout.elevation(x,z):0,scene) && !treeBlocks(x,z,.28,scene);
  }
  registerCampus(id,{
    visualSolids: true, visualRoads: true,
    ...stagedScene(function*(){
      solids=yield* buildCampusScene(layout,bounds);
      dress?.(layout);
    }),
    buildNetwork:()=>({...layout.graph}),
    timingSpan:(_frame,_cityAccess,fallback,minimum)=>({half:Math.max(minimum,Math.min(campusGeometry.gateHalf,fallback))}),
    getBuildings:()=>solids,
    getReplayPaths:()=>paths,
    getCourses:()=>courses,
    getCampusPlan:()=>plan,
    getRejoinLayout:()=>layout,
    getRoads:()=>paths,
    rideElevation:layout.elevation,
    speedBumpAt:layout.speedBumpAt,
    pitchRemoteRiders:layout.tunnels.length>0,
    trafficElevation(x,z,f) {
      if(layout.tunnels.some(bore=>bore.deck(x,z)!==null&&bore.across(f)))return 0;
      return layout.elevation(x,z);
    },
    // Course paint, arch supports and both faces of each banner are built at
    // road datum. Deck rise, where present, is already on the input mesh.
    raiseMesh({vertices}) {
      for(let i=0;i<vertices.length;i+=11) {
        const x=vertices[i],z=vertices[i+2],base=vertices[i+1],height=layout.elevation(x,z);
        if(!height) continue;
        // A short arrow spans two terrain triangles at a crest. Keep its
        // chord above the gravel without raising the foot of an arch.
        const paint=base>=ROAD_Y && base<=ROAD_Y+campusGeometry.trailLift && layout.gravel(x,z);
        vertices[i+1]+=height+(paint?survey.paintLift:0);
      }
    },
    buildTraffic:()=>buildCampusTraffic(layout,id),
    buildingAt,safeToRide,waterHazardAt,
    deckBlocked:(x,z,y,scene)=>layout.tunnels.some(t=>t.deck(x,z)!==null) && !!buildingAt(x,z,.38,y,scene),
    surfaceAt:firm,
    detailAt(x,z,kind) {
      if (kind !== 'paved' || paved(x,z)) return;
      if (layout.plaza(x,z)) return 'tiles';
      return paved(x,z,.16) ? 'curb' : 'tiles';
    },
    surfaceKindAt:(x,z)=>firm(x,z)?'paved':layout.gravel(x,z)?'gravel':'grass',
    flyoverAt:deckAt,deckAligned:layout.graph.deckAligned,nearestSafeRoad:nearest,
    riderGrade([x,y,z],heading) {
      const deck=deckAt(x,z);
      const dx=Math.cos(heading), dz=Math.sin(heading);
      if (deck===null || y<deck-campusGeometry.tolerance)
        return (layout.elevation(x+dx,z+dz)-layout.elevation(x-dx,z-dz))*.5;
      return ((deckAt(x+dx,z+dz)??deck)-(deckAt(x-dx,z-dz)??deck))*.5;
    },
  },mapRevision);
  const courses=fixedCourses(id,layout);
}
