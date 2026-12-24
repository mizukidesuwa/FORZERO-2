// Development-only fixtures. Each factory supplies the two real emitter arguments.
// A private mesh collects every visual layer. Labels are measured, never drawn into a DOM.
import * as assets from '../../src/world/assets/index.js';
import * as styles from '../../src/data/map-assets.js';
import { whut } from '../../src/data/whut.js';
import { arcadePose } from '../../src/data/whut-arcade.js';
import { underpass } from '../../src/world/maps/campuses/underpass.js';
import { shunde2Road } from '../../src/data/shunde2-road.js';
import { Shape } from '../../src/core/shape.js';
import { campusFootprint, facadeOf } from '../../src/world/geometry.js';
import { structureIssues } from '../../src/ui/asset-structure.js';
import { inspectGeometry } from '../../src/ui/asset-inspection.js';

const origin={x:0,z:0}, point=(u,y,v=0)=>[u,y,v];
const pose={...origin,y:0,yaw:0}, plant={...pose,size:1}, center=[0,0];
const span={from:[-4,0],to:[4,0]};
const stone='#c1b49a', crown='#667d4e', paint='#a96850';
const block={...origin,width:12,depth:8,height:9,base:0,color:stone};
const lot={...origin,w:12,depth:8,yaw:0};
const faceAt=side=>facadeOf(lot,side);
const terrain={treeSites:[],range:(min,max)=>(min+max)/2};
const outline=[[-18,-12],[18,-12],[18,12],[-18,12]];

// Preserve the dimensions and orientation of the campus lot, centred in the preview.
const whutSite=name=>[{...whut.lots.find(site=>site.name===name),...origin},{inscription:()=>{},lamp:()=>{}}];
export const recipes={
  emitEastTeachingFour:()=>whutSite('东院教四楼'),
  emitBoxueHall:()=>whutSite('博学主楼'),
  emitNanhuLibrary:()=>whutSite('南湖图书馆'),
  emitJianhuHall:()=>whutSite('鉴湖主楼'),
  emitPegasusSquare:()=>whutSite('飞马广场'),
  emitBaigangMall:()=>whutSite('维佳佰港城'),
  emitCampusStation:()=>whutSite('智园站'),
  emitMafangshanGate:()=>whutSite('卓越门'),
  emitSpeedBump:()=>[{...origin,y:0,dx:1,dz:0,tiles:8}],
  emitCampusStreetLife:()=>[{mode:'rack',index:0}],
  emitUnderpass:()=>[underpass(whut.nodes.mouth,whut.nodes.exit,4.3),{lamp:()=>{}}],
  emitDilaCorner:()=>[{sign:[[2.015,0,.8]]}],
  emitDilaLights:()=>[{t:3,pose:arcadePose(3,false)}],
  emitAzaleaBed:()=>[{...plant,flowering:true}],
  emitSedgeBank:()=>[plant],
  emitWoodlandFloor:()=>[plant],
  emitDeciduous:()=>[{...origin,size:1},{...terrain,treeSites:[]}],
  emitPalm:()=>[{...origin,size:1},{...terrain,treeSites:[]}],
  emitLowTree:()=>[{...origin,size:1,crown}],
  emitGatePalm:()=>[{point,u:0,v:0,height:6}],
  emitRailFence:()=>[span],
  emitStoneRail:()=>[{...span,height:1.1,rail:stone}],
  emitIronGateRail:()=>[span],
  emitLowHedgeBorder:()=>[{...origin,length:8}],
  emitPlantedMedian:()=>[styles.szuWestMedian],
  emitSlopedCourtRail:()=>[{point,z:0}],
  emitLondonLantern:()=>[origin],
  emitMergeHatching:()=>[shunde2Road.mergeApron,{point:(d,lateral)=>[d,0,lateral]}],
  emitCourtyardBench:()=>[{x:0,z:0,yaw:Math.PI/4}],
  emitPlanter:()=>[{...origin,width:4,depth:3,planter:stone,paving:'#ccc2ae'}],
  emitTrailPost:()=>[pose],
  emitParkDirectionSign:()=>[{...pose,title:'湖岸',subtitle:'Lake'},{namedSign:()=>null,plate:()=>{}}],
  emitLondonTrafficVehicle:()=>[{kind:'cab'}],
  emitCityTrafficVehicle:()=>[{paint}],
  emitTrafficChevron:()=>[{lateral:false}],
  emitCampusSignal:()=>[{kind:'cone'}],
  emitTransitBay:()=>[{...pose,mode:'stop',index:0,accent:'#147a78',collides:true}],
  emitCampusCommuter:()=>[{kind:'shared',paint}],
  emitParkShuttleVehicle:()=>[{paint}],
  emitLeapingCarp:()=>[{x:0,y:0,z:0,yaw:0,size:1}],
  emitRockCascade:()=>[{sections:[{x:0,y:1.2,z:0,half:1.3},{x:.15,y:.65,z:1.8,half:1.12},{x:.3,y:0,z:3.2,half:1.6}]}],
  emitWaterBasin:()=>[{...styles.shundeLakeStyle,bank:[...outline,outline[0]]},{opening:()=>0}],
  emitPagoda:()=>[{...origin,base:0,floors:5},{palette:assets.pagodaPalettes.taiping}],
  emitPagodaBase:()=>[{...origin,base:0}],
  emitParkBackdropBuilding:()=>[block],
  emitParkBackdropHill:()=>[{...origin,rx:36,rz:25,height:17,color:crown}],
  emitParkBackdropHouse:()=>[block],
  emitParkGate:()=>[{...origin,base:0},{campusFixtures:[]}],
  emitUclGardenDetails:()=>[{center,outline,...styles.uclGardenDetailStyles['Gordon Square']}],
  emitUclUrbanInfill:()=>[{...lot,height:10,style:styles.uclUrbanInfillStyles.brick}],
  emitUclStreetWall:()=>[{...block,style:styles.uclStreetWallStyles.georgian}],
  emitUclArrivalCourtDetails:()=>[{center,style:styles.uclArrivalCourtStyle}],
  emitUclQuadSeating:()=>[styles.uclCourts.quad],
  emitUclJapaneseGarden:()=>[styles.uclCourts.garden],
  emitSzuFrontageDetails:()=>[{...block,style:styles.szuFrontageDetailStyles.tower}],
  emitShundeGateDetails:()=>[{center,style:styles.shundeGateDetailStyle}],
  emitCourtyardDeck:()=>[{...pose,span:22,level:5.6,phase:.7}],
  emitReflectingPool:()=>[{...pose,w:15,depth:10,jets:16}],
  emitAcademicWing:()=>[{...lot,floors:4,wall:paint,trim:stone,shade:.65}],
  emitTeachingWing:()=>[{...lot,floors:3,palette:[stone,'#dbc6a1','#527171','#826350']},{faceAt}],
  emitShadedCourse:()=>[{face:faceAt(0),base:2,top:9,bays:4,floors:2,family:styles.frontageMaterial.stone,color:stone,trim:paint}],
  emitLakeGarden:()=>[{angle:0,index:2,bank:(a,d)=>[(10-d)*Math.cos(a),0,(10-d)*Math.sin(a)]}],
  emitBridgePlanters:()=>[assets.createCycleFootbridge({...origin,yaw:0,span:16})],
  emitFanlight:()=>[{...pose,width:2,height:1,stone}],
  emitCanalBridge:()=>[{rail:shunde2Road.bridgeRail,supports:shunde2Road.bridgeSupports},
    {frameAt:d=>({p:[0,0,d],side:[1,0,0]}),heightAt:()=>6}],
  emitCampusEntrance:()=>[{name:'正门',form:'west',yaw:0,point,accent:paint},{solid:()=>{},plaque:()=>{}}],
};

export function internalInputs(symbol) {
  const mesh=new Shape(), solids=[];
  const [spec,dependencies={}]=recipes[symbol]();
  const sinks={road:mesh,scenery:mesh,masonry:mesh,foliage:mesh,urban:mesh,pavement:mesh,water:mesh,shape:mesh,
    footprint:(x,z,w,d,yaw,top)=>solids.push(campusFootprint(x,z,w,d,yaw,top)),...dependencies};
  if(symbol==='emitUclArrivalCourtDetails') {
    sinks.footprint=({x,z,width,depth,yaw,height})=>solids.push(campusFootprint(x,z,width,depth,yaw,height));
  }
  return {spec,sinks,mesh,solids};
}

export function internalSample(symbol) {
  const {spec,sinks,mesh,solids}=internalInputs(symbol);
  assets[symbol](spec,sinks);
  for(const f of sinks.campusFixtures??[]) solids.push(campusFootprint(f.x,f.z,f.w,f.depth,0,f.height));
  const report=inspectGeometry(symbol,spec,mesh,solids);
  if(symbol==='emitCourtyardBench') report.issues.push(...structureIssues({id:symbol,...spec},mesh,solids,()=>0));
  return {mesh,solids,report};
}

/** Executable from the repository root, with only production modules imported. */
export function helperExample(symbol) {
  if(['ellipseSections','loftRings','appendModel','faceNormal'].includes(symbol)) return [
    "import {Shape} from './src/core/shape.js';",
    "import {ellipseSections,loftRings,appendModel,faceNormal} from './src/world/assets/index.js';",
    "const part=new Shape(), scene=new Shape();",
    "const rings=ellipseSections([[0,0,.2,.1],[1,.4,.4,.3],[2,.5,.1,.1]],8);",
    "loftRings(part,rings,side=>side<2?'#ab8146':'#477866');",
    "appendModel(scene,part,{x:4,y:1,z:7,yaw:Math.PI/4,scale:1.5});",
    "console.log(scene.indices.length/3,faceNormal(rings[0][0],rings[1][1],rings[1][0]));",
  ].join('\n');
  if(['localFrame','localModel'].includes(symbol)) return [
    "import {Shape} from './src/core/shape.js';",
    "import {localModel,localFrame} from './src/world/assets/index.js';",
    "const site={x:5,y:2,z:8,yaw:Math.PI/4,collides:true};",
    "const scenery=new Shape(), pads=[];",
    "const {box,solid}=localModel(site,{scenery,footprint:(...args)=>pads.push(args)});",
    "for(const u of [-2,2]) { box([u,1,0],[.4,2,.4],'#876952'); solid(u,0,.4,.4,2); }",
    "console.log(localFrame(site).direction(0,0,1),scenery.indices.length/3,pads);",
  ].join('\n');
}
