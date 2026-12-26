import assert from 'node:assert/strict';
import test from 'node:test';
import { buildCandidateCone, buildOriginalCone, computeWorksConeArray } from './cone-candidate.mjs';
import { verifyConeMesh, verifyWorksArray } from './verify-cone.mjs';

test('construction cones follow encounter order on either side of the road', () => {
  for (const leftHand of [false, true]) {
    const row = computeWorksConeArray({ leftHand });
    const check = points => verifyWorksArray(points, leftHand).status;
    assert.equal(check(row), 'PASSED');
    assert.equal(check([...row].reverse()), 'FAILED');
    assert.equal(check(computeWorksConeArray({ leftHand: !leftHand })), 'FAILED');
    for (const bad of [{}, null, { x: NaN, z: 0 }, { x: 0, z: Infinity }, { x: 0, z: '0' }]) {
      assert.equal(check([bad, ...row.slice(1)]), 'FAILED');
    }
  }
});

test('both models reject a shifted origin or oversized base', () => {
  for (const build of [buildOriginalCone, buildCandidateCone]) {
    const check = shape => verifyConeMesh(build.name, shape, { isCandidate: build === buildCandidateCone });
    assert.equal(check(build()).passed, true);
    for (const alter of [x => x + 0.01, x => x * 0.37 / 0.27]) {
      const shape = build();
      const v = shape.vertices;
      for (let i = 0; i < v.length; i += 11) v[i] = alter(v[i]);
      const report = check(shape);
      assert.equal(report.passed, false);
      assert.ok(report.dimension_errors.length);
    }
  }
});

test('a tilted normal on a flat skirt face fails even if it has unit length', () => {
  const shape = buildCandidateCone();
  const v = shape.vertices;
  let i = 0;
  while (i < v.length && !(Math.abs(v[i] - 0.27) < 1e-5 && v[i + 3] === 1)) i += 11;
  assert.ok(i < v.length);
  v[i + 3] = 0.6;
  v[i + 5] = 0.8;
  const report = verifyConeMesh('skirt', shape, { isCandidate: true });
  assert.equal(report.passed, false);
  assert.ok(report.normal_errors.length);
  assert.ok(report.max_coplanar_skirt_normal_diff_deg > 53);
});
