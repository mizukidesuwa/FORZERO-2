// @ts-check
import { ROAD_Y } from '../../core/math.js';
import { signSource } from '../../core/sign-source.js';
import { ambulance } from '../../data/bloomsbury.js';
import { frontageMaterial as finish } from '../../data/map-assets.js';
import { emitFrontageCourse, localModel } from '../assets/index.js';
import { addLampSite, facadeOf, masonry, plate, road, scenery } from '../geometry.js';
import { elevation } from './bloomsbury-terrain.js';

const white='#e8ece5', silver='#b8cbce', shade='#344d59', blue='#165481', red='#bc3342';
const glass='#6c9fa4', mint='#99ceb9';

// https://www.uclh.nhs.uk/news/celebrating-20-years-university-college-hospital-opened-euston-road
// Five levels within the survey ring, another twelve in the west wing.
// Setbacks and plant screens are approximations, all inside the podium roof.
/** @param {number} roof */
function wards(roof) {
  const site={x:-291,z:-91,yaw:.53,w:62,depth:29};
  const {box}=localModel(site,{scenery:masonry});
  const top=roof+12*3.86;
  for(let i=0;i<4;i++) {
    const face=facadeOf(site,i), r=face.width/2;
    const {point,panel,yaw}=face;
    const bays=i%2?12:26;
    emitFrontageCourse({face,left:-r,right:r,base:roof,top,floors:12,bays,
      family:finish.curtainWall,color:glass,offset:0},{masonry});
    for(let j=0;j<12;j++) {
      const y=roof+j*3.86;
      panel(0,y+.52,2*r,1.04,j===0?shade:mint,.07);
      panel(0,y+1.07,2*r,.15,white,.105);
    }
    for(let j=0;j<=bays;j+=2) {
      const u=2*r*j/bays-r;
      masonry.box(point(u,(roof+top)/2,.12),[j%6===0?.37:.17,top-roof,.4],white,yaw);
    }
    // Floor-to-ceiling blue-green glazing at the lift cores.
    const core=i%2?0:r*.55;
    panel(core,(roof+top)/2,6.4,top-roof,'#38717a',.38);
    for(let j=1;j<12;j++) panel(core,roof+j*3.86,6.4,.17,silver,.43);
    for(const side of [-1,1])masonry.box(point(core+side*3.2,(roof+top)/2,.43),[.64,top-roof,.72],white,yaw);
  }
  box([0,top,0],[63.6,.88,30.9],white);
  box([0,top+1.63,0],[57,2.4,24],shade);
  for(let j=0;j<4;j++)box([0,top+.75+j*.58,0],[57.5,.18,24.45],silver);
  box([6,top+3.52,1],[30,1.42,17],'#81919b');
  box([6,top+4.27,1],[30.6,.2,17.5],white);
}

/** @param {string} title @param {string} detail @param {string} paint */
function fascia(title,detail,paint) {
  return signSource(768,104,(ctx,w,h)=>{
    ctx.fillStyle=paint; ctx.fillRect(0,0,w,h);
    ctx.fillStyle=white; ctx.font='bold 69px Arial'; ctx.fillText(title,19,78,280);
    ctx.fillRect(313,14,3,76);
    ctx.font='bold 44px Arial'; ctx.fillText(detail,338,68,410);
  });
}

// Main door at OSM node 2961622601. The walk-in emergency department
// faces Euston Square station across Gower Street, not the ambulance bay.
// https://www.uclh.nhs.uk/our-services/find-service/emergency-services/emergency-department
/** @param {number} x @param {number} z @param {number} yaw @param {boolean} emergency */
function entrance(x,z,yaw,emergency) {
  const {p,box}=localModel({x,z,yaw,y:elevation(x,z)},{scenery:masonry});
  const paint=emergency?red:blue;
  const sign=emergency?fascia('A&E','Emergency',paint):fascia('UCLH','235 Euston Road',paint);
  const spread=emergency?5.7:2.93;
  box([0,2.21,.11],[spread*2,4.54,.26],shade);
  for(let i=-2;i<=2;i++){
    const u=i*spread*.386;
    box([u,1.56,.27],[spread*.38,3.12,.07],i%2?'#426673':'#567f89');
    box([u,3.66,.27],[spread*.38,.94,.07],mint);
    box([u,1.16,.32],[spread*.38,.12,.033],white);
    box([u,1.46,.32],[spread*.38,.056,.033],silver);
  }
  for(const s of [-1,1]){
    const u=s*(spread-.21);
    masonry.tube(p(u,-.1,.41),p(u,4.11,.41),.2,.2,silver,10,false);
    box([u*.6,4.24,1.2],[.18,.28,2.83],silver);
    box([u*.6,4.08,1.24],[.15,.05,1.49],'#fff5ce');
    addLampSite(p(u*.6,4.01,1.24));
  }
  box([0,4.45,1.34],[spread*2+1.55,.18,2.78],silver);
  box([0,4.35,2.71],[spread*2+1.61,.83,.17],paint);
  plate(sign,p(0,4.35,2.824),6.08,.82,yaw);
  // A suspended two-sided blade stays visible along the street.
  box([0,3.64,1.37],[.08,.68,2.4],paint);
  const blade=signSource(290,84,(ctx,w,h)=>{
    ctx.fillStyle=paint;ctx.fillRect(0,0,w,h);ctx.textAlign='center';
    ctx.fillStyle=white;ctx.font='bold 70px Arial';ctx.fillText(emergency?'A&E':'UCLH',w/2,67);
  });
  for(const side of [-1,1])plate(blade,p(side*.06,3.64,1.37),2.36,.66,yaw+side*Math.PI/2);
}

// https://www.uclh.nhs.uk/our-services/our-hospitals/university-college-hospital
// Transport drop-off is on Euston Road. No AI route or flashing lights.
function patientTransport() {
  const {x,z,yaw,w,depth}=ambulance;
  const {p,box}=localModel({...ambulance,y:elevation(x,z)+ROAD_Y},{scenery});
  const yellow='#f2e265', green='#24704d', tyre='#262d34', beacon='#2786c8';
  /** @param {number} u @param {number} v */
  function paving(u,v,lift=.007) {
    const [a,,b]=p(u,0,v);
    return [a,elevation(a,b)+ROAD_Y+lift,b];
  }
  road.quad(paving(-4,-1.46),paving(-4,1.46),paving(4,1.46),paving(4,-1.46),'#646d72');
  for(const v of [-1.37,1.37])
    road.quad(paving(-4,v-.045,.014),paving(-4,v+.045,.014),paving(4,v+.045,.014),paving(4,v-.045,.014),'#edda87');
  // The chassis and patient compartment are equally wide. Share an edge
  // so their side panels never compete for the same depth.
  const sill=.745, chassisBottom=.375, bodyTop=2.655;
  box([0,(chassisBottom+sill)/2,0],[w,sill-chassisBottom,depth],tyre);
  box([-.91,(sill+bodyTop)/2,0],[4.24,bodyTop-sill,depth],yellow);
  box([-.91,2.72,0],[4.19,.14,2.11],white);
  box([1.95,1.04,0],[2.12,.9,2.03],yellow);
  box([1.81,1.87,0],[1.32,.85,1.98],shade);
  box([1.8,2.35,0],[1.38,.16,2.06],yellow);
  box([2.46,1.88,0],[.17,.93,2.01],'#416170',0,-.32);
  box([3.02,.97,0],[.08,.41,1.14],shade);
  for(const s of [-1,1]) {
    for(const u of [-1.98,2.01]){
      scenery.tube(p(u,.38,s*.86),p(u,.38,s*1.11),.38,.38,tyre,12,true);
      scenery.tube(p(u,.38,s*1.11),p(u,.38,s*1.125),.21,.21,silver,10,true);
    }
    for(let i=0;i<7;i++){
      box([-2.68+i*.59,1.12+.32*(i%2),s*1.09],[.58,.31,.03],green);
    }
    box([-.9,2.39,s*1.09],[4.18,.13,.03],green);
    box([1.31,1.89,s*1.015],[.11,.9,.08],yellow);
    box([2.95,1.17,s*.77],[.16,.23,.39],white);
    box([1.99,2.49,s*.64],[.39,.17,.54],beacon);
    box([-2.79,2.81,s*.76],[.36,.14,.42],beacon);
    box([-3.045,1.98,s*.51],[.035,.62,.72],shade);
    box([-3.047,.93,s*.87],[.04,.38,.21],red);
    for(let j=0;j<3;j++)
      box([-3.05,.8+j*.27,s*.41],[.93,.14,.04],red,Math.PI/2,-s*.36);
  }
  const lettering=signSource(384,56,(ctx,w,h)=>{
    ctx.fillStyle=yellow;ctx.fillRect(0,0,w,h);
    ctx.fillStyle=green;ctx.font='bold 43px Arial';ctx.fillText('AMBULANCE',14,44);
  });
  for(const s of [-1,1])plate(lettering,p(-.9,2.01,s*1.11),3.4,.49,yaw+(s<0?Math.PI:0));
}

/** @param {import('./bloomsbury-facades.js').Wall[]} sides @param {number} low @param {number} roof */
export function buildHospital(sides,low,roof) {
  const first=4.75;
  for(const face of sides) {
    const {width,panel,point,yaw}=face;
    if(width<1.25) { panel(low,roof,silver); continue; }
    const bays=Math.max(1,Math.round(width/2.32));
    emitFrontageCourse({face,left:0,right:width,base:low,top:first,bays,
      floors:1,family:finish.steel,color:shade,offset:0},{masonry});
    emitFrontageCourse({face,left:0,right:width,base:first,top:roof,bays,
      floors:4,family:finish.curtainWall,color:glass,offset:0},{masonry});
    for(let level=0;level<4;level++){
      const y=first+(roof-first)*level/4;
      panel(y,y+.67,mint,0,width,.05);
    }
    panel(roof-.38,roof,white,0,width,.08);
    for(let i=1;i<bays;i+=2)masonry.box(point(i*width/bays,(first+roof)/2,.13),[.23,roof-first,.4],silver,yaw);
  }
  wards(roof);
  entrance(-245.2,-139.22,2.753,false);
  entrance(-189.6,-130.1,2.04,true);
  patientTransport();
}
