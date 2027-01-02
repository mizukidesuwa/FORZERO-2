import { ROAD_Y } from '../../../core/math.js';
import { campusGeometry as style } from '../../../data/campus-survey.js';
import { emitWaterBasin,emitUnderpass } from '../../assets/index.js';
import { finishSolidModels, addLampSite, campusFootprint, masonry, namedSign, pavement, plate, road, scenery, water } from '../../geometry.js';
import { landscape, markings } from './grounds.js';
import { squares, plantAvenues } from './avenues.js';
import { riverGardens } from './river-garden.js';
import { buildLandmark } from './landmarks.js';
import { createPavingSurface } from '../../ground-paving.js';

function elevatedRoad({nodes,half},{survey,deckAt}) {
  const [[a,z],[b]]=nodes.map(key=>survey.nodes[key]);
  const at=(x,side)=>[x,deckAt(x,z),z+side*half];
  const steps=Math.ceil((b-a)/3);
  for (let i=1;i<=steps;i++) {
    const l=a+(b-a)*(i-1)/steps, r=a+(b-a)*i/steps;
    road.quad(at(l,-1),at(l,1),at(r,1),at(r,-1),style.asphalt);
    for (const side of [-1,1]) {
      const p=at(l,side),q=at(r,side);
      masonry.quad(p,q,[r,q[1]-.58,q[2]],[l,p[1]-.58,p[2]],'#acb0ac');
    }
  }
}

function layStreets(layout) {
  const pave=createPavingSurface();
  for(const bore of layout.tunnels) {
    emitUnderpass(bore,{road,masonry,scenery,lamp:addLampSite});
    const west=bore.half===3.5;
    for(const [d,sign,title,en] of [[bore.from,-1,west?'西院南门':'鉴湖主楼',west?'WEST CAMPUS':'JIANHU'],
      [bore.to,1,west?'南湖北院':'南湖南院',west?'NANHU NORTH':'NANHU SOUTH']]) {
      const [x,z]=bore.plan(d+sign*.58,0);
      plate(namedSign('↑ '+title,en,west?'#134189':'#15515a','#fffce4'),[x,.4,z],3.35,.65,bore.yaw+sign*Math.PI/2);
    }
    for(const [a,b] of [[0,style.tunnel.apron],[bore.length-style.tunnel.apron,bore.length]]) {
      pave(road,[bore.plan(a,-bore.width),bore.plan(b,-bore.width),bore.plan(b,bore.width),bore.plan(a,bore.width)],ROAD_Y,style.asphalt);
    }
  }
  function ribbon(line,margin,mesh,color) {
    const w=line.half+margin, rows=line.path.rows;
    for (let i=1;i<rows.length;i++) {
      const [x,,z]=rows[i-1].p,[u,,v]=rows[i].p;
      const span=rows[i].distance-rows[i-1].distance;
      const nx=(z-v)*w/span,nz=(u-x)*w/span;
      pave(mesh,[[x+nx,z+nz],[u+nx,v+nz],[u-nx,v-nz],[x-nx,z-nz]],ROAD_Y,color);
    }
    for (const {p:[x,,z]} of rows) {
      pave(mesh,Array.from({length:style.pavingSides},(_,i)=>[x+w*Math.cos(i*Math.PI*2/style.pavingSides),z+w*Math.sin(i*Math.PI*2/style.pavingSides)]),ROAD_Y,color);
    }
  }
  // Reserve the carriageways and courts first so both flush bands are
  // clipped to the existing walk and stop at every junction.
  riverGardens(layout,pave);
  const walks=[];
  for (const line of layout.lines) {
    if (line.kind==='tunnel') continue;
    if (line.kind==='deck') { elevatedRoad(line,layout); continue; }
    ribbon(line,0,road,line.kind==='path'?style.path:style.asphalt);
    if (line.kind!=='bridge') walks.push(line);
  }
  squares(layout,pave);
  for (const line of walks) {
    if (line.garden) ribbon(line,style.curbWidth,road,style.granite);
    else if (line.kind!=='path') ribbon(line,style.curbWidth,road,style.curb);
  }
  for (const line of walks) {
    if (line.garden) ribbon(line,style.walk,pavement,style.pathTrim);
    else if (line.kind==='path') ribbon(line,style.walk,road,style.curb);
    else ribbon(line,style.walk,pavement,style.walkPavers);
  }
}

/** @param {import('./layout.js').CampusLayout} layout @param {import('../../../data/maps.cjs').MapBounds} bounds */
export function* buildCampusScene(layout,bounds) {
  const solids=[],lintels=[];
  layStreets(layout);
  for (const bank of layout.survey.lakes) {
    emitWaterBasin({bank,...style},{water,opening:(x,z)=>layout.paved(x,z)?1:0});
  }
  for (const lot of layout.survey.lots) {
    finishSolidModels();
    buildLandmark(lot,(x,z,w,d,yaw,top)=>solids.push({...campusFootprint(x,z,w,d,yaw,top),name:lot.name}),lintels);
  }
  finishSolidModels();
  yield;
  landscape(layout,solids,bounds);
  finishSolidModels();
  markings(layout);
  plantAvenues(layout,solids,bounds,lintels);
  return solids;
}
