import {
  TAU, add, clamp, cross, mix, normalize, placement, scale, subtract, transform,
} from '../core/math.js';
import { Shape } from '../core/shape.js';
import { TYRE_RADIUS, RIDER_SKIN_HIP, trailHip, trailSole } from '../data/vehicles.js';
import { trailRiderLimbs } from '../data/rider-skin-trail.js';
import { analyzeSkinLimbs, emitStaticSkinParts } from './skin-animation.js';
import { createTrailTubes, emitTrailBody, seatedTorso } from './everyday-rider-mesh.js';
import { bicyclePaints, bicycleStyle } from './vehicles.js';

export const HUB_Y = .347;
export const REAR = [-.62, HUB_Y, 0];
export const FRONT = [.65, HUB_Y, 0];
export const CRANK = [-.062, .374, 0];
export const SEAT = [-.226, .92, 0];
export { TYRE_RADIUS };

export const bicycleTrim = { coal: '#242d2b', brown: '#925c38', orange: '#e28532' };
export const bicycleBars = { campus: [.43, 1.052, .238], road: [.545, .945, .171], climb: [.510, .986, .171], gravel: [.529, .975, .220] };

export function mudguard(mesh, hub, radius, width, color, start = .36, end = Math.PI - .24) {
  const p = (a, s) => [hub[0] + radius * Math.cos(a), hub[1] + radius * Math.sin(a), hub[2] + s * width * .50];
  for (let i = 0; i < 14; i++) {
    const a = mix(start, end, i / 14), b = mix(start, end, (i + 1) / 14);
    mesh.quad(p(a, -1), p(b, -1), p(b, 1), p(a, 1), color, [Math.cos((a + b) / 2), Math.sin((a + b) / 2), 0]);
  }
}

export function frontBasket(mesh, x, y, d, w, h, color) {
  const bottom = (i, j) => [x + i * d * .44, y, j * w * .42], top = (i, j) => [x + i * d * .53, y + h, j * w * .5];
  mesh.box([x, y - .009, 0], [d * .90, .024, w * .86], color);
  for (const side of [-1, 1]) {
    for (const end of [-1, 1]) mesh.tube(bottom(side, end), top(side, end), .008, .010, color, 6);
    mesh.tube(top(side, -1), top(side, 1), .010, .010, color, 6);
    mesh.tube(top(-1, side), top(1, side), .010, .010, color, 6);
    for (const i of [-.68, -.34, 0, .34, .68]) {
      mesh.tube(bottom(i, side), top(i, side), .004, .004, color, 4, false);
      mesh.tube(bottom(side, i), top(side, i), .004, .004, color, 4, false);
    }
  }
}

function trailWheel(radius, width, rim) {
  const mesh = new Shape(), tyre = .045;
  mesh.torus(radius - tyre, tyre, '#303433', 32, 8, width / (tyre * 2));
  mesh.torus(radius - 2 * tyre - .007, .010, rim, 30, 5, 1.5);
  mesh.tube([0, 0, -width * .52], [0, 0, width * .52], radius * .25, radius * .25, '#626b68', 14);
  for (let i = 0; i < 8; i++) {
    const a = i * TAU / 8, p = [Math.cos(a), Math.sin(a), 0];
    mesh.tube(scale(p, radius * .22), scale(p, radius - tyre * 2), .008, .012, rim, 5, false);
  }
  for (let i = 0; i < 22; i++) {
    const a = TAU * i / 22;
    mesh.box([Math.cos(a) * (radius - .006), Math.sin(a) * (radius - .006), 0], [.014, .037, width * .89],
      i % 2 ? '#393a36' : '#464541', 0, a);
  }
  return mesh;
}

function telescopicFork(upper, lower, pivot, front, paint) {
  const fork = p => subtract(p, pivot);
  const x = front[0] - .024, radius = .031;
  const top = pivot[1] + .031, bottom = front[1];
  const seal = bottom + .248;
  for (const s of [-1,1]) {
    const z = s * .085;
    const leg = y => fork([x,y,z]);
    upper.tube(fork([pivot[0],pivot[1],z*.72]),leg(top),radius*1.3,radius,paint,9);
    upper.tube(leg(top),leg(bottom + .122),radius*.70,radius*.7,'#dce1d6',10);
    upper.tube(leg(top+.009),leg(top-.057),radius*1.16,radius,paint,10);
    lower.tube(leg(seal),leg(bottom),radius,radius*.81,'#73817f',10);
    lower.tube(leg(seal+.006),leg(seal-.012),radius*1.07,radius*1.08,'#313b3d',10);
    lower.tube(leg(seal-.012),leg(seal-.031),radius*1.04,radius*1.04,paint,10);
    lower.tube(leg(bottom+.022),fork([front[0],bottom,z]),radius*.9,radius,paint,9);
    lower.tube(fork([front[0],bottom,z]),fork([front[0],bottom,z+s*.014]),.016,.015,'#c5cdcb',6);
  }
}

// Sections run from tail to nose: x, bottom, shoulder, crown, half-width and optional rake.
// Keep the original paint, panel and saddle materials for garage recolouring.
function trailPanel(mesh, sections, paint, sides = [], place = p => p) {
  const rings = sections.map(([x, low, shoulder, high, w, rake = 0]) => {
    const edge = mix(low, shoulder, .24);
    return [[low,-w*.65], [edge,-w], [shoulder,-w], [high,-w*.6],
            [high,w*.6], [shoulder,w], [edge,w], [low,w*.65]]
      .map(([y,z]) => place([x + rake * (high - y), y, z]));
  });
  const quad = (a,b,c,d,color) => mesh.quad(a,b,c,d,color,normalize(cross(subtract(c,a),subtract(d,b))));
  for (let j = 1; j < rings.length; j++) {
    const a = rings[j-1], b = rings[j];
    for (let i = 0; i < 8; i++) {
      const next = (i + 1) % 8;
      const color = i === 1 || i === 5 ? sides[j-1] ?? paint : paint;
      quad(a[i],a[next],b[next],b[i],color);
    }
  }
  for (const end of [[...rings[0]].reverse(), rings[rings.length-1]]) {
    for (let i = 0; i < 3; i++) quad(end[i],end[i+1],end[6-i],end[7-i],paint);
  }
}

export function makeTrailBike() {
  const frame = new Shape(), steering = new Shape(), red = '#cf623a', light = '#e8e1cd', steel = '#808d8b';
  const forkLower = new Shape(), swing = new Shape(), swingPivot = [-.07,.453,0];
  const rear = [-.68, .317, 0], front = [.751, .317, 0], pivot = [.48, .67, 0], fork = p => subtract(p, pivot);
  for (const s of [-1,1]) {
    const z = s*.079;
    swing.tube(add(rear,[0,0,z]),add(swingPivot,[0,0,z]),.032,.041,steel,9);
    swing.tube([rear[0],rear[1],z],[rear[0],rear[1],z+s*.018],.023,.019,light,6);
    const x = -.405;
    swing.tube([x,.371,z],[x,.545,z],.03,.031,'#39453f',9);
    frame.tube([x,.405,z],[x,.719,z],.018,.019,'#c8d1c8',9);
    for (let i=0;i<6;i++) frame.tube([x,.712-i*.025,z],[x,.70-i*.025,z],.041,.041,red,10);
  }
  frame.tube([-.07, .453, 0], [.499, .690, 0], .054, .047, steel, 10);
  frame.tube(swingPivot, [-.36, .691, 0], .030, .035, red, 9);
  const saddle = '#37433c', graphite = '#263239';
  trailPanel(frame, [
    [-.876,.829,.853,.864,.070,.55], [-.626,.726,.784,.810,.110,.54],
    [-.419,.664,.748,.771,.124], [-.159,.610,.737,.762,.092,-.58],
    [.077,.617,.731,.848,.114,-.62], [.214,.566,.766,.878,.148,-.32],
    [.357,.636,.794,.860,.136,-.35], [.449,.687,.763,.805,.078],
  ], red, [red, light, light, graphite]);
  trailPanel(frame, [
    [-.645,.787,.810,.828,.082], [-.486,.753,.807,.835,.111],
    [-.270,.742,.794,.820,.101], [-.114,.748,.799,.827,.094], [.081,.792,.822,.844,.054,-.35],
  ], saddle);
  frame.tube([.230,.869,0],[.230,.893,0],.044,.039,graphite,8);
  frame.box([-.056, .453, 0], [.243, .225, .210], '#53635e');
  for (let i = 0; i < 4; i++) frame.box([-.065, .439 + i * .027, 0], [.245, .010, .242], steel);
  frame.tube([.107, .483, .082], [-.651, .618, .131], .023, .034, '#7a8883', 10);
  frame.tube([-.588, .617, .131], [-.833, .624, .131], .047, .050, '#5b6861', 11);
  frame.tube([-.183, .391, -.177], [-.183, .391, .177], .021, .021, '#465550', 8);
  mudguard(swing, add(rear, [0, .086, 0]), .314, .128, red, .31, 2.9);
  mudguard(forkLower, fork(add(front, [0, .109, 0])), .321, .125, red, .19, 2.93);
  telescopicFork(steering, forkLower, pivot, front, red);
  trailPanel(steering, [
    [.406,.738,.880,.921,.053,.22], [.468,.709,.927,.967,.109,.22],
    [.511,.745,.937,.971,.123,.22], [.544,.775,.862,.914,.085,.22],
  ], light, [graphite, red, light], fork);
  steering.box(fork([.571, .822, 0]), [.032, .061, .093], '#e5ca84', 0, -.10);
  for (const s of [-1, 1]) {
    steering.tube(fork([.465, 1.008, 0]), fork([.429, 1.041, s * .292]), .023, .025, '#39453f', 9);
    steering.box(fork([.488, 1.044, s * .252]), [.127, .040, .147], red, 0, -.11);
  }
  steering.tube(fork([.478, .698, 0]), fork([.46, 1.016, 0]), .027, .027, steel, 9);
  return {
    frame, steering, pivot, forkLower, swing, swingPivot,
    wheels: trailWheel(.317, .092, '#b2b9ad'),
    mounts: [{center:rear,radius:.317}, {center:front,radius:.317,steer:true}],
  };
}

export function makeBicycleBar(shape, toFork, look) {
  const handle = bicycleBars[look.category], trim = bicycleTrim[look.trim];
  for (const side of [-1, 1]) {
    const part = (x, y, z) => toFork([x, y, side * z]);
    const center = part(.438, 1.033, 0), top = part(.485, 1.047, handle[2] * .73);
    shape.tube(center, top, .016, .017, '#90a69c', 8);
    if (look.category === 'campus') {
      shape.tube(top, part(...handle), .018, .020, trim, 8);
      shape.tube(part(.455, 1.034, .160), part(.495, 1.014, .226), .009, .008, '#849386', 7);
    } else {
      const hood = part(handle[0], 1.032, handle[2] * .88), bottom = part(handle[0] - .068, handle[1] - .033, handle[2] * 1.07);
      shape.tube(top, hood, .019, .020, trim, 8);
      shape.tube(hood, part(...handle), .019, .016, trim, 8);
      shape.tube(part(...handle), bottom, .016, .016, trim, 8);
      shape.tube(hood, part(handle[0] + .024, handle[1] - .006, handle[2] * .90), .010, .008, '#849386', 7);
    }
  }
}

export function makeBicycleWheel(wheel, look, tyres) {
  const depth = look.rim === 'deep' || look.rim === 'auto' && look.category === 'road';
  const width = tyres === 'traction' || look.category === 'gravel' ? .030 : tyres === 'race' ? .013 : .021;
  const segments = 36, radius = depth ? .248 : .293;
  wheel.torus(.325, .022, '#242d2b', segments, 6, width / .022);
  if (look.sidewall === 'tan') wheel.torus(.320, .016, '#b77c46', segments, 6, (width + .003) / .016);
  // Continuous rim faces read as a single band as the wheel turns.
  for (const side of [-1, 1]) {
    const point = (i, r, z) => [r * Math.cos(TAU * i / segments), r * Math.sin(TAU * i / segments), side * z];
    for (let i = 0; i < segments; i++) {
      const j = i + side;
      const rim = depth ? '#384447' : '#889588';
      wheel.quad(point(i, radius, .006), point(i, .312, .014), point(j, .312, .014), point(j, radius, .006),
        depth && i === 2 ? '#c4c5ae' : rim, [0, 0, side]);
    }
  }
  wheel.tube([0, 0, -.062], [0, 0, .062], .035, .035, '#596b61', 12);
  for (let i = 0; i < 16; i++) {
    const angle = TAU * i / 16, side = i % 2 === 0 ? -.038 : .038;
    wheel.tube([Math.cos(angle + .35) * .032, Math.sin(angle + .35) * .032, side],
      [Math.cos(angle) * radius, Math.sin(angle) * radius, 0], .003, .003, '#a1ada5', 4, false);
  }
  // Restrained left-side disc brake rotor & brass presta valve stem
  const rotorR = .088, rotorZ = -.044;
  for (let i = 0; i < 12; i++) {
    const a0 = TAU * i / 12, a1 = TAU * (i + 1) / 12;
    wheel.tube([Math.cos(a0) * rotorR, Math.sin(a0) * rotorR, rotorZ],
      [Math.cos(a1) * rotorR, Math.sin(a1) * rotorR, rotorZ], .0045, .0045, '#c0c9c1', 4, false);
    if (i % 2 === 0) {
      wheel.tube([Math.cos(a0) * .028, Math.sin(a0) * .028, rotorZ],
        [Math.cos(a0 + .28) * (rotorR - .004), Math.sin(a0 + .28) * (rotorR - .004), rotorZ],
        .0040, .0036, '#8d9890', 4, false);
    }
  }
  wheel.tube([0, .255, 0], [0, .295, 0], .0030, .0030, '#c9be8a', 4, false);
  if (width >= .030) for (let i = 0; i < 36; i++) {
    const angle = TAU * i / 36;
    wheel.box([Math.cos(angle) * .343, Math.sin(angle) * .343, (i % 2 ? .010 : -.010)], [.010, .008, .020], '#333936', 0, angle);
  }
}

export function addBicycleAccessory(frame, steering, pivot, look, paint, forkLower = steering) {
  if (look.accessory === 'bottle') {
    frame.tube([-.09, .530, 0], [-.122, .667, .001], .033, .036, '#d5c995', 10);
    frame.tube([-.123, .658, 0], [-.125, .692, 0], .027, .019, '#4a5e53', 9);
  }
  if (look.accessory === 'basket') frontBasket(steering, .66 - pivot[0], .756 - pivot[1], .38, .405, .207, '#384a41');
  if (look.accessory === 'computer') {
    steering.box(subtract([.493, 1.069, 0], pivot), [.072, .030, .080], '#303939', 0, -.12);
    steering.box(subtract([.493, 1.086, 0], pivot), [.050, .004, .056], '#8ea6a6', 0, -.12);
  }
  if (paint === 'shared' && look.category === 'campus') {
    mudguard(frame, REAR, .379, .08, '#d1a739');
    mudguard(forkLower, subtract(FRONT, pivot), .379, .08, '#d1a739');
    frame.box([-.531, .348, .052], [.293, .145, .049], '#d4a22b', 0, -.045);
  }
}

// A broad side panel and narrow bevels taper into the head tube. Cut the
// paint breaks into the same surface so the stripes stay flush in motion.
function bicycleDownTube(frame, end, aero, light, paint) {
  const run = subtract(end, CRANK), axis = normalize(run);
  const up = [-axis[1], axis[0], 0];
  const depth = aero ? .061 : light ? .034 : .048;
  const width = aero ? .026 : light ? .028 : .038;
  const section = [[1,-.48],[1,.48],[.58,1],[-.58,1],[-1,.48],[-1,-.48],[-.58,-1],[.58,-1]];
  const ring = (t, size, skew = 0) => section.map(([h,z]) => {
    const center = add(CRANK, scale(run, t + h * skew));
    return add(add(center, scale(up, h * depth * size)), [0, 0, z * width * size]);
  });
  const start = ring(0, 1.06);
  let last = start;
  function panel(next, color) {
    for (let i = 0; i < section.length; i++) {
      const j = (i + 1) % section.length;
      const [h,z] = section[i], [h2,z2] = section[j];
      const normal = normalize(add(scale(up, width * (z2 - z)), [0,0,depth * (h - h2)]));
      frame.quad(last[i], last[j], next[j], next[i], color, normal);
    }
    last = next;
  }
  panel(ring(.24, .97, .05), paint.shade);
  panel(ring(.56, .92, .065), paint.color);
  panel(ring(.628, .92, .065), '#e8e7d1');
  panel(ring(.666, .92, .065), paint.shade);
  panel(ring(.692, .92, .065), paint.highlight);
  panel(ring(.89, .87), paint.color);
  panel(ring(1, .96), paint.shade);
  for (let i = 2; i < section.length; i++) {
    frame.triangle(start[0], start[i], start[i-1], paint.shade, scale(axis, -1));
    frame.triangle(last[0], last[i-1], last[i], paint.shade, axis);
  }
}

export function makeRider(paint = 'classic', look = bicycleStyle(), tyres = 'stock', geometry = 'stock', includeBody = true) {
  const frame = new Shape(), wheels = new Shape(), steering = new Shape(), forkLower = new Shape(), body = new Shape();
  const { color: teal, shade: tealShaded, highlight } = bicyclePaints[paint];
  const chrome = '#90a69c', rubber = '#242d2b', trim = bicycleTrim[look.trim];
  const aero = look.category === 'road' || geometry === 'aero', light = look.category === 'climb' || geometry === 'agile';
  const head = [.426, aero ? .846 : .876, 0];
  const fork = [.51, .684, 0];
  const seatTube = [light ? -.168 : -.192, look.category === 'gravel' ? .719 : .764, 0];

  frame.tube(CRANK, seatTube, .044, .031, teal, 11);
  frame.tube(seatTube, head, paint === 'shared' ? .035 : .028, .034, highlight, 10);
  const headset = t => add(head, scale(subtract(fork, head), t));
  bicycleDownTube(frame, headset(.86), aero, light, bicyclePaints[paint]);
  frame.tube(headset(-.06), headset(.09), .037, .047, '#384447', 10);
  frame.tube(headset(.09), headset(.19), .047, .044, highlight, 10, false);
  frame.tube(headset(.19), fork, .044, .054, tealShaded, 10);
  frame.tube(seatTube, SEAT, .019, .019, chrome, 10);
  const clampBase = add(seatTube, scale(normalize(subtract(SEAT, seatTube)), .033));
  frame.tube(seatTube, clampBase, .036, .033, tealShaded, 9, false);
  frame.tube(clampBase, add(clampBase, [-.005,.023,0]), .035, .033, '#384447', 9);
  frame.tube(add(clampBase, [-.031,.010,-.025]), add(clampBase, [-.031,.010,.025]), .010, .010, '#b8c3bb', 6);
  frame.tube([-.362, .905, 0], [-.157, .905, 0], .013, .013, chrome, 8);
  frame.ellipsoid([-.244, .928, 0], [.179, .027, .084], trim, 14, 6);
  frame.ellipsoid([-.333, .929, 0], [.083, .026, .105], trim, 12, 5);
  frame.ellipsoid([-.322, .866, 0], [.082, .036, .048], '#313a38', 10, 6, -.15);
  for (const side of [-1, 1]) {
    frame.tube([seatTube[0], seatTube[1], side * .029], [REAR[0], REAR[1], side * .066], .018, .013, teal, 8);
    frame.tube([CRANK[0], CRANK[1], side * .046], [REAR[0], REAR[1], side * .061], .024, .013, tealShaded, 8);
    frame.tube([.445, .94, side * .028], [.41, .79, side * .024], .004, .004, '#2a3230', 4, false);
  }
  // Stepped rear cassette gear stack, compact derailleur cage & dual disc brake calipers
  const cogs = [[.068, .036, .040, '#b8c2ba'], [.054, .041, .045, '#8f9a92'], [.042, .046, .051, '#b8c2ba'], [.032, .052, .058, '#8f9a92']];
  for (const [r, z0, z1, col] of cogs) {
    frame.tube([REAR[0], REAR[1], z0], [REAR[0], REAR[1], z1], r, r, col, 14);
  }
  frame.tube([REAR[0] - .012, REAR[1] - .02, .058], [REAR[0] - .038, REAR[1] - .105, .062], .012, .009, '#2e3734', 6);
  for (const py of [.062, .102]) {
    frame.tube([REAR[0] - .028, REAR[1] - py, .052], [REAR[0] - .028, REAR[1] - py, .068], .017, .017, '#47524e', 10);
  }
  frame.box([REAR[0] + .062, REAR[1] + .056, -.048], [.056, .040, .030], '#2c3532', 0, -.35);
  frame.tube([CRANK[0], CRANK[1], -.082], [CRANK[0], CRANK[1], .082], .041, .041, rubber, 11);
  frame.tube([CRANK[0], CRANK[1], .050], [CRANK[0], CRANK[1], .060], .103, .103, chrome, 21);
  frame.tube([CRANK[0], CRANK[1], .062], [CRANK[0], CRANK[1], .067], .077, .077, rubber, 19);
  frame.tube([-.075, .463, .064], [REAR[0], REAR[1] + .047, .065], .007, .007, '#656d61', 5);
  frame.tube([-.071, .286, .064], [REAR[0], REAR[1] - .045, .065], .007, .007, '#656d61', 5);
  frame.tube([-.002, .416, .037], [.336, .593, .033], .007, .007, '#b4bb92', 6);
  frame.box([-.404, .872, 0], [.020, .026, .064], '#232a28');
  frame.box([-.416, .872, 0], [.009, .018, .054], '#f03b2a');

  const pivot = [.483, .756, 0];
  const toFork = (p) => subtract(p, pivot);
  for (const side of [-1, 1]) {
    steering.tube(toFork([.485, .766, side * .046]), toFork([.558, .541, side * .064]), .029, .022, teal, 8);
    steering.tube(toFork([.546, .576, side * .061]), toFork([.582, .477, side * .065]), .014, .014, chrome, 8);
    forkLower.tube(toFork([.566, .514, side * .064]), toFork([FRONT[0], FRONT[1], side * .067]), .022, .017, tealShaded, 8);
  }
  forkLower.box(toFork([FRONT[0] - .066, FRONT[1] + .052, -.050]), [.052, .038, .028], '#2c3532', 0, .42);
  makeBicycleBar(steering, toFork, look);
  steering.tube(toFork([head[0], head[1] - .036, 0]), toFork([.392, 1.016, 0]), .024, .020, chrome, 10);
  steering.tube(toFork([.385, 1.015, 0]), toFork([.447, 1.010, 0]), .023, .019, tealShaded, 9);
  steering.ellipsoid(toFork([.491, 1.001, 0]), [.056, .031, .048], '#354d43', 11, 6);
  steering.ellipsoid(toFork([.527, 1.001, 0]), [.030, .024, .035], '#e6d8ae', 10, 5);

  makeBicycleWheel(wheels, look, tyres);
  addBicycleAccessory(frame, steering, pivot, look, paint, forkLower);
  if (includeBody) emitTrailBody(body);
  return { frame, wheels, steering, forkLower, body, pivot };
}

export function bendLeg(hip, ankle) {
  const upper = .402, lower = .405;
  const direction = normalize([ankle[0] - hip[0], ankle[1] - hip[1], 0]);
  const d = clamp(Math.hypot(ankle[0] - hip[0], ankle[1] - hip[1]), .12, upper + lower - .004);
  const along = (upper * upper - lower * lower + d * d) / (2 * d);
  const bend = Math.sqrt(Math.max(0, upper * upper - along * along));
  const forward = [-direction[1], direction[0], 0];
  const knee = add(hip, add(scale(direction, along), scale(forward, bend)));
  knee[2] = (hip[2] + ankle[2]) * .5 + Math.sign(hip[2]) * .018;
  return knee;
}

function moveJoint(p, a, b, start, end, t) {
  return [
    mix(start[0],end[0],t)+(p[0]-mix(a[0],b[0],t)),
    mix(start[1],end[1],t)+(p[1]-mix(a[1],b[1],t)),
    mix(start[2],end[2],t)+(p[2]-mix(a[2],b[2],t)),
  ];
}

function fitLeg(hip, knee, ankle, shoe, roll, center, bodyPose) {
  const foot = placement(center, 0, 0, roll - shoe.roll);
  const onFoot = point => transform(foot, subtract(point, shoe.center)).slice(0, 3);
  const posedHip = bodyPose ? transform(bodyPose, hip).slice(0, 3) : hip;
  const posedAnkle = onFoot(ankle);
  const posedKnee = bendLeg(posedHip, posedAnkle);
  // Map the authored cuffs, joint surface and muscles onto the two solved leg segments.
  const point = p => {
    if (p[1] <= ankle[1]) return onFoot(p);
    const upper = p[1] >= knee[1];
    const a = upper ? hip : knee, b = upper ? knee : ankle;
    const t = clamp((a[1] - p[1]) / (a[1] - b[1]), 0, 1);
    return moveJoint(p,a,b,upper ? posedHip : posedKnee,upper ? posedKnee : posedAnkle,t);
  };
  return { point, shoe, roll };
}


// The native renderer animates arms. Only bake the six distinct foot positions.
export function trailRiderBody(foot) {
  const skin=trailRiderLimbs, info=analyzeSkinLimbs(skin);
  const mesh=new Shape(), tubes=createTrailTubes(), fits={};
  const offset=trailHip.map((v,i)=>Math.fround(v-RIDER_SKIN_HIP[i]));
  emitTrailBody(mesh,mesh,seatedTorso('trail'));
  for (const side of [-1,1]) {
    const name=side<0?'left':'right', parts=info.legParts[name];
    const part=ending=>parts.find(p=>p.id.endsWith(ending));
    const shoe=part('_shoe');
    const [x,y,z]=trailSole;
    const center=subtract([mix(x,-.09,foot),y*(1-foot),mix(z,.276,foot)*side],offset);
    center[1]+=shoe.size[1]/2;
    fits[name+'Foot']=fitLeg(part('_upper_leg').from,part('_lower_leg').from,part('_ankle').to,shoe,0,center,null);
  }
  emitStaticSkinParts(mesh,skin,'arms',null,tubes.append,fits);
  tubes.draw(mesh);
  return {mesh,offset};
}
