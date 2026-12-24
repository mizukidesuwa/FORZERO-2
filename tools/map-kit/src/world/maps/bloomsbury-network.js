// @ts-check
import { ROAD_Y } from '../../core/math.js';
import { campusId, places } from '../../data/bloomsbury.js';
import { seedItineraries } from '../../data/bloomsbury-rides.js';
import { travelTable } from '../geometry.js';
import { seedRoadNetwork } from '../road-network.js';
import { buildCustomNetworkRoute } from '../route-builder.js';
import { campusGateStations } from './campuses/checkpoints.js';

/** @typedef {import('./bloomsbury-layout.js').Layout} Layout */
/** @typedef {import('../road-network.js').NetworkRoad} Road */
/** @typedef {import('../road-network.js').NetworkEdge} Edge */

/** @param {number[]} point */
function district([x,z]) {
  let nearest='',distance=Infinity;
  for(const [name,u,v] of places) {
    const d=(x-u)**2+(z-v)**2;
    if(d<distance) { distance=d; nearest=name; }
  }
  return nearest;
}

/** Route both the destination snaps and every intervening turn along the
 * connected city streets. Footpaths remain available in the editor.
 * @param {ReturnType<typeof seedRoadNetwork>} graph */
function cityStreets(graph) {
  const seen=new Set();
  /** @type {string[]} */
  let largest=[];
  for(const id of graph.edges.keys()) {
    if(seen.has(id)) continue;
    const nodes=new Set([id]),ids=[];
    for(const node of nodes) {
      seen.add(node);
      for(const edge of graph.edges.get(node)??[]) {
        if(edge.workshopOnly) continue;
        nodes.add(edge.to);
        ids.push(edge.id);
      }
    }
    if(ids.length>largest.length) largest=ids;
  }
  const allowed=new Set(largest);
  /** @type {Map<string,Edge[]>} */
  const edges=new Map();
  /** @type {Record<string,string>} */
  const roadNames={};
  for(const [node,links] of graph.edges) {
    const roads=links.filter(edge=>allowed.has(edge.id));
    if(!roads.length) continue;
    edges.set(node,roads);
    roadNames[node]=roads[0].name;
  }
  return {...graph,edges,roadNames,edgeIds:Object.freeze(largest),
    /** @param {string} id @param {number} [direction] */
    edgeById(id,direction) {
      const edge=graph.edgeById(id,direction);
      return edge&&allowed.has(edge.id)?edge:null;
    },
  };
}

/** A junction must be a shared survey vertex, never a projected crossing.
 * Preserve survey order within both groups for the v1 workshop edge IDs.
 * @param {Layout} layout */
function compile({lines}) {
  /** @typedef {{from:number[],to:number[],half:number,name:string,foot:boolean,used:boolean}} Segment */
  /** @type {Map<string,Segment[]>} */
  const nodes=new Map();
  /** @type {Segment[]} */
  const links=[];
  for(const {points,name,kind,half} of lines) for(let i=1;i<points.length;i++) {
    const link={from:points[i-1],to:points[i],half,name,foot:kind==='path',used:false};
    links.push(link);
    for(const p of [link.from,link.to]) {
      const key=p.join(',');
      const list=nodes.get(key)??[];
      list.push(link);
      nodes.set(key,list);
    }
  }
  /** Collapse survey cuts on a continuous road. This keeps the workshop
   * from placing a timing gate every few metres on a divided street.
   * @param {Segment} link @param {number[]} p */
  function extend(link,p) {
    const result=[p];
    for(;;) {
      const near=nodes.get(p.join(','));
      if(near?.length!==2) break;
      const next=near.find(e=>!e.used);
      if(!next||next.foot!==link.foot||next.name!==link.name) break;
      next.used=true;
      link.half=Math.min(link.half,next.half);
      p=next.from.join(',')===p.join(',')?next.to:next.from;
      result.push(p);
    }
    return result;
  }
  /** @type {Record<string,number[]>} */
  const points={};
  /** @type {Record<string,string>} */
  const endpoints={};
  /** @type {Road[]} */
  const streets=[];
  /** @type {Road[]} */
  const paths=[];
  for(const link of links) {
    if(link.used) continue;
    link.used=true;
    const line=[...extend(link,link.from).reverse(),...extend(link,link.to)];
    const {name,foot,half}=link;
    const label=name||district(line[0])+(foot?'步道':'支路');
    let start=0,length=0;
    for(let i=1;i<line.length;i++) {
      length+=Math.hypot(line[i][0]-line[i-1][0],line[i][1]-line[i-1][1]);
      if(i<line.length-1&&length<150) continue;
      if(line[start].join(',')===line[i].join(',')) {
        if(i===start+1) throw Error('Duplicate Bloomsbury road point '+line[i]);
        i=Math.floor((start+i)/2);
      }
      const a=line[start].join(','), b=line[i].join(',');
      points[a]=line[start];
      points[b]=line[i];
      endpoints[a]??=label;
      endpoints[b]??=label;
      const path=travelTable(line.slice(start,i+1).map(([x,z])=>[x,ROAD_Y,z]),half);
      (foot?paths:streets).push([path,label,a,b]);
      start=i;
      length=0;
    }
  }
  const graph=seedRoadNetwork(points,streets,endpoints,160,5600,paths,.01);
  const navigationGraph=cityStreets(graph);
  return {...graph,navigationGraph,navigationEdgeIds:navigationGraph.edgeIds,gateStations:campusGateStations,
    approach:{gateInset:8,rollIn:5.2},
    /** @param {Edge} edge */
    gateHalfWidth:edge=>Math.min(3.9,edge.path.width-.1),
  };
}

/** @param {Layout} layout */
export function createBloomsburyRoutes(layout) {
  /** @type {ReturnType<typeof compile>|undefined} */
  let cached;
  const get=()=>cached??=compile(layout);
  /** @type {string[][]|undefined} */
  let routes;
  function getSeedRoutes() {
    return routes??=seedItineraries.map(points=>{
      const nodes=points.map(point=>point.join(','));
      const draft=buildCustomNetworkRoute(campusId,nodes,get());
      if(!draft.valid) throw Error('Broken Bloomsbury seed '+nodes.join(' → '));
      return draft.edges.map(edge=>edge.id);
    });
  }
  return {buildNetwork:()=>({...get()}),getSeedRoutes};
}
