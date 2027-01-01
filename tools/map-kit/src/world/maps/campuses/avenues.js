import { whutGrounds,whutSkyline,openAxis } from './whut-grounds.js';
import { campusApproaches } from './campus-approaches.js';
import { TAU, ROAD_Y, range } from '../../../core/math.js';
import { campusEdges, campusGeometry as style } from '../../../data/campus-survey.js';
import { emitPlanter,emitAzaleaBed,emitFloweringTree,emitLowHedgeBorder,transitFootprints, emitCampusArcade, emitCycleShelter, emitMountainTree, emitStreetTreeBed, emitParkBench, emitStreetLamp } from '../../assets/index.js';
import {
  finishSolidModels, addLampSite, campusFootprint, closeToBlock, courseFrame, deciduous, foliage, indexFootprint, offsetVertex,
  palm, pavement, scenery, transitSites, streetCell, treeSites,
} from '../../geometry.js';

function court(pave,{x,z,rx,rz,form}) {
  const fill=(points,tone)=>pave(pavement,points,ROAD_Y-.006,tone);
  if(form==='ring') {
    const point=(angle,r)=>[x+Math.cos(angle)*rx*r,z+Math.sin(angle)*rz*r];
    for(let i=0;i<48;i++) {
      const a=i*TAU/48,b=(i+1)*TAU/48;
      for(const [u,v,tone] of [[0,.32,'#c2b698'],[.32,.38,'#ece2c9'],[.38,.82,'#caa97d'],[.82,.86,'#ece2c9'],[.86,1,'#b79d7b']]) {
        const color=i%6===0?style.pathTrim:tone;
        fill(u?[point(a,u),point(b,u),point(b,v),point(a,v)]:[[x,z],point(b,v),point(a,v)],color);
      }
    }
  } else {
    const edge=(a,b,paint)=>fill([[a,z-rz],[b,z-rz],[b,z+rz],[a,z+rz]],paint);
    const count=Math.ceil(rx/5);
    for(let i=0;i<count;i++) {
      const l=x-rx+2*rx*i/count,r=x-rx+2*rx*(i+1)/count;
      edge(l,r-.47,i%2?'#cbbda5':'#c4bba6');
      edge(r-.47,r,style.pathTrim);
    }
  }
}

export function squares(layout,pave) {
  // The hall walk is tiled around a tree island by diningCourt.
  for (const item of layout.survey.courts) if(item.form!=='hallWalk') court(pave,item);
  const {survey}=layout;
  if(!survey.nodes.boW)return;
  for(const [u,v,w,d,angle] of campusEdges.whut.walks){
    const [x,z]=survey.point(u,v),c=Math.cos(angle)*survey.scale,s=Math.sin(angle)*survey.scale;
    const point=(a,b)=>[x+c*a+s*b,z-s*a+c*b];
    const draw=(a,b,color)=>pave(pavement,[point(-w/2,a),point(w/2,a),point(w/2,b),point(-w/2,b)],ROAD_Y-.006,color);
    draw(-d/2,-d/2+.21,style.pathTrim);
    draw(-d/2+.21,d/2-.21,'#b4b0a0');
    draw(d/2-.21,d/2,style.pathTrim);
  }
}

function seats({survey},put) {
  for(const {x,z,rx,rz,form,seating=true} of survey.courts) {
    if(form!=='ring'||!seating) continue;
    for(let i=0;i<16;i++) {
      const t=TAU*(i+.5)/16;
      const u=x+Math.cos(t)*rx*.94, v=z+Math.sin(t)*rz*.94;
      if(!put.clear(u,v,2)) continue;
      emitParkBench({x:u,z:v,yaw:-t-Math.PI/2},{scenery});
    }
  }
}

export function plantAvenues(layout,solids,layoutBounds,lintels) {
  const {survey,wet,paved,deckAt}=layout;
  const south=Boolean(survey.nodes.cs);
  const index=new Map();
  function indexSolid(f) { indexFootprint(index,f,f,4); }
  for(const f of solids) indexSolid(f);
  function put(x,z,w,d,yaw,top,low) {
    const entry=campusFootprint(x,z,w,d,yaw,top);
    if(low!==undefined) entry.low=low;
    solids.push(entry);
    indexSolid(entry);
  }
  const clear=(x,z,d)=>!wet(x,z) && !layout.gravel(x,z,d) && !paved(x,z,d) && deckAt(x,z)===null &&
    !index.get(streetCell(x,z))?.some(f=>closeToBlock(x,z,f,d));
  const wuhan=Boolean(survey.nodes.boW);
  if (!south && !wuhan) {
    for(const s of [-1,1]) for(const i of [-1,0,1]) {
      const [x,z]=survey.point(768+i*12/survey.scale,916+s*28);
      emitCampusArcade({x,z,collides:true},{scenery,footprint:put});
    }
  }
  for(const lot of survey.lots) if(survey.cycleParking.has(lot.name)) {
    const x=lot.x+lot.w*.2,z=lot.z+lot.depth/2+4;
    emitCycleShelter({x,z,yaw:lot.yaw,collides:true},{scenery,footprint:put});
  }
  seats(layout,{clear});
  if(wuhan) {
    whutSkyline(layout,layoutBounds,put);
    for(const [u,v] of campusEdges.whut.lights) {
      const [x,z]=survey.point(u,v);
      if(!clear(x,z,1))continue;
      emitStreetLamp({x,z,direction:[0,0,v>378?-1:1]},{scenery,lamp:addLampSite});
      put(x,z,.21,.21,0,3.55);
    }
    // Leave a clear sightline between Boxue and the library. Recessed
    // planters flank each court, outside its crossing streets.
    for(const {x,z,rx,rz,form} of survey.courts) {
      if(form==='ring')continue;
      const mallCourt=Math.hypot(x+1265,z-1135)<120;
      for(const s of [-1,1])for(let i=-1;i<=1;i++) {
        const u=x+s*(rx-6),v=z+i*rz*.66;
        if(!clear(u,v,4.4))continue;
        emitPlanter({x:u,z:v,width:6.8,depth:3.7,paving:'#70634b',planter:'#e3d7c1'},{pavement,scenery});
        emitAzaleaBed({x:u,y:.26,z:v,size:1.4,yaw:0,flowering:true},{foliage});
        if(i!==0)emitFloweringTree({x:u,y:.12,z:v,size:1.4,yaw:s*i,cherry:true},{scenery,foliage});
        else emitParkBench({x:u-s*3.95,z:v,yaw:-s*Math.PI/2},{scenery});
        if(mallCourt) {
          put(u,v,6.8,3.7,0,1.1);
          if(i!==0)treeSites.push({x:u,z:v,r:2.8,color:2});
          else put(u-s*3.95,v,.8,2.1,0,.95);
        } else indexSolid(campusFootprint(u,v,7,4));
      }
    }
  }
  // Preserve the long southern view of the belfry and the staircase axes.
  function openView(x,z) {
    if(wuhan) return layout.plaza(x,z)||openAxis(survey,x,z);
    const u=x/survey.scale+survey.u0, v=z/survey.scale+survey.v0;
    if(south) return (u>698 && u<716 && v>537 && v<583) || (Math.abs(u-753)<11 && v>569 && v<623) || (u>632 && u<679 && v>424 && v<449);
    return (v>1442 && v<1480 && Math.abs(u-464)<9) || layout.plaza(x,z) || (v>949 && v<1040 && Math.abs(u-(576+(v-907)*.235))<15) ||
      (Math.abs(v-914)<14 && u>614 && u<812);
  }
  // GS2/GS4 and ZS1/ZS6 identify the street edges. Individual bays and
  // skyline masses are illustrative, kept outside paved and protected areas.
  const site=wuhan?campusEdges.whut:south?campusEdges.gdut:campusEdges.zzu;
  for(const line of layout.lines) {
    const city=line.kind==='city';
    if(!city && !site.streets.includes(line.name)) continue;
    const {path}=line;
    for(const side of [-1,1]) {
      for(const [setback,pitch] of [[campusEdges.setback,campusEdges.bayPitch],
        [campusEdges.frontage,campusEdges.blockPitch],[campusEdges.skyline,campusEdges.skylinePitch]]) {
        if(setback>campusEdges.setback && !city) continue;
        for(let i=0;i<Math.floor(path.length/pitch);i++) {
          const frame=courseFrame(path,(i+(side>0?.35:.68))*pitch);
          const [x,,z]=offsetVertex(frame,side*(path.width+setback),0);
          const yaw=-Math.atan2(frame.f[2],frame.f[0])+(side<0?Math.PI:0);
          const skyline=setback===campusEdges.skyline;
          if(setback>campusEdges.setback) {
            // City faces sit on the outward side of the campus perimeter.
            const outward=south?(Math.abs(x)>860||z< -700||z>520):(x>540||z< -1090||z>1050);
            if(!outward || (x*frame.side[0]+z*frame.side[2])*side<0) continue;
          }
          const index=i+(side>0?0:2);
          const mode=skyline?'skyline':setback===campusEdges.frontage?'shops':
            ['stop','fence','parking','fence','parking'][index%5];
          const radius=skyline?18:mode==='shops'?13:mode==='stop'?4.4:6.25;
          if(!clear(x,z,radius)||openView(x,z)||layout.plaza(x,z)||layout.elevation(x,z)>.02) continue;
          if(skyline && x>=layoutBounds.minX-16 && x<=layoutBounds.maxX+16 &&
            z>=layoutBounds.minZ-16 && z<=layoutBounds.maxZ+16) continue;
          transitSites.push({x,z,yaw,accent:site.accent,mode,index});
          if(!skyline) {
            const [w,d,h]=transitFootprints[mode];
            put(x,z,w,d,yaw,h);
          }
          if(skyline) indexSolid(campusFootprint(x,z,28,19,yaw));
        }
      }
    }
  }
  for(const line of layout.lines) {
    if(line.garden||line.kind==='deck'||line.kind==='bridge'||line.kind==='tunnel') continue;
    const {path}=line;
    const featured=wuhan ? campusEdges.whut.boulevards.includes(line.name) : south ? ['知行大道','工学一号馆前场','工学馆东路','环校南路','挑战路'].includes(line.name)
      : ['天健大道','厚德大道','湖滨路','培英路','毓秀路','核心教学区'].includes(line.name);
    const pruned=south ? ['知行大道','西区北门路'].includes(line.name)
      : survey.nodes.towerE && ['天健大道','泊月路','湖滨路','培英路'].includes(line.name);
    const pitch=wuhan?(featured||path.rows[0].p[2]<-360?site.planePitch:style.treePitch):style.treePitch*(featured ? .73:line.kind==='path'?1.5:1.13);
    finishSolidModels();
    const count=Math.floor(path.length/pitch);
    for(let i=0;i<count;i++) {
      const frame=courseFrame(path,(i+.5)*path.length/count);
      for(const side of [-1,1]) {
        const off=path.width+style.walk+1.35;
        const [x,,z]=offsetVertex(frame,side*off,0);
        if(!clear(x,z,2.6) || openView(x,z)) continue;
        if(featured && south && layout.plaza(x,z)) {
          emitStreetTreeBed({x,z,yaw:-Math.atan2(frame.f[2],frame.f[0]),includeTree:false},{scenery,footprint:put});
        }
        const size=range(1.55,2.25);
        if(wuhan&&featured&&i%3===1) {
          const yaw=-Math.atan2(frame.f[2],frame.f[0]);
          emitLowHedgeBorder({x,z,length:4.5,yaw},{scenery});
          emitAzaleaBed({x,y:.18,z,size:1.08,yaw:-yaw,flowering:i%2===1},{foliage});
        }
        if(wuhan) {
          const scale=(z< -360?1.21:.96)*size/1.93;
          transitSites.push({x,z,mode:'plane',index:i,accent:site.accent,yaw:x+z,scale});
          treeSites.push({x,z,r:size*2.14,color:i%3});
        } else if(featured && south && i%5===0) palm(x,z,size);
        else if(featured && i%9===0) deciduous(x,z,size,i%3);
        else {
          const habitat=line.name.includes('湖')?'bank':'grove';
          // Interleave low-detail crowns along long boulevards, keeping every trunk.
          const roadside=featured ? i%style.groveDetailInterval!==2 : i%8===0;
          const height=size*4.18, canopyClearance=pruned?3.57:0;
          let canopyCeiling=Infinity;
          for(const beam of lintels) {
            if(closeToBlock(x,z,beam,height*.72))canopyCeiling=Math.min(canopyCeiling,beam.height-.22);
          }
          emitMountainTree({x,y:0,z,height,roadside,habitat,compactBranches:true,canopyClearance,canopyCeiling},{
            scenery,foliage,
            // Keep species-specific banks and trimmed trees under lintels.
            streetCrown:habitat==='grove' && !Number.isFinite(canopyCeiling) ?
              ([px,py,pz],angle)=>transitSites.push({mode:'crown',x:px,y:py,z:pz,yaw:-angle,
                index:(i+(side>0?1:0))%3+(roadside?0:3),scale:height/8,accent:site.accent}) : undefined,
          });
          treeSites.push({x,z,r:size*1.93,color:i%3});
        }
        indexSolid(campusFootprint(x,z,.5,.5));
      }
    }
    const lamps=Math.floor(path.length/(featured?style.lampPitch*.65:style.lampPitch));
    for(let i=0;i<lamps;i++) {
      const frame=courseFrame(path,(i+.5)*path.length/lamps);
      const side=i%2?1:-1;
      const [x,,z]=offsetVertex(frame,side*(path.width+style.walk+.4),0);
      if(!clear(x,z,1.25) || openView(x,z)) continue;
      emitStreetLamp({x,z,direction:frame.side.map(n=>-side*n)},{scenery,lamp:addLampSite});
      put(x,z,.21,.21,0,3.55);
    }
  }
  if(wuhan)whutGrounds(layout,{clear,put,indexSolid});
  else if(south||survey.nodes.towerE) campusApproaches(layout,{south,clear,put});
}
