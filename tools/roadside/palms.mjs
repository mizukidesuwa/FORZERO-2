import assert from 'node:assert/strict';

const STRIDE = 11;
const PALM_COLORS = [
  [0x78 / 255, 0x9c / 255, 0x49 / 255],
  [0x6b / 255, 0x8f / 255, 0x42 / 255],
  [0x55 / 255, 0x79 / 255, 0x37 / 255],
  [0x4d / 255, 0x6f / 255, 0x32 / 255],
];

const readPos = (v, i) => [v[i * STRIDE], v[i * STRIDE + 1], v[i * STRIDE + 2]];
const readCol = (v, i) => [v[i * STRIDE + 6], v[i * STRIDE + 7], v[i * STRIDE + 8]];
const sub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]];
const cross = (a, b) => [
  a[1] * b[2] - a[2] * b[1],
  a[2] * b[0] - a[0] * b[2],
  a[0] * b[1] - a[1] * b[0],
];
const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
const distSq = (a, b) => (a[0] - b[0]) ** 2 + (a[1] - b[1]) ** 2 + (a[2] - b[2]) ** 2;
const normalize = a => {
  const l = Math.hypot(a[0], a[1], a[2]);
  return l > 1e-8 ? [a[0] / l, a[1] / l, a[2] / l] : [0, 0, 0];
};
const colDist = (a, b) => Math.hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
const isPalmColor = c => PALM_COLORS.some(p => colDist(c, p) < 0.015);
const ptKey = p => `${Math.round(p[0] * 1000)},${Math.round(p[1] * 1000)},${Math.round(p[2] * 1000)}`;
const edgeKey = (a, b) => {
  const ka = ptKey(a), kb = ptKey(b);
  return ka < kb ? `${ka}|${kb}` : `${kb}|${ka}`;
};

// Matches upwardFacetNormal() in FORZERO-6/src/render/foliage-sculpt.js.
function upwardFacetNormal(a, b, c) {
  const raw = cross(sub(b, a), sub(c, a));
  if (dot(raw, raw) < 1e-10) return [0, 1, 0];
  let n = normalize(raw);
  if (n[1] < 0) n = [-n[0], -n[1], -n[2]];
  if (n[1] < 0.22) n = normalize([n[0], 0.28, n[2]]);
  return n;
}

/**
 * Remove coplanar vertical spine-plane triangles at coastal palm frond tips
 * (caused by emitSolidPalmFrond collapsing the final tip segment's left/right
 * width to zero at sin(pi) with mismatched Y drops) and weld the adjacent
 * sun/shade wing triangles cleanly to the true frond spine apex.
 */
export function fixPalmTips(shape) {
  const v = shape.vertices;
  const ids = shape.indices;
  const vCount = shape.vertexCount ?? Math.floor(v.length / STRIDE);
  const iCount = shape.indexCount ?? ids.length;
  const triCount = Math.floor(iCount / 3);

  const edgeMap = new Map();
  const addEdge = (k, rec) => {
    let arr = edgeMap.get(k);
    if (!arr) { arr = []; edgeMap.set(k, arr); }
    arr.push(rec);
  };

  for (let t = 0; t < triCount; t++) {
    const i0 = ids[t * 3], i1 = ids[t * 3 + 1], i2 = ids[t * 3 + 2];
    const c = readCol(v, i0);
    if (!isPalmColor(c)) continue;
    const p0 = readPos(v, i0), p1 = readPos(v, i1), p2 = readPos(v, i2);
    addEdge(edgeKey(p0, p1), { t, uIdx: i0, vIdx: i1, wIdx: i2, u: p0, v: p1, w: p2, c });
    addEdge(edgeKey(p1, p2), { t, uIdx: i1, vIdx: i2, wIdx: i0, u: p1, v: p2, w: p0, c });
    addEdge(edgeKey(p2, p0), { t, uIdx: i2, vIdx: i0, wIdx: i1, u: p2, v: p0, w: p1, c });
  }

  const removed = new Uint8Array(triCount);
  const welded = new Map(); // tri -> { replaceIdx, newPos }
  let fixed = 0;

  const findWing = (s0, outer, skipA, skipB, targetCol) => {
    const list = edgeMap.get(edgeKey(s0, outer));
    if (!list) return null;
    const hits = list.filter(rec =>
      rec.t !== skipA && rec.t !== skipB && !removed[rec.t] && !welded.has(rec.t) &&
      colDist(rec.c, targetCol) < 0.015
    );
    return hits.length === 1 ? hits[0] : null;
  };

  for (const list of edgeMap.values()) {
    if (list.length < 2) continue;
    for (let i = 0; i < list.length; i++) {
      const A = list[i];
      if (removed[A.t] || welded.has(A.t)) continue;
      for (let j = i + 1; j < list.length; j++) {
        const B = list[j];
        if (B.t === A.t || removed[B.t] || welded.has(B.t)) continue;

        const nA = normalize(cross(sub(A.v, A.u), sub(A.w, A.u)));
        const nB = normalize(cross(sub(B.v, B.u), sub(B.w, B.u)));
        if (Math.hypot(...nA) < 0.5 || Math.hypot(...nB) < 0.5) continue;
        if (Math.abs(dot(nA, nB)) <= 0.995) continue;
        if (Math.abs(nA[1]) >= 0.05) continue;

        const e = normalize(sub(A.v, A.u));
        const perp = cross(e, nA);
        if (dot(sub(A.w, A.u), perp) * dot(sub(B.w, A.u), perp) <= 0) continue;

        const horiz = Math.hypot(A.w[0] - B.w[0], A.w[2] - B.w[2]);
        const dropDiff = Math.abs(A.w[1] - B.w[1]);
        if (horiz >= 0.002 || dropDiff <= 0.01 || dropDiff >= 0.15) continue;
        if (colDist(A.c, B.c) <= 0.05) continue;

        // Identify spine base s0 vs tip s1: wing triangles share (s0, outer).
        let s0 = null, s1 = null, wingA = null, wingB = null;
        for (const [cand0, cand1] of [[A.u, A.v], [A.v, A.u]]) {
          const wA = findWing(cand0, A.w, A.t, B.t, A.c);
          const wB = findWing(cand0, B.w, A.t, B.t, B.c);
          if (wA && wB) {
            s0 = cand0;
            s1 = cand1;
            wingA = wA;
            wingB = wB;
            break;
          }
        }
        assert.ok(s0 && s1 && wingA && wingB,
          `Could not match adjacent wing triangles for coplanar palm tip pair (${A.t}, ${B.t})`);

        // Locate the exact vertex slot of A.w / B.w inside each wing triangle.
        const slotOf = (tri, targetPos) => {
          const base = tri * 3;
          let bestSlot = -1, bestD2 = Infinity;
          for (let k = 0; k < 3; k++) {
            const d2 = distSq(readPos(v, ids[base + k]), targetPos);
            if (d2 < bestD2) { bestD2 = d2; bestSlot = k; }
          }
          assert.ok(bestD2 < 1e-4, `Wing triangle ${tri} missing expected outer vertex`);
          return bestSlot;
        };

        removed[A.t] = 1;
        removed[B.t] = 1;
        welded.set(wingA.t, { slot: slotOf(wingA.t, A.w), apex: s1 });
        welded.set(wingB.t, { slot: slotOf(wingB.t, B.w), apex: s1 });
        fixed++;
        break;
      }
    }
  }

  if (fixed === 0) return undefined;

  const extra = new Float32Array(welded.size * 3 * STRIDE);
  const outIdx = new Uint32Array((triCount - fixed * 2) * 3);
  let outCursor = 0;
  let extraVert = 0;

  for (let t = 0; t < triCount; t++) {
    if (removed[t]) continue;
    const base = t * 3;
    const patch = welded.get(t);
    if (!patch) {
      outIdx[outCursor++] = ids[base];
      outIdx[outCursor++] = ids[base + 1];
      outIdx[outCursor++] = ids[base + 2];
      continue;
    }

    const triVerts = [0, 1, 2].map(k => {
      const src = ids[base + k] * STRIDE;
      const copy = new Float32Array(STRIDE);
      for (let m = 0; m < STRIDE; m++) copy[m] = v[src + m];
      if (k === patch.slot) {
        copy[0] = patch.apex[0];
        copy[1] = patch.apex[1];
        copy[2] = patch.apex[2];
      }
      return copy;
    });
    const n = upwardFacetNormal(
      [triVerts[0][0], triVerts[0][1], triVerts[0][2]],
      [triVerts[1][0], triVerts[1][1], triVerts[1][2]],
      [triVerts[2][0], triVerts[2][1], triVerts[2][2]],
    );
    const startIdx = vCount + extraVert;
    for (let k = 0; k < 3; k++) {
      triVerts[k][3] = n[0];
      triVerts[k][4] = n[1];
      triVerts[k][5] = n[2];
      extra.set(triVerts[k], extraVert * STRIDE);
      outIdx[outCursor++] = startIdx + k;
      extraVert++;
    }
  }

  assert.equal(outCursor, outIdx.length, 'Palm tip index output length mismatch');
  const outVerts = new Float32Array(vCount * STRIDE + extraVert * STRIDE);
  outVerts.set(v.subarray ? v.subarray(0, vCount * STRIDE) : v.slice(0, vCount * STRIDE), 0);
  outVerts.set(extra.subarray(0, extraVert * STRIDE), vCount * STRIDE);

  console.log('Palm tips welded:', fixed);
  return {
    vertices: outVerts,
    indices: outIdx,
    vertexCount: vCount + extraVert,
    indexCount: outIdx.length,
  };
}
