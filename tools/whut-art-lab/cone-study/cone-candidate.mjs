// @ts-check
import { Shape, readShapeGeometry } from '../../map-kit/src/core/shape.js';
import { emitCampusSignal } from '../../map-kit/src/world/assets/traffic-vehicles.js';
import { encounterRules } from '../../map-kit/src/data/campus-events.js';
import { cross, dot, normalize, subtract } from '../../map-kit/src/core/math.js';
import { convexHull2D } from './pose-review/pose-geometry.mjs';

export const CONE_SPEC = Object.freeze({
  baseWidth: 0.54,
  baseHalf: 0.27,
  baseDeckHalf: 0.24,
  baseSkirtY: 0.036,
  baseTopY: 0.056,
  footInnerHalf: 0.195,
  undersideWallY: 0.018,
  undersideHollowR: 0.165,
  undersideHollowY: 0.044,
  collarY: 0.080,
  collarR: 0.228,
  shaftBottomR: 0.208,
  shaftTopY: 0.860,
  shaftTopR: 0.050,
  topInnerR: 0.031,
  throatBottomY: 0.795,
  throatBottomR: 0.025,
  sides: 8,
  // Flush non-overlapping vertical bands from collarY (0.080) to shaftTopY (0.860)
  bands: [
    { y0: 0.080, y1: 0.350, color: '#ff6a15', label: 'orange_lower' },
    { y0: 0.350, y1: 0.480, color: '#fff4d6', label: 'reflective_lower' },
    { y0: 0.480, y1: 0.575, color: '#ff6a15', label: 'orange_mid' },
    { y0: 0.575, y1: 0.675, color: '#fff4d6', label: 'reflective_upper' },
    { y0: 0.675, y1: 0.860, color: '#ff6a15', label: 'orange_top' },
  ],
});

/**
 * Exact shaft radius along the straight linear taper between collarY and shaftTopY.
 * @param {number} y
 */
export function shaftRadiusAt(y) {
  const t = (y - CONE_SPEC.collarY) / (CONE_SPEC.shaftTopY - CONE_SPEC.collarY);
  return CONE_SPEC.shaftBottomR + (CONE_SPEC.shaftTopR - CONE_SPEC.shaftBottomR) * t;
}

/**
 * Compute exact 4-cone construction taper positions from the runtime formula:
 * (`campus-events.js:134-142`, `traffic.cpp:82,329-338`)
 *   d_i = stopDistance - (i + 1) * spacing   (i = 0..3)
 *   offset_i = (leftHand ? -1 : 1) * (lane - (3 - i) * taper)
 * With travel direction +X (`f = [1, 0, 0]`) and first encountered cone (i = 3)
 * at relative origin `(0, 0)`:
 *   p.x = d_i - d_3 = k * spacing            (k = 3 - i = 0..3)
 *   p.z = +offset_i = (leftHand ? +1 : -1) * k * taper
 * @param {{ leftHand?: boolean }} [opts]
 */
export function computeWorksConeArray({ leftHand = false } = {}) {
  const { spacing, taper } = encounterRules;
  const stopDistance = 4 * spacing;
  const dFirst = stopDistance - (3 + 1) * spacing; // 0
  const lane = 0; // relative to first cone's curb offset
  const sign = leftHand ? -1 : 1;
  const out = [];
  for (let k = 0; k < 4; k++) {
    const i = 3 - k; // encounter order k=0..3 corresponds to runtime loop i=3,2,1,0
    const d = stopDistance - (i + 1) * spacing;
    const offset = sign * (lane - (3 - i) * taper);
    out.push({
      encounterIndex: k,
      runtimeLoopIndex: i,
      x: Number((d - dFirst).toFixed(6)),
      z: Number(offset.toFixed(6)),
    });
  }
  return out;
}

/**
 * Emit a planar quad using its exact unit geometric face normal, oriented to
 * agree with `orientRef`. Eliminates coplanar split shading seams and sloped
 * wall normal mismatch.
 * @param {Shape} shape
 * @param {number[]} a @param {number[]} b @param {number[]} c @param {number[]} d
 * @param {string} color
 * @param {number[]} orientRef
 */
function emitPlanarQuad(shape, a, b, c, d, color, orientRef) {
  let n = normalize(cross(subtract(b, a), subtract(c, a)));
  if (dot(n, orientRef) < 0) {
    n = [-n[0], -n[1], -n[2]];
    shape.quad(a, d, c, b, color, n);
  } else {
    shape.quad(a, b, c, d, color, n);
  }
}

/**
 * Emit a triangle with winding strictly verified to agree with `desiredNormal`.
 * @param {Shape} shape
 * @param {number[]} a @param {number[]} b @param {number[]} c
 * @param {string} color
 * @param {number[]} desiredNormal
 */
function emitTri(shape, a, b, c, color, desiredNormal) {
  const n = normalize(desiredNormal);
  const geomN = normalize(cross(subtract(b, a), subtract(c, a)));
  if (dot(geomN, n) >= 0) shape.triangle(a, b, c, color, n);
  else shape.triangle(a, c, b, color, n);
}

/**
 * Generate the 8 perimeter points around an axis-aligned square of half-size `h`
 * ordered to align 1-to-1 with `Shape.tube(..., sides=8)` vertices.
 * @param {number} h
 * @param {number} y
 * @returns {number[][]}
 */
function squareRing8(h, y) {
  /** @type {number[][]} */
  const pts = [];
  for (let i = 0; i < 8; i++) {
    const ang = (Math.PI * 2 * i) / 8;
    const dx = Math.cos(ang);
    const dz = -Math.sin(ang);
    const scale = h / Math.max(Math.abs(dx), Math.abs(dz));
    pts.push([dx * scale, y, dz * scale]);
  }
  return pts;
}

/**
 * Generate the 8 vertices of a circle in the XZ plane matching `Shape.tube(..., sides=8)`.
 * @param {number} r
 * @param {number} y
 * @returns {number[][]}
 */
function circleRing8(r, y) {
  /** @type {number[][]} */
  const pts = [];
  for (let i = 0; i < 8; i++) {
    const ang = (Math.PI * 2 * i) / 8;
    pts.push([Math.cos(ang) * r, y, -Math.sin(ang) * r]);
  }
  return pts;
}

/**
 * Build Original A directly by calling the repo's unmodified `emitCampusSignal`.
 * @returns {Shape}
 */
export function buildOriginalCone() {
  const shape = new Shape();
  emitCampusSignal({ kind: 'cone' }, { shape });
  return shape;
}

/**
 * Standalone reusable low-poly construction cone Candidate B.
 * Same origin (0,0,0 on base bottom plane y=0), coordinate system (+Y up, +X forward,
 * right-handed, metres), footprint (0.54x0.54 m), visual height (0.86 m), single
 * vertex-colored material batch, zero textures, zero shaders.
 * @param {{ shape: Shape }} sinks
 */
export function emitConstructionConeCandidate({ shape }) {
  const S = CONE_SPEC;
  const hOut = S.baseHalf;
  const hDeck = S.baseDeckHalf;
  const hIn = S.footInnerHalf;
  const ySkirt = S.baseSkirtY;
  const yTop = S.baseTopY;
  const yWall = S.undersideWallY;
  const yHollow = S.undersideHollowY;

  const rubberBottom = '#343940';
  const rubberWall = '#292e34';
  const rubberFloor = '#24292e';
  const rubberHollow = '#181c21';
  const rubberSkirt = '#33383d';
  const rubberBevel = '#3c4248';
  const rubberDeck = '#383e44';
  const orangeCollar = '#f05e10';
  const orangeLip = '#f25e10';
  const throatWall = '#3b2216';
  const throatCap = '#24140d';

  // 1. Weighted rubber base: perimeter bottom rim resting cleanly on y = 0
  const sqOutBot = squareRing8(hOut, 0);
  const sqInBot = squareRing8(hIn, 0);
  const sqInWall = squareRing8(hIn, yWall);
  const hollowBot = circleRing8(S.undersideHollowR, yWall);
  const hollowTop = circleRing8(S.undersideHollowR * 0.88, yHollow);

  for (let i = 0; i < 8; i++) {
    const j = (i + 1) % 8;
    // Flat bottom resting rim (y = 0, exact -Y normal)
    emitPlanarQuad(shape, sqOutBot[i], sqOutBot[j], sqInBot[j], sqInBot[i], rubberBottom, [0, -1, 0]);
    // Inner vertical recess lip (exact planar inward axis normal, 0 deg split)
    const midX = (sqInBot[i][0] + sqInBot[j][0]) * 0.5;
    const midZ = (sqInBot[i][2] + sqInBot[j][2]) * 0.5;
    emitPlanarQuad(shape, sqInBot[i], sqInBot[j], sqInWall[j], sqInWall[i], rubberWall, [-midX, 0, -midZ]);
    // Recessed underside floor (y = yWall, exact -Y normal)
    emitPlanarQuad(shape, sqInWall[i], sqInWall[j], hollowBot[j], hollowBot[i], rubberFloor, [0, -1, 0]);
    // Central hollow cone-cavity wall (exact planar inward-sloped normal)
    const hmx = (hollowBot[i][0] + hollowBot[j][0]) * 0.5;
    const hmz = (hollowBot[i][2] + hollowBot[j][2]) * 0.5;
    emitPlanarQuad(shape, hollowBot[i], hollowBot[j], hollowTop[j], hollowTop[i], rubberHollow, [-hmx, -0.22, -hmz]);
    // Central hollow cavity cap (y = yHollow, exact -Y normal)
    emitTri(shape, [0, yHollow, 0], hollowTop[j], hollowTop[i], rubberHollow, [0, -1, 0]);
  }

  // 2. Outer rubber skirt (y = 0 -> 0.036), chamfered bevel (0.036 -> 0.056), flat deck (y = 0.056)
  const sqOutSkirt = squareRing8(hOut, ySkirt);
  const sqDeck = squareRing8(hDeck, yTop);
  const collarRing = circleRing8(S.collarR, yTop);

  for (let i = 0; i < 8; i++) {
    const j = (i + 1) % 8;
    const mx = (sqOutBot[i][0] + sqOutBot[j][0]) * 0.5;
    const mz = (sqOutBot[i][2] + sqOutBot[j][2]) * 0.5;
    // Vertical rubber skirt: exact planar axis normal so both coplanar halves match (0 deg diff)
    emitPlanarQuad(shape, sqOutBot[i], sqOutBot[j], sqOutSkirt[j], sqOutSkirt[i], rubberSkirt, [mx, 0, mz]);
    // Chamfered bevel slope: exact planar outward-upward normal
    emitPlanarQuad(shape, sqOutSkirt[i], sqOutSkirt[j], sqDeck[j], sqDeck[i], rubberBevel, [mx, 0.25, mz]);
    // Flat rubber top deck joining square rim to octagonal collar (exact +Y normal)
    emitPlanarQuad(shape, sqDeck[i], sqDeck[j], collarRing[j], collarRing[i], rubberDeck, [0, 1, 0]);
  }

  // 3. Flared base collar fillet (y = 0.056 -> 0.080)
  shape.tube([0, yTop, 0], [0, S.collarY, 0], S.collarR, S.shaftBottomR, orangeCollar, S.sides, false);

  // 4. Five flush edge-to-edge tapered shaft bands (no overlapping sleeves, no z-fighting)
  for (const band of S.bands) {
    shape.tube(
      [0, band.y0, 0],
      [0, band.y1, 0],
      shaftRadiusAt(band.y0),
      shaftRadiusAt(band.y1),
      band.color,
      S.sides,
      false,
    );
  }

  // 5. Hollow recessed top opening (y = 0.860)
  const topOuter = circleRing8(S.shaftTopR, S.shaftTopY);
  const topInner = circleRing8(S.topInnerR, S.shaftTopY);
  const throatBot = circleRing8(S.throatBottomR, S.throatBottomY);

  for (let i = 0; i < 8; i++) {
    const j = (i + 1) % 8;
    // Flat top lip ring (exact +Y normal)
    emitPlanarQuad(shape, topOuter[i], topOuter[j], topInner[j], topInner[i], orangeLip, [0, 1, 0]);
    // Inward-facing dark inner throat: exact planar face normal (0 deg deviation instead of 67.47 deg)
    const tmx = (topInner[i][0] + topInner[j][0]) * 0.5;
    const tmz = (topInner[i][2] + topInner[j][2]) * 0.5;
    emitPlanarQuad(shape, topInner[i], topInner[j], throatBot[j], throatBot[i], throatWall, [-tmx, 0.09, -tmz]);
    // Inner dark cap (exact +Y normal)
    emitTri(shape, [0, S.throatBottomY, 0], throatBot[i], throatBot[j], throatCap, [0, 1, 0]);
  }
}

/**
 * Build Candidate B Shape.
 * @returns {Shape}
 */
export function buildCandidateCone() {
  const shape = new Shape();
  emitConstructionConeCandidate({ shape });
  return shape;
}

/**
 * Apply rigid-body rotation by `angleRad` around axis Z (clockwise toward +X when angleRad > 0)
 * about `pivot`, then apply vertical translation `offsetY`.
 * @param {number[]} p
 * @param {number} angleRad
 * @param {[number, number, number]} pivot
 * @param {number} offsetY
 * @returns {[number, number, number]}
 */
export function rigidTransformPoint(p, angleRad, pivot, offsetY = 0) {
  const c = Math.cos(angleRad);
  const s = Math.sin(angleRad);
  const dx = p[0] - pivot[0];
  const dy = p[1] - pivot[1];
  return [pivot[0] + dx * c + dy * s, pivot[1] - dx * s + dy * c + offsetY, p[2]];
}

/**
 * Rotate a direction normal with the same rigid-body rotation.
 * @param {number[]} n
 * @param {number} angleRad
 * @returns {[number, number, number]}
 */
export function rigidTransformNormal(n, angleRad) {
  const c = Math.cos(angleRad);
  const s = Math.sin(angleRad);
  return [n[0] * c + n[1] * s, -n[0] * s + n[1] * c, n[2]];
}

/**
 * Compute exact rigid-body pose transforms (upright, tipping 38 deg, side_lying rest)
 * directly from the mesh's 2D XY convex hull so minY == 0 without scaling or squashing.
 * @param {Shape} shape
 */
export function computeRigidPoses(shape) {
  const { vertices } = readShapeGeometry(shape);
  const nVerts = vertices.length / 11;
  /** @type {Array<[number, number]>} */
  const xyPts = [];
  let maxXAtBottom = -Infinity;
  for (let i = 0; i < nVerts; i++) {
    const x = vertices[i * 11];
    const y = vertices[i * 11 + 1];
    xyPts.push([x, y]);
    if (y <= 1e-4 && x > maxXAtBottom) maxXAtBottom = x;
  }

  const hull = convexHull2D(xyPts);
  let restAngleRad = Math.PI / 2;
  let bestEdge = null;
  for (let i = 0; i < hull.length; i++) {
    const a = hull[i];
    const b = hull[(i + 1) % hull.length];
    const lo = a[1] <= b[1] ? a : b;
    const hi = a[1] <= b[1] ? b : a;
    if (lo[0] > 0.1 && hi[0] > 0 && lo[1] < 0.2 && hi[1] > 0.7) {
      const dx = hi[0] - lo[0];
      const dy = hi[1] - lo[1];
      restAngleRad = Math.atan2(dy, dx);
      if (restAngleRad < 0) restAngleRad += Math.PI;
      bestEdge = { lo, hi };
      break;
    }
  }

  const pivotTip = /** @type {[number, number, number]} */ ([maxXAtBottom, 0, 0]);
  const specs = [
    { name: 'upright', label: '直立', angleRad: 0, pivot: /** @type {[number, number, number]} */ ([0, 0, 0]) },
    { name: 'tipping', label: '倾倒中间姿态示意 (38°)', angleRad: (38 * Math.PI) / 180, pivot: pivotTip },
    { name: 'side_lying', label: '侧躺姿态示意', angleRad: restAngleRad, pivot: pivotTip },
  ];

  const poses = {};
  for (const sp of specs) {
    let minY = Infinity;
    let maxY = -Infinity;
    let minX = Infinity;
    let maxX = -Infinity;
    let minZ = Infinity;
    let maxZ = -Infinity;
    for (let i = 0; i < nVerts; i++) {
      const p = rigidTransformPoint(
        [vertices[i * 11], vertices[i * 11 + 1], vertices[i * 11 + 2]],
        sp.angleRad,
        sp.pivot,
        0,
      );
      if (p[0] < minX) minX = p[0];
      if (p[0] > maxX) maxX = p[0];
      if (p[1] < minY) minY = p[1];
      if (p[1] > maxY) maxY = p[1];
      if (p[2] < minZ) minZ = p[2];
      if (p[2] > maxZ) maxZ = p[2];
    }
    const offsetY = -minY;
    const contacts = [];
    for (let i = 0; i < nVerts; i++) {
      const p = rigidTransformPoint(
        [vertices[i * 11], vertices[i * 11 + 1], vertices[i * 11 + 2]],
        sp.angleRad,
        sp.pivot,
        offsetY,
      );
      if (p[1] <= 1e-4) {
        if (!contacts.some((q) => Math.hypot(q[0] - p[0], q[1] - p[1], q[2] - p[2]) < 1e-4)) {
          contacts.push([Number(p[0].toFixed(5)), Number(p[1].toFixed(5)), Number(p[2].toFixed(5))]);
        }
      }
    }
    contacts.sort((a, b) => (Math.abs(a[0] - b[0]) > 1e-4 ? a[0] - b[0] : a[2] - b[2]));
    poses[sp.name] = {
      name: sp.name,
      label: sp.label,
      tilt_deg: Number(((sp.angleRad * 180) / Math.PI).toFixed(3)),
      angle_rad: sp.angleRad,
      pivot: sp.pivot,
      offset_y: offsetY,
      rest_min_y_before_offset: minY,
      ground_min_y_after_offset: 0,
      bounds: {
        min: [Number(minX.toFixed(5)), 0, Number(minZ.toFixed(5))],
        max: [Number(maxX.toFixed(5)), Number((maxY + offsetY).toFixed(5)), Number(maxZ.toFixed(5))],
      },
      contact_count: contacts.length,
      contacts,
      support_edge_local: bestEdge,
    };
  }
  return poses;
}
