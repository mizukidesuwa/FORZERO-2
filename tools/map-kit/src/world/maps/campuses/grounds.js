import { ROAD_Y, UP, WATER_Y, mix, normalize, range, rgb } from '../../../core/math.js';
import { bridgeTrim } from './campus-crossings.js';
import { streetMinus } from '../../ground-paving.js';
import { Shape } from '../../../core/shape.js';
import { campusGeometry as style, campusTraffic, campusEdges } from '../../../data/campus-survey.js';
import { motorTrafficSpeed } from '../../../data/commute.js';
import { campusEnglish } from '../../../data/campus-english.js';
import {
  emitWoodlandFloor, emitFloweringTree, emitParkDirectionSign, emitRockCascade, emitTrailPost,
  emitCityTrafficVehicle, emitMountainTree, emitSpeedBump, emitParkPavilion, emitRailFence, emitReedClump,
} from '../../assets/index.js';
import {
  campusFootprint, cityVehicles, courseFrame, emitTerrain, foliage, masonry, namedSign, plate, road, water, offsetVertex, pavement, scenery, treeSites, transitSites,
} from '../../geometry.js';

// Clip gravel against the terrain triangles themselves. Interpolating X, Y
// and Z on each cut keeps the full width on the ground even at the crest.
function trailFace(points,normal,coveredByStreet) {
  if(points.every(p=>Math.abs(p.offset)>style.trailHalf)) return;
  for(const side of [-1,1]) {
    const clipped=[];
    let a=points.at(-1);
    for(const b of points) {
      const limit=side*style.trailHalf;
      const inside=b.offset*side<=style.trailHalf;
      if(inside!==(a.offset*side<=style.trailHalf)) {
        const t=(limit-a.offset)/(b.offset-a.offset);
        clipped.push({x:mix(a.x,b.x,t),z:mix(a.z,b.z,t),y:mix(a.y,b.y,t),offset:limit});
      }
      if(inside) clipped.push(b);
      a=b;
    }
    points=clipped;
  }
  if(points.length<3 || (points.every(p=>p.y===0) && coveredByStreet(points))) return;
  const centre=rgb(style.trailTint),edge=rgb(style.trailEdge);
  const indices=points.map(({x,y,z,offset})=>{
    const fade=(offset/style.trailHalf)**4;
    return road.vertex([x,y+style.trailLift,z],normal,centre.map((c,i)=>mix(c,edge[i],fade)));
  });
  for(let i=2;i<indices.length;i++) road.indices.push(indices[0],indices[i-1],indices[i]);
}

function wayfinding({trails,elevation,coveredByStreet,tunnels,paved},put) {
  for(const {path,name} of trails) {
    for(const side of [1,-1]) {
      const d=side===1 ? style.trailSignInset : path.length-style.trailSignInset;
      const frame=courseFrame(path,d);
      const [x,,z]=offsetVertex(frame,side*(path.width+3.3),0);
      if(tunnels.length&&paved(x,z,2))continue;
      const y=elevation(x,z), yaw=Math.atan2(-side*frame.f[0],-side*frame.f[2]);
      emitParkDirectionSign({x,y,z,yaw,title:name,subtitle:campusEnglish[name]+'  /  GRAVEL'},{scenery,namedSign,plate});
      for(const u of [-1.53,1.53]) put(x+u*Math.cos(yaw),z-u*Math.sin(yaw),.12,.12,yaw,y+2.52);
    }
    for(let d=style.trailPostPitch;d<path.length-style.runIn;d+=style.trailPostPitch) {
      const side=Math.round(d/style.trailPostPitch)%2?1:-1;
      const [x,,z]=offsetVertex(courseFrame(path,d),side*(path.width+style.postOffset),0);
      const y=elevation(x,z);
      emitTrailPost({x,y,z,firm:false},{masonry});
      put(x,z,.5,.5,0,y+1.02);
    }
    for(let i=1;i*style.fernPitch<path.length-style.runIn;i++) {
      const side=Math.cos(i*1.24)<0?-1:1;
      const [x,,z]=offsetVertex(courseFrame(path,i*style.fernPitch),side*(path.width+1.45+.4*Math.sin(i)),0);
      if(tunnels.length&&paved(x,z,1))continue;
      emitWoodlandFloor({x,y:elevation(x,z),z,size:.75+.29*Math.sin(i*23),yaw:i},{foliage});
    }
    for(let i=1;i*style.trailChips<path.length;i++) {
      const frame=courseFrame(path,i*style.trailChips);
      const [x,,z]=offsetVertex(frame,Math.sin(i*16.41)*path.width*.88,0);
      const at=(u,v)=>[x+u,elevation(x+u,z+v)+style.trailLift+.009,z+v];
      const a=at(-.09,0),b=at(.05,.077),c=at(.08,-.064);
      if(Math.max(a[1],b[1],c[1])<ROAD_Y && coveredByStreet([a,b,c].map(([x,,z])=>({x,z})))) continue;
      road.triangle(a,b,c,style.scree[i%style.scree.length],UP);
    }
  }
}

function groundSurface({survey,grid,coveredByStreet,tunnels},{minX,maxX,minZ,maxZ}) {
  function field(mesh,x,z,u,v) {
    let parts=[[[x,z],[u,z],[u,v],[x,v]]];
    for(const bore of tunnels) parts=parts.flatMap(part=>streetMinus(part,bore.cut));
    for(const piece of parts) {
      const p=piece.map(([a,b])=>[a,0,b]);
      for(let i=2;i<p.length;i++) mesh.triangle(p[0],p[i],p[i-1],style.grass,UP);
    }
  }
  if(!survey.hills.length) {
    if(tunnels.length) return emitTerrain(mesh=>field(mesh,minX,minZ,maxX,maxZ));
    emitTerrain(mesh=>mesh.quad([minX,0,minZ],[minX,0,maxZ],[maxX,0,maxZ],[maxX,0,minZ],style.grass,UP));
    return;
  }
  const step=survey.hillStep;
  const pos=({x,y,z})=>[x,y,z];
  const slope='#859e58';
  emitTerrain(mesh=>{
    // Tile the full extent once. The zero-height border extends outward
    // to the map bounds. Merge equal planes, keeping every bend and the
    // NW–SE diagonal used by the physics sampler in non-planar cells.
    const nx=grid.length-1,nz=grid[0].length-1;
    const panels=[];
    let active=new Map();
    for(let j=1;j<=nz;j++) {
      const row=[];
      for(let i=1;i<=nx;i++) {
        const a=grid[i-1][j-1],b=grid[i-1][j],c=grid[i][j],d=grid[i][j-1];
        const raised=Boolean(a.y||b.y||c.y||d.y);
        const normal=raised?normalize([a.y+b.y-c.y-d.y,2*step,a.y+d.y-b.y-c.y]):UP;
        trailFace([a,b,c],normal,coveredByStreet);
        trailFace([a,c,d],normal,coveredByStreet);
        if(Math.abs(a.y+c.y-b.y-d.y)>style.planeTolerance) {
          mesh.quad(pos(a),pos(b),pos(c),pos(d),slope,normal);
          continue;
        }
        const dx=d.y-a.y,dz=b.y-a.y;
        const last=row.at(-1);
        if(last && last.right===i-1 && last.raised===raised &&
            Math.abs(last.dx-dx)<style.planeTolerance && Math.abs(last.dz-dz)<style.planeTolerance) last.right=i;
        else row.push({left:i-1,right:i,top:j-1,bottom:j,raised,dx,dz,normal});
      }
      const next=new Map();
      for(const span of row) {
        const prev=active.get(span.left);
        if(prev && prev.right===span.right && prev.raised===span.raised &&
            Math.abs(prev.dx-span.dx)<style.planeTolerance && Math.abs(prev.dz-span.dz)<style.planeTolerance) {
          prev.bottom=j;
          next.set(span.left,prev);
        } else {
          panels.push(span);
          next.set(span.left,span);
        }
      }
      active=next;
    }
    const corner=(i,j)=>{
      const {x,y,z}=grid[i][j];
      return [i===0?minX:i===nx?maxX:x,y,j===0?minZ:j===nz?maxZ:z];
    };
    for(const {left:l,right:r,top:t,bottom:b,raised,normal} of panels) {
      if(!raised && tunnels.length) {
        const [x,,z]=corner(l,t),[u,,v]=corner(r,b);
        field(mesh,x,z,u,v);
        continue;
      }
      mesh.quad(corner(l,t),corner(l,b),corner(r,b),corner(r,t),raised?slope:style.grass,normal);
    }
  });
}

function hills(layout,put) {
  const {survey,grid,elevation,gravel,wet}=layout;
  if(!survey.hills.length) return;
  const step=survey.hillStep;
  wayfinding(layout,put);
  emitRockCascade({sections:survey.cascade},{water,scenery});
  for(const {center:[x,z]} of survey.pavilions) {
    emitParkPavilion({x,z,y:elevation(x,z)},{scenery,footprint:put});
  }
  // The grove has its own deterministic scatter, independent of the city
  // planting stream. Leave the riding line, pavilion and river banks open.
  const first=grid[0][0],last=grid.at(-1).at(-1);
  const bole=Boolean(survey.nodes.boW);
  const pitch=bole?campusEdges.whut.grovePitch:style.hillTrees;
  for(let i=first.x;i<last.x;i+=pitch) for(let j=first.z;j<last.z;j+=pitch) {
    const x=i+Math.sin(j*3+i)*step*.5,z=j+Math.cos(i*2-j)*step*.5,y=elevation(x,z);
    // The low lawn berms on Tianjian Avenue are not an extension of the mountain forest.
    if(survey.nodes.towerE && z>survey.nodes.hou[1]) continue;
    if(y<.15 || gravel(x,z,style.trailMargin) || wet(x,z) ||
      survey.pavilions.some(({center:[u,v]})=>Math.hypot(x-u,z-v)<8)) continue;
    const h=Math.sin(2*x+z);
    if(bole&&h<.58) {
      const index=Math.floor(Math.abs(x+z))%3;
      transitSites.push({mode:'plane',x,y:y-.11,z,yaw:i,index,scale:.9+h*.17,accent:style.grass});
      if(h<0)transitSites.push({mode:'parterre',x,y,z,yaw:Math.atan2(elevation(x+1,z)-y,elevation(x,z+1)-y),
        index,scale:.53,accent:style.grass});
    }
    else if(survey.cascade.length && h>.964) emitFloweringTree({x,y,z,size:1.3,yaw:i,cherry:true},{scenery,foliage});
    else emitMountainTree({x,y,z,height:9+2*h,roadside:h<-.93 && gravel(x,z,12),habitat:survey.cascade.length?'ridge':'grove'},{scenery,foliage});
    treeSites.push({x,z,r:4,color:0});
  }
}

function crossings(layout,put) {
  for(const {kind,path,nodes} of layout.lines) {
    if(kind==='bridge') {
      // Use the actual bank intersections. Keep both ramp mouths unobstructed.
      let first=Infinity,last=0;
      for(let d=0;d<=path.length;d+=.5) {
        const {p:[x,,z]}=courseFrame(path,d);
        if(layout.wet(x,z)) { first=Math.min(first,d); last=d; }
      }
      if(first>=last) throw Error('Bridge without water');
      const a=courseFrame(path,Math.max(9,first-1)),b=courseFrame(path,Math.min(path.length-9,last+1));
      for(const side of [-1,1]) {
        const at=frame=>{const [x,,z]=offsetVertex(frame,side*(path.width+style.bridgeAllowance),0);return [x,z];};
        const from=at(a),to=at(b);
        const span=Math.hypot(from[0]-to[0],from[1]-to[1]),yaw=-Math.atan2(a.f[2],a.f[0]);
        scenery.box([(from[0]+to[0])/2,.083,(from[1]+to[1])/2],[span,.16,.52],'#c7bfb2',yaw);
        emitRailFence({from,to},{scenery,footprint:put});
        if(nodes.includes('lingW') && nodes.includes('lingE')) bridgeTrim(from,to,side);
        if(layout.survey.nodes.lingW) {
          for(const [x,z] of [from,to]) {
            // Cap the existing end post. Keep the approach and the deck clear.
            scenery.box([x,.64,z],[.49,1.28,.49],'#a9a18f',yaw);
            scenery.box([x,1.3,z],[.56,.12,.56],'#e3d9be',yaw);
            scenery.box([x,1.16,z],[.51,.13,.51],'#405b5c',yaw);
            scenery.box([x,.21,z],[.55,.32,.55],'#797774',yaw);
          }
        }
      }
    }
    if(kind==='deck') {
      const [a,b]=path.rows.map(row=>row.p);
      const middle=(a[0]+b[0])/2,z=a[2];
      for(const s of [-1,1]) {
        const x=middle+s*8.4;
        scenery.box([x,2.58,z],[3.1,5.16,path.width*2],'#bcb6a4');
        put(x,z,3.1,path.width*2,0,5.16);
        for(let i=0;i<28;i++) {
          const at=(k,h)=>{
            const u=mix(a[0],b[0],k/28);
            return [u,layout.deckAt(u,z)+h,z+s*path.width];
          };
          scenery.quad(at(i,0),at(i+1,0),at(i+1,.75),at(i,.75),'#b6baaf',[0,0,-s]);
          scenery.tube(at(i,.81),at(i+1,.81),.084,.084,'#69726e',4,false);
        }
      }
      scenery.box([middle,4.9,z],[19,.4,path.width*2],'#8a8c80');
    }
  }
}

export function landscape(layout,solids,bounds) {
  const put=(x,z,w,d,yaw,top)=>solids.push(campusFootprint(x,z,w,d,yaw,top));
  groundSurface(layout,bounds);
  hills(layout,put);
  crossings(layout,put);
  for (const bank of layout.survey.lakes) {
    if(bank.length<=5) continue;
    for(let i=1;i<bank.length;i++) {
      const [x,z]=bank[i-1],[u,v]=bank[i];
      const mouth=layout.survey.cascade.at(-1);
      if(mouth && z===mouth.z && v===mouth.z && Math.abs((x+u)*.5-mouth.x)<mouth.half) continue;
      const len=Math.hypot(u-x,v-z), nx=(v-z)/len,nz=(x-u)/len;
      const sign=layout.wet((x+u)/2+nx,(z+v)/2+nz)?-1:1;
      const tone=i%3?'#b9b8a0':'#b4b594';
      const edge=(f,h,d)=>[mix(x,u,f)+nx*d*sign,h,mix(z,v,f)+nz*d*sign];
      scenery.quad(edge(0,.023,0),edge(1,.023,0),edge(1,.026,1.45),edge(0,.026,1.45),tone);
      for(let j=style.banks/2;j<len;j+=style.banks) {
        const t=j/len,[px,,pz]=edge(t,0,range(4.3,7));
        if(layout.gravel(px,pz,3)||layout.elevation(px,pz)>.01||layout.paved(px,pz,4)||layout.wet(px,pz)||layout.plaza(px,pz)) continue;
        if(i%3!==1) {
          emitMountainTree({x:px,y:0,z:pz,height:range(5,9),habitat:'bank',roadside:j<6},{scenery,foliage});
          treeSites.push({x:px,z:pz,r:3,color:2});
        }
        const [rx,,rz]=edge(t,0,-.5);
        if(layout.wet(rx,rz)&&!layout.paved(rx,rz,2))
          emitReedClump({x:rx,y:WATER_Y-.09,z:rz,yaw:i+t},{foliage});
      }
    }
  }
}

export function markings({lines,speedBumps}) {
  for(const bump of speedBumps)emitSpeedBump(bump,{pavement});
  for(const {path,kind} of lines) {
    if(kind!=='city' && !(kind==='street' && path.width>=5)) continue;
    for(let i=1;i<path.rows.length;i++) {
      const a=path.rows[i-1],b=path.rows[i], length=b.distance-a.distance;
      const strip=(d,e,w1,w2,paint)=>{
        const point=(distance,offset)=>offsetVertex(courseFrame(path,distance),offset,ROAD_Y+.012);
        // Paint belongs to the continuous road surface, not the tile grid.
        road.quad(point(d,w1),point(e,w1),point(e,w2),point(d,w2),paint,UP);
      };
      if(length<30) continue;
      for(let d=a.distance+11;d+14<b.distance;d+=9)
        strip(d,d+3,-.09,.09,kind==='city'?'#f1ca78':style.roadPaint);
      for(const side of [-1,1]) {
        const v=(path.width-.45)*side;
        strip(a.distance+10,b.distance-10,v-.07,v+.07,style.roadPaint);
      }
      if(length>100) for(let v=-path.width+1;v<path.width-1;v+=1.3)
        strip(a.distance+7,a.distance+10,v,v+.56,style.roadPaint);
    }
  }
}

export function buildCampusTraffic({lines},campus) {
  const {cars,roadSpeed,roadLength,lane,formation,terminalFade,reentryDistance,collisionOpacity}=campusTraffic;
  const speed=motorTrafficSpeed(campus,roadSpeed);
  const models=cars.map((paint,i)=>{
    const shape=new Shape();
    emitCityTrafficVehicle({paint,bus:i===cars.length-1},{shape});
    const lodModel=new Shape();
    emitCityTrafficVehicle({paint,bus:i===cars.length-1,detail:false},{shape:lodModel});
    return {model:shape,lodModel};
  });
  for(const {path,kind} of lines) {
    if(kind!=='city'||path.length<roadLength) continue;
    for(let i=0;i<models.length;i++) {
      const bus=i===models.length-1,direction=i%2?-1:1;
      cityVehicles.push({path,direction,offset:direction*path.width*lane,...models[i],kind:bus?'bus':'car',
        halfL:bus?4.4:2.25,halfW:bus?1.22:.96,speed,start:(i+.5)*path.length/models.length,
        formation,terminalFade,reentryDistance,collisionOpacity});
    }
  }
}
