// node tools/ride-v8/grades.mjs
// Sample the live 6.x providers. Read only the public course data in this project.
import '../../../FORZERO-6/src/world/bundled-maps.js';
import {setActiveCampus} from '../../../FORZERO-6/src/core/state.js';
import {buildRidingScene} from '../../../FORZERO-6/src/world/scene-builder.js';
import {getCampusProvider} from '../../../FORZERO-6/src/world/registry.js';
import {mkdirSync, readFileSync, writeFileSync} from 'node:fs';
import {resolve} from 'node:path';

const root=resolve(import.meta.dirname,'../..');
const result=[];
for(const campus of ['tai-tam-tuk','bloomsbury','yuehai','shunde','shunde2','gdut','whut','zzu']) {
  setActiveCampus(campus);
  buildRidingScene(campus);
  const query=getCampusProvider(campus);
  const {mapRevision,courses}=JSON.parse(readFileSync(resolve(root,'assets/maps',campus,'official.json'),'utf8'));
  const samples=[];
  for(const course of courses) for(const variant of course.variants) {
    for(const {x,z,fx,fz,height} of variant.gates) {
      const yaw=Math.atan2(fz,fx);
      samples.push([x,height,z,yaw,query.rideElevation(x,z),query.riderGrade([x,height,z],yaw)]);
    }
  }
  result.push({campus,mapRevision,samples});
}
mkdirSync(resolve(root,'build'),{recursive:true});
writeFileSync(resolve(root,'build/drive-grades.json'),JSON.stringify(result));
console.log('Recorded',result.reduce((n,r)=>n+r.samples.length,0),'gate samples');
