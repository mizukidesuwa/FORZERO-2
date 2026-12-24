// @ts-check
import { survey } from './yuehai.js';

// © OpenStreetMap contributors, ODbL 1.0. Way ids use the same extract
// and axis convention as yuehai-survey.json. Markings fit the game widths.
export const twoWayRoads=new Set([
  25447637,27164851,69347868,96327298,208128048,220653222,220880935,231408849,231408851,
  231408863,246621647,246970851,533466795,533466796,533466797,533466798,533466804,533894251,
  586589637,640221834,679999363,707365794,737149490,863485649,984908596,995989153,1051817801,
  1051817802,1100775501,1100775516,1100775517,1126957178,1185869858,1185869860,1185912014,
  1188007708,1463427745,1463622152,1463632268,1463853524,
]);
export const expressLinks=new Set([413035251,1049950453,1049950454,1051817810,1463427726,1578094747]);
export const arterialCrosswalks=new Set([69347634,96326140,328900405,583068251,679999362,
  1126957180,1185869857,1315328751,1463622133,1466141381,1466225963]);
export const parkLoop=232097044;
export const pearl={x:-740,z:-790,r:6.4};
export const lakeside={x:-519,z:-577};
export const parking=[
  {x:-836,z:-464,slots:7},{x:918,z:217,slots:9},{x:153,z:854,slots:8},
];
export const courts=[
  {x:-774.95,z:-292.15,tennis:false},{x:-754.4,z:-292.15,tennis:false},
  {x:-662.85,z:-215.6,tennis:true},{x:-643.2,z:-215.7,tennis:true},{x:-623.1,z:-215.8,tennis:true},
];

/** The dimensions follow the lobby wall and finish at the public walk.
 * @param {number} x @param {number} z @param {number} yaw @param {number} half @param {number} reach */
function apron(x,z,yaw,half,reach) {
  return {x,z,yaw,half,reach,cos:Math.cos(yaw),sin:Math.sin(yaw)};
}
/** @param {number} id @param {number} i @param {number} half @param {number} reach */
function entrance(id,i,half,reach) {
  const ring=survey.blocks.find(b=>b.id===id)?.walls[0];
  if(!ring) throw Error('Missing city entrance '+id);
  const [a,b]=ring[i],[c,d]=ring[(i+1)%ring.length];
  const width=id===533679787?21:id===557836184?17:15;
  return {id,i,width,...apron((a+c)/2,(b+d)/2,Math.atan2(d-b,a-c),half,reach)};
}
export const lobbies=[
  entrance(533679787,0,13,8.6),entrance(557836184,0,13,39.6),entrance(533466839,11,11,16.2),
  entrance(533466823,2,11,14.5),entrance(533466824,1,11,18),
];
export const promenades=[
  apron(187,876.9,-.017,109,6.3),apron(222,864.1,Math.PI-.017,66,4.7),
  apron(433,881.1,-.017,107,6.3),apron(427,867.9,Math.PI-.017,101,4.7),
  apron(-567.65,-558.47,1.92,1.55,51.4),
];
const paving=[...lobbies,...promenades];

/** Public geometry and ground-level collision use the same metric dimensions.
 * @typedef {{x:number,z:number,w:number,depth:number,yaw:number,height:number}} Fixture */
/** @type {Fixture[]} */
export const cityObstacles=[];
for(const {x,z,cos,sin,yaw,width} of lobbies) for(const side of [-1,1]) {
  const u=side*(width*.49-.64);
  cityObstacles.push({x:x+cos*u+sin*2.94,z:z-sin*u+cos*2.94,w:.42,depth:.42,yaw,height:4.43});
}
// Columns sit between carriageways, staggered clear of Shennan Boulevard
// and the two ramps. Each arm bears on the underside of its own deck.
export const viaductPiers=[[-412.4,-965],[-412.28,-930],[-412.02,-895],
  [-411.67,-860],[-411.31,-825],[-410.93,-795]];
for(const [x,z] of viaductPiers) cityObstacles.push({x,z,w:.89,depth:1.18,yaw:0,height:5});
/** @type {Fixture[]} */
export const parkedCars=[];
for(const {x,z,slots} of parking) for(let i=0;i<slots;i++) {
  if(i%4===1) continue;
  const car={x:x+(i-(slots-1)*.5)*2.8,z:z-1.6,w:1.85,depth:4.34,yaw:i%2?Math.PI:0,height:1.52};
  parkedCars.push(car);
  cityObstacles.push(car);
}
// A fan of rectangles follows the circular fountain rim. The paths leading
// to the north gate and around the lawn all stay outside the basin.
for(let i=0;i<8;i++) cityObstacles.push({x:pearl.x,z:pearl.z,w:pearl.r*1.97,depth:2.48,
  height:9.9,yaw:i*Math.PI/8});
for(let i=0;i<6;i++) cityObstacles.push({x:lakeside.x+3.18*Math.cos(i*Math.PI/3),
  z:lakeside.z+3.18*Math.sin(i*Math.PI/3),w:.56,depth:.56,yaw:0,height:3.64});
for(const {x,z,tennis} of courts) {
  if(tennis) cityObstacles.push({x,z,w:12.54,depth:.14,yaw:0,height:1.12});
  else for(const side of [-1,1]) cityObstacles.push({x,z:z+13.6*side,w:.22,depth:.22,yaw:0,height:3.62});
}

/** @param {number} x @param {number} z */
export function onCityPaving(x,z) {
  if(((x>770&&x<940&&z>-470&&z<570)||(x< -495&&z< -510)||(x>60&&z>770&&z<900))&&paving.some(p=>{
    const a=x-p.x,b=z-p.z;
    if(Math.abs(a)>115||Math.abs(b)>46) return false;
    const d=a*p.sin+b*p.cos;
    return d>=0&&d<=p.reach&&Math.abs(a*p.cos-b*p.sin)<p.half;
  })) return true;
  if(x< -450 && z< -190 && z> -500 &&
    courts.some(c=>Math.abs(c.x-x)<(c.tennis?8.6:9.2) && Math.abs(c.z-z)<(c.tennis?15:14.6))) return true;
  return parking.some(p=>Math.abs(p.x-x)<p.slots*1.4+.55 && Math.abs(p.z-z)<4.2);
}
