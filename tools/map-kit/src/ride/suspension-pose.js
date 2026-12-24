// @ts-check
import { clamp, multiply, placement, scale, subtract, transform } from '../core/math.js';
import { suspension } from '../data/dynamics.js';

/** @typedef {{brakePitch?:number, frontTravel?:number, rearTravel?:number}} Motion
 * @typedef {'trail'|'ebike'|'chair'} PoweredKind */

/** Pitch about the foot supports. The hands are fitted to the inverse pose.
 * @param {PoweredKind} kind @param {Motion} motion */
export function supportMotion(kind, motion) {
  if (kind === 'chair') return 0;
  const landing = Math.max(0, Math.min(motion.frontTravel ?? 0, motion.rearTravel ?? 0));
  return clamp((motion.brakePitch ?? 0) + landing * .6, -.155, .165);
}

/** The hubs and lower fork stay in contact space. Rotate the sprung frame
 * about the displaced rear support. The swing arm follows its frame pivot
 * while its other end remains fixed to the rear axle.
 * @param {PoweredKind} kind @param {Float32Array} root
 * @param {number[]} rear @param {number[]} front @param {number[]|undefined} pivot
 * @param {Motion} motion */
export function suspensionPose(kind, root, rear, front, pivot, motion) {
  const f = motion.frontTravel ?? 0, r = motion.rearTravel ?? 0;
  if (!f && !r) return { chassis: root, swing: root };
  const limit = suspension[kind].travel * .625;
  const drop = clamp(r, -limit, limit);
  const pitch = Math.atan2(drop - clamp(f, -limit, limit), front[0] - rear[0]);
  const axis = [rear[0], rear[1] - drop, 0];
  const mount = multiply(placement(axis, 0, 0, pitch), placement([-rear[0], -rear[1], 0]));
  const chassis = multiply(root, mount);
  if (!pivot) return { chassis, swing: root };
  const [x,y] = subtract(pivot, rear);
  const [u,v] = subtract(transform(mount, pivot), rear);
  const angle = Math.atan2(v, u) - Math.atan2(y, x);
  const arm = placement(rear, 0, 0, angle);
  // Allow the short bushing at the frame end to telescope along the arm.
  const ratio = Math.hypot(u, v) / Math.hypot(x, y);
  arm[0] *= ratio; arm[1] *= ratio; arm[4] *= ratio; arm[5] *= ratio;
  return { chassis, swing: multiply(root, multiply(arm, placement(scale(rear, -1)))) };
}
