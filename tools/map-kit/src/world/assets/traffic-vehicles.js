// @ts-check
import { tint } from '../../core/math.js';

/**
 * @typedef {{ box: Function, tube: Function, vertices?: number[] }} VehicleShapeSink
 */

/**
 * FZMS v3 keeps the mesh layout and the signal variants. Only traffic
 * lenses opt into UV.y 4 (running lights) or 5 (tail and brake lights).
 * Transformed scenery sinks do not expose a traffic vertex buffer.
 * @param {VehicleShapeSink} shape
 * @param {number[]} p
 * @param {number[]} size
 * @param {boolean} front
 */
function lens(shape,p,size,front,color=front?'#fff1ca':'#c32c32') {
  const v=shape.vertices, start=v?.length??0;
  shape.box(p,size,color);
  if(v) for(let i=start+10;i<v.length;i+=11) v[i]=front?4:5;
}

/** @param {VehicleShapeSink} shape @param {number} x @param {number} z @param {number} r */
function wheel(shape,x,z,r) {
  const s=Math.sign(z);
  shape.tube([x,r,z-s*.18],[x,r,z],r,r,'#21262c',12);
  shape.tube([x,r,z],[x,r,z+s*.017],r*.62,r*.62,'#acb6b7',12);
  shape.tube([x,r,z+s*.017],[x,r,z+s*.028],r*.30,r*.30,'#475361',8);
}

/** @param {VehicleShapeSink} shape @param {string} paint @param {boolean} upper */
function busBody(shape,paint,upper) {
  const l=upper?4.55:4.04,w=upper?1.137:1.13,h=upper?3.76:2.60;
  const kerb=upper?-1:1,axle=l*.565,glass='#304656',trim='#1e2933';
  const stripe=upper?'#891b26':'#277a83';
  // The inset chassis leaves the tread exposed under the painted skirts.
  shape.box([0,.47,0],[2*l-.10,.54,2*w-.45],trim);
  shape.box([0,(h+.82)/2,0],[2*l,h-.82,2*w],paint);
  shape.box([0,h-.02,0],[2*l-.04,.094,2*w+.02],upper?paint:'#d4dcda');
  if(!upper) shape.box([-.38,h+.098,0],[2.7,.136,1.65],'#b1bfbe');
  for(const side of [-1,1]) {
    /** @type {(x:number,y:number,a:number,b:number,depth:number,color:string)=>void} */
    const sideBox=(x,y,a,b,depth,color)=>
      shape.box([x,y,side*(w+depth)],[a,b,.018],color);
    for(const [left,right] of [[-l,-axle-.43],[-axle+.43,axle-.43],[axle+.43,l]]) {
      shape.box([(left+right)/2,.55,side*(w-.11)],[right-left,.54,.22],paint);
      sideBox((left+right)/2,.35,right-left,.12,.002,stripe);
    }
    for(const x of [-axle,axle]) {
      wheel(shape,x,side*(w+.02),.392);
      shape.box([x,.772,side*(w-.11)],[.86,.096,.22],trim);
    }
    sideBox(0,1.015,2*l,.082,.010,stripe);
    const count=upper?7:6,span=(2*l-.14)/count;
    for(const y of upper?[1.664,3.014]:[1.745]) {
      sideBox(0,y,2*l-.11,.936,.009,trim);
      for(let i=0;i<count;i++)
        sideBox(-l+.07+(i+.5)*span,y,span-.068,.848,.024,glass);
    }
    if(side===kerb) for(const x of [l-.72,-.58]) {
      sideBox(x,1.267,1.13,1.994,.04,trim);
      for(const d of [-1,1]) {
        sideBox(x+.269*d,1.29,.479,1.811,.054,glass);
        sideBox(x+.269*d,.85,.48,.052,.065,trim);
      }
      sideBox(x,.306,1.04,.041,.065,'#f2bc56');
    }
    // Front and rear faces. Keep the upper route display clear of the glazing.
    const front=side>0;
    shape.box([l*side,.54,0],[.03,.56,2*w],paint);
    shape.box([(l+.025)*side,.335,0],[.045,.143,2*w],trim);
    shape.box([(l+.015)*side,1.606,0],[.044,front?1.182:.914,2*w-.12],glass);
    if(upper) shape.box([(l+.015)*side,3.01,0],[.045,.901,2*w-.125],glass);
    if(front) {
      shape.box([l+.041,1.61,.16],[.018,1.19,.046],trim);
      shape.box([l+.028,2.367,0],[.064,.32,1.68],trim);
      for(let j=0;j<3;j++) shape.box([l+.063,2.368,.50-.14*j],[.006,.125,.086],'#ecae46');
    } else {
      for(let j=0;j<3;j++) shape.box([-l-.022,.70+j*.087,0],[.03,.035,1.15],trim);
    }
    for(const edge of [-1,1]) {
      shape.box([side*(l+.022),.656,edge*.88],[.038,.252,.422],trim);
      lens(shape,[side*(l+.052),.66,edge*.868],[.038,front?.132:.193,.274],front);
      shape.box([side*(l+.052),.66,edge*1.052],[.036,.132,.064],'#f0a240');
    }
    shape.box([side*(l+.056),.465,0],[.032,.129,.491],front?'#edf2ee':'#f3c252');
  }
}

/** @param {VehicleShapeSink} shape @param {string} paint */
function cabBody(shape,paint) {
  const trim='#21252b',chrome='#a2adb0',glass='#405460';
  shape.box([0,.635,0],[4.354,.606,1.788],paint);
  shape.box([-.32,1.227,0],[2.857,.677,1.635],glass);
  shape.box([-.32,1.59,0],[2.875,.118,1.70],paint);
  for(const x of [-1.704,-.736,.216,1.06]) shape.box([x,1.231,0],[.104,.632,1.655],paint);
  shape.box([.51,1.721,0],[.309,.143,.647],'#f2bf40');
  shape.box([.68,1.719,0],[.035,.072,.466],trim);
  shape.box([2.19,.651,0],[.068,.528,.844],chrome);
  shape.box([2.224,.651,0],[.018,.467,.736],trim);
  for(let i=-3;i<=3;i++) shape.box([2.239,.65,i*.103],[.013,.409,.022],chrome);
  for(const side of [-1,1]) {
    for(const x of [-1.458,1.458]) wheel(shape,x,.922*side,.323);
    for(const x of [-1.475,-.503,.457]) shape.box([x,.827,side*.896],[.151,.032,.026],chrome);
    shape.box([.914,1.033,.897*side],[.178,.124,.121],paint);
    shape.box([2.181*side,.322,0],[.094,.129,1.798],chrome);
    lens(shape,[2.185,.692,side*.646],[.083,.173,.209],true);
    lens(shape,[-2.185,.653,side*.766],[.068,.273,.124],false);
  }
  shape.box([-2.196,.584,0],[.042,.142,.49],'#f5c958');
}

/**
 * Emit a London cab or double-decker bus mesh into `scenery` at `[0, 0, 0]`.
 * @param {{ kind: 'cab' | 'bus' | string, detail?: boolean }} spec
 * @param {{ scenery: VehicleShapeSink }} sinks
 */
export function emitLondonTrafficVehicle({ kind, detail = true }, { scenery }) {
  const bus = kind === 'bus';
  const length = bus ? 9.3 : 4.5, width = bus ? 2.4 : 1.92;
  const body = bus ? '#b52430' : '#25292e';
  const glass = '#465761';
  if(detail) return bus?busBody(scenery,body,true):cabBody(scenery,body);
  scenery.box([0, .58, 0], [length, .76, width], body);
  if (bus) {
    scenery.box([0, 2.33, 0], [length * .98, 2.87, width * .99], body);
    for (const y of [1.6, 3.05]) scenery.box([0, y, 0], [length * .985, .67, width], glass);
  } else {
    scenery.box([-.33, 1.24, 0], [2.64, .64, 1.76], glass);
    scenery.box([-.40, 1.59, 0], [2.62, .16, 1.76], body);
    scenery.box([.36, 1.73, 0], [.31, .14, .61], '#ecc469');
  }
  for (const side of [-1, 1]) {
    scenery.box([side * length * .32, .28, 0], [.54, .56, width], '#24262a');
  }
}

/**
 * Emit a Shenzhen city sedan or transit bus mesh into `shape`.
 * @param {{ paint: string, bus?: boolean, detail?: boolean }} spec
 * @param {{ shape: VehicleShapeSink }} sinks
 */
export function emitCityTrafficVehicle({ paint, bus = false, detail = true }, { shape }) {
  if(bus && detail) return busBody(shape,paint,false);
  const w = bus ? 2.19 : 1.58, l = bus ? 7.9 : 3.78, top = bus ? 2.49 : 1.24;
  shape.box([0, top * .50, 0], [l, top * .73, w], paint);
  shape.box([-.09, top * .82, 0], [l * (bus ? .92 : .53), top * .34, w * .94], '#4e7680');
  shape.box([-.05, top * .989, 0], [l * (bus ? .98 : .53), .085, w * .96], tint(paint, 1.10));
  if (!detail) {
    shape.box([l*.505, .61, 0],[.08,.21,w*.86],'#fff1b6');
    shape.box([-l*.505, .61, 0],[.08,.21,w*.86],'#e64a32');
    return;
  }
  for (const x of [-l * .29, l * .30]) for (const side of [-1, 1]) {
    shape.tube([x, .30, side * w * .42], [x, .30, side * w * .528], .285, .285, '#363e3d', 9);
  }
  for (const x of [-l * .507, l * .507]) for (const side of [-1, 1]) {
    lens(shape,[x,.55,w*side*.303],[.058,.10,.22],x>0,x<0?'#cf6552':'#ede8bd');
  }
}

/**
 * Emit an open-canopy park sightseeing shuttle mesh into `shape`.
 * @param {{ paint: string }} spec
 * @param {{ shape: VehicleShapeSink }} sinks
 */
export function emitParkShuttleVehicle({ paint }, { shape }) {
  const l = 3.75, w = 1.42;
  shape.box([0, .42, 0], [l, .34, w], paint);
  shape.box([.25, .84, 0], [l * .68, .46, w * .84], '#e6dec6');
  shape.box([1.48, .76, 0], [.52, .36, w * .92], '#4e6d74');
  shape.box([-.05, 1.80, 0], [l * .84, .09, w * .94], '#f2ede0');
  for (const x of [-1.25, 1.25]) for (const z of [-.58, .58]) shape.box([x, 1.18, z], [.08, 1.22, .08], '#3c4743');
  for (const x of [-1.18, 1.18]) for (const side of [-1, 1]) wheel(shape,x,side*.725,.255);
  for (const x of [-l * .505, l * .505]) for (const side of [-1, 1]) lens(shape,[x,.44,side*w*.32],[.048,.10,.20],x>0);
}

/**
 * Geometry in metres, +X is forward. Pedal phases share the same axle,
 * wheelbase and saddle. Distant silhouettes omit spokes and small fittings.
 * @param {{kind:string,paint:string,detail?:boolean,phase?:number}} spec
 * @param {{shape:Pick<import('../../core/shape.js').Shape,'tube'|'box'|'ellipsoid'>}} sinks
 */
export function emitCampusCommuter({kind,paint,detail=true,phase=1},{shape}) {
  if(kind==='shuttle'||kind==='service'||kind==='car') {
    if(detail && kind==='shuttle') return emitParkShuttleVehicle({paint},{shape});
    if(detail && kind==='car') return emitCityTrafficVehicle({paint},{shape});
    const service=kind==='service',l=service?2.62:3.76,w=service?1.28:1.48;
    shape.box([0,.48,0],[l,.68,w],paint);
    shape.box([service?.59:0,1.13,0],[service?.9:l*.73,.82,w*.88],'#4b6a73');
    shape.box([service?.59:0,1.59,0],[service?1.12:l*.82,.11,w*.96],'#f3ecd6');
    if(detail) {
      shape.box([-.53,.83,0],[1.4,.48,1.14],'#738579');
      for(const x of [-.86,.87]) for(const s of [-1,1]) {
        shape.tube([x,.28,s*.48],[x,.28,s*.69],.28,.28,'#333236',8);
        lens(shape,[Math.sign(x)*1.32,.61,s*.42],[.05,.13,.22],x>0);
      }
    }
    return;
  }
  const electric=kind==='ebike',shared=kind==='shared';
  const frame=shared?'#efb323':electric?'#4b999f':'#33495f';
  const wheel=electric?.275:.331,tyre=electric?.054:.032,skin='#cf9370',pants='#28384d';
  /** @param {number[]} a @param {number[]} b @param {number} r @param {string} color */
  const bar=(a,b,r,color)=>shape.tube(a,b,r,r,color,detail?5:3,false);
  for(const x of [-.56,.56]) {
    if(!detail) { shape.tube([x,wheel,-.045],[x,wheel,.045],wheel,wheel,'#273843',5);continue; }
    /** @param {number} i */
    const rim=i=>[x+(wheel-tyre)*Math.cos(i*Math.PI/6),wheel+(wheel-tyre)*Math.sin(i*Math.PI/6),0];
    for(let i=0;i<12;i++) {
      bar(rim(i),rim(i+1),tyre,'#272e38');
      if(i%3===0) bar([x,wheel,0],rim(phase<0?i+1:i),.012,'#abb6af');
    }
  }
  const rear=[-.56,wheel,0],drive=[-.03,.34,0],saddle=[-.22,.91,0],stem=[.42,1,0];
  if(!detail) {
    bar(rear,stem,.092,frame);
    bar([.56,wheel,0],stem,.052,frame);
    bar([-.15,.98,0],[-.06,.32,0],.12,pants);
    bar([-.18,.94,0],[.05,1.49,0],.19,paint);
    shape.box([.07,1.64,0],[.25,.29,.24],'#c69170');
    return;
  }
  for(const [a,b] of [[rear,drive],[drive,saddle],[rear,saddle],[drive,stem],[stem,[.56,wheel,0]]]) bar(a,b,.036,frame);
  if(electric) shape.box([-.08,.47,0],[.63,.27,.26],frame);
  if(shared) shape.box([.59,.86,0],[.27,.17,.36],'#596062');
  bar([.41,1.02,-.28],[.41,1.02,.28],.025,pants);
  shape.box(saddle,[.32,.08,.2],pants);
  bar([-.19,.98,0],[.03,1.41,0],.178,paint);
  shape.ellipsoid([.083,1.607,0],[.123,.154,.122],skin,7,4);
  shape.ellipsoid([.064,1.69,0],[.154,.113,.145],shared?'#fff1cd':paint,7,3);
  for(const s of [-1,1]) {
    const elbow=[.18,1.17,.226*s],ankle=[electric?.136:-.03,.38+(electric?0:phase*s*.144),s*.102];
    const knee=[.13-(electric?0:phase*s*.05),.67+(electric?0:phase*s*.111),s*.118];
    bar([.018,1.375,.123*s],elbow,.065,paint);
    bar(elbow,[.406,1.02,.218*s],.046,skin);
    bar([-.18,.99,s*.105],knee,.086,pants);
    bar(knee,ankle,.06,pants);
    shape.box(ankle,[.228,.083,.113],'#e6e1cb');
    bar(drive,ankle,.023,'#68645c');
  }
}

/** Small high-contrast fittings. No flash overlays or audio cues.
 * @param {{kind:string}} spec @param {{shape:VehicleShapeSink}} sinks */
export function emitCampusSignal({kind},{shape}) {
  if(kind==='cone') {
    shape.box([0,.05,0],[.54,.10,.54],'#393f43');
    shape.tube([0,.1,0],[0,.86,0],.23,.045,'#ff6a15',6);
    shape.tube([0,.41,0],[0,.57,0],.161,.122,'#fff4d6',6);
    return;
  }
  const shuttle=kind==='shuttle', service=kind==='service';
  const y=shuttle?1.91:service?1.73:1.17;
  const rear=shuttle?-1.93:service?-1.35:-.7;
  shape.box([rear*.47,y,0],[.21,.17,shuttle||service?1.27:.54],'#ffb22a');
  for(const side of [-1,1]) shape.box([rear,.66,side*(shuttle?.52:service?.43:.14)],[.11,.21,.24],'#ff4021');
}

/** @param {{lateral:boolean}} spec @param {{shape:import('../../core/shape.js').Shape}} sinks */
export function emitTrafficChevron({lateral},{shape}) {
  for(const sign of [-1,1]) {
    const a=sign*.55;
    const pos=lateral?[0,sign*.53,0]:[sign*.53,0,0];
    const roll=lateral?a+Math.PI/2:a;
    shape.box(pos,[1.45,.7,.12],'#27353e',0,roll);
    shape.box(pos,[1.24,.41,.14],'#ffb421',0,roll);
  }
}
