// @ts-check
import { faceNormal, localFrame, localModel } from './local-model.js';
import { placement, transform } from '../../core/math.js';
import { streetTreeBedStyle } from '../../data/map-authoring.js';
import { speedBumpStyle } from '../../data/campus-survey.js';

/** 黄黑橡胶减速带。分块顶面沿车行方向拱起，两端用深色侧板封边。
 * @param {{x:number,y:number,z:number,dx:number,dz:number,tiles:number}} spec
 * @param {{pavement:Pick<import('../../core/shape.js').Shape,'quad'|'triangle'>}} sinks */
export function emitSpeedBump({x,y,z,dx,dz,tiles},{pavement}) {
  const {block,length,profile,dark,yellow}=speedBumpStyle;
  const step=length/(profile.length-1);
  const {p,direction}=localFrame({x,y,z,yaw:-Math.atan2(dz,dx)});
  /** @param {number} i @param {number} k */
  const vertex=(i,k)=>p(i*step-length/2,profile[i],k*block);
  for(let i=1;i<profile.length;i++){
    const slope=(profile[i]-profile[i-1])/step;
    const up=1/Math.hypot(1,slope);
    const normal=direction(-slope*up,up,0);
    for(let k=-tiles;k<tiles;k++) {
      pavement.quad(vertex(i-1,k),vertex(i-1,k+1),vertex(i,k+1),vertex(i,k),k%2?dark:yellow,normal);
    }
    for(const sign of [-1,1]){
      const k=sign*tiles,a=vertex(i-1,k),b=vertex(i,k);
      pavement.triangle(p(0,0,k*block),sign>0?b:a,sign>0?a:b,dark,direction(0,0,sign));
    }
  }
}

/** @param {{x:number,z:number,yaw:number}} spec
 * @param {{scenery:FurnitureBoxSink,footprint?:(x:number,z:number,w:number,d:number,yaw:number,h:number)=>void}} sinks */
export function emitCampusPortal({x,z,yaw},{scenery,footprint}) {
  const pose=placement([x,0,z],0,yaw);
  for(const u of [-3.72,3.72]){
    const [px,,pz]=transform(pose,[u,0,0]);
    scenery.box([px,.84,pz],[1.20,1.68,1.13],'#97958a',yaw);
    scenery.box([px,1.71,pz],[1.30,.105,1.25],'#bbb6aa',yaw);
    scenery.box([px,2.30,pz],[.44,1.23,.56],'#41675e',yaw);
    footprint?.(px,pz,1.2,1.13,yaw,3.0);
  }
  scenery.box([x,3.10,z],[8.15,.44,.82],'#41675e',yaw);
  scenery.box([x,3.35,z],[8.30,.09,.94],'#c5b596',yaw);
}

/** @param {{x:number,z:number,yaw:number,includeTree?:boolean}} spec
 * @param {{scenery:Pick<import('../../core/shape.js').Shape,'box'|'tube'|'triangle'>,footprint?:(x:number,z:number,w:number,d:number,yaw:number,h:number)=>void}} sinks */
export function emitStreetTreeBed({x,z,yaw,includeTree=true},{scenery,footprint}) {
  const {length,width,rim,soil,planting}=streetTreeBedStyle;
  const pose=placement([x,0,z],0,yaw);
  /** @param {number} u @param {number} y @param {number} v */
  const point=(u,y,v)=>transform(pose,[u,y,v]);
  scenery.box(point(0,.115,0),[length,.22,width],rim,yaw);
  scenery.box(point(0,.226,0),[length-.17,.028,width-.17],soil,yaw);
  for(const u of [-.83,.83]){
    scenery.box(point(u,.255,0),[.40,.095,width-.30],planting,yaw);
    for(const v of [-.31,.26]) scenery.box(point(u+.06,.317,v),[.12,.044,.14],'#d9ba90',yaw);
  }
  if(includeTree){
    scenery.tube(point(0,.22,0),point(.08,3,0),.14,.085,'#77634e',7);
    for(const [u,h,v,r] of [[0,3.32,0,1.34],[-.77,3.02,.32,.80],[.70,3.12,-.36,.92]]){
      const top=point(u,h+r*.76,v),bottom=point(u,h-r*.55,v);
      for(let i=0;i<7;i++){
        const a=i*2*Math.PI/7,b=(i+1)*2*Math.PI/7;
        const p=point(u+r*Math.cos(a),h,v+r*.80*Math.sin(a)),q=point(u+r*Math.cos(b),h,v+r*.80*Math.sin(b));
        scenery.triangle(top,q,p,i%2?'#789157':'#6b8653',[.2,.9,.15]);
        scenery.triangle(bottom,p,q,'#59734b',[0,-.5,.4]);
      }
    }
  }
  footprint?.(x,z,length,width,yaw,.24);
}

/**
 * @typedef {Pick<import('../../core/shape.js').Shape,'box'>} FurnitureBoxSink
 */

/**
 * Emit a wooden park bench with dark metal legs and three backrest slats.
 * @param {{ x: number, z: number, y?: number, yaw?: number }} spec
 * @param {{ scenery: FurnitureBoxSink, groundAt?:(x:number,z:number)=>number }} sinks
 */
export function emitParkBench({ x, z, y = 0, yaw = 0 }, { scenery, groundAt }) {
  // Keep the timbers level while each foot meets all four of its contacts.
  const {ground} = localFrame({x,z,yaw});
  const feet = [-.79, .79].map(d => {
    const contacts = [];
    for (const u of [d - .05, d + .05]) for (const v of [-.29, .29]) {
      contacts.push(ground(u,v,groundAt));
    }
    return { d, low: Math.min(...contacts), high: Math.max(...contacts) };
  });
  const base = Math.max(...feet.map(f => f.high));
  const m = placement([x, y + base, z], 0, yaw);
  /**
   * @param {readonly [number, number, number]} p
   * @param {readonly [number, number, number]} size
   * @param {string} color
   */
  const box = (p, size, color) => scenery.box(transform(m, p), size, color, yaw);
  for (const { d, low } of feet) {
    const extension = base - low;
    box([d, .235 - extension*.5, 0], [.10, .47 + extension, .58], '#3f5145');
    box([d, .59, -.23], [.075, .67, .072], '#3c4b3f');
  }
  for (let i = 0; i < 5; i++) box([0, .451, -.245 + i * .112], [2.07, .078, .088], i % 2 ? '#b88755' : '#c68c59');
  for (let i = 0; i < 3; i++) box([0, .65 + i * .14, -.25], [2.07, .102, .069], '#ab784d');
}

/**
 * Tapered hatch markings at the end of a wider, paved connector.
 * @param {{count:number,step:number,inner:number,outer:number,width:number,color:string}} spec
 * @param {{scenery:Pick<import('../../core/shape.js').Shape,'quad'>, point:(d:number,lateral:number)=>number[]}} sinks
 */
export function emitMergeHatching({ count, step, inner, outer, width, color }, { scenery, point }) {
  for (const side of [-1, 1]) for (let i = 0; i < count; i++) {
    const d = (i + .35) * step, span = (outer - inner) * (1 - i / count);
    const a = side * outer, b = side * (outer - span);
    const edge = [point(d, a), point(d + width, a), point(d + width + span, b), point(d + span, b)];
    if (side > 0) edge.reverse();
    scenery.quad(edge[0], edge[1], edge[2], edge[3], color);
  }
}

/**
 * Seat facing local +Z. Reverse the layout for the existing UCL garden pairs.
 * @param {{ x: number, z: number, yaw?: number, reverse?:boolean }} spec
 * @param {{ scenery: FurnitureBoxSink }} sinks
 */
export function emitCourtyardBench({ x, z, yaw = 0, reverse = false }, sinks) {
  const {box}=localModel({x,z,yaw},sinks);
  const sign=reverse?-1:1;
  for (const side of [-.72, .72]) box([sign*side,.27,0], [.12, .54, .54], '#46564e');
  for (let i = 0; i < 4; i++) box([0,.47,sign*(-.19+i*.125)], [1.95, .08, .09], i % 2 ? '#b78455' : '#c3925e');
  box([0,.75,sign*-.21], [1.95, .08, .08], '#a6754e');
}

/**
 * Emit a bordered courtyard planter bed over an infill paving slab.
 * @param {{ x: number, z: number, width: number, depth: number, paving: string, planter: string }} spec
 * @param {{ pavement: FurnitureBoxSink, scenery: FurnitureBoxSink }} sinks
 */
export function emitPlanter({ x, z, width, depth, paving, planter }, { pavement, scenery }) {
  pavement.box([x, .035, z], [width, .07, depth], paving);
  scenery.box([x, .19, z - depth * .47], [width, .30, .18], planter);
  scenery.box([x, .19, z + depth * .47], [width, .30, .18], planter);
  scenery.box([x - width * .47, .19, z], [.18, .30, depth], planter);
  scenery.box([x + width * .47, .19, z], [.18, .30, depth], planter);
}

/**
 * Emit a capped trail/shortcut warning bollard post at elevated terrain height `y`.
 * @param {{ x: number, y: number, z: number, firm?: boolean }} spec
 * @param {{ masonry: FurnitureBoxSink }} sinks
 */
export function emitTrailPost({ x, y, z, firm = true }, { masonry }) {
  masonry.box([x, y + .46, z], [.50, .92, .50], firm ? '#b6a88d' : '#7d6850');
  masonry.box([x, y + .96, z], [.56, .12, .56], '#d96b43');
}

/**
 * Emit a bilingual roadside direction sign facing approaching riders.
 * @param {{ x: number, y: number, z: number, yaw: number, title: string, subtitle: string }} spec
 * @param {{ scenery: FurnitureBoxSink, namedSign: typeof import('../geometry.js').namedSign,
 *   plate: typeof import('../geometry.js').plate }} sinks
 */
export function emitParkDirectionSign({ x, y, z, yaw, title, subtitle }, { scenery, namedSign, plate }) {
  const width = 4.35, height = .85, top = 2.95;
  const centerY = y + top - height / 2;
  const dx = Math.cos(yaw), dz = -Math.sin(yaw);
  for (const u of [-1.53, 1.53]) {
    scenery.box([x + u * dx, y + 1.18, z + u * dz], [.12, 2.52, .12], '#657365', yaw);
  }
  scenery.box([x, centerY, z], [width + .12, height + .12, .11], '#d5d2a1', yaw);
  const lift = .061;
  plate(namedSign(title, subtitle, '#173d39', '#fff3d5'),
    [x + Math.sin(yaw) * lift, centerY, z + Math.cos(yaw) * lift], width, height, yaw);
}

/**
 * Freestanding bicycle parking. The occupied rack, including the two posts,
 * is the only ground footprint. The projecting roof is overhead.
 * @param {import('./local-model.js').Site} spec
 * @param {{scenery:Pick<import('../../core/shape.js').Shape,'box'|'quad'|'tube'>,footprint?:import('./local-model.js').Footprint}} sinks
 */
export function emitCycleShelter(spec,sinks) {
  const {scenery}=sinks;
  const {p,box,solid,k,direction}=localModel(spec,sinks);
  const metal='#575f5b',rubber='#333934';
  box([0,.07,0],[6.4,.14,2.12],'#968f81');
  solid(0,0,6.4,2.12,2.52);
  for(const x of [-3,3]){
    box([x,1.32,-.78],[.16,2.64,.15],metal);
    scenery.tube(p(x,1.83,-.78),p(x,2.47,.83),.058*k,.058*k,metal,4,false);
  }
  box([0,.48,-.75],[6.14,.12,.12],metal);
  box([0,2.56,0],[6.74,.22,2.83],'#688e87');
  for(const side of [-1,1])box([0,2.55,side*1.41],[6.87,.25,.084],'#c0c4b5');
  for(const [i,paint] of ['#cf7745','#dbab43','#498887','#9db0b8','#4e878b','#d09844'].entries()) {
    const u=(i-2.5)*.95;
    for(const z of [-.55,.55]) {
      /** @param {number} n @param {number} r */
      const rim=(n,r)=>p(u,.465+r*Math.cos(n*Math.PI/6),z+r*Math.sin(n*Math.PI/6));
      for(let j=0;j<12;j++) {
        const a=rim(j,.32),b=rim(j+1,.32),c=rim(j+1,.27),d=rim(j,.27);
        scenery.quad(a,b,c,d,rubber,direction(1,0,0));
        scenery.quad(d,c,b,a,rubber,direction(-1,0,0));
      }
    }
    const hub=p(u,.465,-.55),stem=p(u,1.09,-.4),pedal=p(u,.48,.05),seat=p(u,1,.17);
    for(const [a,b] of [[hub,stem],[stem,pedal],[pedal,seat],[stem,seat],[seat,p(u,.465,.55)]])
      scenery.tube(a,b,.033*k,.033*k,paint,4,false);
    box([u,1.13,-.41],[.52,.061,.09],metal);
    box([u,1.04,.18],[.17,.083,.26],rubber);
  }
}

/** @type {Record<string,[number,number,number]>} */
export const transitFootprints={stop:[8,2.6,3.5],parking:[11,2.6,1.5],shops:[22,9,6.25],fence:[12,.32,1.6]};

/** @typedef {Pick<import('../../core/shape.js').Shape,'box'|'quad'|'tube'>} BayMesh */

/** The parking slab is the only solid. Keep the wheels on its upper face
 * and the full silhouette inside the bay, including the scooter handles.
 * @param {ReturnType<typeof localModel>} frame @param {BayMesh} mesh @param {string} accent */
function parkingBay({p,box,k},mesh,accent) {
  const tyre='#2e3941', rim='#b4bdbe', window='#395966', pillar='#293e4a';
  box([0,.045,0],[11,.09,2.6],'#939b96');
  for (const u of [-5.32,-1.15,3.09,5.31]) box([u,.094,0],[.07,.012,2.23],'#e5dfc7');
  for (const [i,paint] of [accent,'#eee6cf'].entries()) {
    const x=-3.25+4.25*i;
    box([x,.39,0],[3.76,.22,1.47],tyre);
    box([x,.666,0],[3.85,.432,1.64],paint);
    // Windshield and side windows share the sloping cabin edges.
    const back=x-1.41, nose=x+1.19, tail=x-(i ? .86 : 1.14), front=x+.58;
    const rings=[[back,tail],[x-.22,x-.22],[x-.11,x-.11],[nose,front]].map(([lo,hi])=>[
      p(lo,.882,-.788),p(hi,1.377,-.656),p(hi,1.377,.656),p(lo,.882,.788)
    ]);
    for(let j=0;j<rings.length;j++){
      const ring=rings[j];
      if(j===0||j===rings.length-1) {
        const [a,b,c,d]=j===0?[...ring].reverse():ring;
        mesh.quad(a,b,c,d,window,faceNormal(a,b,c));
      }
      if(!j)continue;
      const prev=rings[j-1];
      for(const s of [0,2]){
        const [a,b,c,d]=[prev[s],prev[s+1],ring[s+1],ring[s]];
        mesh.quad(a,b,c,d,j===2?pillar:window,faceNormal(a,b,c));
      }
    }
    box([(tail+front)/2,1.418,0],[front-tail+.08,.084,1.365],paint);
    for(const side of [-1,1]) {
      for(const axle of [x-1.19,x+1.19]) {
        mesh.tube(p(axle,.373,side*.676),p(axle,.373,side*.85),.283*k,.283*k,tyre,8);
        mesh.tube(p(axle,.373,side*.85),p(axle,.373,side*.87),.16*k,.15*k,rim,6);
      }
      box([x+1.913,.735,side*.591],[.065,.131,.36],'#fff1c5');
      box([x-1.913,.719,side*.604],[.068,.165,.33],'#ba4839');
    }
    box([x+1.928,.622,0],[.032,.18,.64],pillar);
  }
  for(const u of [3.75,4.6]) {
    for(const v of [-.59,.59]) mesh.tube(p(u-.084,.308,v),p(u+.084,.308,v),.218*k,.218*k,tyre,8);
    box([u,.51,-.09],[.4,.239,1.24],u<4?accent:'#d2913f');
    box([u,.84,.48],[.15,.79,.15],tyre);
    box([u,1.24,.48],[.62,.09,.11],pillar);
    box([u,.733,-.32],[.44,.21,.72],tyre);
  }
}

/** Small street modules. The occupied pavement is one footprint per bay.
 * @param {import('./local-model.js').Site & {mode:string,accent:string,index:number}} spec
 * @param {{scenery:BayMesh,footprint?:import('./local-model.js').Footprint}} sinks
 */
export function emitTransitBay(spec,sinks) {
  const frame=localModel(spec,sinks), {box,solid}=frame;
  const {accent,mode,index}=spec;
  if(transitFootprints[mode]) solid(0,0,...transitFootprints[mode]);
  const dark='#364958',light='#f6eacf',glass='#60929b',steel='#596467';
  if(mode==='stop') {
    box([0,.09,0],[8,.18,2.6],'#b6b1a3');
    for(const x of [-2.7,0,2.7]) box([x,1.48,.92],[.12,2.96,.15],steel);
    box([0,1.56,.94],[5.35,1.79,.07],glass);
    box([0,1.86,.86],[5.35,.17,.06],light);
    box([0,2.99,0],[6.6,.18,2.55],accent);
    box([0,2.84,-1.23],[6.6,.13,.09],light);
    box([0,.4,.4],[3.4,.46,.39],dark);
    box([0,.66,.38],[3.65,.10,.62],'#c78851');
    box([-3.6,1.67,-.81],[.11,3.34,.11],steel);
    box([-3.6,2.9,-.81],[.19,.99,.83],accent);
    box([-3.6,2.98,-.81],[.21,.38,.59],light);
    box([-3.6,1.71,-.81],[.14,1,.65],light);
    for(let i=0;i<4;i++) box([-3.6,1.41+.18*i,-.81],[.17,.06,.5],i%2?dark:accent);
  } else if(mode==='parking') {
    parkingBay(frame,sinks.scenery,accent);
  } else if(mode==='shops') {
    box([0,3,0],[22,6,9],'#c9b69a');
    box([0,6.1,0],[22.4,.24,9.5],light);
    for(let i=-1;i<=1;i++) {
      box([i*7,1.51,-4.54],[6.5,2.95,.14],dark);
      box([i*7,2,-4.62],[5.9,1.65,.08],glass);
      box([i*7,3.25,-5.12],[7,.49,1.65],i?accent:'#cf7549');
      box([i*7,4.79,-4.52],[5.66,1.18,.11],glass);
      for(const u of [-1,1]) box([i*7+u,4.79,-4.6],[.12,1.25,.1],light);
    }
  } else if(mode==='fence') {
    for(const x of [-6,-3,0,3,6]) box([x,.8,0],[.24,1.6,.32],'#b8b19d');
    for(const y of [.21,.85,1.34]) box([0,y,0],[12,.12,.15],steel);
  } else {
    const h=15+index*17%32;
    box([0,h/2,0],[28,h,19],index%2?'#a3b4b6':'#bdbab3');
    box([3,h+1,0],[13,2,10],'#9facae');
    for(let y=4;y<h;y+=5) box([0,y,-9.55],[25,1.81,.16],'#7f979e');
  }
}
