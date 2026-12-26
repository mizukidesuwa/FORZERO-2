// @ts-check
import assert from 'node:assert/strict';
import test from 'node:test';
import { convexHull2D } from './pose-review/pose-geometry.mjs';
import { buildCandidateCone, computeRigidPoses } from './cone-candidate.mjs';

// Verbatim pre-refactor implementation from cone-candidate.mjs / pose-geometry.mjs.
function origConvexHull2D(points) {
  const pts = [...points].sort((a, b) => (a[0] !== b[0] ? a[0] - b[0] : a[1] - b[1]));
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

function seededPoints(seed, count) {
  let s = seed >>> 0;
  const next = () => {
    s = (Math.imul(s, 1664525) + 1013904223) >>> 0;
    return (s / 0x100000000) * 20 - 10;
  };
  return Array.from({ length: count }, () => /** @type {[number, number]} */ ([next(), next()]));
}

test('convexHull2D matches original implementation across all boundary and random cases', () => {
  /** @type {Array<[string, Array<[number, number]>]>} */
  const cases = [
    ['empty', []],
    ['single', [[1, 2]]],
    ['two_points', [[3, 4], [-1, 2]]],
    ['duplicates', [[1, 1], [1, 1], [1, 1]]],
    ['collinear_horizontal', [[0, 0], [1, 0], [2, 0], [3, 0]]],
    ['collinear_diagonal', [[-2, -2], [0, 0], [2, 2], [4, 4]]],
    ['square', [[0, 0], [1, 0], [1, 1], [0, 1]]],
    ['irregular_polygon', [[0, 0], [4, 0], [5, 2], [3, 4], [1, 3], [-1, 1]]],
    ['with_interior_points', [[0, 0], [4, 0], [4, 4], [0, 4], [2, 2], [1, 1], [3, 2], [2, 3]]],
    ['near_duplicates_below_threshold', [[0, 0], [5e-8, 0], [1, 0], [1, 5e-8], [0, 1]]],
    ['threshold_exact_and_above', [[0, 0], [1e-7, 0], [1.01e-7, 0], [1, 0], [0, 1]]],
    ['threshold_below_dedup', [[0, 0], [0.99e-7, 0], [1, 0], [0, 1]]],
    ['negative_coords', [[-5, -5], [-1, -4], [-3, -1], [-6, -2], [-3, -3]]],
    ['permuted_order_a', [[1, 1], [0, 0], [0, 1], [1, 0]]],
    ['permuted_order_b', [[0, 1], [1, 0], [1, 1], [0, 0]]],
    ['seeded_random_50', seededPoints(42, 50)],
    ['seeded_random_200', seededPoints(20261226, 200)],
  ];

  for (const [label, pts] of cases) {
    const snapshot = pts.map(p => [...p]);
    const got = convexHull2D(pts);
    const exp = origConvexHull2D(pts);
    assert.deepEqual(got, exp, `Mismatch on case '${label}'`);
    assert.deepEqual(pts, snapshot, `Input mutated on case '${label}'`);
  }

  // Verify cone-candidate integration still produces valid rigid poses.
  const poses = computeRigidPoses(buildCandidateCone());
  assert.ok(Number.isFinite(poses.side_lying.angle_rad) && poses.side_lying.angle_rad > 0);
});
