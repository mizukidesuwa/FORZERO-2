import {StudioMesh} from '../preview.js';
import { Shape } from '../../src/core/shape.js';
import { emitParkBench } from '../../src/world/assets/street-furniture.js';
function finish(shape,name) {
  const mesh=new StudioMesh(shape);
  return [Object.assign(mesh,{colored:true,uv:true,material:0,name})];
}

export function original() {
  const scenery = new Shape();
  emitParkBench({x:0,z:0}, {scenery});
  return finish(scenery,'park-bench');
}

// Keep the 2.07 m footprint and +Z facing convention. No collision footprint.
export function courtyard(detail=true) {
  const body = new Shape();
  const enamel = '#255854', bronze = '#bc8951', dark = '#193f3f';
  const wood = ['#b6653f','#cf8050','#b97244','#be7145','#d28b55'];
  const slat = (p,size,color) => detail ? body.beveledBox(p,size,color,.16) : body.box(p,size,color);
  for (const x of [-.82,.82]) {
    // Splayed cast legs wrap underneath the seat. The lowest plates sit at y=0.
    for (const sign of [-1,1]) {
      const z = sign * .222;
      body.box([x,.015,z],[.135,.03,.116],dark);
      body.tube([x,.022,z],[x,.41,sign*.155],.035,.05,enamel,detail?8:4,false);
    }
    body.box([x,.397,0],[.103,.058,.54],dark);
    body.tube([x,.38,-.19],[x,.915,-.291],.046,.032,enamel,detail?8:4,true);
    if (!detail) continue;
    body.tube([x,.382,.16],[x,.672,.22],.025,.032,enamel,8,false);
    body.tube([x,.657,.221],[x,.657,-.248],.032,.032,enamel,8,true);
    slat([x,.689,-.012],[.10,.036,.45],wood[1]);
    for (const z of [.21,-.235]) body.tube([x,.658,z],[x,.697,z],.032,.032,bronze,8,true);
  }
  body.box([0,.336,.139],[1.63,.054,.053],dark);
  const n = detail ? 5 : 3;
  for (let i=0; i<n; i++) {
    const t=i/(n-1);
    slat([0,.453-.012*Math.sin(Math.PI*t),-.217+t*.434],[2.07,.054,.51/n-.009],wood[i]);
  }
  for (let i=0; i<3; i++) {
    const y=.616+.132*i, z=-.19-.025*i;
    slat([0,y,z],[2.07,.111,.058],wood[(i+2)%5]);
    if (detail) for (const x of [-.82,.82]) body.tube([x,y,z+.026],[x,y,z+.033],.012,.011,bronze,8,true);
  }
  return finish(body, detail ? 'courtyard-near' : 'courtyard-far');
}
