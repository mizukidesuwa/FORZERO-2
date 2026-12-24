import {
  ORIGIN, TAU, add, clamp, dot, lerpPoint, mix, multiply, normalize, placement, scale, subtract, transform,
} from '../core/math.js';
import { Shape } from '../core/shape.js';
import { TYRE_RADIUS, WHEEL_TEETH_RATIO, RIDER_SKIN_HIP, riderContacts, vehicleSkinMounts } from '../data/vehicles.js';
import { bicycleMotion } from '../data/ride-presentation.js';
import { supportMotion, suspensionPose } from './suspension-pose.js';
import everydayRider from '../data/everyday-rider.cjs';
import { trailRiderArt,trailRiderLimbs } from '../data/rider-skin-trail.js';
import { createTrailTubes, emitTrailBody, seatedTorso } from './everyday-rider-mesh.js';
import { skinSpecHash } from './rider-skin.js';
import { analyzeSkinLimbs, emitAnimatedSkinLimbs, emitStaticSkinParts } from './skin-animation.js';
import { bicyclePaints, bicycleStyle } from './vehicles.js';

export const HUB_Y = .347;
export const REAR = [-.62, HUB_Y, 0];
export const FRONT = [.65, HUB_Y, 0];
export const CRANK = [-.062, .374, 0];
export const SEAT = [-.226, .92, 0];
export const CRANK_RADIUS = .158;
const PEDAL_SIZE = [.108, .028, .106];
export { TYRE_RADIUS, WHEEL_TEETH_RATIO };
const shirt = '#e87542';
const sleeve = '#e98752';
const skin = '#d59a72';
const hair = '#342b26';
const shorts = '#344650';
export const grips = [.43, 1.052, .238];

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

export function poweredWheel(radius, width, rim, tread = false, castor = false) {
  const mesh = new Shape(), tyre = castor ? .019 : tread ? .045 : .035;
  mesh.torus(radius - tyre, tyre, '#303433', 32, 8, width / (tyre * 2));
  mesh.torus(radius - 2 * tyre - .007, .010, rim, 30, 5, 1.5);
  mesh.tube([0, 0, -width * .52], [0, 0, width * .52], radius * .25, radius * .25, '#626b68', 14);
  for (let i = 0; i < 8; i++) {
    const a = i * TAU / 8, p = [Math.cos(a), Math.sin(a), 0];
    mesh.tube(scale(p, radius * .22), scale(p, radius - tyre * 2), .008, .012, rim, 5, false);
  }
  if (tread) for (let i = 0; i < 22; i++) {
    const a = TAU * i / 22;
    mesh.box([Math.cos(a) * (radius - .006), Math.sin(a) * (radius - .006), 0], [.014, .037, width * .89],
      i % 2 ? '#393a36' : '#464541', 0, a);
  }
  return mesh;
}

export function seatedBody(pose) {
  // Keep the shared powered-vehicle body free of mandatory safety gear. A
  // SkinSpec may add its own declared silhouette when the bike rig is used.
  const mesh = new Shape(), { hip, shoulder, head, foot, hand, feetWidth, seatWidth, armsWidth } = pose;
  mesh.ellipsoid(hip, [.135, .094, seatWidth], shorts, 12, 7);
  mesh.tube(add(hip, [0, .045, 0]), shoulder, .142, .177, shirt, 12);
  mesh.ellipsoid(shoulder, [.128, .105, seatWidth + .025], shirt, 13, 8);
  mesh.tube(shoulder, head, .054, .052, skin, 9);
  mesh.ellipsoid(head, [.103, .13, .094], skin, 15, 9);
  mesh.ellipsoid(add(head, [.05, -.035, 0]), [.075, .070, .082], skin, 12, 7);
  mesh.ellipsoid(add(head, [.006, .064, 0]), [.111, .077, .102], hair, 12, 8);
  for (const side of [-1, 1]) {
    const arm = add(shoulder, [0, 0, side * armsWidth]);
    const palm = [hand[0], hand[1], side * hand[2]];
    const elbow = [mix(arm[0], palm[0], .48) - .035, mix(arm[1], palm[1], .61) - .065, side * (hand[2] + .029)];
    mesh.tube(arm, lerpPoint(arm, elbow, .63), .066, .052, sleeve, 9);
    mesh.tube(lerpPoint(arm, elbow, .60), elbow, .045, .039, skin, 8);
    mesh.tube(elbow, palm, .040, .026, skin, 8);
    mesh.ellipsoid(palm, [.045, .032, .034], skin, 10, 6);
    mesh.ellipsoid(add(head, [.114, .022, side * .056]), [.008, .009, .007], hair, 7, 5);
    const upper = add(hip, [0, 0, side * (seatWidth * .60)]), ankle = add(foot, [0, .041, side * feetWidth]);
    const knee = [mix(upper[0], ankle[0], .74) + .16, lerpPoint(upper, ankle, .42)[1] + .12, side * (feetWidth + .004)];
    mesh.tube(upper, knee, .082, .055, shorts, 10);
    mesh.tube(knee, ankle, .049, .033, skin, 9);
    mesh.ellipsoid(add(ankle, [.031, -.022, 0]), [.104, .048, .052], '#d9dacb', 12, 6);
  }
  return mesh;
}

// The sliders, seals and axle caps travel with the wheel. The stanchions
// overlap inside the sliders through the full soft-spring stroke.
function telescopicFork(upper, lower, pivot, front, trail, paint) {
  const fork = p => subtract(p, pivot);
  const x = front[0] - .024, radius = trail ? .031 : .023;
  const top = pivot[1] + .031, bottom = front[1];
  const seal = bottom + (trail ? .248 : .186);
  for (const s of [-1,1]) {
    const z = s * (trail ? .085 : .065);
    const leg = y => fork([x,y,z]);
    upper.tube(fork([pivot[0],pivot[1],z*.72]),leg(top),radius*1.3,radius,paint,9);
    upper.tube(leg(top),leg(bottom + (trail ? .122 : .064)),radius*.70,radius*.7,'#dce1d6',10);
    upper.tube(leg(top+.009),leg(top-.057),radius*1.16,radius,paint,10);
    lower.tube(leg(seal),leg(bottom),radius,radius*.81,'#73817f',10);
    lower.tube(leg(seal+.006),leg(seal-.012),radius*1.07,radius*1.08,'#313b3d',10);
    lower.tube(leg(seal-.012),leg(seal-.031),radius*1.04,radius*1.04,paint,10);
    lower.tube(leg(bottom+.022),fork([front[0],bottom,z]),radius*.9,radius,paint,9);
    lower.tube(fork([front[0],bottom,z]),fork([front[0],bottom,z+s*.014]),.016,.015,'#c5cdcb',6);
  }
}

export function makeEbike() {
  const frame = new Shape(), steering = new Shape(), rubber = '#303936', trim = '#93aa9f', shell = '#dce4cc';
  const forkLower = new Shape(), swing = new Shape(), swingPivot = [-.24,.55,0];
  const rear = [-.63, .286, 0], front = [.69, .286, 0], pivot = [.46, .61, 0], fork = p => subtract(p, pivot);
  swing.tube(rear, swingPivot, .051, .057, '#6d897c', 10);
  frame.tube([-.23, .53, 0], [.22, .34, 0], .064, .059, '#547d6d', 10);
  frame.tube([.22, .34, 0], [.46, .63, 0], .063, .049, '#668b78', 10);
  frame.tube([-.245, .50, 0], [-.23, .78, 0], .027, .027, trim, 9);
  frame.ellipsoid([-.24, .805, 0], [.205, .041, .122], rubber, 15, 7);
  frame.box([-.39, .49, 0], [.21, .289, .161], '#354e47', 0, -.32);
  frame.box([-.365, .53, 0], [.052, .193, .167], '#425d51', 0, -.32);
  frame.box([.091, .355, 0], [.341, .063, .20], '#526458');
  frame.box([-.71, .625, 0], [.43, .039, .21], '#7d9590');
  frame.box([-.923, .622, 0], [.052, .044, .124], '#b45740');
  mudguard(swing, rear, .315, .085, shell);
  mudguard(forkLower, fork(front), .319, .096, shell);
  telescopicFork(steering, forkLower, pivot, front, false, trim);
  steering.tube(fork([.47, .56, 0]), fork([.44, 1.012, 0]), .029, .022, trim, 10);
  for (const s of [-1, 1]) {
    steering.tube(fork([.44, 1.01, 0]), fork([.398, 1.027, s * .266]), .018, .018, rubber, 9);
  }
  frontBasket(steering, .687 - pivot[0], .691 - pivot[1], .325, .364, .183, '#52665b');
  steering.box(fork([.817, .635, 0]), [.079, .081, .127], '#e9e7cb');
  return {
    frame, steering, pivot, forkLower, swing, swingPivot, body: seatedBody({
      hip: [-.24, .871, 0], shoulder: [-.182, 1.19, 0], head: [-.095, 1.401, 0], foot: [.089, .405, 0],
      hand: [.398, 1.038, .25], feetWidth: .125, seatWidth: .166, armsWidth: .142,
    }), wheels: poweredWheel(.286, .060, '#aab6a9'), mounts: [{ center: rear, radius: .286 }, { center: front, radius: .286, steer: true }],
    tagHeight: 1.76,
    grip: [.398, 1.038, .25],
  };
}

export function makeWheelchair() {
  const frame = new Shape(), frameColor = '#677f87', fabric = '#343c45', pad = '#536673';
  const base = new Shape();
  const rear = [-.15, .263, 0], chairs = [];
  for (const side of [-1, 1]) {
    const p = (x, y, z) => [x, y, z * side];
    base.tube(p(-.40, .24, .21), p(.46, .20, .20), .026, .024, frameColor, 8);
    frame.tube(p(-.34, .44, .26), p(-.43, .95, .26), .023, .021, frameColor, 8);
    frame.tube(p(-.30, .31, .235), p(-.14, .702, .244), .023, .024, frameColor, 8);
    frame.tube(p(.183, .68, .248), p(.183, .38, .248), .020, .023, frameColor, 8);
    frame.box(p(-.029, .70, .275), [.411, .05, .10], pad);
    base.tube(p(.421, .26, .213), p(.447, .099, .232), .016, .017, frameColor, 7);
    base.tube(p(-.405, .235, .22), p(-.56, .108, .24), .015, .014, frameColor, 7);
    base.tube(p(-.15,.263,.18),p(-.15,.263,.325),.046,.032,frameColor,10);
    base.tube(p(.19,.20,.191),p(.19,.36,.191),.029,.022,'#a6b8b5',8);
    frame.tube(p(.19,.29,.191),p(.19,.45,.191),.035,.031,pad,8);
    mudguard(base, p(rear[0], rear[1], .325), .280, .096, frameColor, .36, 2.81);
    chairs.push({ center: p(rear[0], rear[1], .325), radius: .263 }, { center: p(.449, .099, .232), radius: .099, caster: true });
  }
  base.box([-.131, .31, 0], [.487, .20, .389], '#435a59');
  frame.box([-.107, .482, 0], [.495, .103, .465], fabric);
  frame.box([-.340, .715, 0], [.104, .438, .455], fabric, 0, .12);
  frame.box([-.393, .748, 0], [.037, .375, .435], pad, 0, .12);
  frame.box([.415, .137, 0], [.286, .042, .388], '#78868a');
  frame.box([.217, .728, .269], [.135, .054, .099], '#303a3d');
  frame.tube([.201, .747, .269], [.212, .817, .269], .012, .021, '#57676a', 8);
  frame.ellipsoid([.213, .822, .269], [.024, .020, .023], '#2f3b3d', 10, 6);
  return {
    frame, base, body: seatedBody({
      hip: [-.201, .571, 0], shoulder: [-.205, .925, 0], head: [-.155, 1.12, 0], foot: [.42, .163, 0],
      hand: [.214, .786, .269], feetWidth: .109, seatWidth: .160, armsWidth: .141,
    }), wheels: poweredWheel(.263, .075, '#8b9d9d'), casters: poweredWheel(.099, .049, '#80908e', false, true),
    mounts: chairs, tagHeight: 1.50,
  };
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
  frame.ellipsoid([.131, .698, 0], [.334, .113, .138], red, 15, 8, -.12);
  frame.ellipsoid([-.340, .772, 0], [.289, .048, .106], '#37433c', 14, 7);
  frame.box([-.056, .453, 0], [.243, .225, .210], '#53635e');
  for (let i = 0; i < 4; i++) frame.box([-.065, .439 + i * .027, 0], [.245, .010, .242], steel);
  frame.tube([.107, .483, .082], [-.651, .618, .131], .023, .034, '#7a8883', 10);
  frame.tube([-.588, .617, .131], [-.833, .624, .131], .047, .050, '#5b6861', 11);
  frame.tube([-.183, .391, -.177], [-.183, .391, .177], .021, .021, '#465550', 8);
  frame.box([-.500, .662, 0], [.186, .126, .189], light);
  mudguard(swing, add(rear, [0, .086, 0]), .314, .128, red, .31, 2.9);
  mudguard(forkLower, fork(add(front, [0, .109, 0])), .321, .125, red, .19, 2.93);
  telescopicFork(steering, forkLower, pivot, front, true, red);
  steering.box(fork([.539, .856, 0]), [.053, .195, .179], light, 0, -.12);
  steering.box(fork([.571, .822, 0]), [.032, .061, .093], '#e5ca84', 0, -.10);
  for (const s of [-1, 1]) {
    steering.tube(fork([.465, 1.008, 0]), fork([.429, 1.041, s * .292]), .023, .025, '#39453f', 9);
    steering.box(fork([.488, 1.044, s * .252]), [.127, .040, .147], red, 0, -.11);
  }
  steering.tube(fork([.478, .698, 0]), fork([.46, 1.016, 0]), .027, .027, steel, 9);
  return {
    frame, steering, pivot, forkLower, swing, swingPivot, body: seatedBody({
      hip: [-.27, .843, 0], shoulder: [-.123, 1.166, 0], head: [.003, 1.376, 0], foot: [-.17, .43, 0],
      hand: [.429, 1.052, .277], feetWidth: .158, seatWidth: .168, armsWidth: .146,
    }), wheels: poweredWheel(.317, .092, '#b2b9ad', true), mounts: [{ center: rear, radius: .317 }, { center: front, radius: .317, steer: true }],
    tagHeight: 1.76,
    grip: [.429, 1.052, .277],
  };
}

export function vehicleSkinTransform(kind) {
  const mount = vehicleSkinMounts[kind] ?? vehicleSkinMounts.bike;
  const s = mount.scale ?? 1;
  return new Float32Array([
    s, 0, 0, 0,
    0, s, 0, 0,
    0, 0, s, 0,
    mount.hip[0] - s * RIDER_SKIN_HIP[0],
    mount.hip[1] - s * RIDER_SKIN_HIP[1],
    mount.hip[2] - s * RIDER_SKIN_HIP[2],
    1,
  ]);
}

// The workshop preview also consumes the same model poses and has its own
// renderer. Only the riding device provides a shared range allocation.
function uploadRig(gpu,shapes) {
  return gpu.rigMeshes ? gpu.rigMeshes(shapes) : shapes.map(shape=>shape ? new gpu.Mesh(shape) : null);
}

export function uploadPoweredRig(gpu, kind) {
  const model = kind === 'ebike' ? makeEbike() : kind === 'chair' ? makeWheelchair() : makeTrailBike();
  const [frame,body,wheels,casters,steering,forkLower,swing,base]=uploadRig(gpu,
    [model.frame,model.body,model.wheels,model.casters,model.steering,model.forkLower,model.swing,model.base]);
  return {
    ...model,
    kind,
    skinTransform: vehicleSkinTransform(kind),
    frame, body, wheels, casters, steering, forkLower, swing, base,
  };
}

// Pivot a mounted pose about the line between its soles. Apply the inverse to the
// steering target before fitting the arms so braking never pulls a hand off the bar.
function supportPitch(kind, pitch) {
  const pivot = riderContacts[kind].sole;
  return multiply(placement(pivot,0,0,pitch),placement(scale(pivot,-1)));
}

export function poweredRiderPose(rig, root, rider, entry, limbs) {
  const pushing = rider.footStep > 0 && rig.kind !== 'chair' && entry.hasLegs;
  const body = entry.mounted(rig.kind, pushing ? Math.ceil(rider.footStep * 5) : 0);
  const armed = (rig.kind !== 'chair' && entry.hasArms) || entry.animated;
  if (armed) limbs.arms(rig, entry.skin, rider.steering ?? 0, entry.fitted ? supportMotion(rig.kind,rider) : 0,
    entry.animated ? (rider.travel??0)*1.4 : 0);
  return poweredPose(rig,root,rider,body,armed ? limbs.mesh : null,entry.fitted);
}

export function poweredPose(rig, root, rider, skinBody = null, armMesh = null, fitted = false) {
  const bodyMesh = skinBody ?? rig.body;
  // A fitted chair has four fixed contacts, including the armrest and joystick.
  const pitch = fitted ? supportMotion(rig.kind,rider) : rider.brakePitch;
  const {chassis, swing} = rig.mounts.length
    ? suspensionPose(rig.kind,root,rig.mounts[0].center,rig.mounts[1].center,rig.swingPivot,rider)
    : {chassis:root, swing:root};
  const bodyRoot = pitch ? multiply(chassis, fitted ? supportPitch(rig.kind,-pitch) : placement(ORIGIN,0,0,-pitch)) : chassis;
  const bodyTransform = skinBody ? multiply(bodyRoot, rig.skinTransform ?? vehicleSkinTransform(rig.kind)) : bodyRoot;
  const items = [[rig.frame, chassis], [bodyMesh, bodyTransform]];
  if (skinBody && armMesh) items.push([armMesh, bodyTransform]);
  const angle = -.25 * rider.steering;
  const turn = rig.steering ? placement(rig.pivot, 0, angle, 0) : null;
  const steer = turn ? multiply(turn, placement(scale(rig.pivot, -1))) : null;
  if (turn) items.push([rig.steering, multiply(chassis, turn)]);
  if (rig.forkLower) items.push([rig.forkLower, multiply(root, turn)]);
  if (rig.swing) items.push([rig.swing, swing]);
  if (rig.base) items.push([rig.base, root]);
  for (const { center, radius, steer: swivels, caster } of rig.mounts) {
    const centerPoint = swivels ? transform(steer, center) : center;
    const yaw = swivels || caster ? angle : 0;
    const distance = rig.kind === 'chair' ? rider.travel - center[2] * (rider.wheelTurn ?? 0) : rider.travel;
    items.push([caster ? rig.casters : rig.wheels, multiply(root, placement(centerPoint, 0, yaw, -distance / radius))]);
  }
  return items;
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

export function makeRiderSkinBody(skinSpec, { excludeLimbs = 'none' } = {}) {
  const body = new Shape();
  emitCustomRiderBody(body, skinSpec, excludeLimbs);
  return body;
}

export function riderSkinBodyCache(gpu, capacity = 8) {
  const skins = new Map();
  return {
    prepare(skin) {
      if (!skin) return null;
      // Keep the compact default identity in saves, ghosts and room messages.
      if (skin.id === 'default') skin = everydayRider;
      const hash = skinSpecHash(skin) ?? '';
      const key = `${skin.id}:${hash}`;
      let entry = skins.get(key);
      if (entry) skins.delete(key);
      else {
        const info = analyzeSkinLimbs(skin);
        // Only allocate geometry for the vehicle actually used by this rider.
        const meshes = new Map();
        const meshFor = (excludeLimbs, mount, foot = 0) => {
          const variant = mount ? mount + '/' + foot : excludeLimbs;
          if (!meshes.has(variant)) {
            const shape = mount ? mountedBody(skin, info, mount, foot / 5) : makeRiderSkinBody(skin, { excludeLimbs });
            meshes.set(variant, new gpu.Mesh(shape));
          }
          return meshes.get(variant);
        };
        const standard=isEverydayRider(skin);
        const precise = standard || fittedSkinChains(info);
        entry = {
          skin, hash, animated:!!info.moving?.length, hasArms:info.hasArms, hasLegs:info.hasLegs, fitted:Boolean(precise),
          get mesh() { return meshFor('none'); },
          // The default torso is already part of the packed bicycle. A null
          // override selects rig.body without uploading a second copy.
          get bikeBodyMesh() {
            return standard && gpu.rigMeshes ? null : meshFor(info.hasArms || info.hasLegs || info.moving?.length ? 'all' : 'none');
          },
          get poweredBodyMesh() { return meshFor(info.hasArms || info.moving?.length ? 'arms' : 'none'); },
          mounted(vehicle, foot = 0) {
            if ((precise || info.moving?.length) && riderContacts[vehicle]) return meshFor(null, vehicle,foot);
            return vehicle === 'chair' ? this.mesh : this.poweredBodyMesh;
          },
          dispose() { for (const mesh of meshes.values()) mesh.dispose?.(); },
        };
      }
      skins.set(key, entry);
      if (skins.size > capacity) {
        const [old, build] = skins.entries().next().value;
        build.dispose();
        skins.delete(old);
      }
      return entry;
    },
  };
}

export function bicycleRigCache(gpu, capacity = 8) {
  const rigs = new Map();
  return {
    prepare(appearance) {
      const { paint, look, tyres, frame } = appearance;
      const key = [paint, tyres, frame, ...Object.values(look)].join('/');
      let rig = rigs.get(key);
      if (rig) rigs.delete(key);
      else {
        const shapes = makeRider(paint, look, tyres, frame, true, null);
        const upperCount = shapes.steering.indices.length;
        const lowerOffset = shapes.steering.vertices.length / 11;
        shapes.steering.vertices.push(...shapes.forkLower.vertices);
        for (const index of shapes.forkLower.indices) shapes.steering.indices.push(lowerOffset + index);
        const [chassis,wheel,fork,body] = uploadRig(gpu,[shapes.frame,shapes.wheels,shapes.steering,shapes.body]);
        rig = {
          frame: chassis, fork, wheel,
          forkUpper: { ...fork, count: upperCount, offset: fork.offset ?? 0 },
          forkLower: { ...fork, count: fork.count - upperCount, offset: (fork.offset ?? 0) + upperCount * Uint32Array.BYTES_PER_ELEMENT },
          body, pivot: shapes.pivot, grip: bicycleBars[look.category], look, paint,
        };
      }
      rigs.set(key, rig);
      if (rigs.size > capacity) {
        const [old, build] = rigs.entries().next().value;
        for (const mesh of [build.frame, build.fork, build.wheel, build.body]) mesh.dispose();
        rigs.delete(old);
      }
      return rig;
    },
  };
}

export function bicycleBodyTransform(pose) {
  const hip = [-.222, .99, 0];
  // The signed pitch already travels through limb fitting and local replays.
  const brake = clamp((pose.brakePitch ?? 0) / bicycleMotion.fullBrakePitch, -.5, 1);
  const flex = (pose.impact ?? 0) * bicycleMotion.landingFlex;
  const shift = [pose.tuck * bicycleMotion.tuckReach + pose.stand * .070 - brake * bicycleMotion.brakeShift,
    pose.bob + pose.stand * bicycleMotion.standRise - flex * (.32 + pose.stand * .68), 0];
  return multiply(
    placement(add(hip, shift), pose.bodyRoll ?? 0, 0,
      bicycleMotion.tuckPitch * pose.tuck + .055 * pose.stand + brake * bicycleMotion.brakeRelief - flex * 1.7),
    placement(scale(hip, -1)),
  );
}

function emitSkinAccessory(mesh, accessory, colors, points, height) {
  const { type, anchor = 'body', scale: size = 1, color } = accessory;
  const point = points[anchor] ?? points.body;
  const tint = color ?? colors.accent;
  const amount = size * height;
  if (type === 'eye') mesh.ellipsoid(add(point, [.17 * amount, .01, .09 * amount]), [.032 * amount, .040 * amount, .028 * amount], tint, 10, 6);
  else if (type === 'belly') mesh.ellipsoid(add(point, [.14 * amount, -.01, 0]), [.050 * amount, .18 * amount, .16 * amount], tint, 14, 8);
  else if (type === 'scarf') mesh.tube(add(point, [.02 * amount, .09 * amount, 0]), add(point, [.08 * amount, .02 * amount, 0]), .035 * amount, .028 * amount, tint, 10);
  else if (type === 'vest') mesh.ellipsoid(add(point, [.02 * amount, 0, 0]), [.19 * amount, .24 * amount, .21 * amount], tint, 14, 8, -.20);
  else if (type === 'tail') mesh.tube(add(point, [-.13 * amount, -.01, 0]), add(point, [-.29 * amount, .06 * amount, .08 * amount]), .035 * amount, .012 * amount, tint, 8);
  else if (type === 'antenna') {
    mesh.tube(add(point, [.02 * amount, .13 * amount, 0]), add(point, [.06 * amount, .29 * amount, .04 * amount]), .012 * amount, .008 * amount, tint, 7);
    mesh.ellipsoid(add(point, [.06 * amount, .30 * amount, .04 * amount]), [.025 * amount, .025 * amount, .025 * amount], tint, 8, 5);
  }
}

function emitDeclaredSkinModel(mesh, spec, excludeLimbs = 'none') {
  if (isEverydayRider(spec)) {
    emitTrailBody(mesh);
    const tubes = createTrailTubes();
    emitStaticSkinParts(mesh, trailRiderLimbs, excludeLimbs, null, tubes.append);
    tubes.draw(mesh);
  } else {
    emitStaticSkinParts(mesh, spec, excludeLimbs);
  }
}

function emitCustomRiderBody(mesh, spec, excludeLimbs = 'none') {
  if (!spec || isEverydayRider(spec) || spec.model?.parts?.length) {
    emitDeclaredSkinModel(mesh, spec ?? everydayRider, excludeLimbs);
    return;
  }
  const palette = spec.palette ?? {}, p = spec.proportions ?? {};
  const h = p.heightScale ?? 1, width = p.bodyWidthScale ?? 1, depth = p.bodyDepthScale ?? 1;
  const headWidth = p.headWidthScale ?? 1, headHeight = p.headHeightScale ?? 1;
  const neckWidth = p.neckWidthScale ?? 1, neckLength = p.neckLengthScale ?? .08;
  const body = palette.body ?? shirt, belly = palette.belly ?? body, eye = palette.eye ?? '#172719';
  const accent = palette.accent ?? '#e6e2c5', skinTone = palette.skin ?? body;
  const hip = [-.222, .990, 0];
  const point = (x, y, z = 0) => [hip[0] + x * depth, hip[1] + y * h, z * width];
  const bodyCenter = point(.10, .23);
  mesh.ellipsoid(bodyCenter, [.205 * depth, .29 * h, .235 * width], body, 18, 12, -.24);
  mesh.ellipsoid(point(.235, .255), [.075 * depth, .19 * h, .18 * width], belly, 16, 9, -.20);
  const shoulder = point(.01, .39), headBase = point(.07, .48 + neckLength * .55);
  if (spec.headMode === 'integrated') mesh.ellipsoid(headBase, [.205 * depth, .205 * h * headHeight, .185 * width * headWidth], body, 18, 11, -.10);
  else {
    mesh.tube(shoulder, headBase, .065 * neckWidth, .058 * neckWidth, skinTone, 10);
    mesh.ellipsoid(headBase, [.145 * depth, .18 * h * headHeight, .145 * width * headWidth], skinTone, 16, 10, -.10);
  }
  const eyeScale = Math.min(headWidth, headHeight);
  mesh.ellipsoid(add(headBase, [.17 * depth, .02 * h, .085 * width * eyeScale]), [.035 * depth, .043 * h, .030 * width], eye, 10, 6);
  mesh.ellipsoid(add(headBase, [.17 * depth, .02 * h, -.085 * width * eyeScale]), [.035 * depth, .043 * h, .030 * width], eye, 10, 6);
  if (excludeLimbs==='none'&&spec.limbMode !== 'hidden') for (const side of [-1, 1]) {
    const radius = .052 * (p.limbRadiusScale ?? 1), hand = [.43, 1.052, side * .238];
    const shoulderPoint = point(.01, .39, side * .15 * width), elbow = point(.20, .28, side * .21 * width);
    mesh.tube(shoulderPoint, elbow, radius, radius * .86, body, 9);
    mesh.tube(elbow, hand, radius * .78, radius * .55, skinTone, 9);
    mesh.ellipsoid(hand, [.045 * (p.handScale ?? 1), .032 * (p.handScale ?? 1), .035 * (p.handScale ?? 1)], skinTone, 9, 6);
  }
  if (excludeLimbs!=='all'&&spec.limbMode === 'full') for (const side of [-1, 1]) {
    const radius = .055 * (p.limbRadiusScale ?? 1), thigh = point(-.04, -.01, side * .13 * width);
    const knee = point(.02, -.22, side * .16 * width), ankle = point(.13, -.42, side * .15 * width);
    mesh.tube(thigh, knee, radius, radius * .86, body, 9);
    mesh.tube(knee, ankle, radius * .80, radius * .52, skinTone, 9);
    mesh.ellipsoid(ankle, [.12 * (p.footScale ?? 1), .042 * (p.footScale ?? 1), .052 * (p.footScale ?? 1)], accent, 10, 6);
  }
  const points = { body: bodyCenter, head: headBase, back: bodyCenter, leftHand: [.43, 1.052, -.238], rightHand: [.43, 1.052, .238] };
  for (const accessory of spec.accessories ?? []) emitSkinAccessory(mesh, accessory, { body, belly, eye, accent }, points, h);
}

export function makeRider(paint = 'classic', look = bicycleStyle(), tyres = 'stock', geometry = 'stock', includeBody = true, skinSpec = null) {
  const frame = new Shape(), wheels = new Shape(), steering = new Shape(), forkLower = new Shape(), body = new Shape();
  const { color: teal, shade: tealShaded, highlight } = bicyclePaints[paint];
  const chrome = '#90a69c', rubber = '#242d2b', trim = bicycleTrim[look.trim];
  const aero = look.category === 'road' || geometry === 'aero', light = look.category === 'climb' || geometry === 'agile';
  const head = [.426, aero ? .846 : .876, 0];
  const fork = [.51, .684, 0];
  const seatTube = [light ? -.168 : -.192, look.category === 'gravel' ? .719 : .764, 0];

  frame.tube(CRANK, seatTube, .044, .031, teal, 11);
  frame.tube(seatTube, head, paint === 'shared' ? .035 : .028, .034, highlight, 10);
  if (aero) frame.ellipsoid([.261, .545, 0], [.378, .047, .025], teal, 14, 7, .82);
  else frame.tube(CRANK, fork, light ? .032 : .051, light ? .027 : .038, teal, 11);
  frame.tube(head, fork, .044, .054, tealShaded, 12);
  frame.tube(seatTube, SEAT, .019, .019, chrome, 10);
  frame.tube([seatTube[0], seatTube[1] - .015, 0], [seatTube[0], seatTube[1] + .022, 0], .035, .034, '#b8c3bb', 10);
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
  if (includeBody) {
    if (skinSpec?.id && skinSpec.id !== 'default') emitCustomRiderBody(body, skinSpec);
    else emitTrailBody(body);
  }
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

function bicyclePedal(side, angle) {
  return [CRANK[0] + CRANK_RADIUS * Math.cos(angle), CRANK[1] + CRANK_RADIUS * Math.sin(angle), side * .146];
}

const everydayEligibility = new WeakMap();
export function isEverydayRider(skin) {
  if (skin === everydayRider || skin?.id === 'default') return true;
  if (skin?.id !== everydayRider.id) return false;
  if (!everydayEligibility.has(skin)) {
    everydayEligibility.set(skin, skinSpecHash(skin) === skinSpecHash(everydayRider));
  }
  return everydayEligibility.get(skin);
}

// Opt in by geometry and explicit role, never by a user-supplied skin id. Cache misses too.
const fittedChains = new WeakMap();
function fittedChain(parts, side, arm) {
  if (fittedChains.has(parts)) return fittedChains.get(parts);
  const name = side < 0 ? 'left' : 'right';
  const anchor = name + (arm ? 'Hand' : 'Foot');
  const find = suffix => {
    const bind = ['sleeve','upper_leg'].includes(suffix) ? 'upper' : ['forearm','lower_leg'].includes(suffix) ? 'lower' : 'end';
    return parts.find(p=>p.anchor===anchor&&p.bind===bind) ?? parts.find(p=>p.anchor===anchor&&p.id===name+'_'+suffix);
  };
  const first = find(arm ? 'sleeve' : 'upper_leg');
  const second = find(arm ? 'forearm' : 'lower_leg');
  const end = find(arm ? 'hand' : 'shoe');
  let chain = null;
  if (first?.from && second?.from && end?.center && end.primitive !== 'ellipsoid' &&
      end.center[2]*side > 0 && Math.hypot(...subtract(first.to,second.from)) < .003) {
    const a = first.from, b = second.from, c = second.to;
    const fits = arm
      ? a[0] < b[0] && b[0] < end.center[0] && Math.hypot(...subtract(c,end.center)) < .003
      : a[1] > b[1] && b[1] > c[1] && end.center[1] <= c[1] && !end.yaw &&
        Math.hypot(...subtract(c,end.center)) < .12;
    if (fits) chain = { a, b, c, end };
  }
  fittedChains.set(parts, chain);
  return chain;
}

export function fittedSkinChains(info) {
  return Number(!!fittedChain(info.armParts.left,-1,true)) + Number(!!fittedChain(info.armParts.right,1,true)) +
    Number(!!fittedChain(info.legParts.left,-1,false)) + Number(!!fittedChain(info.legParts.right,1,false));
}

function fitImportedArm(parts, side, grip, bodyPose) {
  const chain = fittedChain(parts, side, true);
  return chain ? fitArm(chain.a, chain.b, chain.end.center, side, grip, bodyPose) : null;
}

function fitEverydayArm(parts, side, grip, bodyPose) {
  const sleeve = parts.find(part => part.id.endsWith('_sleeve'));
  const hand = parts.find(part => part.id.endsWith('_hand'));
  const shoulder = sleeve.from, wrist = hand.center;
  const elbow = parts.find(part => part.id.endsWith('_forearm')).from;
  return fitArm(shoulder, elbow, wrist, side, grip, bodyPose);
}

// Preserve the original order of interpolation, subtraction and addition,
// with only the final joint position surviving the solve.
function moveJoint(p, a, b, start, end, t) {
  return [
    mix(start[0],end[0],t)+(p[0]-mix(a[0],b[0],t)),
    mix(start[1],end[1],t)+(p[1]-mix(a[1],b[1],t)),
    mix(start[2],end[2],t)+(p[2]-mix(a[2],b[2],t)),
  ];
}

// Pin the hand to the selected bar. Flex both segments around the elbow as the torso moves.
function fitArm(shoulder, elbow, wrist, side, grip, bodyPose) {
  const upper = bodyPose ? transform(bodyPose, shoulder).slice(0,3) : shoulder;
  const d = subtract(grip, upper), length = Math.max(.001, Math.hypot(d[0],d[1],d[2]));
  const upperLength = .30, lowerLength = .32;
  const reach = Math.min(length, upperLength + lowerLength);
  const mid = (upperLength ** 2 - lowerLength ** 2 + reach ** 2) / (2 * Math.max(.001, reach));
  const bend = Math.sqrt(Math.max(0, upperLength ** 2 - mid ** 2));
  const axis = scale(d, 1 / length), pole = [-.4, -.9, side * .35];
  const projected = normalize(subtract(pole, scale(axis, dot(axis, pole))));
  const joint = add(lerpPoint(upper, grip, clamp(mid / Math.max(.001, reach), 0, 1)), scale(projected, bend));
  return p => {
    const lower = p[0] >= elbow[0];
    const a = lower ? elbow : shoulder, b = lower ? wrist : elbow;
    const t = clamp((p[0] - a[0]) / (b[0] - a[0]), 0, 1);
    return moveJoint(p,a,b,lower ? joint : upper,lower ? grip : joint,t);
  };
}

// The sole under the ball of the foot stays on the upper pedal face as the shoe pitches.
function fitEverydayBicycleLeg(parts, side, angle, bodyPose, foot, stride) {
  const thigh = parts.find(part => part.id.endsWith('_upper_leg'));
  const hip = thigh.from, knee = parts.find(part => part.id.endsWith('_lower_leg')).from;
  const ankle = parts.find(part => part.id.endsWith('_ankle')).to;
  const shoe = parts.find(part => part.id.endsWith('_shoe'));
  return fitBicycleLeg(hip, knee, ankle, shoe, side, angle, bodyPose, foot, stride);
}

function fitImportedBicycleLeg(parts, side, angle, bodyPose, foot, stride) {
  const chain = fittedChain(parts, side, false);
  return chain ? fitBicycleLeg(chain.a, chain.b, chain.c, chain.end, side, angle, bodyPose, foot, stride) : null;
}

function bicycleFootTarget(pedal, side, foot, stride) {
  if (!foot) return pedal;
  // As the bike rolls backwards, the planted foot moves forward relative to the frame.
  const ground = stride == null ? [-.09, 0, side * .23] :
    [-.12 + side * .19 * Math.sin(stride), .095 * Math.max(0, -side * Math.cos(stride)) - PEDAL_SIZE[1] / 2, side * .25];
  return lerpPoint(pedal, ground, foot);
}

function fitBicycleLeg(hip, knee, ankle, shoe, side, angle, bodyPose, foot, stride) {
  const pedal = bicycleFootTarget(bicyclePedal(side, angle), side, foot, stride);
  const roll = mix(shoe.roll + .12 * Math.sin(angle) - .07, 0, stride == null ? 0 : foot);
  const contact = transform(placement(ORIGIN, 0, 0, roll), [shoe.size[0] * .18, -shoe.size[1] / 2, 0]);
  const center = subtract(add(pedal, [0, PEDAL_SIZE[1] / 2, 0]), contact);
  return fitLeg(hip, knee, ankle, shoe, roll, center, bodyPose);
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

// Pose the selected riding kit on a standing skeleton. Reuse each garment,
// glove and shoe, including user-authored limb chains.
export function standingRider(skin) {
  const standard=isEverydayRider(skin);
  const torso=new Shape(),head=new Shape(),limbs=new Shape();
  const kit=standard?trailRiderLimbs:skin;
  const info=analyzeSkinLimbs(kit);
  let pivot=trailRiderArt.headCenter;
  if(standard)emitTrailBody(torso,head);
  else if(skin.model?.parts?.length) {
    const face=part=>part.anchor==='head'||part.id==='head';
    emitStaticSkinParts(torso,skin,'all',(_,p)=>face(p));
    emitStaticSkinParts(head,skin,'all',(_,p)=>!face(p));
    pivot=info.staticParts.find(p=>p.id==='head')?.center??pivot;
  } else emitCustomRiderBody(torso,skin,'all');
  const hip=RIDER_SKIN_HIP;
  function pose({hands,weight,dip,turn,look}) {
    limbs.clearGeometry();
    const tilt=standard?.53:.22;
    const bodyPose=multiply(placement([.016,.855-dip,weight],-.07*weight,turn,tilt-.65*dip),
      placement(scale(hip,-1)));
    const headPose=multiply(bodyPose,multiply(placement(pivot,0,look,standard?-.49-dip:-.24),placement(scale(pivot,-1))));
    const tubes=standard?createTrailTubes():null;
    emitAnimatedSkinLimbs(limbs,kit,{
      bodyPose,steerTransform:placement(ORIGIN),grip:[0,0,0],spin:0,drawTube:tubes?.append,
      fitArm(parts,s) {
        const contact=hands[s===1?1:0];
        if(standard)return fitEverydayArm(parts,s,contact,bodyPose);
        const fit=fitImportedArm(parts,s,contact,bodyPose);
        if(fit)return fit;
        const sleeve=parts.find(p=>p.id.endsWith('_sleeve'));
        const forearm=parts.find(p=>p.id.endsWith('_forearm'));
        const glove=parts.find(p=>p.id.endsWith('_hand'));
        if(sleeve?.from&&forearm?.from&&glove?.center&&sleeve.from[0]<forearm.from[0]&&forearm.from[0]<glove.center[0])
          return fitArm(sleeve.from,forearm.from,glove.center,s,contact,bodyPose);
        const {minX,spanX}=info.armSpan[s<0?'left':'right'];
        const end=parts.find(p=>p.center)?.center??[minX+spanX,1.05,s*.23];
        return p=>lerpPoint(transform(bodyPose,p),add(contact,subtract(p,end)),clamp((p[0]-minX)/spanX,0,1));
      },
      fitLeg(parts,s) {
        const chain=fittedChain(parts,s,false);
        const shoe=chain?.end??parts.find(p=>p.id.endsWith('_shoe'));
        const sole=[.06+s*.075,(shoe?.size?.[1]??.1)/2,s*.195];
        if(chain)return fitLeg(chain.a,chain.b,chain.c,shoe,0,sole,bodyPose);
        const thigh=parts.find(p=>p.id.endsWith('_upper_leg'));
        const shin=parts.find(p=>p.id.endsWith('_lower_leg'));
        const ankle=parts.find(p=>p.id.endsWith('_ankle'))?.to??shin?.to;
        if(thigh?.from&&shin?.from&&ankle&&shoe?.center&&shoe.size&&thigh.from[1]>shin.from[1]&&shin.from[1]>ankle[1])
          return fitLeg(thigh.from,shin.from,ankle,shoe,0,sole,bodyPose);
        const {hipY,spanY}=info.legSpan[s<0?'left':'right'];
        const anchor=shoe?.center??[.08,hipY-spanY,s*.14];
        return {point:p=>lerpPoint(transform(bodyPose,p),add(sole,subtract(p,anchor)),clamp((hipY-p[1])/spanY,0,1)),shoe,roll:0};
      },
    });
    tubes?.draw(limbs);
    for(const s of [-1,1]){
      const side=s<0?'left':'right';
      if(!info.armParts[side].length){
        const shoulder=[.04,1.31,s*.16],elbow=[.19,1.14,s*.21],wrist=[.41,1.05,s*.23];
        const point=fitArm(shoulder,elbow,wrist,s,hands[s===1?1:0],bodyPose);
        limbs.tube(point(shoulder),point(elbow),.08,.05,skin.palette?.body??'#276eac');
        limbs.tube(point(elbow),point(wrist),.05,.035,skin.palette?.skin??'#e0a67e');
        limbs.ellipsoid(point(wrist),[.063,.044,.048],skin.palette?.accent??'#293b41');
      }
      if(!info.legParts[side].length){
        const a=transform(bodyPose,add(hip,[0,0,s*.1])),b=[s*.075,.085,s*.195],knee=bendLeg(a,b);
        limbs.tube(a,knee,.095,.065,skin.palette?.body??'#345064');
        limbs.tube(knee,b,.06,.04,skin.palette?.skin??'#e0a67e');
        limbs.ellipsoid(add(b,[.044,-.033,0]),[.13,.05,.066],skin.palette?.accent??'#273347');
      }
    }
    return {bodyPose,headPose};
  }
  return {torso,head,limbs,pose};
}

// Powered vehicles have fixed foot supports. Bake the fit once per skin/vehicle.
function mountedBody(skin, info, vehicle, foot = 0) {
  const standard = isEverydayRider(skin);
  const torso = standard ? seatedTorso(vehicle) : undefined;
  if (standard) {
    skin = trailRiderLimbs;
    info = analyzeSkinLimbs(skin);
  }
  const mesh = new Shape();
  const mount = vehicleSkinTransform(vehicle), contacts = riderContacts[vehicle];
  const local = p => p.map((v,i) => (v - mount[12+i]) / mount[0]);
  const fits = {};
  for (const side of [-1,1]) {
    const name = side < 0 ? 'left' : 'right';
    const parts = info.legParts[name];
    const leg = standard ? {
      a: parts.find(part=>part.id.endsWith('_upper_leg')).from,
      b: parts.find(part=>part.id.endsWith('_lower_leg')).from,
      c: parts.find(part=>part.id.endsWith('_ankle')).to,
      end: parts.find(part=>part.id.endsWith('_shoe')),
    } : fittedChain(parts,side,false);
    if (leg) {
      const [x,y,z] = contacts.sole;
      const center = local([mix(x,-.09,foot),y*(1-foot),mix(z,.276,foot)*side]);
      center[1] += leg.end.size[1] / 2;
      fits[name+'Foot'] = fitLeg(leg.a,leg.b,leg.c,leg.end,0,center,null);
    }
    if (vehicle === 'chair') {
      const point = (standard ? fitEverydayArm : fitImportedArm)(info.armParts[name],side,local(contacts[name]),torso);
      if (point) fits[name+'Hand'] = { point };
    }
  }
  if (standard) emitTrailBody(mesh,mesh,torso);
  const tubes = standard ? createTrailTubes() : null;
  emitStaticSkinParts(mesh, skin, vehicle === 'chair' ? 'none' : 'arms', null, tubes?.append, fits);
  tubes?.draw(mesh);
  return mesh;
}

function emitBicycleCranks(shape, spin) {
  for (const side of [-1, 1]) {
    const a = spin + (side < 0 ? Math.PI : 0);
    const pedal = bicyclePedal(side, a);
    shape.tube([CRANK[0], CRANK[1], side * .076], [pedal[0], pedal[1], side * .103], .020, .017, '#b4baab', 8);
    shape.tube([pedal[0], pedal[1], side * .095], [pedal[0], pedal[1], side * .189], .011, .011, '#6b7c70', 9);
    shape.box(pedal, PEDAL_SIZE, '#354742');
    shape.box([pedal[0], pedal[1], side * .2], [.068, .018, .010], '#d1a05a');
  }
}

export function movingPoweredSkinArms(skinSpec, rig, steering = 0, shape = new Shape(), brakePitch = 0, phase = 0) {
  if (rig.kind==='chair' && skinSpec?.schemaVersion===2) {
    emitAnimatedSkinLimbs(shape,skinSpec,{bodyPose:null,steerTransform:null,grip:null,spin:phase,mode:'powered'});
    return shape;
  }
  const standard = isEverydayRider(skinSpec);
  if ((!standard && !skinSpec?.model?.parts?.length) || !rig?.steering || !rig?.grip) return shape;
  const angle = -.25 * steering;
  const turn = placement(rig.pivot, 0, angle, 0);
  const steer = multiply(turn, placement(scale(rig.pivot, -1)));
  const tubes = standard ? shape.trailTubes ?? createTrailTubes() : null;
  emitAnimatedSkinLimbs(shape, standard ? trailRiderLimbs : skinSpec, {
    drawTube: tubes?.append,
    fitArm: standard ? fitEverydayArm : fitImportedArm,
    bodyPose: standard ? seatedTorso(rig.kind) : null,
    steerTransform: brakePitch ? multiply(supportPitch(rig.kind,brakePitch),steer) : steer,
    grip: rig.grip,
    spin: phase,
    mode: 'powered',
    skinTransform: rig.skinTransform ?? vehicleSkinTransform(rig.kind),
  });
  tubes?.draw(shape);
  return shape;
}

export function movingParts(distance, steerTransform, grip = grips, rider, shape = new Shape()) {
  const spin = rider?.pedalPhase ?? (-distance / TYRE_RADIUS / WHEEL_TEETH_RATIO);
  const foot = rider?.footStep ?? 0;
  const stride = rider?.reversing ? -distance * TAU / 1.2 : null;
  const tuck = rider?.tuck ?? 0, stand = rider?.stand ?? 0;
  const bob = .009 * Math.cos(spin * 2) + stand * .012 * Math.sin(spin)
    + (stride == null ? 0 : foot * (.008 * Math.cos(2 * stride) - .035));
  const bodyPose = bicycleBodyTransform({ tuck, stand, bob, brakePitch: rider?.brakePitch, bodyRoll: rider?.bodyRoll,
    impact: rider?.impact });
  const standard = !rider?.skin || isEverydayRider(rider.skin);
  if (standard || rider.skin.model?.parts?.length) {
    emitBicycleCranks(shape, spin);
    const tubes = standard ? shape.trailTubes ?? createTrailTubes() : null;
    emitAnimatedSkinLimbs(shape, standard ? trailRiderLimbs : rider.skin, {
      drawTube: tubes?.append,
      bodyPose, steerTransform, grip, spin, mode: 'bike', crankRadius: CRANK_RADIUS,
      fitArm: standard ? fitEverydayArm : fitImportedArm,
      fitLeg: (parts,side,angle,body) => (standard ? fitEverydayBicycleLeg : fitImportedBicycleLeg)(
        parts,side,angle,body,foot,stride),
    });
    tubes?.draw(shape);
    return { shape, bodyPose };
  }
  const customSkin = rider?.skin?.id && rider.skin.id !== 'default';
  const palette = rider?.skin?.palette ?? {};
  const limbSkin = customSkin && rider.skin.headMode === 'integrated' ? palette.body ?? skin : skin;
  const limbSleeve = customSkin ? palette.body ?? sleeve : sleeve;
  const limbShorts = customSkin ? palette.belly ?? shorts : shorts;
  for (const side of [-1, 1]) {
    const a = spin + (side < 0 ? Math.PI : 0);
    const pedal = bicyclePedal(side, a);
    const footAngle = mix(.12 * Math.sin(a) - .07, 0, stride == null ? 0 : foot);
    const shoePlacement = placement(add(bicycleFootTarget(pedal, side, foot, stride), [.037, .032, 0]), 0, 0, footAngle);
    const hip = transform(bodyPose, [-.222, .990, side * .109]);
    const ankle = transform(shoePlacement, [-.076, .048, 0]);
    const knee = bendLeg(hip, ankle);
    const cuff = lerpPoint(hip, knee, .82);
    const shoeCuff = lerpPoint(ankle, knee, .29);
    shape.tube([CRANK[0], CRANK[1], side * .076], [pedal[0], pedal[1], side * .103], .020, .017, '#b4baab', 8);
    shape.tube([pedal[0], pedal[1], side * .095], [pedal[0], pedal[1], side * .189], .011, .011, '#6b7c70', 9);
    shape.box(pedal, PEDAL_SIZE, '#354742');
    shape.box([pedal[0], pedal[1], side * .2], [.068, .018, .010], '#d1a05a');
    shape.tube(hip, cuff, .080, .060, limbShorts, 11);
    shape.tube(lerpPoint(cuff, knee, -.17), cuff, .064, .059, limbSleeve, 11);
    shape.tube(cuff, knee, .056, .050, limbSkin, 11, false);
    shape.ellipsoid(knee, [.053, .049, .054], limbSkin, 10, 6);
    shape.tube(knee, shoeCuff, .050, .031, limbSkin, 11, false);
    shape.tube(shoeCuff, ankle, .033, .028, '#d9d8b9', 10);
    shape.ellipsoid(transform(shoePlacement, ORIGIN), [.115, .043, .050], '#e8e2c8', 14, 7, footAngle);
    shape.ellipsoid(transform(shoePlacement, [.010, -.028, 0]), [.118, .020, .051], '#536758', 15, 7, footAngle);
    shape.tube(transform(shoePlacement, [-.033, .038, side * .035]), transform(shoePlacement, [.061, .015, side * .043]), .007, .005, '#567c6f', 6);

    const shoulder = transform(bodyPose, [-.02, 1.347, side * .143]);
    const hand = transform(steerTransform, [grip[0], grip[1] + .016, side * grip[2]]);
    const elbow = lerpPoint(transform(bodyPose, [.151, 1.136, side * .204]), hand, tuck * .25);
    const hem = lerpPoint(shoulder, elbow, .57);
    shape.ellipsoid(shoulder, [.067, .075, .071], limbSleeve, 13, 7, -.22);
    shape.tube(shoulder, hem, .070, .058, limbSleeve, 11);
    shape.tube(hem, elbow, .052, .041, limbSkin, 10, false);
    shape.ellipsoid(elbow, [.043, .048, .042], limbSkin, 10, 6);
    shape.tube(elbow, hand.slice(0, 3), .045, .028, limbSkin, 11);
    shape.ellipsoid(hand, [.048, .029, .038], limbSkin, 11, 7, -.12);
  }
  return { shape, bodyPose };
}
