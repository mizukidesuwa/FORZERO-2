// @ts-check
import { CITY_ASPHALT, ROAD_Y, clamp } from '../../../core/math.js';
import { campusGeometry, courtPlatform, speedBumpStyle as bump } from '../../../data/campus-survey.js';
import { along, courseFrame, joinTrack, makeCourse, pointDistance, streetGapSquared, travelTable } from '../../geometry.js';
import { underpass } from './underpass.js';
import { campusGateStations } from './checkpoints.js';
import { trailCourse, upland } from './upland.js';
import { seedRoadNetwork } from '../../road-network.js';
import { indexStreets, streetCell } from '../../spatial-grid.js';
import { localFrame } from '../../assets/local-model.js';

/** @typedef {import('../../../data/campus-survey.js').Survey} Survey */
/** @typedef {ReturnType<typeof campusLayout>} CampusLayout */
/** @typedef {ReturnType<typeof seedRoadNetwork>} RoadGraph */

/** @param {number} x @param {number} z @param {number[][]} bank */
function inLake(x,z,bank) {
  let submerged = false;
  for (let i=1;i<bank.length;i++) {
    const [u,v] = bank[i-1], [s,t] = bank[i];
    if ((v>z)!==(t>z) && x < u+(z-v)*(s-u)/(t-v)) submerged = !submerged;
  }
  return submerged;
}

/**
 * Build paths once per revision. Keep the plan vertices exact even where a
 * short link meets a long one. Only the racing line rounds the intersections.
 * @param {Survey} survey
 */
export function campusLayout(survey) {
  const {nodes,roads,lakes,routes} = survey;
  const lines = roads.map(spec => {
    const points = spec.nodes.map(id => {
      const [x,z] = nodes[id];
      return [x,ROAD_Y,z];
    });
    if (spec.garden) {
      if (points.length!==2 || spec.kind!=='path') throw Error('River garden needs one walking approach');
      points.splice(1,0,...spec.garden.via.map(([x,z])=>[x,ROAD_Y,z]));
    }
    return { ...spec, path:travelTable(points,spec.half) };
  });
  const speedBumps=survey.speedBumps?lines.filter(({kind,path})=>
    kind==='street'&&path.width>=bump.minWidth&&path.rows[1].distance>bump.minRun
  ).map(({path})=>{
    const {p,f}=courseFrame(path,bump.start+bump.length/2);
    const tiles=Math.floor(path.width*bump.blocksPerMetre);
    return {x:p[0],y:p[1],z:p[2],dx:f[0],dz:f[2],tiles,
      halfWidth:tiles*bump.block,length:bump.length,profile:bump.profile};
  }):[];
  /** Return only bands within reach of either axle. @param {number} x @param {number} z */
  function speedBumpAt(x,z) {
    for(let i=0;i<speedBumps.length;i++) {
      const b=speedBumps[i];
      const u=x-b.x,v=z-b.z;
      if(Math.abs(u*b.dx+v*b.dz)<=b.length/2+bump.probeMargin&&
        Math.abs(v*b.dx-u*b.dz)<=b.halfWidth+bump.probeMargin)return b;
    }
  }
  const paths = lines.map(line => line.path);
  const gradePaths = lines.filter(line => line.kind!=='deck').map(line => line.path);
  const streets = indexStreets(gradePaths, undefined, true);
  // Keep even the corners of terrain cells outside the pavement and sidewalks.
  const apron = campusGeometry.walk + Math.SQRT2*survey.hillStep;
  const taper = campusGeometry.hillTaper;
  const slopes = survey.hills.length ? indexStreets(gradePaths,
    Math.max(...gradePaths.map(path=>path.width))+apron+taper, true) : null;
  const shores=indexStreets(lakes.map(bank=>travelTable(bank.map(([x,z])=>[x,0,z]),0)),apron,true);
  const overpasses=lines.filter(line=>line.kind==='deck');
  const tunnels=lines.filter(line=>line.kind==='tunnel').map(line=>
    underpass(nodes[line.nodes[0]],nodes[line.nodes[1]],line.half));
  const terrain=upland(survey,natural,vergeScale);
  // Only the grid construction calls vergeScale. Don't retain the two wide
  // construction indices in the closures used by the riding queries.
  slopes?.clear();
  shores.clear();
  const safePaths=[...gradePaths,...terrain.trails.map(t=>t.path)];
  const banks = (terrain.stream.length?[...lakes,terrain.stream]:lakes).map(bank => {
    const xs = bank.map(p=>p[0]), zs = bank.map(p=>p[1]);
    return {bank,left:Math.min(...xs),right:Math.max(...xs),top:Math.min(...zs),bottom:Math.max(...zs)};
  });
  /** @param {number} x @param {number} z @param {number} [extra] */
  function paved(x,z,extra=0) {
    return streets.get(streetCell(x,z))?.some(s => streetGapSquared(s,x,z)<=(s.path.width+extra)**2) ?? false;
  }
  const platforms=survey.lots.filter(l=>l.play).map(courtPlatform);
  const gardens=lines.flatMap(({garden,path,nodes:keys})=>{
    if(!garden) return [];
    const [x,z]=nodes[keys[1]], {yaw,board:[left,right,back,front]}=garden;
    const {p}=localFrame({x,z,yaw});
    const corners=[[left,back],[left,front],[right,front],[right,back]].map(([u,d])=>{
      const [a,,b]=p(u,0,d);
      return [a,b];
    });
    const c=Math.cos(yaw),s=Math.sin(yaw);
    /** @param {number} a @param {number} b */
    const contains=(a,b,pad=0)=>{
      const u=(a-x)*c-(b-z)*s, d=(a-x)*s+(b-z)*c;
      return u>=left-pad && u<=right+pad && d>=back-pad && d<=front+pad;
    };
    return [{...garden,x,z,path,corners,contains}];
  });
  /** @param {number} x @param {number} z */
  function plaza(x,z) {
    return survey.courts.some(c => Math.abs(x-c.x)<=c.rx && Math.abs(z-c.z)<=c.rz &&
      (c.form!=='ring'||((x-c.x)/c.rx)**2+((z-c.z)/c.rz)**2<=1)) ||
      platforms.some(p=>p.contains(x,z)) || gardens.some(g=>g.contains(x,z));
  }
  /** @param {number} x @param {number} z */
  function wet(x,z) {
    return banks.some(b => x>=b.left && x<=b.right && z>=b.top && z<=b.bottom && inLake(x,z,b.bank));
  }
  /** @param {number} x @param {number} z */
  function deckAt(x,z) {
    for(const t of tunnels) {
      const deck=t.deck(x,z);
      if(deck!==null) return deck;
    }
    for (const line of overpasses) {
      const a=nodes[line.nodes[0]], b=nodes[line.nodes[1]];
      if (x>=a[0] && x<=b[0] && Math.abs(z-a[1])<=line.half) {
        const t=clamp(Math.min(x-a[0],b[0]-x)/campusGeometry.ramp,0,1);
        return CITY_ASPHALT+campusGeometry.clearance*t*t*(3-2*t);
      }
    }
    return null;
  }
  /** @param {number} x @param {number} z */
  function elevation(x,z) {
    for(const t of tunnels) if(t.contains(x,z)) return t.grade(t.station(x,z));
    return terrain.elevation(x,z);
  }
  /** @param {number} x @param {number} z @param {number} [y] */
  function nearest(x,z,y) {
    let best = Infinity, d = 0, path = gradePaths[0];
    for (const lane of safePaths) {
      for (let i=1;i<lane.rows.length;i++) {
        const a=lane.rows[i-1], b=lane.rows[i], span=b.distance-a.distance;
        const dx=b.p[0]-a.p[0], dz=b.p[2]-a.p[2];
        const t=clamp(((x-a.p[0])*dx+(z-a.p[2])*dz)/(span*span),0,1);
        const gap=(x-a.p[0]-t*dx)**2+(z-a.p[2]-t*dz)**2;
        if(y!==undefined && tunnels.some(bore=>bore.deck(x,z)!==null &&
          bore.across([dx,0,dz])!==(y>-campusGeometry.tunnel.drop/2))) continue;
        if (gap<best) { best=gap; d=a.distance+t*span; path=lane; }
      }
    }
    const {f}=courseFrame(path,d);
    const [px,py,pz]=along(path,d);
    const upper=tunnels.some(bore=>bore.deck(px,pz)!==null&&bore.across(f));
    return {p:[px,py+(upper?0:elevation(px,pz)),pz],heading:Math.atan2(f[2],f[0])};
  }
  /** @param {number} x @param {number} z */
  function natural(x,z) {
    let height=0;
    for (const h of survey.hills) {
      const f=1-((x-h.x)/h.rx)**2-((z-h.z)/h.rz)**2;
      if (f>0) height+=h.h*Math.min(1,f*1.04)**2;
    }
    return height;
  }
  /** @param {number} x @param {number} z */
  function vergeScale(x,z) {
    if (!slopes) return 1;
    if(survey.nodes.towerE && survey.courts.some(p=>Math.abs(x-p.x)<p.rx+apron && Math.abs(z-p.z)<p.rz+apron)) return 0;
    if(shores.get(streetCell(x,z))?.some(s=>streetGapSquared(s,x,z)<=apron*apron) ||
      lakes.some(bank=>inLake(x,z,bank)) ||
      survey.lots.some(p=>Math.abs(x-p.x)<p.w/2+apron && Math.abs(z-p.z)<p.depth/2+apron)) return 0;
    const nearby=slopes.get(streetCell(x,z));
    if (!nearby) return 1;
    /** @type {number} */
    let verge=taper;
    for (const s of nearby)
      verge=Math.min(verge,Math.sqrt(streetGapSquared(s,x,z))-s.path.width-apron);
    const t=clamp(verge/taper,0,1);
    return t*t*(3-2*t);
  }
  const endpoints = Object.fromEntries(routes.flatMap(r=>r.stops));
  const graph = seedRoadNetwork(nodes,lines.map(line=>[line.path,line.name,...line.nodes]),endpoints,
    campusGeometry.minimum,campusGeometry.maximum);
  // Each paved segment is capped with a regular polygon. Its inscribed
  // radius gives a conservative convex region for discarding hidden gravel.
  /** @param {{x:number,z:number}[]} points */
  function coveredByStreet(points) {
    if(!points.length) return false;
    const {x,z}=points[0];
    return streets.get(streetCell(x,z))?.some(s=>{
      const radius=s.path.width*Math.cos(Math.PI/campusGeometry.pavingSides);
      return points.every(p=>streetGapSquared(s,p.x,p.z)<radius*radius);
    })??false;
  }
  const upperPaths=new Set(overpasses.map(line=>line.path));
  const aboveTunnel=new Set(graph.edgeIds.filter(id=>{
    const edge=graph.edgeById(id);
    return edge && tunnels.some(t=>t.crosses(along(edge.path,edge.start),along(edge.path,edge.end)));
  }));
  /** @param {{path:typeof paths[number],id?:string}} edge */
  const elevated=edge=>upperPaths.has(edge.path)||aboveTunnel.has(edge.id??'');
  /** @param {readonly number[]} f @param {number} [x] @param {number} [z] */
  function deckAligned(f,x,z) {
    if(x!==undefined&&z!==undefined) for(const t of tunnels) if(t.deck(x,z)!==null) return t.across(f);
    return Math.abs(f[0])>Math.abs(f[2]);
  }
  const roadNames=Object.fromEntries(lines.flatMap(line=>line.nodes.slice(line.garden?1:0).map(id=>[id,line.name])));
  const network={...graph,roadNames,elevated,deckAligned,deckAt,approach:{gateInset:12,rollIn:5.2},
    gateStations:campusGateStations,
    gateHalfWidth:(/** @type {{path:typeof paths[number]}} */ edge)=>Math.min(campusGeometry.gateHalf,edge.path.width-.22)};
  return {survey,lines,paths,speedBumps,speedBumpAt:speedBumps.length?speedBumpAt:undefined,paved,plaza,platforms,gardens,wet,deckAt,nearest,coveredByStreet,graph:network,...terrain,tunnels,elevation};
}

/** @param {RoadGraph} graph @param {string[]} ids */
export function itinerary(graph,ids) {
  return ids.slice(1).map((to,i) => {
    const edge=graph.edges.get(ids[i])?.find(e=>e.to===to);
    if (!edge) throw new Error('Missing campus link '+ids[i]+' → '+to);
    return {...edge};
  });
}

/** @param {string} campus @param {CampusLayout} layout */
export function fixedCourses(campus,{graph,survey,trails,elevation}) {
  const courses=survey.routes.map(({id,name,description,nodes,stops})=>{
    const parts=itinerary(graph,nodes);
    const loop=nodes[0]===nodes[nodes.length-1];
    if (!loop) {
      const start=parts[0], end=parts[parts.length-1];
      start.start+=Math.sign(start.end-start.start)*Math.min(start.span*.4,campusGeometry.runIn);
      end.end-=Math.sign(end.end-end.start)*Math.min(end.span*.4,campusGeometry.runIn);
    }
    const path=joinTrack(parts,[]);
    const spec=stops.map(([at,label],i) => {
      const distance=i===0 ? 0 : i===stops.length-1 ? path.length : pointDistance(path,survey.nodes[at]);
      return [distance,label,campusGeometry.gateHalf];
    });
    if(survey.nodes.bridgeN && parts.some(graph.elevated)) {
      const [x]=survey.nodes.bridgeN;
      const nearest=pointDistance(path,[x,survey.nodes.rampW[1]]);
      const frame=courseFrame(path,nearest);
      const centre=nearest+(x-frame.p[0])*frame.f[0];
      spec.splice(spec.findIndex(([d])=>Number(d)>centre),0,[centre,'广工通道上方',campusGeometry.gateHalf]);
    }
    return makeCourse(id,name,description,path,spec,path.length,
      {campus,absolute:true,flyover:parts.some(graph.elevated),gateStations:campusGateStations});
  });
  return [...courses,...trails.map(line=>trailCourse(campus,line,elevation))];
}
