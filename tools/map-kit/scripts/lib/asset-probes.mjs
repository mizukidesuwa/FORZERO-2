import { Shape } from '../../src/core/shape.js';
import { emitCourtyardBench } from '../../src/world/assets/index.js';
import { createMapPackageScene } from '../../src/world/map-package-scene.js';
import { parseMapPackage } from '../../src/world/map-package-format.js';
import { exampleMap, inspectPlacement } from '../../src/ui/asset-inspection.js';
import { structureIssues } from '../../src/ui/asset-structure.js';

// Each scenario is independent, with a non-zero centre height to catch double lifting.
export function probeStructure(id) {
  const issues=[];
  let cases=0;
  for(const yaw of [0,Math.PI/4,Math.PI/2]) {
    if(id==='emitCourtyardBench') {
      const mesh=new Shape(),spec={id,x:10,z:12,yaw};
      emitCourtyardBench(spec,{scenery:mesh});
      issues.push(...structureIssues(spec,mesh,[],()=>0));
      cases++;
    }
    if(id==='park-bench'||id==='portal-crane') {
      const bench=id==='park-bench';
      const scenarios=bench?[-.1,0,.1].map(slope=>({slope})):[.5,1,2].map(scale=>({scale,slope:0}));
      for(const {slope,scale} of scenarios) {
        const map=exampleMap(id);
        const {minX,maxX}=map.bounds;
        const a=8+minX*slope,b=8+maxX*slope;
        map.terrain={...map.terrain,columns:2,rows:2,heights:[a,b,a,b]};
        Object.assign(map.assets[0],{yaw,z:32},bench?{}:{collides:true,scale});
        const pack=parseMapPackage(JSON.stringify(map)), spec=pack.assets[0];
        const scene=createMapPackageScene(pack);
        const {report,solids}=inspectPlacement(scene,0,spec);
        issues.push(...report.issues.map(issue=>({...issue,input:{...issue.input,slope}})));
        if(!bench) {
          for(const [x,z,blocked] of [[spec.x,spec.z,false],...solids.map(f=>[f.x,f.z,true])]) {
            const hit=Boolean(scene.provider.buildingAt(x,z,0));
            if(hit!==blocked) issues.push({code:'PASSAGE',asset:id,part:blocked?'pad':'centre',input:{...spec,x,z},
              actual:hit,expected:blocked,hint:'四处支脚应阻挡，中央通道应留空。'});
          }
        }
        cases++;
      }
    }
  }
  return {cases,issues};
}
