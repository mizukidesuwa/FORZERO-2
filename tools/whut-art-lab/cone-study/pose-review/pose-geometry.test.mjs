// @ts-check
import assert from 'node:assert/strict';
import test from 'node:test';
import {
  buildPoseMatrix,
  computeTipPivot,
  evaluatePoseOnPlane,
  makeGroundPlane,
  mirrorMeshZ,
  sweepRigidPoses,
  translateMesh,
  validateMesh,
} from './pose-geometry.mjs';

/**
 * Independent synthetic unit cube mesh: [-0.5, 0.5] x [0, 1] x [-0.5, 0.5], stride 3.
 * Zero dependency on cone-candidate.mjs or any repo asset.
 */
function makeUnitCubeMesh() {
  const vertices = new Float64Array([
    -0.5, 0, -0.5,
     0.5, 0, -0.5,
     0.5, 0,  0.5,
    -0.5, 0,  0.5,
    -0.5, 1, -0.5,
     0.5, 1, -0.5,
     0.5, 1,  0.5,
    -0.5, 1,  0.5,
  ]);
  const indices = new Uint32Array([
    0, 2, 1, 0, 3, 2, // bottom
    4, 5, 6, 4, 6, 7, // top
    0, 1, 5, 0, 5, 4, // -z
    2, 3, 7, 2, 7, 6, // +z
    0, 4, 7, 0, 7, 3, // -x
    1, 2, 6, 1, 6, 5, // +x
  ]);
  return { vertices, indices, stride: 3 };
}

/**
 * Independent synthetic tapered frustum (4-sided pyramid frustum) with base on y=0.
 */
function makeSyntheticFrustumMesh() {
  const vertices = new Float64Array([
    -0.4, 0, -0.3,
     0.4, 0, -0.3,
     0.4, 0,  0.3,
    -0.4, 0,  0.3,
    -0.1, 1, -0.1,
     0.1, 1, -0.1,
     0.1, 1,  0.1,
    -0.1, 1,  0.1,
  ]);
  const indices = new Uint32Array([
    0, 2, 1, 0, 3, 2,
    4, 5, 6, 4, 6, 7,
    0, 1, 5, 0, 5, 4,
    2, 3, 7, 2, 7, 6,
    0, 4, 7, 0, 7, 3,
    1, 2, 6, 1, 6, 5,
  ]);
  return { vertices, indices, stride: 3 };
}

test('flat ground sweep reports exact upright, pivot, side-lying penetration, and inverted residual without silent lift', () => {
  const cube = makeUnitCubeMesh();
  const flat = makeGroundPlane({ id: 'flat', label: 'flat', longGrade: 0, crossGrade: 0 });
  const sweep = sweepRigidPoses(cube, flat, 'edge', 'slope_aligned', { stepDeg: 15, extraLiftY: 0.042 });

  // Upright: grounded cleanly at 0
  assert.equal(sweep.critical_poses.upright.uncorrected.contact_state, 'grounded');
  assert.ok(Math.abs(sweep.critical_poses.upright.uncorrected.min_signed_dist_m) < 1e-6);

  // 45° over bottom edge: pivot stays grounded
  assert.ok(Math.abs(sweep.critical_poses.over_pivot.uncorrected.min_signed_dist_m) < 1e-6);

  // 90° side-lying on cube face: still touching y=0 with 0 penetration
  assert.ok(Math.abs(sweep.critical_poses.horizontal_90.uncorrected.min_signed_dist_m) < 1e-6);

  // 135° past 90°: upper face swings underground; MUST report penetration, NOT silently lift!
  const step135 = sweep.steps.find((s) => Math.abs(s.tilt_deg - 135) < 0.01);
  assert.ok(step135);
  assert.equal(step135.uncorrected.contact_state, 'penetrating');
  const expected135 = -Math.SQRT1_2; // x=+0.5,y=1 -> rel=(0,1) rotated 135° -> y' = cos(135°) = -0.707107
  assert.ok(Math.abs(step135.uncorrected.min_signed_dist_m - expected135) < 1e-4);
  assert.ok(Math.abs(step135.recommended_support_offset.along_normal_m - (-expected135)) < 1e-4);

  // 180° inverted: min_signed_dist_m = -1.0, recommended offset = +1.0
  const inv = sweep.critical_poses.inverted;
  assert.equal(inv.uncorrected.contact_state, 'penetrating');
  assert.ok(Math.abs(inv.uncorrected.min_signed_dist_m + 1.0) < 1e-6);
  assert.ok(Math.abs(inv.recommended_support_offset.along_normal_m - 1.0) < 1e-6);
});

test('longitudinal slope (+8%) and cross-slope (+4%) detect exact world_vertical penetration and slope_aligned flushness', () => {
  const cube = makeUnitCubeMesh();
  const up8 = makeGroundPlane({ id: 'up8', label: '+8%', longGrade: 0.08, crossGrade: 0 });
  const cross4 = makeGroundPlane({ id: 'cross4', label: '+4%', longGrade: 0, crossGrade: 0.04 });

  const sVert = sweepRigidPoses(cube, up8, 'edge', 'world_vertical', { stepDeg: 45 });
  const expectedPen = (0.5 * 0.08) / Math.hypot(0.08, 1);
  assert.equal(sVert.critical_poses.upright.uncorrected.contact_state, 'penetrating');
  assert.ok(Math.abs(sVert.critical_poses.upright.uncorrected.max_penetration_m - expectedPen) < 1e-5);
  // vertical_y offset must equal along_normal / n.y
  const inv = sVert.critical_poses.inverted;
  assert.ok(
    Math.abs(inv.recommended_support_offset.vertical_y_m - inv.recommended_support_offset.along_normal_m / up8.normal[1]) < 1e-5,
  );

  const sAligned = sweepRigidPoses(cube, up8, 'edge', 'slope_aligned', { stepDeg: 45 });
  assert.equal(sAligned.critical_poses.upright.uncorrected.contact_state, 'grounded');
  assert.ok(Math.abs(sAligned.critical_poses.upright.uncorrected.min_signed_dist_m) < 1e-6);

  const sCross = sweepRigidPoses(cube, cross4, 'corner', 'world_vertical', { stepDeg: 45 });
  const expectedCrossPen = (0.5 * 0.04) / Math.hypot(0.04, 1);
  assert.ok(Math.abs(sCross.critical_poses.upright.uncorrected.max_penetration_m - expectedCrossPen) < 1e-5);
});

test('mirror symmetry across Z preserves signed distance on mirrored cross-slope', () => {
  const frustum = makeSyntheticFrustumMesh();
  const mirrored = mirrorMeshZ(frustum);
  const posCross = makeGroundPlane({ id: 'cp', label: '+4%', longGrade: 0, crossGrade: 0.04 });
  const negCross = makeGroundPlane({ id: 'cn', label: '-4%', longGrade: 0, crossGrade: -0.04 });

  const sPos = sweepRigidPoses(frustum, posCross, 'corner', 'world_vertical', { stepDeg: 30 });
  const sNeg = sweepRigidPoses(mirrored, negCross, 'edge', 'world_vertical', { stepDeg: 30 });
  assert.ok(Math.abs(sPos.critical_poses.upright.uncorrected.min_signed_dist_m - sNeg.critical_poses.upright.uncorrected.min_signed_dist_m) < 1e-6);

  const pivotPos = computeTipPivot(frustum, 'edge');
  const pivotNeg = computeTipPivot(mirrored, 'edge');
  const resPos = evaluatePoseOnPlane(frustum, posCross, buildPoseMatrix(posCross, pivotPos, 'world_vertical', 0.4));
  const resNeg = evaluatePoseOnPlane(mirrored, negCross, buildPoseMatrix(negCross, pivotNeg, 'world_vertical', 0.4));
  assert.ok(Math.abs(resPos.uncorrected.min_signed_dist_m - resNeg.uncorrected.min_signed_dist_m) < 1e-6);
});

test('negative tests: rejects NaN, Infinity, and degenerate zero-area triangles', () => {
  const flat = makeGroundPlane({ id: 'flat', label: 'flat' });

  const nanMesh = makeUnitCubeMesh();
  nanMesh.vertices[3] = Number.NaN;
  assert.equal(validateMesh(nanMesh).valid, false);
  assert.throws(() => sweepRigidPoses(nanMesh, flat, 'edge', 'slope_aligned'), /non-finite/i);

  const infMesh = makeUnitCubeMesh();
  infMesh.vertices[1] = Number.POSITIVE_INFINITY;
  assert.equal(validateMesh(infMesh).valid, false);
  assert.throws(() => sweepRigidPoses(infMesh, flat, 'edge', 'slope_aligned'), /non-finite/i);

  // Degenerate zero-area triangle (collinear/repeated vertex)
  const degMesh = {
    vertices: new Float64Array([0, 0, 0, 1, 0, 0, 2, 0, 0]),
    indices: new Uint32Array([0, 1, 2]),
    stride: 3,
  };
  assert.equal(validateMesh(degMesh).valid, false);
  assert.equal(validateMesh(degMesh).degenerateTriangles, 1);
  assert.throws(() => sweepRigidPoses(degMesh, flat, 'edge', 'slope_aligned'), /degenerate/i);

  // Out-of-bounds index
  const oobMesh = {
    vertices: new Float64Array([0, 0, 0, 1, 0, 0, 0, 1, 0]),
    indices: new Uint32Array([0, 1, 9]),
    stride: 3,
  };
  assert.equal(validateMesh(oobMesh).valid, false);
  assert.throws(() => sweepRigidPoses(oobMesh, flat, 'edge', 'slope_aligned'), /out-of-bounds/i);
});

test('deliberate penetration (-0.05 m) and hover (+0.042 m) are detected verbatim in uncorrected residuals', () => {
  const flat = makeGroundPlane({ id: 'flat', label: 'flat' });
  const sunken = translateMesh(makeUnitCubeMesh(), [0, -0.05, 0]);
  const hovered = translateMesh(makeUnitCubeMesh(), [0, 0.042, 0]);

  const idMat = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1];
  const rSunk = evaluatePoseOnPlane(sunken, flat, idMat);
  assert.equal(rSunk.uncorrected.contact_state, 'penetrating');
  assert.ok(Math.abs(rSunk.uncorrected.min_signed_dist_m + 0.05) < 1e-6);
  assert.ok(Math.abs(rSunk.uncorrected.max_penetration_m - 0.05) < 1e-6);
  assert.equal(rSunk.uncorrected.min_clearance_hover_m, 0);
  assert.ok(Math.abs(rSunk.recommended_support_offset.along_normal_m - 0.05) < 1e-6);

  const rHover = evaluatePoseOnPlane(hovered, flat, idMat);
  assert.equal(rHover.uncorrected.contact_state, 'hovering');
  assert.ok(Math.abs(rHover.uncorrected.min_signed_dist_m - 0.042) < 1e-6);
  assert.ok(Math.abs(rHover.uncorrected.min_clearance_hover_m - 0.042) < 1e-6);
  assert.equal(rHover.uncorrected.max_penetration_m, 0);
  assert.ok(Math.abs(rHover.recommended_support_offset.along_normal_m + 0.042) < 1e-6);
});
