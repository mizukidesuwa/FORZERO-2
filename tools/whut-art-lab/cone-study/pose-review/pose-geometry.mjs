// @ts-check
/**
 * Pure, model-agnostic rigid-body pose & ground-plane contact geometry module.
 *
 * Conventions:
 *   - Right-handed Cartesian coordinates, units in metres (m).
 *   - +X forward, +Y up, +Z right.
 *   - Column-major 4x4 matrices matching src/render/camera.cpp (mat4_transform_point):
 *       x' = m[0]*x + m[4]*y + m[8]*z  + m[12]
 *       y' = m[1]*x + m[5]*y + m[9]*z  + m[13]
 *       z' = m[2]*x + m[6]*y + m[10]*z + m[14]
 *
 * Design rules:
 *   - ZERO file I/O, ZERO cone-specific constants, ZERO UI/render dependencies.
 *   - Always reports UNCORRECTED signed distance / penetration / hover FIRST.
 *   - Never silently lifts poses; recommended_support_offset is emitted separately.
 *   - Geometric envelope metrics are NOT mass, center-of-mass, inertia, or dynamics.
 */

const EPS_AREA = 1e-10;
const EPS_CONTACT = 1e-4;
const EPS_NORM = 1e-12;

/** @typedef {[number, number, number]} Vec3 */
/** @typedef {number[]} Mat4 Column-major 16-element matrix */
/** @typedef {{ vertices: Float32Array|Float64Array|number[], indices: Uint32Array|Uint16Array|number[], stride?: number }} MeshInput */

/** @param {Vec3} a @param {Vec3} b @returns {number} */
export function dot3(a, b) {
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

/** @param {Vec3} a @param {Vec3} b @returns {Vec3} */
export function cross3(a, b) {
  return [
    a[1] * b[2] - a[2] * b[1],
    a[2] * b[0] - a[0] * b[2],
    a[0] * b[1] - a[1] * b[0],
  ];
}

/** @param {Vec3} a @param {Vec3} b @returns {Vec3} */
export function sub3(a, b) {
  return [a[0] - b[0], a[1] - b[1], a[2] - b[2]];
}

/** @param {Vec3} a @param {Vec3} b @returns {Vec3} */
export function add3(a, b) {
  return [a[0] + b[0], a[1] + b[1], a[2] + b[2]];
}

/** @param {Vec3} a @param {number} s @returns {Vec3} */
export function scale3(a, s) {
  return [a[0] * s, a[1] * s, a[2] * s];
}

/** @param {Vec3} a @returns {number} */
export function len3(a) {
  return Math.hypot(a[0], a[1], a[2]);
}

/** @param {Vec3} a @returns {Vec3} */
export function normalize3(a) {
  const l = len3(a);
  if (!Number.isFinite(l) || l <= EPS_NORM) {
    throw new Error(`Cannot normalize zero or non-finite vector: [${a.join(', ')}]`);
  }
  return [a[0] / l, a[1] / l, a[2] / l];
}

/** @returns {Mat4} */
export function identityMat4() {
  return [
    1, 0, 0, 0,
    0, 1, 0, 0,
    0, 0, 1, 0,
    0, 0, 0, 1,
  ];
}

/**
 * Column-major multiplication A * B (matching src/render/camera.cpp mat4_multiply).
 * @param {Mat4} a @param {Mat4} b @returns {Mat4}
 */
export function multiplyMat4(a, b) {
  const r = new Array(16);
  for (let col = 0; col < 16; col += 4) {
    for (let row = 0; row < 4; row++) {
      r[col + row] =
        a[row] * b[col] +
        a[row + 4] * b[col + 1] +
        a[row + 8] * b[col + 2] +
        a[row + 12] * b[col + 3];
    }
  }
  return r;
}

/** @param {Vec3} t @returns {Mat4} */
export function translationMat4(t) {
  return [
    1, 0, 0, 0,
    0, 1, 0, 0,
    0, 0, 1, 0,
    t[0], t[1], t[2], 1,
  ];
}

/**
 * Right-handed rotation matrix about unit axis by angleRad (Rodrigues formula).
 * @param {Vec3} axis @param {number} angleRad @returns {Mat4}
 */
export function rotationAxisAngleMat4(axis, angleRad) {
  if (!Number.isFinite(angleRad)) {
    throw new Error(`Non-finite rotation angle: ${angleRad}`);
  }
  const [ux, uy, uz] = normalize3(axis);
  const c = Math.cos(angleRad);
  const s = Math.sin(angleRad);
  const t = 1 - c;
  return [
    t * ux * ux + c,      t * ux * uy + s * uz, t * ux * uz - s * uy, 0,
    t * ux * uy - s * uz, t * uy * uy + c,      t * uy * uz + s * ux, 0,
    t * ux * uz + s * uy, t * uy * uz - s * ux, t * uz * uz + c,      0,
    0,                    0,                    0,                    1,
  ];
}

/**
 * Transform a point by a column-major 4x4 matrix.
 * @param {Mat4} m @param {Vec3} p @returns {Vec3}
 */
export function transformPoint(m, p) {
  return [
    m[0] * p[0] + m[4] * p[1] + m[8] * p[2] + m[12],
    m[1] * p[0] + m[5] * p[1] + m[9] * p[2] + m[13],
    m[2] * p[0] + m[6] * p[1] + m[10] * p[2] + m[14],
  ];
}

/**
 * Transform a direction normal by the upper-left 3x3 of a rigid-body matrix.
 * @param {Mat4} m @param {Vec3} n @returns {Vec3}
 */
export function transformNormal(m, n) {
  return normalize3([
    m[0] * n[0] + m[4] * n[1] + m[8] * n[2],
    m[1] * n[0] + m[5] * n[1] + m[9] * n[2],
    m[2] * n[0] + m[6] * n[1] + m[10] * n[2],
  ]);
}

/**
 * Strictly validate an arbitrary indexed triangle mesh.
 * Rejects empty arrays, invalid stride, out-of-bounds indices, NaN/Infinity,
 * and degenerate zero-area triangles.
 * @param {MeshInput} mesh
 * @param {{ areaTolerance?: number }} [opts]
 */
export function validateMesh(mesh, { areaTolerance = EPS_AREA } = {}) {
  /** @type {string[]} */
  const errors = [];
  if (!mesh || !mesh.vertices || !mesh.indices) {
    return {
      valid: false,
      errors: ['Mesh must provide vertices and indices arrays'],
      vertexCount: 0,
      triangleCount: 0,
      nonFiniteCount: 0,
      degenerateTriangles: 0,
      stride: 0,
      aabb: null,
    };
  }
  const stride = mesh.stride ?? 11;
  const { vertices, indices } = mesh;
  if (!Number.isInteger(stride) || stride < 3) {
    errors.push(`Invalid vertex stride: ${stride}`);
  }
  if (vertices.length === 0 || (stride >= 3 && vertices.length % stride !== 0)) {
    errors.push(`Vertex buffer length ${vertices.length} is empty or not divisible by stride ${stride}`);
  }
  if (indices.length === 0 || indices.length % 3 !== 0) {
    errors.push(`Index buffer length ${indices.length} is empty or not divisible by 3`);
  }
  if (errors.length > 0) {
    return {
      valid: false,
      errors,
      vertexCount: 0,
      triangleCount: 0,
      nonFiniteCount: 0,
      degenerateTriangles: 0,
      stride,
      aabb: null,
    };
  }

  const vertexCount = vertices.length / stride;
  const triangleCount = indices.length / 3;
  let nonFiniteCount = 0;
  for (let i = 0; i < vertices.length; i++) {
    if (!Number.isFinite(vertices[i])) nonFiniteCount++;
  }
  if (nonFiniteCount > 0) {
    errors.push(`Found ${nonFiniteCount} non-finite value(s) (NaN/Infinity) in vertex buffer`);
  }

  let oobIndices = 0;
  let degenerateTriangles = 0;
  let minX = Infinity, minY = Infinity, minZ = Infinity;
  let maxX = -Infinity, maxY = -Infinity, maxZ = -Infinity;

  for (let i = 0; i < vertexCount; i++) {
    const o = i * stride;
    const x = vertices[o], y = vertices[o + 1], z = vertices[o + 2];
    if (!Number.isFinite(x) || !Number.isFinite(y) || !Number.isFinite(z)) continue;
    if (x < minX) minX = x;
    if (x > maxX) maxX = x;
    if (y < minY) minY = y;
    if (y > maxY) maxY = y;
    if (z < minZ) minZ = z;
    if (z > maxZ) maxZ = z;
  }

  if (nonFiniteCount === 0) {
    for (let t = 0; t < triangleCount; t++) {
      const ia = indices[t * 3];
      const ib = indices[t * 3 + 1];
      const ic = indices[t * 3 + 2];
      if (
        !Number.isInteger(ia) || !Number.isInteger(ib) || !Number.isInteger(ic) ||
        ia < 0 || ib < 0 || ic < 0 || ia >= vertexCount || ib >= vertexCount || ic >= vertexCount
      ) {
        oobIndices++;
        continue;
      }
      const pa = /** @type {Vec3} */ ([vertices[ia * stride], vertices[ia * stride + 1], vertices[ia * stride + 2]]);
      const pb = /** @type {Vec3} */ ([vertices[ib * stride], vertices[ib * stride + 1], vertices[ib * stride + 2]]);
      const pc = /** @type {Vec3} */ ([vertices[ic * stride], vertices[ic * stride + 1], vertices[ic * stride + 2]]);
      const area = 0.5 * len3(cross3(sub3(pb, pa), sub3(pc, pa)));
      if (!Number.isFinite(area) || area <= areaTolerance) degenerateTriangles++;
    }
    if (oobIndices > 0) errors.push(`Found ${oobIndices} out-of-bounds or invalid triangle index entry`);
    if (degenerateTriangles > 0) errors.push(`Found ${degenerateTriangles} degenerate triangle(s) (area <= ${areaTolerance} m^2)`);
  }

  const aabb = Number.isFinite(minX)
    ? {
        min: /** @type {Vec3} */ ([minX, minY, minZ]),
        max: /** @type {Vec3} */ ([maxX, maxY, maxZ]),
        size: /** @type {Vec3} */ ([maxX - minX, maxY - minY, maxZ - minZ]),
      }
    : null;

  return {
    valid: errors.length === 0,
    errors,
    vertexCount,
    triangleCount,
    nonFiniteCount,
    degenerateTriangles,
    stride,
    aabb,
  };
}

/**
 * Assert mesh validity or throw with full diagnostic message.
 * @param {MeshInput} mesh
 */
export function assertValidMesh(mesh) {
  const check = validateMesh(mesh);
  if (!check.valid) {
    throw new Error(`Invalid mesh input: ${check.errors.join('; ')}`);
  }
  return check;
}

/**
 * Mirror a mesh across the XY plane (Z -> -Z), preserving outward winding by
 * swapping triangle indices (ib, ic) and flipping normal Z when stride >= 6.
 * @param {MeshInput} mesh
 * @returns {{ vertices: Float64Array, indices: Uint32Array, stride: number }}
 */
export function mirrorMeshZ(mesh) {
  const check = assertValidMesh(mesh);
  const stride = check.stride;
  const v = Float64Array.from(mesh.vertices);
  for (let i = 0; i < check.vertexCount; i++) {
    const o = i * stride;
    v[o + 2] = -v[o + 2];
    if (stride >= 6) v[o + 5] = -v[o + 5];
  }
  const idx = Uint32Array.from(mesh.indices);
  for (let t = 0; t < check.triangleCount; t++) {
    const tmp = idx[t * 3 + 1];
    idx[t * 3 + 1] = idx[t * 3 + 2];
    idx[t * 3 + 2] = tmp;
  }
  return { vertices: v, indices: idx, stride };
}

/**
 * Translate every vertex of a mesh by delta (utility for synthetic tests).
 * @param {MeshInput} mesh
 * @param {Vec3} delta
 */
export function translateMesh(mesh, delta) {
  const check = assertValidMesh(mesh);
  const stride = check.stride;
  const v = Float64Array.from(mesh.vertices);
  for (let i = 0; i < check.vertexCount; i++) {
    const o = i * stride;
    v[o] += delta[0];
    v[o + 1] += delta[1];
    v[o + 2] += delta[2];
  }
  return { vertices: v, indices: Uint32Array.from(mesh.indices), stride };
}

/**
 * Extract unique vertex positions from an indexed mesh.
 * @param {MeshInput} mesh
 * @returns {Vec3[]}
 */
export function extractUniquePositions(mesh) {
  const stride = mesh.stride ?? 11;
  const count = mesh.vertices.length / stride;
  /** @type {Vec3[]} */
  const unique = [];
  const seen = new Set();
  for (let i = 0; i < count; i++) {
    const o = i * stride;
    const x = mesh.vertices[o];
    const y = mesh.vertices[o + 1];
    const z = mesh.vertices[o + 2];
    const key = `${Math.round(x * 1e6)},${Math.round(y * 1e6)},${Math.round(z * 1e6)}`;
    if (!seen.has(key)) {
      seen.add(key);
      unique.push([x, y, z]);
    }
  }
  return unique;
}

/**
 * Construct a ground plane passing through world origin (0, 0, 0):
 *   y(x, z) = longGrade * x + crossGrade * z
 * with unit upward normal n = normalize(-longGrade, 1, -crossGrade)
 * and right-handed orthonormal slope frame R_slope = [tx, n, tz].
 * @param {{ id: string, label: string, longGrade?: number, crossGrade?: number, source?: string, isAssumption?: boolean }} spec
 */
export function makeGroundPlane({
  id,
  label,
  longGrade = 0,
  crossGrade = 0,
  source = 'unspecified',
  isAssumption = false,
}) {
  if (!Number.isFinite(longGrade) || !Number.isFinite(crossGrade)) {
    throw new Error(`Non-finite ground slope grades: (${longGrade}, ${crossGrade})`);
  }
  const normal = normalize3([-longGrade, 1, -crossGrade]);
  const tx0 = normalize3([1, longGrade, 0]);
  const tz = normalize3(cross3(tx0, normal));
  const tx = normalize3(cross3(normal, tz));
  /** @type {Mat4} */
  const frameMat = [
    tx[0], tx[1], tx[2], 0,
    normal[0], normal[1], normal[2], 0,
    tz[0], tz[1], tz[2], 0,
    0, 0, 0, 1,
  ];
  return {
    id,
    label,
    longGrade,
    crossGrade,
    longAngleDeg: roundN((Math.atan(longGrade) * 180) / Math.PI, 4),
    crossAngleDeg: roundN((Math.atan(crossGrade) * 180) / Math.PI, 4),
    normal,
    tangentX: tx,
    tangentZ: tz,
    frameMat,
    source,
    isAssumption,
  };
}

/** @param {number} v @param {number} digits */
export function roundN(v, digits = 6) {
  const f = 10 ** digits;
  const r = Math.round(v * f) / f;
  return Object.is(r, -0) ? 0 : r;
}

/** @param {Vec3} p @param {number} digits */
function roundVec3(p, digits = 6) {
  return /** @type {Vec3} */ ([roundN(p[0], digits), roundN(p[1], digits), roundN(p[2], digits)]);
}

/** @param {Mat4} m @param {number} digits */
function roundMat4(m, digits = 6) {
  return m.map((x) => roundN(x, digits));
}

/**
 * Determine base tipping pivot and rotation axis for 'edge' (+X) or 'corner' (+X/+Z).
 * @param {MeshInput} mesh
 * @param {'edge'|'corner'} direction
 */
export function computeTipPivot(mesh, direction) {
  const check = assertValidMesh(mesh);
  const stride = check.stride;
  const minY = /** @type {NonNullable<typeof check.aabb>} */ (check.aabb).min[1];
  const baseTol = 1e-3;
  let maxX = -Infinity;
  let maxZ = -Infinity;
  let minX = Infinity;
  let minZ = Infinity;
  for (let i = 0; i < check.vertexCount; i++) {
    const o = i * stride;
    const x = mesh.vertices[o], y = mesh.vertices[o + 1], z = mesh.vertices[o + 2];
    if (y <= minY + baseTol) {
      if (x > maxX) maxX = x;
      if (x < minX) minX = x;
      if (z > maxZ) maxZ = z;
      if (z < minZ) minZ = z;
    }
  }
  if (!Number.isFinite(maxX)) {
    throw new Error('Could not locate base vertices near minY');
  }
  if (direction === 'edge') {
    const midZ = 0.5 * (minZ + maxZ);
    return {
      direction: /** @type {const} */ ('edge'),
      label: '底座边 (+X)',
      pivotLocal: /** @type {Vec3} */ ([maxX, minY, midZ]),
      axisLocal: /** @type {Vec3} */ ([0, 0, -1]),
      tipDirLocal: /** @type {Vec3} */ ([1, 0, 0]),
      pivotSegmentLocal: /** @type {[Vec3, Vec3]} */ ([[maxX, minY, minZ], [maxX, minY, maxZ]]),
    };
  }
  if (direction === 'corner') {
    return {
      direction: /** @type {const} */ ('corner'),
      label: '底座角 (+X/+Z)',
      pivotLocal: /** @type {Vec3} */ ([maxX, minY, maxZ]),
      axisLocal: normalize3([1, 0, -1]),
      tipDirLocal: normalize3([1, 0, 1]),
      pivotSegmentLocal: /** @type {[Vec3, Vec3]} */ ([[maxX, minY, maxZ], [maxX, minY, maxZ]]),
    };
  }
  throw new Error(`Unsupported tip direction: ${direction}`);
}

/**
 * 2D convex hull (CCW) via Andrew's monotone chain.
 * @param {Array<[number, number]>} points
 * @returns {Array<[number, number]>}
 */
export function convexHull2D(points) {
  const pts = [...points].sort((a, b) => (a[0] !== b[0] ? a[0] - b[0] : a[1] - b[1]));
  /** @type {Array<[number, number]>} */
  const uniq = [];
  for (const p of pts) {
    if (!uniq.length || Math.hypot(p[0] - uniq[uniq.length - 1][0], p[1] - uniq[uniq.length - 1][1]) > 1e-7) {
      uniq.push(p);
    }
  }
  if (uniq.length <= 2) return uniq;
  const cross2 = (o, a, b) => (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0]);
  const lo = [];
  for (const p of uniq) {
    while (lo.length >= 2 && cross2(lo[lo.length - 2], lo[lo.length - 1], p) <= 0) lo.pop();
    lo.push(p);
  }
  const hi = [];
  for (let i = uniq.length - 1; i >= 0; i--) {
    const p = uniq[i];
    while (hi.length >= 2 && cross2(hi[hi.length - 2], hi[hi.length - 1], p) <= 0) hi.pop();
    hi.push(p);
  }
  lo.pop();
  hi.pop();
  return lo.concat(hi);
}

/**
 * Build the UNCORRECTED rigid-body 4x4 matrix for tipping `angleRad` about `pivotSpec`.
 * - 'slope_aligned': M = R_slope * T(pivot) * R(axis, angleRad) * T(-pivot)
 * - 'world_vertical': M = T(pivot) * R(axis, angleRad) * T(-pivot)
 * @param {ReturnType<typeof makeGroundPlane>} plane
 * @param {ReturnType<typeof computeTipPivot>} pivotSpec
 * @param {'slope_aligned'|'world_vertical'} alignment
 * @param {number} angleRad
 * @returns {Mat4}
 */
export function buildPoseMatrix(plane, pivotSpec, alignment, angleRad) {
  const localTip = multiplyMat4(
    translationMat4(pivotSpec.pivotLocal),
    multiplyMat4(
      rotationAxisAngleMat4(pivotSpec.axisLocal, angleRad),
      translationMat4(scale3(pivotSpec.pivotLocal, -1)),
    ),
  );
  if (alignment === 'slope_aligned') {
    return multiplyMat4(plane.frameMat, localTip);
  }
  if (alignment === 'world_vertical') {
    return localTip;
  }
  throw new Error(`Unsupported alignment mode: ${alignment}`);
}

/**
 * Compute the exact analytical side-lying rest tilt angle where the outer upper
 * convex-hull edge lies parallel to the ground plane (normal `plane.normal`).
 * @param {MeshInput} mesh
 * @param {ReturnType<typeof makeGroundPlane>} plane
 * @param {ReturnType<typeof computeTipPivot>} pivotSpec
 * @param {'slope_aligned'|'world_vertical'} alignment
 */
export function findSideLyingRestAngle(mesh, plane, pivotSpec, alignment) {
  const check = assertValidMesh(mesh);
  const minY = /** @type {NonNullable<typeof check.aabb>} */ (check.aabb).min[1];
  const height = /** @type {NonNullable<typeof check.aabb>} */ (check.aabb).size[1];
  const positions = extractUniquePositions(mesh);
  /** @type {Array<[number, number]>} */
  const uvPts = [];
  for (const p of positions) {
    const rel = sub3(p, pivotSpec.pivotLocal);
    uvPts.push([dot3(rel, pivotSpec.tipDirLocal), p[1] - minY]);
  }
  const hull = convexHull2D(uvPts);

  // Pick the convex-hull edge on the +tipDir outer silhouette connecting base/skirt to top rim.
  let bestEdge = null;
  let hullAlphaRad = Math.PI / 2;
  let bestSpan = -1;
  for (let i = 0; i < hull.length; i++) {
    const a = hull[i];
    const b = hull[(i + 1) % hull.length];
    const lo = a[1] <= b[1] ? a : b;
    const hi = a[1] <= b[1] ? b : a;
    const span = hi[1] - lo[1];
    // Must be on the advancing +u outer hull (highest u at base/top side)
    if (lo[0] >= -1e-3 && lo[1] < 0.35 * height && hi[1] > 0.65 * height && span > bestSpan) {
      bestSpan = span;
      bestEdge = { lo, hi };
      hullAlphaRad = Math.atan2(hi[1] - lo[1], hi[0] - lo[0]);
    }
  }
  if (!bestEdge) {
    // Fallback for cubes/boxy shapes: rightmost edge going from bottom to top
    for (let i = 0; i < hull.length; i++) {
      const a = hull[i];
      const b = hull[(i + 1) % hull.length];
      const lo = a[1] <= b[1] ? a : b;
      const hi = a[1] <= b[1] ? b : a;
      if (lo[0] >= -1e-3 && hi[0] >= -1e-3 && hi[1] - lo[1] > 0.5 * height) {
        bestEdge = { lo, hi };
        hullAlphaRad = Math.atan2(hi[1] - lo[1], hi[0] - lo[0]);
        break;
      }
    }
  }

  let slopeShiftRad = 0;
  if (alignment === 'world_vertical') {
    const nu = dot3(plane.normal, pivotSpec.tipDirLocal);
    const nv = plane.normal[1];
    slopeShiftRad = Math.atan2(nu, nv);
  }
  const restAngleRad = hullAlphaRad + slopeShiftRad;
  return {
    restAngleRad,
    restAngleDeg: roundN((restAngleRad * 180) / Math.PI, 4),
    hullAngleDeg: roundN((hullAlphaRad * 180) / Math.PI, 4),
    slopeShiftDeg: roundN((slopeShiftRad * 180) / Math.PI, 4),
    supportEdgeUV: bestEdge,
  };
}

/**
 * Evaluate a single rigid-body pose relative to `plane`.
 * Strictly records UNCORRECTED metrics first, then emits `recommended_support_offset`
 * separately without altering the uncorrected state.
 * @param {MeshInput} mesh
 * @param {ReturnType<typeof makeGroundPlane>} plane
 * @param {Mat4} poseMatrix
 * @param {{ label?: string, tiltDeg?: number, pivotWorld?: Vec3, extraLiftY?: number }} [meta]
 */
export function evaluatePoseOnPlane(mesh, plane, poseMatrix, meta = {}) {
  assertValidMesh(mesh);
  const positions = extractUniquePositions(mesh);
  const n = plane.normal;

  let minSignedDist = Infinity;
  let maxSignedDist = -Infinity;
  let minWorldY = Infinity;
  /** @type {Vec3} */
  let lowestPlanePt = [0, 0, 0];
  /** @type {Vec3} */
  let lowestWorldYPt = [0, 0, 0];

  let minX = Infinity, minY = Infinity, minZ = Infinity;
  let maxX = -Infinity, maxY = -Infinity, maxZ = -Infinity;

  /** @type {Array<{ p: Vec3, d: number }>} */
  const transformed = [];
  for (const lp of positions) {
    const wp = transformPoint(poseMatrix, lp);
    const d = dot3(wp, n);
    transformed.push({ p: wp, d });
    if (d < minSignedDist) {
      minSignedDist = d;
      lowestPlanePt = wp;
    }
    if (d > maxSignedDist) maxSignedDist = d;
    if (wp[1] < minWorldY) {
      minWorldY = wp[1];
      lowestWorldYPt = wp;
    }
    if (wp[0] < minX) minX = wp[0];
    if (wp[0] > maxX) maxX = wp[0];
    if (wp[1] < minY) minY = wp[1];
    if (wp[1] > maxY) maxY = wp[1];
    if (wp[2] < minZ) minZ = wp[2];
    if (wp[2] > maxZ) maxZ = wp[2];
  }

  /** @type {Vec3[]} */
  const rawSupportPts = [];
  for (const item of transformed) {
    if (item.d <= minSignedDist + EPS_CONTACT) {
      if (!rawSupportPts.some((q) => len3(sub3(q, item.p)) < EPS_CONTACT)) {
        rawSupportPts.push(roundVec3(item.p, 5));
      }
    }
  }
  rawSupportPts.sort((a, b) => (Math.abs(a[0] - b[0]) > 1e-4 ? a[0] - b[0] : a[2] - b[2]));

  const maxPenetration = Math.max(0, -minSignedDist);
  const minClearanceHover = Math.max(0, minSignedDist);
  const offsetAlongNormal = -minSignedDist;
  const offsetVerticalY = offsetAlongNormal / n[1];
  const offsetVecNormal = scale3(n, offsetAlongNormal);
  const postOffsetMatrix = multiplyMat4(translationMat4(offsetVecNormal), poseMatrix);

  const postSupportPts = rawSupportPts.map((pt) => roundVec3(add3(pt, offsetVecNormal), 5));

  const state =
    maxPenetration > EPS_CONTACT
      ? 'penetrating'
      : minClearanceHover > EPS_CONTACT
        ? 'hovering'
        : 'grounded';

  /** @type {Record<string, any>} */
  const out = {
    label: meta.label ?? '',
    tilt_deg: meta.tiltDeg !== undefined ? roundN(meta.tiltDeg, 4) : null,
    pose_matrix: roundMat4(poseMatrix, 6),
    uncorrected: {
      contact_state: state,
      min_signed_dist_m: roundN(minSignedDist, 6),
      max_signed_dist_m: roundN(maxSignedDist, 6),
      max_penetration_m: roundN(maxPenetration, 6),
      min_clearance_hover_m: roundN(minClearanceHover, 6),
      lowest_point_to_plane_world: roundVec3(lowestPlanePt, 5),
      lowest_world_y_point: roundVec3(lowestWorldYPt, 5),
      support_point_count: rawSupportPts.length,
      support_points_world: rawSupportPts,
    },
    recommended_support_offset: {
      along_normal_m: roundN(offsetAlongNormal, 6),
      vertical_y_m: roundN(offsetVerticalY, 6),
      offset_vector_normal_world: roundVec3(offsetVecNormal, 6),
      post_offset_matrix: roundMat4(postOffsetMatrix, 6),
      post_offset_support_points_world: postSupportPts,
    },
    world_aabb_uncorrected: {
      min: roundVec3([minX, minY, minZ], 5),
      max: roundVec3([maxX, maxY, maxZ], 5),
      size: roundVec3([maxX - minX, maxY - minY, maxZ - minZ], 5),
    },
    envelope_note: 'geometric_envelope_only_not_dynamics_mass_or_inertia',
  };

  if (meta.pivotWorld) {
    out.pivot_world = roundVec3(meta.pivotWorld, 5);
  }
  if (typeof meta.extraLiftY === 'number' && Number.isFinite(meta.extraLiftY)) {
    const liftedDist = minSignedDist + meta.extraLiftY * n[1];
    out.with_extra_y_lift = {
      lift_y_m: meta.extraLiftY,
      min_signed_dist_m: roundN(liftedDist, 6),
      max_penetration_m: roundN(Math.max(0, -liftedDist), 6),
      min_clearance_hover_m: roundN(Math.max(0, liftedDist), 6),
    };
  }
  return out;
}

/**
 * Continuous rigid-body pose sweep from 0° to 180° for a mesh on a ground plane,
 * injecting exact analytical critical angles (upright, over-pivot 45°, side-lying, 90°, 180°).
 * @param {MeshInput} mesh
 * @param {ReturnType<typeof makeGroundPlane>} plane
 * @param {'edge'|'corner'} direction
 * @param {'slope_aligned'|'world_vertical'} alignment
 * @param {{ stepDeg?: number, extraLiftY?: number }} [opts]
 */
export function sweepRigidPoses(mesh, plane, direction, alignment, { stepDeg = 5, extraLiftY = 0.042 } = {}) {
  assertValidMesh(mesh);
  if (!Number.isFinite(stepDeg) || stepDeg <= 0 || stepDeg > 90) {
    throw new Error(`Invalid sweep stepDeg: ${stepDeg}`);
  }
  const pivotSpec = computeTipPivot(mesh, direction);
  const rest = findSideLyingRestAngle(mesh, plane, pivotSpec, alignment);

  /** @type {Array<{ deg: number, tags: string[] }>} */
  const angleEntries = [];
  const pushAngle = (deg, tag) => {
    const existing = angleEntries.find((e) => Math.abs(e.deg - deg) < 0.02);
    if (existing) {
      if (tag && !existing.tags.includes(tag)) existing.tags.push(tag);
      // Keep exact analytical critical angle if tag is non-empty
      if (tag === 'side_lying') existing.deg = deg;
    } else {
      angleEntries.push({ deg, tags: tag ? [tag] : [] });
    }
  };

  for (let d = 0; d <= 180; d += stepDeg) pushAngle(d, '');
  pushAngle(0, 'upright');
  pushAngle(45, 'over_pivot');
  pushAngle(rest.restAngleDeg, 'side_lying');
  pushAngle(90, 'horizontal_90');
  pushAngle(180, 'inverted');
  angleEntries.sort((a, b) => a.deg - b.deg);

  const pivotWorld = alignment === 'slope_aligned'
    ? transformPoint(plane.frameMat, pivotSpec.pivotLocal)
    : pivotSpec.pivotLocal;
  const pivotSegWorld = pivotSpec.pivotSegmentLocal.map((pt) =>
    roundVec3(alignment === 'slope_aligned' ? transformPoint(plane.frameMat, pt) : pt, 5),
  );

  const steps = angleEntries.map((entry) => {
    const rad = (entry.deg * Math.PI) / 180;
    const mat = buildPoseMatrix(plane, pivotSpec, alignment, rad);
    const evaluated = evaluatePoseOnPlane(mesh, plane, mat, {
      label: entry.tags.join(',') || `tilt_${entry.deg}`,
      tiltDeg: entry.deg,
      pivotWorld,
      extraLiftY,
    });
    return {
      tags: entry.tags,
      ...evaluated,
    };
  });

  const maxPenetrationStep = steps.reduce((best, s) =>
    s.uncorrected.max_penetration_m > best.uncorrected.max_penetration_m ? s : best,
  );
  const maxHoverStep = steps.reduce((best, s) =>
    s.uncorrected.min_clearance_hover_m > best.uncorrected.min_clearance_hover_m ? s : best,
  );

  const pickTag = (tag) => steps.find((s) => s.tags.includes(tag)) ?? null;
  return {
    plane_id: plane.id,
    direction,
    alignment,
    step_deg: stepDeg,
    pivot_local: roundVec3(pivotSpec.pivotLocal, 5),
    pivot_world: roundVec3(pivotWorld, 5),
    pivot_segment_world: pivotSegWorld,
    axis_local: roundVec3(pivotSpec.axisLocal, 6),
    tip_dir_local: roundVec3(pivotSpec.tipDirLocal, 6),
    side_lying_rest: rest,
    critical_poses: {
      upright: pickTag('upright'),
      over_pivot: pickTag('over_pivot'),
      side_lying: pickTag('side_lying'),
      horizontal_90: pickTag('horizontal_90'),
      inverted: pickTag('inverted'),
    },
    worst_uncorrected: {
      max_penetration_m: maxPenetrationStep.uncorrected.max_penetration_m,
      max_penetration_at_deg: maxPenetrationStep.tilt_deg,
      max_hover_m: maxHoverStep.uncorrected.min_clearance_hover_m,
      max_hover_at_deg: maxHoverStep.tilt_deg,
    },
    steps,
  };
}
