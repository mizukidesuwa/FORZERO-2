// Exact terrain-clipped convex PolyLot builders for irregular natural rocks
// (tai-tam-tuk cliff-outcrop) and elliptical mounds (shunde parkHills/parkTower).
// Each prism emits its own independent PolyLot with ONE outer ring — never merge
// multiple prisms into a single PolyLot's rings[], because MapWorldQuery treats
// rings[1..] as interior holes.

const TAU = Math.PI * 2;

/** Matches FORZERO-6/src/world/assets/mountain-scenery.js:hash01 verbatim. */
function hash01(a, b, c = 0) {
  const v = Math.sin(a * 12.9898 + b * 78.233 + c * 37.719) * 43758.5453;
  return v - Math.floor(v);
}

/** 2D monotone-chain convex hull (CCW in XZ), returning [[x, z], ...]. */
export function convexHull2D(points) {
  if (points.length <= 2) return points.slice();
  const sorted = points
    .slice()
    .sort((a, b) => (a[0] !== b[0] ? a[0] - b[0] : a[1] - b[1]));
  const unique = [];
  for (const p of sorted) {
    const prev = unique[unique.length - 1];
    if (!prev || Math.hypot(p[0] - prev[0], p[1] - prev[1]) > 1e-6) {
      unique.push(p);
    }
  }
  if (unique.length <= 2) return unique;
  const cross = (o, a, b) => (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0]);
  const lower = [];
  for (const p of unique) {
    while (lower.length >= 2 && cross(lower[lower.length - 2], lower[lower.length - 1], p) <= 1e-9) {
      lower.pop();
    }
    lower.push(p);
  }
  const upper = [];
  for (let i = unique.length - 1; i >= 0; i--) {
    const p = unique[i];
    while (upper.length >= 2 && cross(upper[upper.length - 2], upper[upper.length - 1], p) <= 1e-9) {
      upper.pop();
    }
    upper.push(p);
  }
  lower.pop();
  upper.pop();
  return lower.concat(upper);
}

function makePolyLotFromRing(ring, low, roof) {
  let minX = Infinity, maxX = -Infinity, minZ = Infinity, maxZ = -Infinity;
  for (const [px, pz] of ring) {
    if (px < minX) minX = px;
    if (px > maxX) maxX = px;
    if (pz < minZ) minZ = pz;
    if (pz > maxZ) maxZ = pz;
  }
  return {
    x: (minX + maxX) * 0.5,
    z: (minZ + maxZ) * 0.5,
    w: maxX - minX,
    depth: maxZ - minZ,
    low,
    roof,
    rings: [ring],
  };
}

/**
 * Generate the exact 3 pentagonal rock prisms of emitCliffOutcrop lifted by
 * specY = rideElevation(spec.x, spec.z), clip every triangle edge to the rider
 * height band y - terrain(wx, wz) in [minBand, maxBand], and emit one convex
 * PolyLot per prism.
 *
 * @param {{ x: number, z: number, width: number, depth: number, height: number, yaw?: number }} spec
 * @param {(wx: number, wz: number) => number} elevFn
 * @param {number} [minBand]
 * @param {number} [maxBand]
 */
export function buildCliffOutcropPolyLots(spec, elevFn, minBand = 0.0, maxBand = 1.8) {
  const { x, z, width, depth, height, yaw = 0 } = spec;
  const specY = elevFn(x, z);
  const cos = Math.cos(yaw), sin = Math.sin(yaw);
  const pt = (u, y, v) => [x + u * cos + v * sin, specY + y, z - u * sin + v * cos];

  const fracture = hash01(x, z) - 0.5;
  const prisms = [
    [0, 0, width * 0.44, height, depth * 0.44, 0.25 + fracture],
    [-width * 0.24, depth * 0.14, width * 0.28, height * (0.72 + fracture * 0.18), depth * 0.30, 1.35],
    [width * 0.22, -depth * 0.16, width * 0.25, height * (0.56 - fracture * 0.18), depth * 0.26, 2.45],
  ];

  const lots = [];
  for (const [ox, oz, rx, ry, rz, twist] of prisms) {
    const sides = 5;
    const base = [];
    const shoulder = [];
    for (let i = 0; i < sides; i++) {
      const a = (i / sides) * TAU + twist;
      const wob = 0.86 + 0.24 * Math.sin(i * 2.7 + twist * 2.1);
      base.push(pt(ox + Math.cos(a) * rx * wob, -0.45, oz + Math.sin(a) * rz * wob));
      const a2 = a + 0.22;
      const wob2 = 0.62 + 0.20 * Math.cos(i * 1.9 - twist);
      shoulder.push(pt(ox + Math.cos(a2) * rx * wob2, ry * (0.64 + 0.14 * (i % 2)), oz + Math.sin(a2) * rz * wob2));
    }
    const peak = pt(ox + rx * 0.08, ry, oz - rz * 0.06);

    const tris = [];
    for (let i = 0; i < sides; i++) {
      const j = (i + 1) % sides;
      tris.push([base[i], shoulder[j], base[j]]);
      tris.push([base[i], shoulder[i], shoulder[j]]);
      tris.push([shoulder[i], peak, shoulder[j]]);
    }

    const clipped = [];
    const clipEdge = (p, dp, q, dq) => {
      if (Math.abs(dq - dp) < 1e-9) return;
      for (const plane of [minBand, maxBand]) {
        if ((dp < plane && dq > plane) || (dp > plane && dq < plane)) {
          const t = (plane - dp) / (dq - dp);
          clipped.push([p[0] + t * (q[0] - p[0]), p[2] + t * (q[2] - p[2])]);
        }
      }
    };

    for (const tri of tris) {
      const ds = tri.map(v => v[1] - elevFn(v[0], v[2]));
      for (let i = 0; i < 3; i++) {
        if (ds[i] >= minBand && ds[i] <= maxBand) {
          clipped.push([tri[i][0], tri[i][2]]);
        }
      }
      clipEdge(tri[0], ds[0], tri[1], ds[1]);
      clipEdge(tri[1], ds[1], tri[2], ds[2]);
      clipEdge(tri[2], ds[2], tri[0], ds[0]);
    }

    if (clipped.length < 3) continue;
    const hull = convexHull2D(clipped);
    if (hull.length < 3) continue;
    lots.push(makePolyLotFromRing(hull, -Infinity, specY + ry));
  }
  return lots;
}

/**
 * Emit an elliptical PolyLot ring with `segs` vertices matching the given
 * center and semi-axes (rx, rz).
 */
export function buildEllipsePolyLot(cx, cz, rx, rz, low = -Infinity, roof = Infinity, segs = 16) {
  const ring = [];
  for (let i = 0; i < segs; i++) {
    const a = (i / segs) * TAU;
    ring.push([cx + Math.cos(a) * rx, cz + Math.sin(a) * rz]);
  }
  return makePolyLotFromRing(ring, low, roof);
}
