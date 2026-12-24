// @ts-check
import { randomSource } from '../../core/math.js';
import { emitAzaleaBed, emitParkBench, emitWoodlandFloor } from '../assets/index.js';
import { courseFrame, foliage, offsetVertex, scenery, treeSites } from '../geometry.js';
import { citySites } from './yuehai-city.js';
import { elevation, onPlaza } from './yuehai-terrain.js';
import { emitShrubs } from './yuehai-trees.js';

/** @typedef {import('./yuehai-layout.js').Layout} Layout */
/** @typedef {{x:number,z:number,r:number}} Site */
/** @typedef {import('./yuehai-trees.js').Species} Species */

/** Campus green space excluding the established lake district and Lixiang Park.
 * @param {number} x @param {number} z */
export function inCampus(x,z) {
  return x>=-430 && x<=675 && z>=-832 && z<=761 &&
    !(x< -390 && z> -575 && z<330) && !(x>575 && z>=-275 && z<145);
}

/** Space for the crown and for the underlying planting ring is reserved
 * after all station pads, sports fixtures and sight lines are known.
 * @param {Layout} layout @param {Site[]} reserved */
export function emitAvenues(layout,reserved) {
  const rand=randomSource(20260623);
  const {claim,tree}=citySites(layout,reserved);
  const offset=treeSites.length;
  /** @param {number} x @param {number} z */
  function open(x,z) {
    return inCampus(x,z) && !(x<=175 && z>=-55 && z<=420) && !onPlaza(x,z);
  }
  /** @param {number} x @param {number} z @param {Species} kind @param {boolean} [detail] */
  function plant(x,z,kind,detail=true) {
    if(!open(x,z)) return;
    const tall=kind==='palm'||kind==='banyan';
    tree(x,z,(tall?10.6:7.8)+rand()*(tall?4.5:3.7),detail?kind:undefined);
  }
  // Royal palms on the axis north of the gym. Red flame trees mark the
  // hall approaches. Continuous rows stop at gates, driveways and bus stops.
  for(const {path,id,half,kind} of layout.lines) {
    if(kind!=='street'||path.length<24) continue;
    const principal=half>=4;
    const axis=id===222088986 || id===231664133 || id===231086120;
    const step=axis?11.7:principal?14.3:18.5;
    for(const sign of [-1,1]) for(let d=6+rand()*3,i=0;d<path.length-5;d+=step,i++) {
      const frame=courseFrame(path,d);
      const [x,,z]=offsetVertex(frame,sign*(half+(principal?3.7:2.74)),0);
      if(!open(x,z)||layout.junctionAt(x,z,path,2.1)) continue;
      const species=axis?'palm':i%6===0?'flame':i%3===1?'banyan':'camphor';
      plant(x,z,species,axis||i%3===0||rand()<.34);
      if(i%6===1 && !axis) {
        const [u,,v]=offsetVertex(courseFrame(path,d+6.2),sign*(half+2.88),0);
        if(open(u,v)&&claim(u,v,1.33,1.86))
          emitParkBench({x:u,z:v,yaw:Math.atan2(-sign*frame.side[0],-sign*frame.side[2])},{scenery,groundAt:elevation});
      }
    }
  }
  // Clustered orchard, groves on the ridge, sports perimeter and the two
  // sides of the southern courtyards. Keep lower density beside the library.
  /** @type {[number,number,number,number,number,Species][]} */
  const groves=[
    [-121,-617,123,96,208,'lychee'],[-296,-411,79,165,169,'banyan'],[-318,-635,65,103,92,'camphor'],
    [-70,-352,124,66,124,'lychee'],[102,-505,112,138,174,'camphor'],[57,-710,110,39,65,'flame'],
    [275,-596,122,136,145,'banyan'],[506,-676,127,67,112,'camphor'],[495,-439,137,135,190,'camphor'],
    [392,-182,133,157,133,'banyan'],[199,-115,133,155,132,'camphor'],[-167,-161,140,90,108,'flame'],
    [-303,-117,70,106,67,'camphor'],[-4,-104,105,67,56,'banyan'],[319,40,125,112,126,'camphor'],
    [-133,460,244,41,118,'flame'],[121,551,92,170,142,'palm'],[259,532,107,169,153,'camphor'],
    [477,391,122,190,217,'banyan'],[421,207,158,51,93,'flame'],[454,674,137,79,110,'camphor'],
  ];
  for(const [x,z,a,b,n,species] of groves) for(let i=0;i<n;i++) {
    const t=i*2.39996+.29*rand(),r=Math.sqrt((i+rand())/n);
    plant(x+a*r*Math.cos(t),z+b*r*Math.sin(t),i%5===4?'camphor':species,
      species==='lychee'?i%3===0:rand()<.21);
  }
  // Low foliage hugs the edges of tree groups, leaving the lawn open.
  for(const {x,z} of treeSites.slice(offset)) {
    if(rand()>.47) continue;
    const yaw=rand()*Math.PI*2;
    const u=x+3*Math.cos(yaw),v=z+3*Math.sin(yaw),y=elevation(u,v);
    if(!open(u,v)||layout.paved(u,v,3.5)||layout.waterHazardAt(u,v)||layout.buildingAt(u,v,2)) continue;
    if(reserved.some(s=>s.r>5 && (s.x-u)**2+(s.z-v)**2<(s.r+1.4)**2)) continue;
    if(rand()<.19) emitShrubs(u,v,Math.floor(rand()*65535));
    else if(rand()<.62) emitAzaleaBed({x:u,z:v,y,size:.73+rand()*.26,yaw,flowering:rand()<.52},{foliage});
    else emitWoodlandFloor({x:u,z:v,y,size:1.22,yaw},{foliage});
  }
}
