import { campusEdges } from '../../../data/campus-survey.js';
import { whutAvenues } from './whut-avenues.js';
import { whutWestApproach } from './whut-west.js';
import { mapVenuesFor } from '../../../data/map-venues.js';
import { emitCampusArcade, emitWhutZhiyuanGrounds } from '../../assets/index.js';
import { addLampSite, campusFootprint,courseFrame,foliage,lotPoint,namedSign,offsetVertex,pavement,plate,road,scenery,transitSites,treeSites } from '../../geometry.js';

const rules=campusEdges.whut;
const protectedSites=['whutGate','station','ball','stadium','track','courts','pool','pegasus'];
const accent=rules.accent;
const mallArea=(x,z)=>Math.hypot(x+1265,z-1135)<130;
const venueEntries=mapVenuesFor('whut').map(v=>v.entry);
const clearOfVenues=(x,z,pad=4.2)=>!venueEntries.some(([vx,vz])=>Math.hypot(vx-x,vz-z)<pad);

// View corridors across the two squares, along the south gate axis and in
// front of the arcades. Leave the central walk and its approaches unobstructed.
export function openAxis(survey,x,z) {
  const u=x/survey.scale+survey.u0,v=z/survey.scale+survey.v0;
  return u>540&&u<592&&v>196&&v<323||u>1162&&u<1203&&v>157&&v<320||
    u>1767&&u<1801&&v>-420&&v<-370||u>1456&&u<1510&&v>-541&&v<-484||
    u>-60&&u<3&&v>979&&v<1050;
}

export function whutGrounds(layout,{clear,indexSolid,put}) {
  const {survey,lines}=layout;
  whutAvenues(layout,{clear,put});
  let racks=0;
  const ok=(x,z,r)=>clear(x,z,r)&&!layout.plaza(x,z)&&!openAxis(survey,x,z)&&
    !layout.elevation(x,z)&&!survey.courts.some(c=>Math.abs(c.x-x)<c.rx+1&&Math.abs(c.z-z)<c.rz+1&&c.form==='ring');
  function prop(mode,x,z,yaw,index,scale=1) {
    transitSites.push({mode,x,z,yaw,index,scale,accent});
  }
  const reserve=(x,z,w,d,yaw)=>indexSolid(campusFootprint(x,z,w,d,yaw));
  function park(x,z,yaw,i) {
    if(racks>=rules.parkingLimit||!clearOfVenues(x,z,5.2))return;
    for(const d of [-2.58,0,2.58])if(!ok(x+Math.cos(yaw)*d,z-Math.sin(yaw)*d,1.85))return;
    const canopy=i%4===1;
    prop(canopy?'shelter':'rack',x,z,yaw,i);
    reserve(x,z,6.55,2.62,yaw);
    if(canopy)for(const u of [-3,3]) {
      const [a,,b]=lotPoint(campusFootprint(x,z,0,0,yaw),u,0,-.78);
      put(a,b,.16,.15,yaw,2.65);
    }
    racks++;
  }
  // Stagger small residential parking courts. Distribute the first row across
  // every precinct before allocating remaining bays to the busier approaches.
  for(const [j,lot] of survey.lots.entries()){
    if(protectedSites.includes(lot.form))continue;
    const {x,z,w,depth,yaw}=lot,rect=campusFootprint(x,z,w,depth,yaw);
    const face=lot.form==='mall'||lot.form==='nanhu'?1:j%2?1:-1;
    const count=Math.min(6,Math.floor(w/rules.cycleBay));
    for(let k=0;k<count;k++){
      if(k===Math.floor(count/2))continue;
      // Leave both edges of the canteen's 11.4 m entrance carpet clear.
      const u=lot.name==='智苑食堂'&&k===2?-9.6:(k-.5*(count-1))*rules.cycleBay;
      const [a,,b]=lotPoint(rect,u,0,face*(depth*.5+6.8));
      park(a,b,yaw+(face>0?0:Math.PI),j+k);
    }
    const civic=['shops','dining','hall','office'].includes(lot.form);
    const [a,,b]=lotPoint(rect,0,0,face*(depth*.5+7.8));
    // Placement reservation only. Do not fill the vacated bay with a locker.
    if(lot.name==='智苑食堂')reserve(a,b,11.4,6,yaw);
    if(ok(a,b,2.7)&&clearOfVenues(a,b,4.8)) {
      const mode=civic?'locker':j%2?'notice':'seat';
      prop(mode,a,b,yaw+(face>0?0:Math.PI),0);
      if(mallArea(a,b)&&mode==='locker')put(a,b,4.71,.7,yaw,2.2);
      else reserve(a,b,5,1.6,yaw);
    }
    // Office entrances already have a nameplate on the canopy.
    if((civic&&lot.form!=='office')||(lot.form==='dorm'&&j%3===0)) {
      const [u,,v]=lotPoint(rect,0,0,depth*.5+1.82);
      if(ok(u,v,1.24)){
        scenery.box([u,3.9,v],[7.2,1.46,.22],accent,yaw);
        const p=lotPoint(rect,0,3.9,depth*.5+1.98);
        plate(namedSign(lot.name,civic?'WHUT    /    CAMPUS':'RESIDENCE',accent,'#fff5e6'),p,7,1.35,yaw);
      }
    }
  }
  // Cycle banks face the public forecourts, beyond the gate wings.
  for(const [u,v,angle] of [[-62,1046,-.27],[-7,1050,-.27],[1157,299,0],[1207,306,0],[545,278,1.57],[589,285,1.57]]) {
    const [x,z]=survey.point(u,v);
    for(let j=-1;j<=1;j++){
      const a=x+Math.cos(angle)*j*rules.cycleBay,b=z-Math.sin(angle)*j*rules.cycleBay;
      if(!clear(a,b,3.8)||!clearOfVenues(a,b,4.5))continue;
      prop(j?'rack':'shelter',a,b,angle,j+1);
      if(mallArea(a,b))put(a,b,6.4,2.12,angle,j?1.15:2.4);
      else reserve(a,b,6.74,2.83,angle);
    }
  }
  for(const {kind,path,name} of lines) {
    if(kind==='tunnel')continue;
    const major=rules.boulevards.includes(name);
    for(let i=0; i*rules.verge+12<path.length; i++) {
      const frame=courseFrame(path,8+i*rules.verge);
      for(const s of [-1,1]){
        const yaw=-Math.atan2(frame.f[2],frame.f[0])+(s>0?Math.PI:0);
        const [x,,z]=offsetVertex(frame,s*(path.width+6.1),0);
        if(ok(x,z,3.5)&&clearOfVenues(x,z,4.8)&&(major||i%3===1)){
          prop(i%13===1?'seat':'parterre',x,z,yaw,i);
          reserve(x,z,6.7,1.5,yaw);
        }
        if(major&&i%3===0){
          const [a,,b]=offsetVertex(frame,s*(path.width+10),0);
          park(a,b,yaw,i);
        }
        // A second row of taller trees frames the old courtyards.
        const [u,,v]=offsetVertex(frame,s*(path.width+14.8+Math.sin(i)*2.4),0);
        if((i%3===0||v<-380)&&ok(u,v,4.6)&&clearOfVenues(u,v,4.8)){
          prop('plane',u,v,i*.8,i,.83+Math.cos(i)*.14);
          treeSites.push({x:u,z:v,r:4,color:i%3});reserve(u,v,.66,.66,0);
        }
      }
    }
  }
  // Colonnades and shaded benches run along the paved outer edges, leaving
  // the centre of Boxue Square and the front of the library free.
  for(const [u,v,yaw] of [[531,273,1.55],[531,284,1.55],[599,275,1.55],[599,286,1.55],
    [1471,-532,0],[1507,-532,0],[1799,-405,1.57],[1799,-374,1.57]]) {
    const [x,z]=survey.point(u,v);
    if(!clear(x,z,6.7))continue;
    emitCampusArcade({x,z,yaw,collides:true},{scenery,footprint:put});
    prop('seat',x,z,yaw,0);
  }
  for(const {x,z,rx,rz,form} of survey.courts) {
    if(form==='ring')continue;
    const mall=mallArea(x,z);
    for(const s of [-1,1])for(let j=-2;j<=2;j++){
      const a=x+s*(rx-12),b=z+j*rz*.365;
      if(rx<25||!clear(a,b,3.5)||!clearOfVenues(a,b,4.2))continue;
      prop('parterre',a,b,Math.PI/2,0);
      if(j%2===0){
        prop('plane',a,b,j,2,.64);
        if(mall)treeSites.push({x:a,z:b,r:3.4,color:2});
      }
      if(mall)put(a,b,1.6,6.4,0,.9);
      else reserve(a,b,2,7,0);
    }
  }
  emitWhutZhiyuanGrounds(layout,{clear,indexSolid,put},{pavement,road,scenery,foliage,transitSites,addLampSite});
  whutWestApproach(survey);
}

// Towers share three prototypes in a separate, longer viewing range.
export function whutSkyline({survey,lines,wet},bounds,put) {
  const rows=[[98,66,1,0,14],[94,100,0,1,6],[112,342,0,1,4],[374,980,1,.19,7],
    [721,838,1,.18,8],[949,478,1,.14,11],[1102,380,1,.13,10],[1629,225,.14,1,8],
    [660,-148,1,-.5,9],[1011,-165,1,-.52,6],[1263,-646,1,0,12],[2010,-538,0,1,11],
    [1082,-456,1,0,4],[-133,1154,1,0,9]];
  for(const [u,v,du,dv,n] of rows)for(let j=0;j<n;j++){
    const [x,z]=survey.point(u+du*j*52+Math.cos(j*3)*7,v+dv*j*52+Math.sin(j*3)*8);
    const variant=(j+Math.abs(v))%3;
    if(x<bounds.minX+20||z<bounds.minZ+20||x>bounds.maxX-20||z>bounds.maxZ-20)continue;
    if(wet(x,z)||lines.some(({path})=>path.rows.slice(1).some((r,k)=>{
      const [a,,b]=path.rows[k].p,dx=r.p[0]-a,dz=r.p[2]-b;
      const t=Math.max(0,Math.min(1,((x-a)*dx+(z-b)*dz)/(dx*dx+dz*dz)));
      return Math.hypot(x-a-t*dx,z-b-t*dz)<24+path.width;
    })))continue;
    if(survey.lots.some(l=>Math.hypot(x-l.x,z-l.z)<22+Math.hypot(l.w,l.depth)/2))continue;
    const yaw=-Math.atan2(dv,du);
    transitSites.push({mode:'tower',index:variant,x,z,yaw,accent});
    put(x,z,37,19,yaw,3.12*(11+variant*6));
  }
}
