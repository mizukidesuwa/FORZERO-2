// @ts-check
import { tint } from '../../core/math.js';

/**
 * @typedef {{ box: Function, tube: Function }} VehicleShapeSink
 */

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
  scenery.box([0, .58, 0], [length, .76, width], body);
  if (!detail) {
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
    return;
  }
  for (const side of [-1, 1]) {
    const x = side * length * .48;
    scenery.box([x, .52, 0], [.15, .16, width], bus ? body : '#666b70');
    for (const edge of [-1, 1]) {
      scenery.box([x + side * .09, .69, edge * width * .35], [.055, .16, .28], side > 0 ? '#f4e3b7' : '#ed444d');
      const axle = side * length * .32;
      const z = edge * width * .45;
      scenery.tube([axle, .29, z - .13], [axle, .29, z + .13], .29, .29, '#24262a', 8);
    }
  }
  if (bus) {
    scenery.box([0, 2.33, 0], [length * .98, 2.87, width * .99], body);
    for (const y of [1.6, 3.05]) {
      scenery.box([0, y, 0], [length * .985, .67, width], glass);
      for (const x of [-3, -1.5, 0, 1.5, 3]) {
        scenery.box([x, y, 0], [.10, .69, width + .012], body);
      }
    }
    scenery.box([length * .497, 2.39, 0], [.045, .32, 1.4], '#282a28');
    scenery.box([length * .501, 2.39, -.34], [.026, .12, .49], '#f1c156');
  } else {
    scenery.box([-.33, 1.24, 0], [2.64, .64, 1.76], glass);
    scenery.box([-.40, 1.59, 0], [2.62, .16, 1.76], body);
    for (const x of [-1.58, -.68, .32, .95]) scenery.box([x, 1.24, 0], [.10, .66, 1.78], body);
    scenery.box([.36, 1.73, 0], [.31, .14, .61], '#ecc469');
  }
}

/**
 * Emit a Shenzhen city sedan or transit bus mesh into `shape`.
 * @param {{ paint: string, bus?: boolean, detail?: boolean }} spec
 * @param {{ shape: VehicleShapeSink }} sinks
 */
export function emitCityTrafficVehicle({ paint, bus = false, detail = true }, { shape }) {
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
    shape.box([x, .55, w * side * .303], [.058, .10, .22], x < 0 ? '#cf6552' : '#ede8bd');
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
  for (const x of [-1.18, 1.18]) for (const side of [-1, 1]) shape.tube([x, .26, side * .60], [x, .26, side * .74], .24, .24, '#303837', 8);
  for (const x of [-l * .505, l * .505]) for (const side of [-1, 1]) shape.box([x, .44, side * w * .32], [.06, .10, .20], x < 0 ? '#cf6552' : '#ede8bd');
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
        shape.box([Math.sign(x)*1.32,.61,s*.42],[.05,.13,.22],x>0?'#ffe8a2':'#ba4339');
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
