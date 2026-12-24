// Rebuild the lower trunk of WHUT's instanced plane trees without overlapping
// the bare wood and limewash sleeves. Preserves the white-painted base look,
// exact leaning pose, vertex-0 wood colour (used by the far canopy envelope),
// and the exact lower-trunk radius (< y = 0.5m) measured for collision parity.
import assert from 'node:assert/strict';

const FLOATS_PER_VERTEX = 11;
const TUBE_SIDES = 7;
const TUBE_VERTS = (TUBE_SIDES + 1) * 2; // 16
const TUBE_INDICES = TUBE_SIDES * 6; // 42
const WOOD_BOT_RADIUS = 0.41;
const WOOD_TOP_AT_BAND_BOT = 0.40; // 15mm inside the 0.415m limewash coat
const WHITE_BOT_RADIUS = 0.415;
const WHITE_TOP_RADIUS = 0.37;
const WOOD_BOT_AT_BAND_TOP = 0.36; // matches original wood taper (0.3597m)
const WOOD_STEM_TOP_RADIUS = 0.26;
const LOWER_END_Y = -0.14;

function sub(a, b) {
  return [a[0] - b[0], a[1] - b[1], a[2] - b[2]];
}

function cross(a, b) {
  return [
    a[1] * b[2] - a[2] * b[1],
    a[2] * b[0] - a[0] * b[2],
    a[0] * b[1] - a[1] * b[0],
  ];
}

function len(a) {
  return Math.hypot(a[0], a[1], a[2]);
}

function norm(a) {
  const l = Math.max(len(a), 1e-8);
  return [a[0] / l, a[1] / l, a[2] / l];
}

function ringCenter(vertices, baseVert, offset) {
  let x = 0, y = 0, z = 0;
  for (let i = 0; i < TUBE_SIDES; i++) {
    const o = (baseVert + i * 2 + offset) * FLOATS_PER_VERTEX;
    x += vertices[o];
    y += vertices[o + 1];
    z += vertices[o + 2];
  }
  return [x / TUBE_SIDES, y / TUBE_SIDES, z / TUBE_SIDES];
}

function vertexColor(vertices, vertIndex) {
  const o = vertIndex * FLOATS_PER_VERTEX;
  return [vertices[o + 6], vertices[o + 7], vertices[o + 8]];
}

function isSameColor(a, b, eps = 1e-3) {
  return Math.abs(a[0] - b[0]) < eps && Math.abs(a[1] - b[1]) < eps && Math.abs(a[2] - b[2]) < eps;
}

/**
 * Rebuild a single WHUT plane-tree prototype's near mesh so the bare wood stem
 * and white-painted base band are non-overlapping butt-joined frusta with thin
 * watertight paint lips. Branches and foliage ellipsoids are copied verbatim.
 *
 * @param {Float32Array} vertices
 * @param {Uint32Array} indices
 * @returns {{ vertices: Float32Array, indices: Uint32Array }}
 */
export function rebuildWhutPlaneTreeTrunk(vertices, indices) {
  const vertCount = vertices.length / FLOATS_PER_VERTEX;
  assert.ok(vertCount > TUBE_VERTS * 2, 'Plane tree vertex buffer too small');
  assert.ok(indices.length > TUBE_INDICES * 2, 'Plane tree index buffer too small');

  // Verify expected FORZERO-6 planeTree layout before rewriting.
  const woodColor = vertexColor(vertices, 0);
  const whiteColor = vertexColor(vertices, TUBE_VERTS);
  assert.ok(
    whiteColor[0] > 0.8 && whiteColor[1] > 0.78 && whiteColor[2] > 0.72,
    'Unexpected WHUT white paint vertex colour'
  );
  for (let i = 0; i < TUBE_VERTS; i++) {
    assert.ok(isSameColor(vertexColor(vertices, i), woodColor), 'Unexpected wood tube layout');
    assert.ok(isSameColor(vertexColor(vertices, TUBE_VERTS + i), whiteColor), 'Unexpected white tube layout');
  }
  for (let i = 0; i < TUBE_INDICES; i++) {
    assert.ok(indices[i] < TUBE_VERTS, 'Wood index out of range');
    assert.ok(
      indices[TUBE_INDICES + i] >= TUBE_VERTS && indices[TUBE_INDICES + i] < TUBE_VERTS * 2,
      'White index out of range'
    );
  }
  for (let i = TUBE_INDICES * 2; i < indices.length; i++) {
    assert.ok(indices[i] >= TUBE_VERTS * 2, 'Branch/foliage references lower trunk vertex');
  }

  const stemTop = ringCenter(vertices, 0, 1);
  const whiteBot = ringCenter(vertices, TUBE_VERTS, 0);
  const whiteTop = ringCenter(vertices, TUBE_VERTS, 1);
  const delta = sub(whiteTop, whiteBot);
  const axis = norm(delta);
  const u = norm(cross(axis, Math.abs(axis[1]) > 0.85 ? [0, 0, 1] : [0, 1, 0]));
  const v = cross(axis, u);

  const ringAngles = Array.from({ length: TUBE_SIDES + 1 }, (_, i) => {
    const a = (Math.PI * 2 * i) / TUBE_SIDES;
    return [Math.cos(a), Math.sin(a)];
  });

  const outV = [];
  const outI = [];
  const pushVert = (p, n, c) => {
    const idx = outV.length / FLOATS_PER_VERTEX;
    outV.push(p[0], p[1], p[2], n[0], n[1], n[2], c[0], c[1], c[2], 0, 0);
    return idx;
  };
  const radialDir = (cos, sin) => [
    u[0] * cos + v[0] * sin,
    u[1] * cos + v[1] * sin,
    u[2] * cos + v[2] * sin,
  ];
  const emitSideTube = (a, b, r1, r2, color, flatBottomY = null) => {
    const segLen = Math.max(len(sub(b, a)), 0.001);
    const taper = (r1 - r2) / segLen;
    const start = outV.length / FLOATS_PER_VERTEX;
    for (let i = 0; i <= TUBE_SIDES; i++) {
      const [cos, sin] = ringAngles[i];
      const d = radialDir(cos, sin);
      const n = norm([d[0] + axis[0] * taper, d[1] + axis[1] * taper, d[2] + axis[2] * taper]);
      const p0 = [
        a[0] + d[0] * r1,
        flatBottomY !== null ? flatBottomY : a[1] + d[1] * r1,
        a[2] + d[2] * r1,
      ];
      const p1 = [b[0] + d[0] * r2, b[1] + d[1] * r2, b[2] + d[2] * r2];
      pushVert(p0, n, color);
      pushVert(p1, n, color);
      if (i > 0) {
        const cur = start + i * 2;
        outI.push(cur - 2, cur, cur + 1, cur - 2, cur + 1, cur - 1);
      }
    }
  };
  const emitAnnulus = (center, rInner, rOuter, color, facingUp) => {
    const n = facingUp ? axis : [-axis[0], -axis[1], -axis[2]];
    const start = outV.length / FLOATS_PER_VERTEX;
    for (let i = 0; i <= TUBE_SIDES; i++) {
      const [cos, sin] = ringAngles[i];
      const d = radialDir(cos, sin);
      pushVert(
        [center[0] + d[0] * rInner, center[1] + d[1] * rInner, center[2] + d[2] * rInner],
        n,
        color
      );
      pushVert(
        [center[0] + d[0] * rOuter, center[1] + d[1] * rOuter, center[2] + d[2] * rOuter],
        n,
        color
      );
      if (i > 0) {
        const cur = start + i * 2;
        // cur-2: inner[i-1], cur-1: outer[i-1], cur: inner[i], cur+1: outer[i]
        if (facingUp) {
          outI.push(cur - 2, cur - 1, cur + 1, cur - 2, cur + 1, cur);
        } else {
          outI.push(cur - 2, cur, cur + 1, cur - 2, cur + 1, cur - 1);
        }
      }
    }
  };

  // 1. Lower bare wood root stub (vertex 0 stays wood colour for canopyEnvelope).
  //    Top ring is coaxial & coplanar with whiteBot, recessed 15mm inside paint.
  emitSideTube([0, LOWER_END_Y, 0], whiteBot, WOOD_BOT_RADIUS, WOOD_TOP_AT_BAND_BOT, woodColor, LOWER_END_Y);

  // 2. Bottom limewash lip connecting bare wood (0.400) -> white coat (0.415).
  emitAnnulus(whiteBot, WOOD_TOP_AT_BAND_BOT, WHITE_BOT_RADIUS, whiteColor, false);

  // 3. White-painted band (exact original pose & radii: 0.415 at whiteBot -> 0.370 at whiteTop).
  emitSideTube(whiteBot, whiteTop, WHITE_BOT_RADIUS, WHITE_TOP_RADIUS, whiteColor);

  // 4. Top limewash lip connecting bare wood (0.360) -> white coat (0.370).
  emitAnnulus(whiteTop, WOOD_BOT_AT_BAND_TOP, WHITE_TOP_RADIUS, whiteColor, true);

  // 5. Upper bare wood trunk from whiteTop (0.360) to stemTop (0.260) using the same frame.
  emitSideTube(whiteTop, stemTop, WOOD_BOT_AT_BAND_TOP, WOOD_STEM_TOP_RADIUS, woodColor);

  // 6. Copy all branches, twigs, and foliage ellipsoids verbatim.
  const keepVertStart = TUBE_VERTS * 2;
  const newKeepBase = outV.length / FLOATS_PER_VERTEX;
  for (let i = keepVertStart * FLOATS_PER_VERTEX; i < vertices.length; i++) {
    outV.push(vertices[i]);
  }
  const indexShift = newKeepBase - keepVertStart;
  for (let i = TUBE_INDICES * 2; i < indices.length; i++) {
    outI.push(indices[i] + indexShift);
  }

  return {
    vertices: Float32Array.from(outV),
    indices: Uint32Array.from(outI),
  };
}
