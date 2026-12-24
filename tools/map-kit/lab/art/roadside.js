// @ts-check
import { Shape } from '../../src/core/shape.js';
import { StudioMesh } from '../preview.js';
import { courtyard } from './bench.js';

/** @param {Shape} shape @param {string} name */
function finish(shape,name) {
  return [Object.assign(new StudioMesh(shape),{colored:true,uv:true,material:0,name})];
}

// A single two-sided board. The placement retains the authored spacing and
// direction even when riding the route in reverse.
function chevron() {
  const shape=new Shape();
  const enamel='#174147',rim='#efb553',steel='#7d908e',night='#0d2934';
  shape.box([0,.55,0],[.077,1.1,.077],steel);
  shape.box([0,.065,0],[.15,.13,.14],enamel);
  for(const y of [.72,.86]) shape.box([0,y,0],[.09,.058,.09],rim);
  shape.beveledBox([0,1.32,0],[1.04,.62,.072],rim,.1);
  shape.box([0,1.32,0],[.978,.56,.083],night);
  for(const face of [-1,1]) {
    const normal=[0,0,face];
    for(const dx of [-.175,.175]) {
      for(const side of [-1,1]) {
        const points=[[.158,0],[.019,0],[-.163,.212],[-.024,.212]]
          .map(([u,h])=>[dx+u,1.32+h*side,face*.044]);
        if(face===side)points.reverse();
        shape.quad(points[0],points[1],points[2],points[3],'#ffcc49',normal);
      }
    }
  }
  return finish(shape,'reservoir-chevron');
}

// +X projects over the pavement. Keep the bulb centred on the game's
// original light site at [.80, 3.527, 0].
function lantern() {
  const shape=new Shape();
  const enamel='#28575a', bronze='#c68848', shadow='#203b45';
  shape.tube([0,0,0],[0,.18,0],.14,.111,shadow,8);
  shape.tube([0,.18,0],[0,.58,0],.105,.072,enamel,8,false);
  shape.tube([0,.58,0],[0,3.55,0],.064,.047,enamel,7,false);
  for(const [y,r] of [[.19,.114],[.58,.08],[3.11,.07],[3.55,.066]]) {
    shape.tube([0,y-.021,0],[0,y+.021,0],r,r,bronze,8);
  }
  shape.tube([0,3.14,0],[.41,3.55,0],.032,.03,shadow,5,false);
  shape.tube([0,3.51,0],[.46,3.69,0],.048,.042,enamel,6,false);
  shape.tube([.44,3.69,0],[.8,3.69,0],.042,.037,enamel,6,false);
  shape.beveledBox([.8,3.63,0],[.43,.12,.25],enamel,.15);
  shape.box([.8,3.569,0],[.38,.02,.21],bronze);
  shape.box([.8,3.543,0],[.31,.032,.175],'#fff1c3');
  return finish(shape,'reservoir-lantern');
}

export const designs=Object.freeze({
  'road-chevron':chevron,
  'street-lamp':lantern,
  'park-bench':()=>courtyard(),
});

// Per-prototype envelopes in metres. Single models are merged into the
// static scene buffers. The editor keeps full precision through placement.
export const dimensions=Object.freeze({
  'road-chevron':{min:[-.53,0,-.09],max:[.53,1.66,.09],width:1.04,faces:180,forward:'+Z'},
  'street-lamp':{min:[-.16,0,-.16],max:[1.04,3.78,.16],width:1.155,faces:440,forward:'+X'},
  'park-bench':{min:[-1.04,0,-.4],max:[1.04,1.03,.36],width:2.07,faces:1250,forward:'+Z'},
});
