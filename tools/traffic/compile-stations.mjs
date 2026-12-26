import assert from 'node:assert/strict';
import { courseFrame, pointDistance, joinTrack } from '../map-kit/src/world/geometry.js';
import { commuteLines } from '../map-kit/src/data/commute.js';
import { plans } from './stations.mjs';

function unique(matches, label) {
  assert.equal(matches.length,1,'Expected one route or stop for '+label);
  return matches[0];
}

export function compileStations(id, sources, index, graph, bytes) {
  const plan=plans[id];
  if (!plan) return;
  const district=sources.find(s=>s.district)?.district;
  assert(district,id+' requires an event district');
  const trips=district.trips.flat();
  const routes=[...trips,...district.gates.flat()];
  const slow=routes.filter(r=>r.via.split(' ').some(n=>plan.slowNodes?.includes(n))).map(r=>index(r.path));
  const lines=commuteLines[id];
  function corridor(source, chain) {
    const list=source==='trip'?trips:lines;
    const entry=unique(list.filter(r=>(' '+r.via+' ').includes(' '+chain+' ')),chain);
    if (source==='trip') return entry;
    assert.equal(source,'commute');
    // Match exported geometry, independent of the order of city traffic.
    const nodes=entry.via.split(' ');
    const links=nodes.slice(1).map((to,i)=>graph.edges.get(nodes[i]).find(e=>e.to===to));
    assert(links.every(e=>!graph.elevated(e) && !e.workshopOnly),chain);
    const {rows}=joinTrack(links);
    return unique(sources.filter(s=>s.kind===entry.kind && s.path.rows.length===rows.length &&
      rows.every(({p},i)=>p.every((v,k)=>v===s.path.rows[i].p[k]))),chain);
  }
  function project(path,xy) {
    const at=pointDistance(path,xy),{p}=courseFrame(path,at);
    assert(Math.hypot(p[0]-xy[0],p[2]-xy[1])<2,id+' disconnected projection '+xy);
    return at;
  }
  function clear(path,from,to) {
    assert(from>0 && to<path.length,'short approach');
    for(let d=from;d<=to;d+=1) {
      const {p,side}=courseFrame(path,d);
      for(const lane of [-1,0,1]) {
        const offset=lane*(path.width-.25);
        assert(district.deckAt(p[0]+offset*side[0],p[2]+offset*side[2])==null,'grade separation');
      }
    }
  }
  const stations=(plan.stations??[]).map(({source,out,back,cross,stop,junction,phase})=>{
    assert(Number.isFinite(phase) && phase>=0 && phase<=60,'Invalid service phase');
    assert(out.split(' ').includes(junction) && cross.split(' ').includes(junction),
      'Select a common junction on the approach and crossing');
    const outbound=corridor(source,out), inbound=corridor(source,back);
    const a=outbound.path,b=inbound.path,c=corridor(source,cross).path;
    let at;
    if(stop==='return-dwell') {
      assert.equal(inbound.kind,'shuttle');
      const dwell=unique(inbound.timetable.times.filter((t,i,ts)=>i && ts[i-1].distance===t.distance),back);
      const {p}=courseFrame(b,dwell.distance);
      at=project(a,[p[0],p[2]]);
    } else {
      // Preserve the link-end arc coordinate used by historical timetables.
      assert.equal(outbound.links[0].to,stop);
      at=outbound.links[0].span;
    }
    const {p}=courseFrame(a,at);
    const reverse=project(b,[p[0],p[2]]);
    const turn=project(a,graph.points[junction]), through=project(c,graph.points[junction]);
    clear(a,at-45,at+28);
    clear(b,reverse-45,reverse+28);
    clear(a,turn-16,turn+16);
    clear(c,through-16,through+16);
    console.log(id,'stop',p,'junction',graph.points[junction],'half widths',a.width,b.width,c.width);
    return {out:index(a),back:index(b),cross:index(c),at,reverse,turn,through,phase};
  });
  let base=2166136261;
  for(const byte of Buffer.from(bytes)) base=Math.imul(base^byte,16777619)>>>0;
  return {schema:1,base,leftHand:!!district.leftHand,slow,stations};
}
