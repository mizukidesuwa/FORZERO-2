// node tools/playback/legacy.mjs [--check]
// Generate only public course identities. No user saves are consulted.
import assert from 'node:assert/strict';
import { readFile, writeFile } from 'node:fs/promises';
import '../../../FORZERO-6/src/world/bundled-maps.js';
import { mapDefinitions } from '../../../FORZERO-6/src/data/maps.js';
import { legacyGhostMapRevisions } from '../../../FORZERO-6/src/data/legacy-ghosts.js';
import { courseLayoutFingerprint } from '../../../FORZERO-6/src/race/route-layout.js';
import { coursesByCampus } from '../../../FORZERO-6/src/world/scene-builder.js';
import { resolveRouteRef } from '../../../FORZERO-6/src/world/route-resolver.js';
import { makeNetworkCourse, networkForCampus } from '../../../FORZERO-6/src/world/seed-courses.js';
const rows=[];
const workshop=JSON.parse(await readFile(new URL('workshop.ghost.json',import.meta.url),'utf8'));
for(const [direction,layout] of [['reverse',workshop.course.layout],['forward','1df22863']]){
  const code=workshop.course.routeCode.replace('.reverse.','.'+direction+'.');
  const {event}=resolveRouteRef(code,{networkFor:networkForCampus,makeNetworkCourse});
  assert.equal(event.id,workshop.course.id);
  assert.equal(courseLayoutFingerprint(event),layout);
  assert.equal(event.gates.length,workshop.run.splits.length);
}
for (const {id, mapRevision} of mapDefinitions()) {
  for (const kind of ['official','designed']) {
    const path=new URL('../../assets/maps/'+id+'/'+kind+'.json',import.meta.url);
    let text;
    try { text=await readFile(path,'utf8'); }
    catch(e){ if(e.code==='ENOENT'&&kind==='designed') continue; throw e; }
    const snapshot=JSON.parse(text);
    assert.equal(snapshot.mapRevision,mapRevision);
    for (const course of snapshot.courses) for (const v of course.variants) {
      const {event}=resolveRouteRef(v.code,{coursesByCampus,networkFor:networkForCampus,makeNetworkCourse});
      assert.equal(event.gates.length,v.gates.length);
      rows.push([id,mapRevision,legacyGhostMapRevisions[id]===mapRevision,event.id,
        courseLayoutFingerprint(event),event.gates.length,v.name,kind==='designed'?v.code:'',v.direction,v.laps]);
    }
  }
}
const data=rows.map(row=>'{'+row.map(value=>JSON.stringify(value)).join(',')+'},\n').join('');
const out=new URL('../../src/race/playback_layouts.inc',import.meta.url);
if (process.argv.includes('--check')) assert.equal(await readFile(out,'utf8'),data);
else await writeFile(out,data);
console.log('Verified',rows.length,'course layouts and two workshop directions');
