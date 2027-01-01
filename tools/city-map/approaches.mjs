// Map labels describe lots, including open grounds and pools. Select a
// separate stopping place on the same side of an existing ground street.
// The published centre still owns the text and the hit area on the map.
import { setActiveCampus } from '../map-kit/src/core/state.js';
import { buildRidingScene } from '../map-kit/src/world/scene-builder.js';
import { courseFrame, trafficSources, treeSites } from '../map-kit/src/world/geometry.js';

function streets(lines) {
  const result = [];
  for (const {name,kind,path,half} of lines) {
    if (kind==='deck' || kind==='tunnel') continue;
    for (let i=1;i<path.rows.length;++i) {
      const [x,,z]=path.rows[i-1].p, [u,,v]=path.rows[i].p;
      const length=Math.hypot(u-x,v-z);
      if (length<4) continue;
      result.push({name,x,z,length,dx:(u-x)/length,dz:(v-z)/length,half});
    }
  }
  return result;
}

// Project the centre and points along all four facades. For long
// buildings the accessible end can be on a different street.
function candidates(lot,roads) {
  const c=Math.cos(lot.yaw), s=Math.sin(lot.yaw);
  const w=lot.w/2, d=lot.depth/2;
  const out=[];
  for (const road of roads) {
    const {x,z,dx,dz,length,half}=road;
    const centre=(lot.x-x)*dx+(lot.z-z)*dz;
    const side=(lot.z-z)*dx-(lot.x-x)*dz;
    const reach=Math.hypot(w,d)+half+80;
    if (Math.abs(side)>reach || centre< -reach || centre>length+reach) continue;
    const alongU=c*dx-s*dz, alongV=s*dx+c*dz;
    const extent=w*Math.abs(alongU)+d*Math.abs(alongV);
    const from=Math.max(2,Math.min(length-2,centre));
    const offsets=[0,-.36,.36,-.72,.72,-1,1].map(f=>centre+extent*f);
    // Look along the same frontage when its projection falls on a turn
    // or a vehicle stopping zone, including beyond the facade corners.
    for (const d of [4,8,12,18,24,32,40,48]) offsets.push(from+d,from-d);
    for (const t of new Set(offsets.map(v=>Math.max(2,Math.min(length-2,v))))) {
      const midX=x+t*dx, midZ=z+t*dz;
      // Use the exported road width. The authoring preview also counts
      // the sidewalk as paved, but it isn't part of the riding surface.
      // Aim the tyres just inside the pavement edge. The rider extends
      // laterally by up to .52 m even at rest. Reserve that extra space
      // for passing vehicles instead of parking the rider in their lane.
      for (const inset of [.08,.6,1.6]) {
        const offset=Math.max(0,half-inset);
        const px=midX-Math.sign(side)*offset*dz, pz=midZ+Math.sign(side)*offset*dx;
        const u=(px-lot.x)*c-(pz-lot.z)*s, v=(px-lot.x)*s+(pz-lot.z)*c;
        const excessU=u-Math.max(-w,Math.min(w,u)), excessV=v-Math.max(-d,Math.min(d,v));
        const gap=Math.hypot(excessU,excessV);
        if (gap>75) continue;
        // Prefer a clear view near the middle of the frontage and a
        // paved shoulder over stopping in the traffic lane.
        const cost=gap+.21*Math.hypot(u,v)+inset*3+(Math.min(t,length-t)<7?4:0);
        out.push({road,x:px,z:pz,midX,midZ,gap,cost,
          toX:s*excessV+c*excessU,toZ:c*excessV-s*excessU});
      }
    }
  }
  return out.sort((a,b)=>a.cost-b.cost);
}

export function campusApproaches(id,provider,venues) {
  setActiveCampus(id);
  buildRidingScene(id);
  const roads=streets(provider.getRejoinLayout().lines);
  // Free traffic can move the authored stop by four percent of the
  // path length. Reserve the approach, dwell and merge on its own side.
  const district=trafficSources().find(s=>s.district)?.district;
  const reserved=[];
  for (const {path,fraction} of district?.sites??[]) {
    const side=(district.leftHand?-1:1)*(path.width-1.12);
    const start=path.length*(fraction-.04)-22, end=path.length*(fraction+.04)+14;
    for (let d=Math.max(0,start);d<=Math.min(end,path.length);d+=1.5) {
      const {p,f}=courseFrame(path,d);
      reserved.push({x:p[0]-side*f[2],z:p[2]+side*f[0]});
    }
  }
  const clear=(x,z)=>provider.safeToRide(x,z,true,false) && provider.flyoverAt(x,z)==null &&
    provider.surfaceKindAt(x,z)==='paved' && Math.abs(provider.rideElevation(x,z))<.2;
  function reachable(p) {
    const {x,z,midX,midZ,road:{dx,dz}}=p;
    if (!clear(x,z) || provider.buildingAt(x,z,1.35) ||
        reserved.some(q=>(q.x-x)**2+(q.z-z)**2<2.5**2) ||
        treeSites.some(t=>(t.x-x)**2+(t.z-z)**2<1.5**2)) return false;
    // A frontage can coincide with a junction. Keep the stopping space
    // outside any road that crosses it, including the rounded corners.
    for (const r of roads) {
      if (r===p.road || Math.abs(dx*r.dx+dz*r.dz)>.96) continue;
      const t=Math.max(0,Math.min(r.length,(x-r.x)*r.dx+(z-r.z)*r.dz));
      if (Math.hypot(x-r.x-t*r.dx,z-r.z-t*r.dz)<r.half+1.1) return false;
    }
    // The wheelbase must fit at rest. Test the link from the street as
    // well, so an empty patch across a fence cannot become a stop.
    const steps=Math.ceil(Math.hypot(midX-x,midZ-z)/.45);
    for (let i=0;i<=steps;i++) {
      const f=i/Math.max(1,steps);
      for (const side of [-1.05,0,1.05])
        if (!clear(x+(midX-x)*f+dx*side,z+(midZ-z)*f+dz*side)) return false;
    }
    return true;
  }
  function facesLot({x,z,toX,toZ,gap}) {
    for (let i=1;i<gap-1;i+=.8) {
      const px=x-i*toX/gap, pz=z-i*toZ/gap;
      if (provider.buildingAt(px,pz,.4,1) || provider.waterHazardAt(px,pz)) return false;
    }
    return true;
  }
  return lot=>{
    // A named service point already has an outdoor interaction circle.
    // Select its real anchor so stopping there also enables the action.
    const same=venues.filter(v=>v.name===lot.name);
    if (same.length===1) {
      const {entry:[x,z],radius,id}=same[0];
      const gap=Math.hypot(x-lot.x,z-lot.z);
      if (gap<=Math.hypot(lot.w,lot.depth)/2+radius+25 && provider.safeToRide(x,z,true,false))
        return {x,z,gap,id,radius:Math.min(3.2,radius),access:'Service'};
    }
    let fallback;
    for (const p of candidates(lot,roads)) {
      if (fallback && p.cost>fallback.cost+18) break;
      if (!reachable(p)) continue;
      if (facesLot(p)) return {...p,access:p.gap<=18?'Outside':'Roadside'};
      fallback??=p;
    }
    return fallback && {...fallback,access:'Roadside'};
  };
}
