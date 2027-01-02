// @ts-check

export const campusGeometry = Object.freeze({
  brick:'#b45943', brickTrim:'#f5d7ae', concrete:'#c5bdab', limestone:'#e9e0cb',
  glazing:'#57787f', granite:'#ad9281', clockHeight:56, towerFace:'#da7252',
  bridgeAllowance:.28, hillStep:4, hillTaper:12, hillTrees:11.5, banks:9, roadPaint:'#efe5c7',
  planeTolerance:1e-11, pavingSides:12, walk:1.75, curb:'#c5c4b6', pathTrim:'#e1d6b6', lampPitch:52, treePitch:16,
  curbWidth:.22, walkPavers:'#b3ad9e',
  ramp:87, clearance:5.6, tolerance:.35, runIn:16, gateHalf:3.4,
  // Measure the turn across the rounded junction. Distances are in metres.
  exitGate:{probe:9, minTurn:5, setback:24, gap:12, clearance:4},
  tunnel:{ramp:84,drop:5.2,thickness:.66,apron:12,shoulder:.55,wall:.35,step:2,lampPitch:9,
    parapet:.72,trim:.15,lip:.22,gutter:.24,railWidth:.13,
    west:{stripe:'#165cbd',height:1.95,panel:'#e5edf3',centre:'#f2ac53'},
    nanhu:{stripe:'#16827f',height:1.22,panel:'#d9d6c8',centre:'#ffdd9b'}},
  minimum:480, maximum:2350, grass:'#8eaa72', path:'#bcb8a8', asphalt:'#576268',
  terraceRadius:12, terraceFlat:7, channelDepth:.65, channelBlend:8, trailSpacing:1.7,
  trailHalf:3.2, trailBlend:35, hillsideGrade:.305, trailMargin:1.8, trailGate:2.95, trailLift:.023, trailPaintLift:.008,
  fernPitch:10, groveDetailInterval:4, trailSignInset:12, postOffset:1.15, trailPostPitch:32.5, trailChips:1.35,
  trailTint:'#c69d69', trailEdge:'#977858', scree:['#e0c89e','#967352','#ad875c'],
  shallows:4.8, deepUv:.42, foamUv:.98, floorHeight:3.7,
});

// Lengths in metres. The mesh and the wheel probes use the same transverse profile.
export const speedBumpStyle=Object.freeze({
  minWidth:5,minRun:68,start:15.35,length:.45,blocksPerMetre:1.62,block:.51,
  profile:[0,.027,.044,.050,.044,.027,0],dark:'#393b37',yellow:'#ebae42',
  probeMargin:1.25,
});
export const campusEdges={
  fade:[236,324], cell:192,
  bayPitch:72, blockPitch:94, skylinePitch:78, setback:8.6, frontage:26, skyline:68,
  gdut:{accent:'#147a78',streets:['东区校道','东区南路','生活东区西门','环教路','知行大道','生活西区中路']},
  zzu:{accent:'#ad4939',streets:['厚德大道','天健大道','东门广场','南门广场','秋实路','桃李路','仁和大道西侧']},
  whut:{towerFade:[510,655],economyFade:[145,204],grovePitch:7.3,planePitch:11.8,cycleBay:7.15,parkingLimit:245,verge:11.8,accent:'#13747e',streets:['智园路','理工大道','鉴湖迎宾路','博学楼前路','佰港城外街','学海路','西院生活路','东院图书馆路'],
    walks:[[223,235,83,8,-.05],[223,223,72,6,-.05],[223,250,76,6,-.05],[225,236,6,32,0],
      [230,311,72,6,-.05],[230,282,73,6,-.05],[336,238,73,10,-.16],[351,240,6,18,0],
      [660,239,70,7,-.2],[656,243,6,18,0],[427,390,49,7,-.18],[428,399,6,22,-.18],
      [1172,147,72,8,-.15],[1182,159,12,30,-.15],[1033,55,36,8,-.16],[1031,68,6,33,-.16],
      [1435,-85,118,7,-.1],[1433,-73,6,25,-.1],[1381,-78,5,19,-.1],[1493,-75,6,28,-.1],
      [1410,-477,42,7,0],[1408,-484,5,16,0],[1737,-334,62,8,0],[1730,-338,6,10,0],
      [1723,-283,53,6,0],[1730,-290,5,12,0],[1851,-266,37,5,0],[1746,-230,55,8,0]],
    lights:[[260,369],[259,384],[243,381.5],[242,365.8],[279,363],[262,354]],
    boulevards:['智园路','智园南路','博学楼前路','鉴湖迎宾路','鉴湖大门','学海路','西院图书馆路','东院教学路','佰港城外街']},
};

export const campusTraffic=Object.freeze({
  roadSpeed:10.5, roadLength:580, lane:.48, formation:{sparse:3,standard:6,gap:34,sightDistance:110,sightDot:.66},
  terminalFade:21, reentryDistance:55, collisionOpacity:.7,
  cars:['#437687','#ddd7c9','#ac5942','#546465','#d8ba64','#f4efd8'],
});

/** @typedef {[number,number]} Pair */
/** @typedef {{name:string,caption:string,via:Pair[],yaw:number,groves:[number,number,number,number][],board:[number,number,number,number]}} RiverGarden */
/** @typedef {{name:string,half:number,nodes:string[],kind:'street'|'path'|'bridge'|'city'|'deck'|'tunnel',garden?:RiverGarden}} CampusRoad */
/** @typedef {{sport:'basketball'|'tennis'|'basketball-volleyball',across:number,rows:number,rotate?:boolean,offset?:[number,number],fenced?:boolean}} CourtLayout */
/** @typedef {{zone:string,name:string,form:string,x:number,z:number,w:number,depth:number,floors:number,yaw:number,play?:CourtLayout}} CampusLot */

/** One painted platform per parcel. Share its extent between the mesh,
 * survey surface queries and native paved triangles.
 * @param {CampusLot} site */
export function courtPlatform(site) {
  if(!site.play)throw new Error('Missing court layout: '+site.name);
  const {across,rows,rotate=false,offset:[u,v]=[0,0]}=site.play;
  const w=site.w-2*Math.abs(u)-2,d=site.depth-2*Math.abs(v)-2;
  const pitchX=Math.min(20,(rotate?d:w)/across),pitchZ=Math.min(36,(rotate?w:d)/rows);
  if(!(across>0 && rows>0 && pitchX>=18 && pitchZ>=32))throw new Error('Court layout exceeds parcel: '+site.name);
  const rx=(rotate?pitchZ*rows:pitchX*across)*.5,rz=(rotate?pitchX*across:pitchZ*rows)*.5;
  const c=Math.cos(site.yaw),s=Math.sin(site.yaw);
  const x=site.x+u*c+v*s,z=site.z-u*s+v*c;
  /** @param {number} dx @param {number} dz */
  const corner=(dx,dz)=>[x+c*dx+s*dz,z-s*dx+c*dz];
  const corners=[corner(-rx,-rz),corner(-rx,rz),corner(rx,rz),corner(rx,-rz)];
  /** @param {number} px @param {number} pz */
  const contains=(px,pz)=>Math.abs((px-x)*c-(pz-z)*s)<=rx && Math.abs((px-x)*s+(pz-z)*c)<=rz;
  return {pitchX,pitchZ,u,v,rx,rz,corners,contains};
}
/** @typedef {{id:string,name:string,description:string,nodes:string[],stops:[string,string][]}} CampusRoute */
/** @typedef {{id:string,name:string,description:string,points:Pair[],heights:number[],gates:[number,string][]}} CampusTrail */
/** @typedef {ReturnType<typeof createSurvey>} Survey */

/**
 * Coordinates in the annotated campus plans are measured right and down.
 * Roads, parcels and shores use the same transform. Never connect by proximity.
 * @param {number} u0 @param {number} v0 @param {number} scale metres per plan unit
 * @param {(v:number)=>number} [northing] optional correction of diagram distortion
 */
export function createSurvey(u0, v0, scale, northing=v=>v) {
  /** @type {Record<string, Pair>} */
  const nodes = Object.create(null);
  /** @type {CampusRoad[]} */
  const roads = [];
  /** @type {{x:number,z:number,rx:number,rz:number,h:number}[]} */
  const hills=[];
  /** @param {number} u @param {number} v @param {number} rx @param {number} rz @param {number} h */
  function rise(u,v,rx,rz,h) {
    const [x,z]=point(u,v);
    hills.push({x,z,rx:rx*scale,rz:rz*scale,h});
  }
  /** @type {CampusTrail[]} */
  const trails=[];
  /** @type {{x:number,z:number,half:number,y:number}[]} */
  const cascade=[];
  /** @type {{center:Pair,y:number}[]} */
  const pavilions=[];
  /** Trail controls are plan coordinates with game elevations in metres.
   * The route is independent of the surveyed street graph and its seed order.
   * @param {string} id @param {string} name @param {string} description
   * @param {[number,number,number][]} controls @param {[number,string][]} gates */
  function trail(id,name,description,controls,gates) {
    trails.push({id,name,description,points:controls.map(([u,v])=>point(u,v)),heights:controls.map(p=>p[2]),gates});
  }
  /** @type {CampusLot[]} */
  const lots = [];
  /** @type {Pair[][]} */
  const lakes = [];
  /** @type {CampusRoute[]} */
  const routes = [];
  /** @type {{x:number,z:number,rx:number,rz:number,form:string,seating?:boolean}[]} */
  const courts=[];
  /** @type {[string,number,number][]} */
  const labels=[];
  /** @param {number} u @param {number} v @param {number} w @param {number} d @param {string} [form] */
  function court(u,v,w,d,form='stone') {
    const [x,z]=point(u,v);
    courts.push({x,z,rx:w*scale/2,rz:d*scale/2,form});
  }
  /** @param {number} u @param {number} v @returns {Pair} */
  const point = (u, v) => [(u - u0) * scale, (northing(v) - v0) * scale];
  /** @param {string} name @param {number} half @param {CampusRoad['kind']} kind @param {...(string|[string,number,number])} chain */
  function link(name, half, kind, ...chain) {
    const ids = chain.map(entry => {
      if (typeof entry === 'string') {
        if (!nodes[entry]) throw new Error('Undefined junction ' + entry);
        return entry;
      }
      const [key,u,v] = entry;
      if (nodes[key]) throw new Error('Repeated junction ' + key);
      nodes[key] = point(u,v);
      return key;
    });
    /** @type {CampusRoad} */
    const road={name,half,kind,nodes:ids};
    roads.push(road);
    return road;
  }
  /** @param {string} zone @param {string} name @param {string} form @param {number} u @param {number} v @param {number} width @param {number} depth @param {number} floors @param {number} [yaw] @param {CourtLayout} [play] */
  function lot(zone,name,form,u,v,width,depth,floors,yaw = 0,play) {
    const [x,z] = point(u,v);
    if (form==='pool') lake([u-width/2,v-depth/2],[u+width/2,v-depth/2],[u+width/2,v+depth/2],[u-width/2,v+depth/2]);
    lots.push({zone,name,form,x,z,w:width*scale,depth:depth*scale,floors,yaw,play});
  }
  /** @param {...Pair} outline */
  function lake(...outline) {
    lakes.push([...outline,outline[0]].map(([u,v]) => point(u,v)));
  }
  /** @param {string} id @param {string} name @param {string} description @param {string} chain @param {[string,string][]} stops */
  function route(id,name,description,chain,stops) {
    routes.push({id,name,description,nodes:chain.split(' '),stops});
  }
  return {speedBumps:false,paintLift:Number(campusGeometry.trailPaintLift),hillStep:Number(campusGeometry.hillStep),cycleParking:new Set(/** @type {string[]} */ ([])),u0,v0,scale,point,nodes,roads,lots,lakes,hills,rise,trails,trail,cascade,pavilions,routes,labels,courts,court,link,lot,lake,route};
}
