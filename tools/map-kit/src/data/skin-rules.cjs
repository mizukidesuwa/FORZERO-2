// @ts-check
'use strict';
const skinV2 = require('./skin-v2.cjs');

/** @param {Record<string, any>} source */
function parseSkinV2(source) {
  return skinV2.parse(source,{
    id:new RegExp(SKIN_CONSTANTS.skinIdPattern),retired:SKIN_CONSTANTS.retiredIds,
    vehicles:SKIN_CONSTANTS.vehicles,defaults:SKIN_CONSTANTS.proportionDefaults,envelope:skinModelEnvelope,
  });
}

const SKIN_ID_LIMIT = 48;
const SKIN_CONSTANTS = Object.freeze({
  retiredIds: Object.freeze(['yellow-orb', 'forzero-club-rider']),
  schemaVersion: 1,
  rig: 'shared-rider-v1',
  maxAccessories: 6,
  maxTriangleBudget: 4000,
  maxModelParts: 72,
  maxIdLength: SKIN_ID_LIMIT,
  skinIdPattern: `^[a-z0-9][a-z0-9_-]{0,${SKIN_ID_LIMIT-1}}$`,
  maxLabelLength: 64,
  maxPaletteEntries: 16,
  maxUnresolvedEntries: 12,
  maxSpecBytes: 50_000,
  modelAnchors: Object.freeze(['body', 'head', 'neck', 'back', 'leftHand', 'rightHand', 'leftFoot', 'rightFoot']),
  partIdPattern: '^[a-z][a-z0-9_-]{0,31}$',
  materialPattern: '^[a-z][a-zA-Z0-9_-]{0,23}$',
  forbiddenPartPattern: 'helmet|backpack',
  coordinateRange: Object.freeze([-2.5, 2.5]),
  sizeRange: Object.freeze([.004, 1.2]),
  radiusRange: Object.freeze([.004, .45]),
  modelTriangleCosts: Object.freeze({ ellipsoid: 288, tube: 40, box: 12, 'bevel-box': 44 }),
  classes: Object.freeze(['palette', 'accessory', 'model']),
  headModes: Object.freeze(['separate', 'integrated']),
  limbModes: Object.freeze(['full', 'simplified', 'hidden']),
  animationProfiles: Object.freeze(['seated', 'seated-soft', 'upright']),
  vehicles: Object.freeze(['bike', 'ebike', 'chair', 'trail']),
  accessories: Object.freeze(['eye', 'belly', 'scarf', 'vest', 'tail', 'antenna']),
  proportionRules: Object.freeze({
    heightScale: Object.freeze([0.94, 1.06]),
    bodyWidthScale: Object.freeze([0.88, 1.14]),
    bodyDepthScale: Object.freeze([0.88, 1.14]),
    headWidthScale: Object.freeze([0.90, 1.12]),
    headHeightScale: Object.freeze([0.90, 1.12]),
    limbRadiusScale: Object.freeze([0.85, 1.12]),
    handScale: Object.freeze([0.85, 1.15]),
    footScale: Object.freeze([0.85, 1.15]),
    neckWidthScale: Object.freeze([0.88, 1.14]),
    neckLengthScale: Object.freeze([0.04, 0.22]),
  }),
  proportionDefaults: Object.freeze({
    heightScale: 1,
    bodyWidthScale: 1,
    bodyDepthScale: 1,
    headWidthScale: 1,
    headHeightScale: 1,
    limbRadiusScale: 1,
    handScale: 1,
    footScale: 1,
    neckWidthScale: 1,
    neckLengthScale: 0.08,
  }),
  boundsRules: Object.freeze({
    width: Object.freeze([0.76, 1.10]),
    height: Object.freeze([1.42, 1.92]),
    depth: Object.freeze([0.60, 0.96]),
  }),
  geometryRules: Object.freeze({
    depth: Object.freeze([0.45, 0.96]),
    height: Object.freeze([1.08, 1.90]),
    width: Object.freeze([0.40, 1.10]),
    bodySpan: Object.freeze([0.26, 0.78]),
    headSpan: Object.freeze([0.18, 0.56]),
    bodyEllipsoid: Object.freeze([
      Object.freeze([0.15, 0.27]), Object.freeze([0.21, 0.35]), Object.freeze([0.14, 0.29]),
    ]),
    bodyBox: Object.freeze([
      Object.freeze([0.30, 0.54]), Object.freeze([0.42, 0.70]), Object.freeze([0.28, 0.58]),
    ]),
    headEllipsoid: Object.freeze([
      Object.freeze([0.11, 0.22]), Object.freeze([0.11, 0.22]), Object.freeze([0.11, 0.22]),
    ]),
    headBox: Object.freeze([
      Object.freeze([0.22, 0.44]), Object.freeze([0.22, 0.44]), Object.freeze([0.22, 0.44]),
    ]),
    bodyCenter: Object.freeze([
      Object.freeze([-0.35, 0.15]), Object.freeze([1.05, 1.30]), Object.freeze([-0.10, 0.10]),
    ]),
    headCenter: Object.freeze([
      Object.freeze([-0.05, 0.20]), Object.freeze([1.45, 1.72]), Object.freeze([-0.10, 0.10]),
    ]),
    hipOffset: Object.freeze({ xFactor: 0.72, xMinimum: 0.76, yFactor: 0.75, zFactor: 0.72 }),
  }),
  riderHip: Object.freeze([-0.222, 0.990, 0]),
});

/** Count validated primitives using the same costs as Shape and the LAN admission gate.
 * @param {readonly {primitive:string}[]} parts @returns {number}
 */
function skinTriangleCount(parts) {
  const costs = /** @type {Record<string,number>} */ (SKIN_CONSTANTS.modelTriangleCosts);
  return parts.reduce((sum, p) => sum + (Object.hasOwn(p,'v2') ? skinV2.cost(p) : costs[p.primitive]), 0);
}

/**
 * @typedef {'ellipsoid' | 'tube' | 'box' | 'bevel-box'} SkinPrimitiveKind
 * @typedef {object} SkinModelPrimitive
 * @property {string} id
 * @property {SkinPrimitiveKind} primitive
 * @property {string} material
 * @property {boolean} [v2]
 * @property {string} [bind]
 * @property {number} [intensity]
 * @property {string} [finish]
 * @property {number} [sides]
 * @property {any} [geometry]
 * @property {any[]} [chain]
 * @property {string} [anchor]
 * @property {number[]} [center]
 * @property {number[]} [size]
 * @property {number[]} [from]
 * @property {number[]} [to]
 * @property {number} [radius]
 * @property {number} [radius2]
 * @property {number} yaw
 * @property {number} roll
 * @typedef {{ low: number[], high: number[] }} SkinPartBounds
 */

/**
 * @param {'ellipsoid' | 'box' | 'bevel-box'} primitive
 * @param {number[]} scaledSize
 * @param {number} yaw
 * @param {number} roll
 * @returns {number[]}
 */
function rotatedSkinHalfExtents(primitive, scaledSize, yaw, roll) {
  const [x, y, z] = scaledSize;
  const cosYaw = Math.cos(yaw), sinYaw = Math.sin(yaw);
  const cosRoll = Math.cos(roll), sinRoll = Math.sin(roll);
  // Shape uses placement(center, 0, yaw, roll): roll about Z, then yaw about Y.
  const rows = [
    [cosYaw * cosRoll, -cosYaw * sinRoll, sinYaw],
    [sinRoll, cosRoll, 0],
    [-sinYaw * cosRoll, sinYaw * sinRoll, cosYaw],
  ];
  return rows.map(([rx, ry, rz]) => primitive === 'ellipsoid'
    ? Math.hypot(rx * x, ry * y, rz * z)
    : (Math.abs(rx * x) + Math.abs(ry * y) + Math.abs(rz * z)) * 0.5);
}

/**
 * Compute the scaled model and part bounds used by both skin validators.
 * @param {readonly SkinModelPrimitive[]} parts
 * @param {Readonly<Record<string, number>>} proportions
 * @returns {SkinPartBounds & { partBounds: Map<string, SkinPartBounds> }}
 */
function skinModelEnvelope(parts, proportions) {
  const [hipX, hipY] = SKIN_CONSTANTS.riderHip;
  const { heightScale, bodyWidthScale, bodyDepthScale, headHeightScale, headWidthScale, limbRadiusScale } = proportions;
  const low = [Infinity, Infinity, Infinity], high = [-Infinity, -Infinity, -Infinity];
  /** @type {Map<string, SkinPartBounds>} */
  const partBounds = new Map();
  /** @param {number[]} coords */
  const point = ([x, y, z]) => [
    hipX + (x - hipX) * bodyDepthScale,
    hipY + (y - hipY) * heightScale,
    z * bodyWidthScale,
  ];
  /**
   * @param {string} id
   * @param {number[]} center
   * @param {number[]} extent
   */
  const include = (id, center, extent) => {
    const lo = center.map((value, axis) => value - extent[axis]);
    const hi = center.map((value, axis) => value + extent[axis]);
    for (let axis = 0; axis < 3; axis++) {
      low[axis] = Math.min(low[axis], lo[axis]);
      high[axis] = Math.max(high[axis], hi[axis]);
    }
    partBounds.set(id, { low: lo, high: hi });
  };
  for (const part of parts) {
    if (part.primitive === 'tube') {
      const from = point(part.from ?? [0, 0, 0]);
      const to = point(part.to ?? [0, 0, 0]);
      const baseRadius = part.radius ?? 0;
      const radius = Math.max(baseRadius, part.radius2 ?? baseRadius) * limbRadiusScale;
      include(part.id, from.map((value, axis) => (value + to[axis]) * 0.5),
        from.map((value, axis) => Math.abs(to[axis] - value) * 0.5 + radius));
      continue;
    }
    const isHead = /head|eye/i.test(part.id);
    const axisScale = [
      bodyDepthScale,
      heightScale * (isHead ? headHeightScale : 1),
      bodyWidthScale * (isHead ? headWidthScale : 1),
    ];
    const center = point(part.center ?? [0, 0, 0]);
    const scaledSize = (part.size ?? [0, 0, 0]).map((value, axis) => value * axisScale[axis]);
    include(part.id, center, rotatedSkinHalfExtents(part.primitive, scaledSize, part.yaw, part.roll));
  }
  return { low, high, partBounds };
}

/** @param {any} spec @returns {string} */
function canonicalSkinText(spec) {
  return JSON.stringify({
    schemaVersion: spec.schemaVersion,
    id: spec.id,
    label: spec.label,
    class: spec.class,
    rig: spec.rig,
    palette: spec.palette,
    proportions: spec.proportions,
    headMode: spec.headMode,
    limbMode: spec.limbMode,
    animationProfile: spec.animationProfile,
    accessories: spec.accessories,
    allowedVehicles: spec.allowedVehicles,
    bounds: spec.bounds,
    triangleBudget: spec.triangleBudget,
    model: spec.model ?? null,
    unlock: spec.unlock ?? null,
  });
}

/** @param {any} spec @returns {string} */
function computeSkinSpecHash(spec) {
  let hash = 2166136261;
  for (const char of canonicalSkinText(spec)) {
    hash ^= char.codePointAt(0) ?? 0;
    hash = Math.imul(hash, 16777619) >>> 0;
  }
  return `fnv1a-${hash.toString(16).padStart(8, '0')}`;
}

module.exports = {
  SKIN_CONSTANTS, skinV2, parseSkinV2,
  skinTriangleCount,
  skinModelEnvelope,
  canonicalSkinText,
  computeSkinSpecHash,
};
