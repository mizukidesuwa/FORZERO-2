// @ts-check
import everydayRider from './everyday-rider.cjs';

/** @typedef {import('./skin-rules.cjs').SkinModelPrimitive} Part */
/** @typedef {[number, number, number]} Point */

export const trailKit = Object.freeze({
  shell: '#278bb8', crown: '#4aa4c4', liner: '#213c49', vent: '#183743',
  jersey: '#276eac', yoke: '#3589b9', flank: '#235d89', hem: '#224e68',
  stripe: '#cdf2ea', inset: '#183e5b',
  shorts: '#454e54', glove: '#293b41',
  skin: '#e0a67e', sock: '#3e535a', shoe: '#cf9e43',
});

// Local modelling coordinates in metres. The compact saved and network skin stays "default".
export const trailRiderArt = Object.freeze({
  meshTriangleLimit: 3200,
  headCenter: [.184, 1.477, 0],
  headPitch: -.14,
  // Seated posture relative to the road bike. Rotate about the waist, keeping
  // the helmet level and the hips and foot contacts in the seat frame.
  waist: [-.193,1.028,0],
  seatedPitch: { trail:.23 },
});

/** @param {-1 | 1} side @returns {Part[]} */
function trailLimbs(side) {
  const label = side < 0 ? 'left' : 'right';
  /** @param {number} x @param {number} y @param {number} z @returns {Point} */
  const p = (x, y, z) => [x, y, side * z];
  const arm = side < 0 ? 'leftHand' : 'rightHand';
  const leg = side < 0 ? 'leftFoot' : 'rightFoot';
  /** @param {string} id @param {string} material @param {typeof arm | typeof leg} anchor
   * @param {Point} from @param {Point} to @param {number} radius @param {number} radius2 @returns {Part} */
  const tube = (id, material, anchor, from, to, radius, radius2) => ({
    id: label + '_' + id, primitive: 'tube', material, anchor, from, to, radius, radius2, yaw: 0, roll: 0,
  });
  const shoulder = p(.042, 1.302, .158), elbow = p(.192, 1.133, .218);
  const cuff = p(.128, 1.205, .194), wrist = p(.411, 1.054, .231);
  const hip = p(-.228, 1.005, .083), knee = p(.047, .760, .132);
  const shortsEnd = p(-.005, .806, .122), sockTop = p(-.064, .593, .140), ankle = p(-.093, .545, .143);
  return [
    tube('sleeve', 'jersey', arm, shoulder, cuff, .091, .077),
    tube('upper_arm', 'skin', arm, cuff, elbow, .055, .047),
    tube('forearm', 'skin', arm, elbow, wrist, .047, .032),
    { id: label + '_hand', primitive: 'bevel-box', material: 'glove', anchor: arm,
      center: wrist, size: [.088, .060, .070], yaw: 0, roll: -.13 },
    tube('upper_leg', 'shorts', leg, hip, shortsEnd, .109, .085),
    tube('knee', 'skin', leg, shortsEnd, knee, .061, .055),
    tube('lower_leg', 'skin', leg, knee, sockTop, .055, .043),
    tube('ankle', 'sock', leg, sockTop, ankle, .046, .037),
    { id: label + '_shoe', primitive: 'bevel-box', material: 'shoe', anchor: leg,
      center: p(-.073, .519, .143), size: [.183, .075, .100], yaw: 0, roll: -.046 },
  ];
}

// Only passed to the renderer. The public declaration still identifies existing imports and ghosts.
/** @type {Readonly<import('../ride/rider-skin.js').SkinSpec>} */
export const trailRiderLimbs = Object.freeze({
  ...everydayRider, palette: trailKit,
  model: { version: 1, parts: [...trailLimbs(-1), ...trailLimbs(1)] },
});
