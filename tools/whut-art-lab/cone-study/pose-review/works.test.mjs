import assert from 'node:assert/strict';
import test from 'node:test';
import { buildWorksAnalysis } from './generate-sweep.mjs';
import { ENGINEERING_PARAMS as params, loadConeModels } from './load-cones.mjs';

const meshes = loadConeModels();
const data = buildWorksAnalysis(meshes, params.slopes.find(s => s.id === 'flat'));
const near = (a,b) => assert.ok(Math.abs(a-b) < 0.0011, `${a} vs ${b}`);

for (const key of ['original_a', 'candidate_b']) {
  test(`${key}: compare the same cone, including taper, for both traffic directions`, () => {
    const k = params.assumptions.knocked_cone_index;
    const half = params.assumptions.schematic_half_width_m;
    const inset = params.works.curb_inset_m + k * params.works.taper_m;
    for (const side of Object.values(data)) {
      const station = side.cones[k];
      const m = side.models[key];
      const c = m.clearance_m;
      near(station.z, (side.left_hand ? 1 : -1) * k * params.works.taper_m);
      near(c.standing_to_centerline_m, half - inset - 0.27);
      near(c.standing_to_opposite_curb_m, 2 * half - inset - 0.27);
      near(c.knocked_k1_roadward_to_centerline_m, half - inset - c.k1_roadward_extent_from_center_m);
      near(c.standing_to_centerline_m - c.knocked_k1_roadward_to_centerline_m, c.extra_lane_encroachment_vs_standing_m);
      near(c.knocked_k1_roadward_to_opposite_curb_m - c.knocked_k1_roadward_to_centerline_m, half);
      assert.ok(side.cones[0].x < station.x && station.x < side.cones[2].x);
      assert.ok(c.knocked_k1_along_travel_gap_to_k2_m < c.knocked_k1_along_travel_gap_to_k0_m);
      near(station.x - m.views.far_28m_3p.camera_eye[0], 28 + params.camera.third.distance_m);
    }
    assert.deepEqual(data.left_hand.models[key].clearance_m, data.right_hand.models[key].clearance_m);
  });
}
