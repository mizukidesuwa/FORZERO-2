// @ts-check
import { Shape } from '../../core/shape.js';
import { commuteRules } from '../../data/commute.js';
import { londonEncounters,londonLines,routeNumber } from '../../data/bloomsbury-traffic.js';
import { buildDistrict } from '../campus-events.js';
import { commuterModels } from '../commute.js';
import { londonTraffic } from '../../data/traffic.js';
import { emitCampusCommuter, emitCityTrafficVehicle, emitLondonTrafficVehicle } from '../assets/traffic-vehicles.js';
import { cityVehicles, pointDistance, travelTable } from '../geometry.js';
import { timetable } from '../traffic-timetable.js';

/** @param {import('../../data/bloomsbury-traffic.js').LondonLine} line
 * @param {boolean} detail @param {number} [phase] */
function vehicle({kind,route,paint},detail,phase=1) {
  const model=new Shape();
  if(kind==='car'){
    emitCityTrafficVehicle({detail,paint:paint??commuteRules.shapes.car.paint},{shape:model});
    if(detail){
      model.box([-1.903,.493,0],[.034,.121,.511],'#efc559');
      model.box([1.903,.493,0],[.034,.121,.511],'#f1f2e5');
      for(const side of [-1,1])model.box([-.154,1.032,side*.742],[.095,.35,.023],'#253948');
    }
    return model;
  }
  if(kind==='bike'){
    const color=paint??commuteRules.shapes.bike.paint;
    emitCampusCommuter({kind,paint:color,detail,phase},{shape:model});
    // Preserve the same delivery bag silhouette in both pedal phases and LOD.
    model.box([-.336,1.292,0],[.34,.427,.412],color);
    if(detail){
      model.box([-.342,1.46,0],[.363,.061,.437],'#26333a');
      model.box([-.345,1.24,0],[.353,.064,.426],'#f4eab6');
    }
    return model;
  }
  emitLondonTrafficVehicle({kind,detail},{scenery:model});
  if(detail && kind==='bus'){
    // Front glazing, access doors on the kerb side, lights and wheel hubs.
    const rubber='#242b34',glass='#384e60';
    model.box([4.58,1.54,0],[.068,1.11,2.19],glass);
    model.box([4.58,3.06,0],[.068,.87,2.16],glass);
    model.box([4.625,1.54,.23],[.028,1.12,.046],rubber);
    model.box([4.66,.32,0],[.03,.14,2.28],rubber);
    for(const side of [-1,1]){
      model.box([4.66,.68,side*.88],[.046,.23,.48],rubber);
      model.box([4.69,.68,side*.85],[.035,.15,.30],'#fff0c1');
      model.box([4.69,.68,side*1.06],[.035,.15,.09],'#f89d47');
      model.box([-4.657,.71,side*1.02],[.03,.30,.14],'#f74d42');
      model.box([side*4.672,.52,0],[.04,.135,.53],side>0?'#f7f2db':'#f7c853');
      for(const x of [-2.976,2.976]){
        model.tube([x,.325,side*1.15],[x,.325,side*1.23],.33,.33,rubber,12);
        model.tube([x,.325,side*1.23],[x,.325,side*1.25],.19,.19,'#879398',10);
      }
    }
    for(const x of [3.87,-.76]){
      model.box([x,1.24,-1.206],[1.16,2,.044],rubber);
      for(const half of [-1,1])model.box([x+.28*half,1.27,-1.236],[.48,1.79,.035],glass);
    }
  }
  if(detail && route===390){
    // Amber route digits on the front display.
    model.box([4.687,2.37,0],[.045,.47,1.44],'#202633');
    for(const [u,v,w,h] of routeNumber)
      model.box([4.716,2.37+v*.17,-u*.18],[.016,h*.17,w*.18],'#ffd571');
  }
  return model;
}

/** Each stop contributes its own braking and dwell delay. The shared
 * scheduler still owns phases, density, spawn protection and direction.
 * @param {ReturnType<typeof travelTable>} path @param {number} speed @param {number[][]} stops */
function service(path,speed,stops) {
  const base=timetable(path,speed);
  if(!stops.length)return base;
  const adjusted=base.times.map(p=>({...p}));
  const stations=new Set();
  for(const stop of stops) {
    const table=timetable(path,speed,pointDistance(path,stop)/path.length);
    let index=0;
    for(let i=1;i<table.times.length;i++){
      const step=table.times[i];
      if(step.distance===table.times[i-1].distance) {
        stations.add(index);
      } else {
        index++;
        adjusted[index].time+=step.time-base.times[index].time;
      }
    }
  }
  const times=adjusted.flatMap(({time,distance},i)=>stations.has(i)?
    [{time,distance},{time:time+commuteRules.stopSeconds,distance}]:[{time,distance}]);
  const duration=times[times.length-1].time;
  return {times,duration,period:duration+base.period-base.duration};
}

/** @param {{edges:Map<string,import('../road-network.js').NetworkEdge[]>}} network */
export function buildLondonTraffic({edges}) {
  const distant=new Shape();
  emitCampusCommuter({kind:'bike',paint:commuteRules.shapes.shared.paint,detail:false},{shape:distant});
  // Use a closed car for local pickups instead of an open campus shuttle.
  const district=buildDistrict('bloomsbury',{edges,elevated:edge=>edge.workshopOnly,deckAt:()=>null},
    (kind,bike)=>commuterModels(kind==='shuttle'?'car':kind,bike),distant,londonEncounters);
  for(const line of londonLines){
    const {kind,route,street,counts,points,speed,lane,stops}=line;
    const path=travelTable(points.map(([x,z])=>[x,0,z]),lane+1.5);
    const {halfL,halfW,height}=kind==='bike'||kind==='car'?commuteRules.shapes[kind]:londonTraffic.dimensions[kind];
    cityVehicles.push({kind,route,street,path,speed,counts,lane:-lane,district:line===londonLines[0]?district:null,
      timetable:service(path,speed,stops),model:vehicle(line,true),lodModel:vehicle(line,false),
      pedalModel:kind==='bike'?vehicle(line,true,-1):undefined,
      halfL,halfW,height,terminalFade:londonTraffic.terminalFade,
      reentryDistance:commuteRules.reentry,collisionOpacity:londonTraffic.collisionOpacity});
  }
}
