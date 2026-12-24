// @ts-check
import { TAU, randomSource } from '../../core/math.js';
import { lakeCircuit, survey } from '../../data/yuehai.js';
import { emitAzaleaBed, emitWoodlandFloor } from '../assets/index.js';
import {
  courseFrame, foliage, indexStreets, inOutline, lampSites, offsetVertex, putObstacle,
  streetCell, streetGapSquared, travelTable, treeSites,
} from '../geometry.js';
import { elevation, onPlaza, submerged } from './yuehai-terrain.js';
import { emitShrubs, emitTree } from './yuehai-trees.js';

/** @typedef {import('./yuehai-layout.js').Layout} Layout */
/** @typedef {import('./yuehai-trees.js').Species} Species */
/** @typedef {{x:number,z:number,r:number}} Site */

// Follow the outer bends of the hill. Leave the library lawn, the tennis
// courtyard and the path down to the footbridge outside the forest.
const hill=[[-65,111],[66,113],[89,99],[104,159],[148,194],[146,207],[93,281],
  [49,353],[2,383],[-45,354],[-96,311],[-114,276],[-125,217],[-117,187]];
const shore=indexStreets([...survey.lakes,...survey.islands].map(ring=>
  travelTable([...ring,ring[0]].map(([x,z])=>[x,0,z]),0)),12);

/** @param {number} x @param {number} z @param {number} gap */
function nearWater(x,z,gap) {
  return submerged(x,z)||shore.get(streetCell(x,z))?.some(s=>streetGapSquared(s,x,z)<gap*gap);
}

/** @param {Layout} layout @param {Site[]} [reserved] Sign and street furniture footprints. */
export function emitGrove(layout,reserved=[]) {
  const {paved,buildingAt,crossings}=layout;
  const rand=randomSource(20260614);
  const first=treeSites.length;
  const maxRadius=4.95;
  /** @type {Map<number,Site[]>} */
  const stands=new Map();
  /** @param {Site} site */
  function exclude(site) {
    putObstacle(stands,site,site.x,site.z,site.r+maxRadius,site.r+maxRadius);
  }
  const fixtures=[...reserved,...lampSites.map(([x,,z])=>({x,z,r:1.4}))];
  for(const site of fixtures) exclude(site);
  /** @param {number} x @param {number} z @param {number} r */
  function occupied(x,z,r) {
    return stands.get(streetCell(x,z))?.some(s=>(x-s.x)**2+(z-s.z)**2<(r+s.r)**2);
  }
  /** Keep the whole ground footprint off the 1.6 m sidewalk and leave
   * the library forecourt to its own planting plan.
   * @param {number} x @param {number} z @param {number} margin */
  function clear(x,z,margin) {
    if(x< -565||x>175||z< -55||z>420||(x> -42&&x<72&&z>8&&z<62)) return false;
    return !paved(x,z,margin+1.64)&&!onPlaza(x,z)&&!onPlaza(x-margin,z)&&!onPlaza(x+margin,z)
      &&!onPlaza(x,z-margin)&&!onPlaza(x,z+margin)&&crossings.flyoverAt(x,z)===null;
  }
  /** @param {number} x @param {number} z @param {number} h @param {Species} kind
   * @param {boolean} detail @param {boolean} [island] */
  function tree(x,z,h,kind,detail,island=false) {
    const palm=kind==='palm', bamboo=kind==='bamboo';
    // Use the smaller gaps in the camphor stands for understory.
    const shrub=kind==='camphor'&&h<7.4;
    const r=palm ? 1.46 : bamboo ? 1.68 : Math.min(maxRadius,h*(detail ? .336 : .275));
    const margin=shrub ? 2.68 : kind==='lychee' ? 1.8 : .66;
    const setback=island ? 3 : palm ? 7 : 8;
    if(occupied(x,z,r)||!clear(x,z,margin)||nearWater(x,z,setback)
      ||buildingAt(x,z,Math.max(5,r*1.23))) return;
    exclude({x,z,r});
    const seed=(Math.imul(Math.round(x*100),73856093)^Math.imul(Math.round(z*100),19349663))>>>0;
    if(shrub) return emitShrubs(x,z,seed);
    emitTree({x,z,h,kind,detail,seed},paved);
    treeSites.push({x,z,r:palm ? 2.2 : h*(kind==='banyan' ? .72 : .5),color:palm?1:0});
  }

  // Seven high stems just inside the curved steps at the west end of the
  // upper lake. The rail and shore planting follow the same circular arc.
  for(let i=0;i<7;i++) {
    const a=-.22+2.12*i/6;
    tree(-294.1+9*Math.cos(a),123.9+9*Math.sin(a),9.5+rand()*2.6,'palm',true);
  }
  /** @type {[Species,number[][]][]} */
  const accents=[
    ['willow',[[-269,82,10],[-193,67,11],[-126,134,9],[-332,144,10],[-355,187,12],
      [-249,224,10],[-377,290,11],[-465,344,10],[-495,234,10],[-450,329,10],[-282,224,11]]],
    ['flame',[[-337,64,11],[-316,94,11],[-239,69,12],[-116,51,11],[-50,81,11],
      [-109,182,12],[-141,264,11],[-325,220,12],[-393,328,11],[101,30,10],[-101,127,10]]],
    ['banyan',[[-279,69,13],[-364,120,14],[-287,235,14],[-385,174,13],[-110,130,13],
      [-152,58,12],[-68,53,14],[-51,95,12],[-85,157,14],[-121,222,14],[-100,293,14],
      [-42,347,14],[100,266,13],[95,69,14],[137,63,13],[-384,276,13],[-433,334,13],
      [-468,357,14],[-414,305,13],[-261,226,12],[-302,219,14]]],
    ['lychee',[[-342,49,8],[-330,65,8],[-312,80,7],[-361,105,8],[-359,138,8],[-205,35,8],
      [-159,34,8],[-107,27,8],[-45,72,8],[-50,102,8],[-91,171,8],[-119,205,8.6],
      [-119,250,8],[-74,328,8],[-336,241,7],[-282,301,8],[-169,314,8]]],
    ['bamboo',[[-36,128,8],[-57,154,10],[-69,175,9],[-84,193,9],[-94,214,9],[-88,246,10],
      [-80,270,10],[-37,226,8],[-10,196,9],[24,221,9],[29,242,10],[47,296,9],[4,338,10]]],
  ];
  for(const [kind,places] of accents) for(const [x,z,h] of places) tree(x,z,h,kind,true);

  // The broadest crowns face the hill. Stagger the two verges and leave
  // windows towards the water, especially between the library and the lake.
  const {hill:westSlope,north,south,west}=lakeCircuit;
  const rows=[westSlope,north,west,south,488453361,231664133,231530784];
  for(const {id,path,half} of layout.lines) {
    if(!rows.includes(id)) continue;
    const lakeside=id===westSlope||id===north;
    const step=randomSource(id);
    for(const side of [-1,1]) for(let d=10+step()*7;d<path.length-5;d+=10+step()*6) {
      const [x,,z]=offsetVertex(courseFrame(path,d),side*(half+3.1+step()*2.15),0);
      if((id===westSlope&&side>0&&z>59&&z<179)
        ||(id===north&&side<0&&((x> -235&&x< -198)||(x> -154&&x< -62)))) continue;
      const fig=step()<(lakeside ? .41 : .2);
      tree(x,z,9.8+step()*4.4,fig?'banyan':'camphor',lakeside||step()>.72);
    }
  }

  // Tangled island groves with a clear path dividing the two banks.
  for(let i=0;i<185;i++) {
    const x=-474+76*rand(),z=239+80*rand();
    if(!survey.islands.some(r=>inOutline(x,z,r))) continue;
    tree(x,z,7+rand()*7,i%6===0?'willow':i%5===0?'banyan':'camphor',i%4===0,true);
  }
  // A tall evergreen canopy over the crest, with shrubs filling
  // gaps at the edges. Sampling the polygon keeps the meadows distinct.
  for(let i=0;i<1550;i++) {
    const x=-125+276*rand(),z=98+286*rand();
    if(!inOutline(x,z,hill)) continue;
    const h=i<950?9.1+rand()*6.2:5.3+rand()*2;
    const detail=h>8&&paved(x,z,5.8)&&i%4===0;
    tree(x,z,h,detail&&i%12===0?'banyan':'camphor',detail);
  }
  // Small stands on the west slope and the open grass between the lakes.
  for(const [u,v,w,d,count] of [
    [-384,33,24,76,37],[-334,100,41,28,35],[-354,157,22,38,29],[-283,256,68,43,63],
    [-422,175,32,30,26],[-398,323,36,59,54],[-466,382,54,27,27],[-183,350,54,34,24],
    [-132,11,31,22,19],[-13,-22,36,23,22],[116,60,29,52,22],[158,163,24,38,24],
    [-524,292,28,58,63],[-445,192,41,26,35],[-474,357,39,27,29],[-108,136,21,19,17],
  ]) {
    for(let i=0;i<count;i++) {
      const a=TAU*rand(),scale=Math.sqrt(rand()),x=u+scale*w*Math.cos(a),z=v+scale*d*Math.sin(a);
      tree(x,z,6+rand()*7,i%5?'camphor':'banyan',i%7===0);
    }
  }

  // Short runs of ferns and azaleas nestle around roots. Each piece gets
  // its own ground sample and a setback for the full spread of its leaves.
  for(let i=first;i<treeSites.length;i++) {
    const {x:u,z:v}=treeSites[i];
    if(rand()>.41) continue;
    const yaw=TAU*rand(),flowering=rand()<.18;
    for(let j=0;j<3;j++) {
      const a=yaw+j*.51,r=2.1+rand()*1.8,x=u+r*Math.cos(a),z=v+r*Math.sin(a);
      const size=.66+rand()*.57,bed=j===0,margin=size*(bed?2.34:1.04);
      if(!clear(x,z,margin)||nearWater(x,z,8+margin)||buildingAt(x,z,margin+1)
        ||fixtures.some(s=>(x-s.x)**2+(z-s.z)**2<(s.r+margin)**2)) continue;
      const p={x,z,y:elevation(x,z),size,yaw:a+Math.PI*.5};
      if(bed) emitAzaleaBed({...p,flowering},{foliage});
      else emitWoodlandFloor(p,{foliage});
    }
  }
}
