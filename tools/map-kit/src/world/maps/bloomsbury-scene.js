// @ts-check
import { ROAD_Y } from '../../core/math.js';
import { engineering, survey } from '../../data/bloomsbury.js';
import { campusIds } from '../../data/bloomsbury-campus.js';
import { stationBlocks } from '../../data/bloomsbury-stations.js';
import { buildCampus } from './bloomsbury-campus.js';
import { buildStations } from './bloomsbury-stations.js';
import { busFlags, routeNumber } from '../../data/bloomsbury-traffic.js';
import { quadContains, wilkinsIds } from '../../data/bloomsbury-wilkins.js';
import { localModel } from '../assets/index.js';
import { courseFrame, finishSolidModels, foliage, offsetVertex, road, scenery, treeSites, addLampSite, plate, namedSign } from '../geometry.js';
import { buildEngineering } from './bloomsbury-engineering.js';
import { drawBlocks } from './bloomsbury-facades.js';
import { goughBunting } from './bloomsbury-gough.js';
import { buildGround, elevation } from './bloomsbury-terrain.js';
import { buildWilkins } from './bloomsbury-wilkins.js';
import { universityCourts } from './bloomsbury-university.js';
import { gardenDetails } from './bloomsbury-gardens.js';
import { campusStreetDetails, hasCycleEdges } from './bloomsbury-streets.js';

/** @typedef {import('./bloomsbury-layout.js').Layout} Layout */

/** @param {Layout} layout */
function plantTrees(layout){
  const palette=['#739452','#749c5f','#668947','#739056','#96a655'];
  const c=Math.cos(.596),sn=Math.sin(.596);
  for(const [i,[x,z]] of survey.trees.entries()){
    finishSolidModels();
    if(quadContains(x,z)||layout.paved(x,z,.4)||layout.buildingAt(x,z,.8))continue;
    const y=elevation(x,z),s=.84+((i*97)%17)/34, h=5.68*s;
    const central=Math.hypot(x,z)<360;
    scenery.tube([x,y-.12,z],[x,y+h,z],.235*s,.144*s,'#746452',5,false);
    treeSites.push({x,z});
    // Keep the surveyed trunk and its clearance. Mix upright crowns and
    // broad, forked trees in the local axes of the square gardens.
    const u=x*c-z*sn,v=z*c+x*sn;
    const garden=(u>103 && u<177 && v>0 && v<110) ||
      (u>130 && u<170 && v>131 && v<265) || (u>160 && u<345 && v>390 && v<570);
    if(garden && i%4===0){
      foliage.ellipsoid([x,y+h+1.4*s,z],[2.28*s,4.06*s,2.16*s],'#4e7855',7,5,0,i);
      continue;
    }
    // Retain the large crown through the centre. Smaller lateral crowns
    // intersect it, so a single pair of intermediate rings is sufficient.
    const broad=garden && i%4===1;
    foliage.ellipsoid([x,y+h+(broad?1.28:.65)*s,z],
      broad?[3.68*s,2.85*s,3.53*s]:[3.32*s,3.46*s,3.35*s],palette[i%5],central?6:5,4,0,i%6);
    if(!central && !garden)continue;
    for(const side of [-1,1]){
      const spread=side*(broad?2.55:1.89)*s,dx=Math.cos(i)*spread,dz=Math.sin(i)*spread;
      scenery.tube([x,y+h*.49,z],[x+dx,y+h*.92,z+dz],.17*s,.093*s,'#766047',5,false);
      foliage.ellipsoid([x+dx,y+h,z+dz],[2.3*s,2.48*s,2.14*s],palette[(i+side+5)%5],5,3,0,i%3);
    }
  }
}

/** @param {number} x @param {number} z @param {number} dir */
function streetLight(x,z,dir) {
  const y=elevation(x,z), iron='#3a4547';
  // Joined rings: no buried end caps or overlapping cylinder inside the foot.
  scenery.tube([x,y+.84,z],[x,y+5.26,z],.106,.054,iron,5,false);
  scenery.tube([x,y-.04,z],[x,y+.84,z],.165,.106,iron,5,false);
  scenery.tube([x,y+5.21,z],[x,y+5.8,z],.165,.28,'#ffe4a6',6,false);
  for(let i=0;i<6;i++){
    const t=i*Math.PI/3;
    const a=[x+.32*Math.cos(t),y+5.8,z-.32*Math.sin(t)];
    const b=[x+.32*Math.cos(t+Math.PI/3),y+5.8,z-.32*Math.sin(t+Math.PI/3)];
    scenery.triangle(a,b,[x,y+6.05,z],iron,[.6*Math.cos(t+.524),.8,-.6*Math.sin(t+.524)]);
  }
  treeSites.push({x,z,kind:'streetlamp'});
  addLampSite([x,y+5.45,z]);
  if(dir) {
    scenery.box([x+.34*Math.cos(dir),y+3.68,z-.34*Math.sin(dir)],[.67,1.28,.05],'#184461',dir);
    scenery.box([x+.34*Math.cos(dir),y+3.07,z-.34*Math.sin(dir)],[.67,.14,.055],'#d68242',dir);
  }
}

/** @param {Layout} layout */
function streets(layout){
  const tags=new Set();
  const core=new Set(['Gower Street','Torrington Place','Gordon Street','Malet Place','University Street','Gower Place','Byng Place','Chenies Mews']);
  for(const {id,path,kind,half,name} of layout.lines) {
    const near=core.has(name);
    if(kind==='path' && !near)continue;
    /** @param {number} at @param {number} side */
    function atSide(at,side) {
      const [x,,z]=offsetVertex(courseFrame(path,at),side,0);
      return [x,elevation(x,z)+ROAD_Y+.017,z];
    }
    /** @param {number} from @param {number} to @param {number} offset @param {number} w @param {string} color */
    function mark(from,to,offset,w,color) {
      road.quad(atSide(from,offset-w),atSide(from,offset+w),atSide(to,offset+w),atSide(to,offset-w),color);
    }
    if(half>=3.3 && kind!=='path'){
      for(let d=3;d<path.length-3;d+=8)mark(d,d+2.65,0,.069,'#ece9d8');
      if(!hasCycleEdges(id)&&(near||kind==='city'))for(const sign of [-1,1]) {
        for(let d=4;d<path.length-4;d+=5)for(const delta of [.23,.44])
          mark(d,Math.min(d+5,path.length-3),sign*(half-delta),.052,'#efca68');
      }
    }
    if(!near && (kind!=='city'||path.length<36))continue;
    for(let d=9;d<path.length-7;d+=near?25:50){
      const a=courseFrame(path,d),side=(Math.round(d/25)%2?1:-1);
      const [x,,z]=atSide(d,(half+.78)*side);
      if(layout.buildingAt(x,z,.53)||quadContains(x,z)||layout.paved(x,z,.17))continue;
      const yaw=-Math.atan2(a.f[2],a.f[0]);
      streetLight(x,z,near?yaw:0);
      if(!near||tags.has(name))continue;
      tags.add(name);
      const dir=yaw+(side>0?Math.PI:0);
      scenery.box([x,elevation(x,z)+2.72,z],[2.8,.59,.09],'#273d49',dir);
      plate(namedSign(name.toUpperCase(),'LONDON    /    WC1','#fff8dd','#253441'),
        [x+.057*Math.sin(dir),elevation(x,z)+2.72,z+.057*Math.cos(dir)],2.74,.536,dir);
    }
  }
}

// Follow the surveyed footways to Euston Grove. The station forecourt
// changes during construction so these are removable surface treatments.
function campusApproaches() {
  /** @param {number} x @param {number} z @param {number} yaw */
  function surface(x,z,yaw) {
    const c=Math.cos(yaw),s=Math.sin(yaw);
    /** @param {number} u @param {number} v @param {number} lift */
    function point(u,v,lift) {
      const a=x+c*u+s*v, b=z-s*u+c*v;
      return [a,elevation(a,b)+ROAD_Y+lift,b];
    }
    /** @param {number} u @param {number} v @param {number} w @param {number} d @param {string} color */
    return (u,v,w,d,color,lift=.013)=>{
      const a=u-w/2,b=u+w/2,l=v-d/2,r=v+d/2;
      road.quad(point(a,l,lift),point(a,r,lift),point(b,r,lift),point(b,l,lift),color);
    };
  }
  // Signal crossings: Gower Street 9736083294 and 7050696570,
  // paired Euston Road crossings 1573841943 and 2962597585, plus
  // Bernard Street and the two approaches to Russell Square.
  for(const [x,z,yaw,half] of [
    [-138.6,-75.2,-.982,4.97],[-115,-39.9,-.982,4.3],
    [-23.16,-277.36,.48,5],[-30.14,-260.4,.49,5],
    [510.68,124.12,.668,3.28],[489.91,139.39,.595,4.3],[508.65,142.01,-.907,6.51],
  ]){
    const mark=surface(x,z,yaw), dots=Math.floor((half-.27)/.49);
    for(const side of [-1,1]){
      for(let j=-dots;j<=dots;j++)mark(side*1.54,j*.49,.18,.15,'#f5f2dc',.026);
      mark(0,side*(half+.62),3.13,1.09,'#bc8366',.024);
      for(let j=-6;j<=6;j++)mark(j*.23,side*(half+.62),.06,.91,'#d8a686',.03);
    }
  }
  // Concourse apron and two flush drainage strips. Terrain sampling keeps
  // panels on the gentle fall towards Euston Grove.
  const apron=surface(-25.61,-406.5,.579);
  for(let i=-8;i<14;i++)for(let j=0;j<8;j++){
    const u=i*1.81,v=.97+j*1.93;
    apron(u,v,1.775,1.896,(i+j)%2?'#b6aea2':'#bfb8ab',.005);
    if(j===0 || j===7)apron(u,v,1.792,.113,'#6a716f',.014);
  }
  const terrace=surface(-16.6,-371.85,-2.556);
  for(let j=0;j<9;j++)for(let i=-4;i<=4;i++){
    const u=1.42*i, v=.694+j*1.382;
    terrace(u,v,1.414,1.376,(i+j)%2?'#afa99c':'#bbb6a8',.011);
    if(i===-4 || i===4)terrace(u,v,.135,1.37,'#7f8580',.015);
  }
  const walk=[[-26.4,-407.2],[-16.8,-404.2],[-11.3,-378.8],[-.5,-364.1],[1.3,-360.9],
    [5.1,-355.6],[7.1,-353.5],[11.8,-349],[17.8,-343],[19.9,-339.1],[22.9,-333.1],
    [23.2,-329.3],[19.6,-325.7],[-29,-296.6],[-33.6,-293.3],[-37.7,-290.4],[-39.6,-284.8],[-40.4,-278.8]];
  for(let i=1;i<walk.length;i++){
    const [x,z]=walk[i-1], dx=walk[i][0]-x,dz=walk[i][1]-z;
    const length=Math.hypot(dx,dz), n=Math.ceil(length/1.85), step=length/n;
    const tile=surface(x,z,-Math.atan2(dz,dx));
    for(let k=0;k<n;k++) {
      const u=(k+.5)*step;
      tile(u,0,step-.035,2.36,k%2?'#ccbda3':'#d3c6ab',.018+(i%2)*.004);
      for(const side of [-1,1])tile(u,side*1.1,step-.04,.116,'#7c8583',.029+(i%2)*.004);
    }
  }
  // Paired stone channels frame the pedestrian section of Malet Place.
  const lane=surface(72.7,117.8,2.158);
  for(let i=0;i<48;i++)for(const side of [-1,1]){
    lane(i*2,side*2.83,1.97,.31,'#918e86',.012);
    lane(i*2,side*2.58,1.98,.075,'#dbd1bf',.012);
  }
}

function flagStops(){
  const paper='#f5f0df',ink='#223747',red='#c52f35';
  const flag=namedSign('BUS STOP','EUSTON ROAD',red,paper);
  for(const [x,z,angle] of busFlags){
    const y=elevation(x,z),yaw=angle-Math.PI/2;
    const {p,box}=localModel({x,y,z,yaw},{scenery});
    scenery.tube(p(0,-.08,0),p(0,3.86,0),.071,.061,'#404953',8);
    treeSites.push({x,z});
    box([0,3.45,0],[1.03,.96,.10],paper);
    box([0,3.82,0],[1.05,.28,.12],red);
    box([0,1.57,0],[.46,.87,.16],red);
    for(const face of [1,-1]){
      plate(flag,p(0,3.82,.067*face),1.02,.20,yaw+(face===1?0:Math.PI));
      box([0,1.57,.084*face],[.39,.80,.012],paper);
      for(let i=0;i<5;i++)box([0,1.84-i*.13,.097*face],[.32,.03,.012],ink);
      for(const [u,v,w,h] of routeNumber)
        box([u*.19*face,3.32+v*.19,.06*face],[w*.19,h*.19,.02],ink);
    }
  }
}

/** @param {Layout} layout */
export function* buildLondon(layout) {
  buildGround();
  yield* drawBlocks(layout.lots.filter(({block:{id}})=>!wilkinsIds.has(id) && id!==engineering.front &&
    !campusIds.has(id) && !stationBlocks.has(id)),layout.lines);
  yield;
  streets(layout);
  goughBunting();
  campusApproaches();
  campusStreetDetails(layout);
  flagStops();
  plantTrees(layout);
  yield;
  buildWilkins();
  finishSolidModels();
  buildEngineering();
  buildCampus(layout);
  universityCourts();
  gardenDetails();
  finishSolidModels();
  buildStations(layout);
}
