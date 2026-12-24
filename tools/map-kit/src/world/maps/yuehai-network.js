// @ts-check
import { ROAD_Y } from '../../core/math.js';
import { campusId, places, revision, viaductWays } from '../../data/yuehai.js';
import { courses, roadNames, seedLegs } from '../../data/yuehai-routes.js';
import { courseFrame, joinTrack, makeCourse, travelTable } from '../geometry.js';
import { seedRoadNetwork } from '../road-network.js';

/** @typedef {import('./yuehai-layout.js').Layout} Layout */
/** @typedef {import('../../data/yuehai-routes.js').Leg} Leg */
/** @typedef {import('../road-network.js').NetworkEdge} Edge */
/** @typedef {{id:number,points:number[][],half:number,kind:string}} Way */
/** @typedef {{p:number[],distance:number}} Row */

/** @param {number[][]} pts @param {number} half */
const pathOf=(pts,half)=>travelTable(pts.map(([x,z])=>[x,ROAD_Y,z]),half);
/** @param {number[]} p */
const key=([x,z])=>x+','+z;

/** Split at actual junctions only. A geometric crossing between different
 * levels never creates a transfer. The ramp joins project onto the host
 * street within half a metre of its original centreline.
 * @param {Layout} layout */
function roads(layout) {
  /** @param {number} id */
  function approach(id) {
    const way=layout.lines.find(l=>l.id===id);
    if(!way) throw Error('No landing '+id);
    return way.points.slice();
  }
  /** @type {Way[]} */
  const ways=[];
  for(const line of layout.lines) {
    const {id,half,kind}=line;
    if(id<0||viaductWays.has(id)||id===220071437||layout.crossings.ramps.some(r=>r.id===id)) continue;
    const points=line.points.slice();
    if(id===488453361) {
      points.splice(20,0,approach(-1)[1]);
      points.splice(12,0,approach(-3)[1]);
    }
    if(id===1266340893) points.splice(1,0,approach(-2)[2]);
    if(id===222088986) points.splice(1,0,[368.5,-740.3]);
    ways.push({points,id,half,kind});
  }
  for(const [i,path] of layout.crossings.paths.entries()) {
    const points=path.rows.map(/** @param {Row} row */ ({p})=>[p[0],p[2]]);
    if(i<2) {
      points.unshift(...approach(-1-2*i).reverse().slice(0,-1));
      points.push(...approach(-2-2*i).slice(1));
    }
    ways.push({id:-11-i,points,half:path.width,kind:'deck'});
  }
  for(const {id,path} of layout.crossings.ramps) {
    const points=path.rows.map(/** @param {Row} row */ ({p})=>[p[0],p[2]]);
    ways.push({id,points,half:path.width,kind:'deck'});
  }
  return ways;
}

/** Workshop gates belong on the exit straight, particularly where a ramp
 * runs into a narrow footpath. Keep enough of the original gap on both sides.
 * @param {ReturnType<typeof travelTable>} path @param {number[]} anchors */
function gateStations(path,anchors) {
  /** @param {number} at @param {number} i @param {number} direction */
  function exit(at,i,direction) {
    if(!i||i===anchors.length-1) return at;
    const span=Math.abs(anchors[i+direction]-at);
    let best=Infinity,choice=at;
    for(let s=0;s<=Math.min(19,span*.55);s++) {
      const d=at+s*direction;
      const a=courseFrame(path,d-7).f,b=courseFrame(path,d+7).f;
      const score=1-a[0]*b[0]-a[2]*b[2]+.001*Math.abs(s-8);
      if(score<best) {choice=d;best=score;}
    }
    return choice;
  }
  return {forward:anchors.map((at,i)=>exit(at,i,1)),reverse:anchors.map((at,i)=>path.length-exit(at,i,-1))};
}

/** @param {Way[]} ways @param {Leg[]} legs */
function itinerary(ways,legs) {
  let previous='';
  return legs.map(([id,a,b])=>{
    const way=ways.find(l=>l.id===id);
    if(!way) throw Error('Missing road '+id);
    const p=way.points,from=a<0?p.length+a:a,to=b<0?p.length+b:b;
    if(!p[from]||!p[to]||previous&&previous!==key(p[from])) throw Error('Broken route at '+[id,a,b,previous,p[from]]);
    previous=key(p[to]);
    const path=pathOf(p,way.half);
    return {path,start:path.rows[from].distance,end:path.rows[to].distance,way,from,to};
  });
}

/** Move a timing gate a few metres off an apex while retaining the sequence.
 * @param {ReturnType<typeof travelTable>} path @param {number} fraction */
function station(path,fraction) {
  if(fraction===0||fraction===1) return fraction*path.length;
  const centre=path.length*fraction;
  let best=Infinity,at=centre;
  for(let d=centre-14;d<=centre+14;d++) {
    const a=courseFrame(path,d-6).f,b=courseFrame(path,d+6).f;
    const cost=1-a[0]*b[0]-a[2]*b[2]+.0015*Math.abs(d-centre);
    if(cost<best) {best=cost; at=d;}
  }
  return at;
}

/** @param {number} x @param {number} z */
function district(x,z) {
  let name='',best=Infinity;
  for(const [label,a,b] of places) {
    const d=(x-a)**2+(z-b)**2;
    if(d<best) {best=d;name=label;}
  }
  return name;
}

/** @param {Layout} layout */
export function createYuehaiRoutes(layout) {
  const ways=roads(layout);
  const fixed=courses.map(spec=>{
    const parts=itinerary(ways,spec.legs);
    const path=joinTrack(parts,[]);
    const gates=spec.gates.map((name,i)=>[station(path,i/(spec.gates.length-1)),name,spec.half]);
    const event=makeCourse(spec.id,spec.name,spec.description,path,gates,path.length,
      {campus:campusId,mapRevision:revision,absolute:true,flyover:parts.some(p=>p.way.kind==='deck')});
    if(spec.night) Object.assign(event,{environment:{weather:'night',seed:'baishi',speed:1.6,angle:Math.PI/2,
      vector:[0,1],label:'偏北风',grade:'2级风'}});
    return event;
  });

  // A graph is shared by the workshop, venue directions and seeded rides.
  // Use separate path objects per span so a closed way can visit its first
  // junction twice without nearest-point snapping back to metre zero.
  function compile() {
    const pool=[...courses.map(s=>s.legs),...seedLegs].map(legs=>itinerary(ways,legs));
    const junctions=new Set(),seen=new Set();
    for(const way of ways) for(const p of way.points) {
      const k=key(p);
      if(seen.has(k)) junctions.add(k);
      seen.add(k);
    }
    for(const route of pool) for(const part of route) {
      junctions.add(key(part.way.points[part.from]));
      junctions.add(key(part.way.points[part.to]));
    }
    /** @type {Record<string,number[]>} */
    const points={};
    /** @type {Record<string,string>} */
    const names={};
    const ids=new Map();
    /** @param {number[]} p */
    const node=p=>{
      const k=key(p);
      if(!ids.has(k)) {
        const id='p'+ids.size;
        ids.set(k,id);
        points[id]=p;
        names[id]=district(p[0],p[1]);
      }
      return ids.get(k);
    };
    /** @type {import('../road-network.js').NetworkRoad[]} */
    const specs=[];
    /** @type {Map<Way,{a:number,b:number,index:number}[]>} */
    const spans=new Map();
    const decks=new Set();
    for(const way of ways) {
      const {points:p,half,id,kind}=way;
      /** @type {{a:number,b:number,index:number}[]} */
      const chain=[];
      spans.set(way,chain);
      let a=0,length=0;
      for(let b=1;b<p.length;b++) {
        length+=Math.hypot(p[b][0]-p[b-1][0],p[b][1]-p[b-1][1]);
        if(b<p.length-1 && !junctions.has(key(p[b])) && (length<165||kind==='deck')) continue;
        if(length<.01) {a=b;length=0;continue;}
        // A closed way with a single entrance needs a second tap point.
        if(key(p[a])===key(p[b])) b=Math.floor((a+b)/2);
        const chunk=p.slice(a,b+1),path=pathOf(chunk,half);
        const middle=chunk[Math.floor(chunk.length/2)];
        const title=roadNames[id]??district(middle[0],middle[1])+(kind==='path'?'步道':'附近');
        if(kind==='deck') decks.add(path);
        if(kind!=='path'||chunk.every(([x,z])=>!layout.buildingAt(x,z,.39)&&!layout.waterHazardAt(x,z))) {
          chain.push({a,b,index:specs.length});
          specs.push([path,title,node(p[a]),node(p[b])]);
        }
        a=b;
        length=0;
      }
    }
    const network=seedRoadNetwork(points,specs,names,160,5600,[],.005);
    const navigationEdgeIds=connectedEdges(network);
    const seedRoutes=pool.map(route=>route.flatMap(({way,from,to})=>{
      const pieces=spans.get(way)?.filter(e=>e.a>=Math.min(from,to)&&e.b<=Math.max(from,to));
      if(!pieces?.length||pieces[0].a!==Math.min(from,to)||pieces[pieces.length-1].b!==Math.max(from,to))
        throw Error('Missing route span '+[way.id,from,to]);
      if(from>to) pieces.reverse();
      return pieces.map(e=>{
        const [path,,start,finish]=specs[e.index];
        const edge=network.edges.get(from>to?finish:start)?.find(item=>item.path===path);
        if(!edge) throw Error('Unreachable span '+[way.id,e.a,e.b]);
        return edge.id;
      });
    }));
    return {network:{...network,navigationEdgeIds,gateStations,approach:{gateInset:8,rollIn:5.2},
      /** @param {Edge} edge */
      elevated:edge=>decks.has(edge.path),
      /** @param {Edge} edge */
      gateHalfWidth:edge=>Math.min(3.9,edge.path.width-.1),
    },seedRoutes};
  }
  /** @type {ReturnType<typeof compile>|undefined} */
  let cached;
  const get=()=>cached??=compile();
  return {fixed,buildNetwork:()=>({...get().network}),getSeedRoutes:()=>get().seedRoutes};
}

/** Keep a disconnected courtyard from winning a navigation snap over the
 * connected street beside it. Local loops remain available to the workshop.
 * @param {ReturnType<typeof seedRoadNetwork>} network */
function connectedEdges({edges}) {
  const seen=new Set();
  /** @type {string[]} */
  let longest=[];
  for(const id of edges.keys()) {
    if(seen.has(id)) continue;
    const component=new Set([id]),group=[];
    for(const node of component) {
      seen.add(node);
      for(const e of edges.get(node)??[]) {
        group.push(e.id);
        component.add(e.to);
      }
    }
    if(group.length>longest.length) longest=group;
  }
  return longest;
}
