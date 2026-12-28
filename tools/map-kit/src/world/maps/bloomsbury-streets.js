// @ts-check
import { ROAD_Y } from '../../core/math.js';
import { busFlags } from '../../data/bloomsbury-traffic.js';
import { courseFrame, offsetVertex } from '../geometry.js';
import { drape } from './bloomsbury-terrain.js';

/** @typedef {import('./bloomsbury-layout.js').Layout} Layout
 * @typedef {Layout['lines'][number]} Line */

// These three lengths of Gower have a separately surveyed track on each
// side. The generic double yellows would run down the centres of the tracks.
const divided=new Set([694562117,694563847,694563842]);
/** @param {number} id */
export function hasCycleEdges(id){return divided.has(id);}

// Use the paving cutter even on long straight lines. These are flush road
// markings; none contributes a kerb or new obstacle to the riding surface.
const white=drape('#f5f0dc',ROAD_Y+.032), gold=drape('#f4cd60',ROAD_Y+.032);
const iron=drape('#42494c',ROAD_Y+.022), steel=drape('#85837a',ROAD_Y+.029);
const track=drape('#587a76',ROAD_Y+.021), seam=drape('#cecbba',ROAD_Y+.026);

/** Local u follows traffic and v goes to its right.
 * @param {number} x @param {number} z @param {number} c @param {number} s */
function stencil(x,z,c,s) {
  /** @param {number} u @param {number} v */
  const at=(u,v)=>[x+c*u-s*v,z+s*u+c*v];
  /** @param {typeof white} fill @param {number} a @param {number} b
   * @param {number} d @param {number} e @param {number} width */
  function stroke(fill,a,b,d,e,width) {
    const k=width/(2*Math.hypot(d-a,e-b)),u=(b-e)*k,v=(d-a)*k;
    fill([at(a-u,b-v),at(a+u,b+v),at(d+u,e+v),at(d-u,e-v)]);
  }
  return stroke;
}

// Road lettering uses a compact stroke alphabet. Horizontal coordinates
// run across the lane, vertical coordinates run towards the approaching rider.
/** @type {Record<string,number[][]>} */
const letters={
  B:[[0,2,0,0,1,0,1.25,.25,1.25,.77,1,1,0,1],[1,1,1.3,1.23,1.3,1.77,1,2,0,2]],
  U:[[0,0,0,1.7,.3,2,1,2,1.3,1.7,1.3,0]],
  S:[[1.3,.32,1,0,.26,0,0,.28,0,.74,.26,1,1,1,1.3,1.26,1.3,1.73,1,2,.26,2,0,1.69]],
  T:[[0,0,1.3,0],[.65,0,.65,2]],
  O:[[0,.3,.3,0,1,0,1.3,.3,1.3,1.7,1,2,.3,2,0,1.7,0,.3]],
  P:[[0,2,0,0,1,0,1.3,.28,1.3,.74,1,1,0,1]],
  L:[[0,0,0,2,1.3,2]],K:[[0,0,0,2],[1.3,0,0,1.13],[.5,.69,1.3,2]],
  R:[[0,2,0,0,1,0,1.3,.28,1.3,.74,1,1,0,1],[.6,1,1.3,2]],
  I:[[0,0,1.3,0],[.65,0,.65,2],[0,2,1.3,2]],
  G:[[1.3,.3,1,0,.3,0,0,.3,0,1.7,.3,2,1,2,1.3,1.7,1.3,1.1,.65,1.1]],
  H:[[0,0,0,2],[1.3,0,1.3,2],[0,1,1.3,1]],
};

/** @param {ReturnType<typeof stencil>} line @param {typeof white} fill
 * @param {string} word @param {number} u @param {number} v @param {number} height
 * @param {number} pitch @param {number} pen */
function text(line,fill,word,u,v,height,pitch,pen) {
  for(let i=0;i<word.length;i++) {
    if(word[i]===' ')continue;
    const left=v+pitch*(i-word.length/2+.175);
    for(const path of letters[word[i]])for(let j=2;j<path.length;j+=2){
      const du=(path[j-1]-path[j+1])*height/2,dv=(path[j]-path[j-2])*pitch/2;
      const a=u+(1-path[j-1])*height/2,b=left+path[j-2]*pitch/2;
      const k=pen*.31/Math.hypot(du,dv);
      line(fill,a-k*du,b-k*dv,a+(1+k)*du,b+(1+k)*dv,pen);
    }
  }
}

function busCages() {
  // The six existing 390 flags have both bearings and a surveyed side.
  // Keep the legend in the near lane and leave the opposing road clear.
  for(const [x,z,angle] of busFlags) {
    const line=stencil(x,z,Math.cos(angle),-Math.sin(angle));
    for(let i=0;i<12;i++)line(gold,-10+i*1.6,3.72,-9+i*1.6,3.72,.15);
    for(const end of [-10,8.6])for(let i=0;i<3;i++)
      line(gold,end,1.05+i*.96,end,1.78+i*.96,.15);
    text(line,gold,'BUS',.83,2.32,1.82,.62,.119);
    text(line,gold,'STOP',-1.58,2.32,1.82,.58,.119);
  }
}

function crossingApproaches() {
  // The two existing Gower Street signal crossings, viewed from both
  // pavements. The first lane in each case carries traffic from the right.
  for(const [x,z,half] of [[-138.6,-75.2,4.97],[-115,-39.9,4.3]]) {
    for(const side of [-1,1]) {
      const c=.5554*side,s=.8316*side;
      const approach=stencil(x,z,c,s);
      approach(white,-3.26,-half+.55,-3.26,-.22,.28);
      const across=stencil(x,z,-s,c);
      const u=-half+1.04;
      text(across,white,'LOOK RIGHT',u,-.17,.365,.22,.036);
      across(white,u,1.02,u,1.36,.052);
      for(const dir of [-1,1])across(white,u,1.36,u+.12*dir,1.23,.057);
    }
  }
}

/** @param {ReturnType<typeof stencil>} line */
function cycleSymbol(line){
  for(const v of [-.465,.465])for(let i=0;i<10;i++) {
    const a=Math.PI*i/5,b=Math.PI*(i+1)/5;
    line(white,.36*Math.sin(a),v+.268*Math.cos(a),
      .36*Math.sin(b),v+.268*Math.cos(b),.081);
  }
  for(const [a,b,u,v] of [[0,-.465,.05,.01],[.05,.01,.49,.3],[.49,.3,.49,-.16],
    [.49,-.16,0,-.465],[.05,.01,.68,-.23],[.68,-.38,.68,-.09],
    [0,.465,.88,.183],[.88,.183,.88,.452]])line(white,a,b,u,v,.082);
}

// Only use dedicated path records. In particular the central carriageway
// at Torrington and the pedestrian route along Malet Place remain unpainted.
const cycleways=new Set([
  694562108,694563841,694563838,694563845,694563837,694565505, // Gower
  687481230,17926240,1205368693,1205368694,605078471,1203154075, // Torrington
  236141827,166615245,1205368710,1205368711, // Byng and Gordon Square
  403199895,1205368717,1205368721,1205368723, // Tavistock
]);

/** @param {Line} line */
function cycleTrack({path,half}) {
  // Stop before the short doglegs back onto the main road at junctions.
  const start=path.rows[1].distance,end=path.rows[path.rows.length-2].distance;
  const width=Math.min(.97,half-.15);
  /** @param {number} at @param {number} lateral */
  function edge(at,lateral) {
    const [x,,z]=offsetVertex(courseFrame(path,at),lateral,0);
    return [x,z];
  }
  const cuts=path.rows.slice(1,-1).map(row=>row.distance);
  for(let i=1;i<cuts.length;i++) {
    const a=cuts[i-1],b=cuts[i];
    track([edge(a,-width),edge(a,width),edge(b,width),edge(b,-width)]);
    for(const side of [-1,1]) {
      const v=side*width;
      seam([edge(a,v-.053),edge(a,v+.053),edge(b,v+.053),edge(b,v-.053)]);
    }
  }
  const count=Math.max(1,Math.round((end-start)/47));
  for(let i=0;i<count;i++) {
    const {p,f}=courseFrame(path,start+(i+.5)*(end-start)/count);
    cycleSymbol(stencil(p[0],p[2],f[0],f[2]));
  }
}

/** @param {Line} line */
function gutters({half,path}) {
  // Gratings on the asphalt side of the kerb. Break at each junction,
  // staying outside the double yellow lines and the cycleway symbols.
  for(let d=12;d<path.length-7;d+=27)for(const side of [-1,1]) {
    const frame=courseFrame(path,d),[x,,z]=offsetVertex(frame,side*(half-.78),0);
    const line=stencil(x,z,frame.f[0],frame.f[2]);
    line(iron,-.34,0,.34,0,.434);
    for(const j of [-1,1])line(steel,-.32,.18*j,.32,.18*j,.043);
    for(let j=-3;j<=3;j++)line(steel,.095*j,-.16,.095*j,.16,.046);
  }
}

const drains=new Set(['Gower Street','Woburn Square','Bedford Way','Gordon Square',
  'Russell Square','Malet Street','Tottenham Court Road','University Street']);

/** @param {Layout} layout */
export function campusStreetDetails(layout) {
  busCages();
  crossingApproaches();
  for(const line of layout.lines) {
    if(cycleways.has(line.id))cycleTrack(line);
    if(line.kind!=='path' && !hasCycleEdges(line.id) && drains.has(line.name))gutters(line);
  }
}
