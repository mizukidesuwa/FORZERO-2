// @ts-check
/**
 * Generate full offline pose sweep data, 4-cone knockdown visibility/gap metrics,
 * B-vs-A objective audit, and concise GPT interface document.
 *
 * Usage: node generate-sweep.mjs --out-dir <dir>
 */
import { mkdir, writeFile } from 'node:fs/promises';
import { join, resolve } from 'node:path';
import { pathToFileURL } from 'node:url';
import {
  add3,
  computeTipPivot,
  cross3,
  dot3,
  evaluatePoseOnPlane,
  findSideLyingRestAngle,
  len3,
  multiplyMat4,
  normalize3,
  roundN,
  rotationAxisAngleMat4,
  scale3,
  sub3,
  sweepRigidPoses,
  transformPoint,
  translationMat4,
  buildPoseMatrix,
} from './pose-geometry.mjs';
import {
  ENGINEERING_PARAMS,
  HEIGHT_AND_CONTACT_SEMANTICS,
  SOURCE_PROVENANCE,
  loadConeModels,
} from './load-cones.mjs';
import { parseOutDirArgs } from '../cli-args.mjs';

function parseArgs() {
  return parseOutDirArgs('generate-sweep.mjs');
}

/**
 * Compute camera basis & perspective projection matching src/render/camera.cpp.
 * @param {[number, number, number]} eye
 * @param {[number, number, number]} target
 * @param {number} fovRad Vertical FOV in radians
 * @param {number} width
 * @param {number} height
 */
export function makeCamera(eye, target, fovRad, width, height) {
  const back = normalize3(sub3(eye, target));
  const right = normalize3(cross3([0, 1, 0], back));
  const up = cross3(back, right);
  const aspect = width / height;
  const tanY = Math.tan(fovRad * 0.5);
  const tanX = tanY * aspect;
  return { eye, target, right, up, back, fovRad, width, height, tanX, tanY };
}

/**
 * Project a 3D world point to 2D pixel coords (or null if behind camera).
 * @param {ReturnType<typeof makeCamera>} cam
 * @param {[number, number, number]} p
 * @param {{ width?: number, height?: number, near?: number }} [options]
 */
export function projectPoint(cam, p, options = {}) {
  const { width = cam.width, height = cam.height, near = 0.15 } = options;
  const rel = sub3(p, cam.eye);
  const cx = dot3(rel, cam.right);
  const cy = dot3(rel, cam.up);
  const cz = dot3(rel, cam.back); // positive behind eye; in front is -cz > 0
  const depth = -cz;
  if (depth <= near) return null;
  const ndcX = cx / (depth * cam.tanX);
  const ndcY = cy / (depth * cam.tanY);
  return {
    x: (ndcX * 0.5 + 0.5) * width,
    y: (0.5 - ndcY * 0.5) * height,
    depth,
    inView: ndcX >= -1 && ndcX <= 1 && ndcY >= -1 && ndcY <= 1,
  };
}

/**
 * Build a rigid-body 4x4 placement matrix for a cone in a 4-cone array.
 * Standing cone: pure translation to (x, y, z).
 * Knocked cone: side-lying resting cleanly on y=0 (explicitly labeled as post-offset geometric pose)
 * tipped along `tipYawRad` (0 = +X forward, -PI/2 = -Z left/roadway for RH, +PI/2 = +Z right/roadway for LH).
 */
export function buildWorksConeMatrix(mesh, flatPlane, { x, z, knocked, tipYawRad }) {
  if (!knocked) {
    return translationMat4([x, 0, z]);
  }
  const pivotSpec = computeTipPivot(mesh, 'edge');
  const rest = findSideLyingRestAngle(mesh, flatPlane, pivotSpec, 'slope_aligned');
  const rawMat = buildPoseMatrix(flatPlane, pivotSpec, 'slope_aligned', rest.restAngleRad);
  const evalRaw = evaluatePoseOnPlane(mesh, flatPlane, rawMat);
  const postMat = evalRaw.recommended_support_offset.post_offset_matrix;
  // Rotate side-lying pose around world Y to align tip direction +X -> tipYawRad
  const yawMat = rotationAxisAngleMat4([0, 1, 0], tipYawRad);
  // Center the knocked cone's base pivot at (x, 0, z) rather than drifting by offset
  const baseMat = multiplyMat4(yawMat, postMat);
  return multiplyMat4(translationMat4([x, 0, z]), baseMat);
}

/**
 * Compute world AABB & screen bounding box for a transformed mesh.
 */
function projectMeshBounds(mesh, mat, cam) {
  const stride = mesh.stride ?? 11;
  const n = mesh.vertices.length / stride;
  let minWX = Infinity, maxWX = -Infinity;
  let minWY = Infinity, maxWY = -Infinity;
  let minWZ = Infinity, maxWZ = -Infinity;
  let minSX = Infinity, maxSX = -Infinity;
  let minSY = Infinity, maxSY = -Infinity;
  let visibleVerts = 0;

  for (let i = 0; i < n; i++) {
    const o = i * stride;
    const wp = transformPoint(mat, [mesh.vertices[o], mesh.vertices[o + 1], mesh.vertices[o + 2]]);
    if (wp[0] < minWX) minWX = wp[0];
    if (wp[0] > maxWX) maxWX = wp[0];
    if (wp[1] < minWY) minWY = wp[1];
    if (wp[1] > maxWY) maxWY = wp[1];
    if (wp[2] < minWZ) minWZ = wp[2];
    if (wp[2] > maxWZ) maxWZ = wp[2];
    const sp = projectPoint(cam, wp);
    if (sp) {
      if (sp.x < minSX) minSX = sp.x;
      if (sp.x > maxSX) maxSX = sp.x;
      if (sp.y < minSY) minSY = sp.y;
      if (sp.y > maxSY) maxSY = sp.y;
      if (sp.inView) visibleVerts++;
    }
  }
  const hasScreen = Number.isFinite(minSX);
  return {
    world_aabb: {
      min: [roundN(minWX, 4), roundN(minWY, 4), roundN(minWZ, 4)],
      max: [roundN(maxWX, 4), roundN(maxWY, 4), roundN(maxWZ, 4)],
    },
    screen_box: hasScreen
      ? {
          x0: roundN(minSX, 1),
          y0: roundN(minSY, 1),
          x1: roundN(maxSX, 1),
          y1: roundN(maxSY, 1),
          w_px: roundN(maxSX - minSX, 1),
          h_px: roundN(maxSY - minSY, 1),
          h_pct: roundN(((maxSY - minSY) / cam.height) * 100, 2),
          visible_ratio: roundN(visibleVerts / n, 3),
        }
      : null,
  };
}

function boxOverlapRatio(a, b) {
  if (!a || !b) return 0;
  const ix = Math.max(0, Math.min(a.x1, b.x1) - Math.max(a.x0, b.x0));
  const iy = Math.max(0, Math.min(a.y1, b.y1) - Math.max(a.y0, b.y0));
  const inter = ix * iy;
  const areaB = Math.max(1e-6, (b.x1 - b.x0) * (b.y1 - b.y0));
  return roundN(inter / areaB, 3);
}

/**
 * Audit reflective band vertical heights, hidden underside triangles, and cost delta of B vs A.
 */
function auditCandidateB(modelA, modelB, sweepsA, sweepsB, works) {
  const stride = modelB.stride;
  const nTris = modelB.indices.length / 3;
  let undersideTris = 0;
  let throatInnerTris = 0;
  let thinBandVerts = 0;
  for (let t = 0; t < nTris; t++) {
    const ia = modelB.indices[t * 3] * stride;
    const ib = modelB.indices[t * 3 + 1] * stride;
    const ic = modelB.indices[t * 3 + 2] * stride;
    const ys = [modelB.vertices[ia + 1], modelB.vertices[ib + 1], modelB.vertices[ic + 1]];
    const maxY = Math.max(...ys);
    const minY = Math.min(...ys);
    // Underside recess/hollow triangles stay <= undersideHollowY (0.044) with -Y or inward normals
    const nyAvg = (modelB.vertices[ia + 4] + modelB.vertices[ib + 4] + modelB.vertices[ic + 4]) / 3;
    if (maxY <= 0.0445 && nyAvg < -0.1) undersideTris++;
    if (minY >= 0.794 && maxY <= 0.861 && nyAvg > -0.1) {
      const rMax = Math.max(
        Math.hypot(modelB.vertices[ia], modelB.vertices[ia + 2]),
        Math.hypot(modelB.vertices[ib], modelB.vertices[ib + 2]),
        Math.hypot(modelB.vertices[ic], modelB.vertices[ic + 2]),
      );
      if (rMax <= 0.032) throatInnerTris++;
    }
  }
  for (let i = 0; i < modelB.vertexCount; i++) {
    const o = i * stride;
    if (modelB.vertices[o + 6] > 0.95 && modelB.vertices[o + 7] > 0.90 && modelB.vertices[o + 8] > 0.75) {
      thinBandVerts++;
    }
  }

  const flatEdgeA = sweepsA.find((s) => s.plane_id === 'flat' && s.direction === 'edge' && s.alignment === 'slope_aligned');
  const flatEdgeB = sweepsB.find((s) => s.plane_id === 'flat' && s.direction === 'edge' && s.alignment === 'slope_aligned');
  const flatCornerA = sweepsA.find((s) => s.plane_id === 'flat' && s.direction === 'corner' && s.alignment === 'slope_aligned');
  const flatCornerB = sweepsB.find((s) => s.plane_id === 'flat' && s.direction === 'corner' && s.alignment === 'slope_aligned');

  // Compute reflective band screen thickness at 28 m in 3P (1280x720, fov=0.96)
  const far = works.models.original_a.views.far_28m_3p;
  const station = works.cones[ENGINEERING_PARAMS.assumptions.knocked_cone_index];
  const origin = [station.x, 0, station.z];
  const cam28 = makeCamera(sub3(far.camera_eye, origin), sub3(far.camera_target, origin),
    ENGINEERING_PARAMS.camera.third.fov_rad, 1280, 720);
  const bLowerPx = Math.abs(
    (projectPoint(cam28, [0, 0.48, 0])?.y ?? 0) - (projectPoint(cam28, [0, 0.35, 0])?.y ?? 0),
  );
  const bUpperPx = Math.abs(
    (projectPoint(cam28, [0, 0.675, 0])?.y ?? 0) - (projectPoint(cam28, [0, 0.575, 0])?.y ?? 0),
  );
  const bMidGapPx = Math.abs(
    (projectPoint(cam28, [0, 0.575, 0])?.y ?? 0) - (projectPoint(cam28, [0, 0.48, 0])?.y ?? 0),
  );
  const aBandPx = Math.abs(
    (projectPoint(cam28, [0, 0.57, 0])?.y ?? 0) - (projectPoint(cam28, [0, 0.41, 0])?.y ?? 0),
  );

  return {
    triangle_ratio_b_over_a: roundN(modelB.triangleCount / modelA.triangleCount, 2),
    vertex_ratio_b_over_a: roundN(modelB.vertexCount / modelA.vertexCount, 2),
    b_underside_hidden_tris: undersideTris,
    b_underside_share_pct: roundN((undersideTris / modelB.triangleCount) * 100, 1),
    b_throat_inner_tris: throatInnerTris,
    b_reflective_verts: thinBandVerts,
    flat_edge_side_tilt_deg: {
      a: flatEdgeA.side_lying_rest.restAngleDeg,
      b: flatEdgeB.side_lying_rest.restAngleDeg,
      delta: roundN(flatEdgeB.side_lying_rest.restAngleDeg - flatEdgeA.side_lying_rest.restAngleDeg, 3),
    },
    flat_corner_side_tilt_deg: {
      a: flatCornerA.side_lying_rest.restAngleDeg,
      b: flatCornerB.side_lying_rest.restAngleDeg,
      delta: roundN(flatCornerB.side_lying_rest.restAngleDeg - flatCornerA.side_lying_rest.restAngleDeg, 3),
    },
    far_28m_band_px_at_720p: {
      a_single_band_px: roundN(aBandPx, 2),
      b_lower_band_px: roundN(bLowerPx, 2),
      b_mid_orange_gap_px: roundN(bMidGapPx, 2),
      b_upper_band_px: roundN(bUpperPx, 2),
    },
    findings: [
      `B 几何成本为 A 的 ${roundN(modelB.triangleCount / modelA.triangleCount, 2)}× 三角面（${modelB.triangleCount} vs ${modelA.triangleCount}）、${roundN(modelB.vertexCount / modelA.vertexCount, 2)}× 顶点（${modelB.vertexCount} vs ${modelA.vertexCount}），其中底部凹腔（仅在完全倒置/近景底朝上可见）占约 ${undersideTris} 面（${roundN((undersideTris / modelB.triangleCount) * 100, 1)}%）。`,
      `骑手沿路距 k=1 为 28 m，按右行第三人称 720p 视角投影该处直立锥桶的中轴，B 的双反光带间距仅约 ${roundN(bMidGapPx, 2)} px、上反光带仅约 ${roundN(bUpperPx, 2)} px，A 的单宽反光带约 ${roundN(aBandPx, 2)} px，混色和闪烁风险待真机复核。`,
      `B 底部裙边更矮（0.036 m vs A 0.10 m），平地边倾侧躺几何参考角 B=${flatEdgeB.side_lying_rest.restAngleDeg}° vs A=${flatEdgeA.side_lying_rest.restAngleDeg}°，差异仅 ${roundN(Math.abs(flatEdgeB.side_lying_rest.restAngleDeg - flatEdgeA.side_lying_rest.restAngleDeg), 2)}°。`,
    ],
    candidate_fix: '仅当后续美术阶段决定启用 B 替换 A 时，建议制作简化版 B-lite（保留原 A/B 不动）：用单张实心底面替代底部凹腔（可省约 ' + undersideTris + ' 面）、合并双细反光带为单一 ≥0.16 m 宽带或仅近景 LOD 使用双带，并以 6-8 棱无顶口凹槽锥身控制在 ≤120 面内。物理首接阶段继续沿用原件 A（vehicles.fzms#30）。',
  };
}

export function buildWorksAnalysis(models, flatPlane) {
  const { spacing_m, taper_m, curb_inset_m } = ENGINEERING_PARAMS.works;
  const { schematic_half_width_m, oblique_approach_yaw_deg, knocked_cone_index } = ENGINEERING_PARAMS.assumptions;
  const roadW = schematic_half_width_m * 2;
  const views = [
    { id: 'near_6m_3p', label: '近距 6m (3P)', mode: '3p', distToK1: 6.0, yawDeg: 0 },
    { id: 'mid_14m_3p', label: '中距 14m (3P)', mode: '3p', distToK1: 14.0, yawDeg: 0 },
    { id: 'far_28m_3p', label: '远距 28m (3P)', mode: '3p', distToK1: 28.0, yawDeg: 0 },
    { id: 'oblique_10m_1p', label: '斜向 15° / 10m (1P)', mode: '1p', distToK1: 10.0, yawDeg: oblique_approach_yaw_deg },
  ];

  const sides = [
    { id: 'right_hand', label: '右行四桶 (whut)', leftHand: false, curbZ: curb_inset_m, roadCenterZ: -(schematic_half_width_m - curb_inset_m), tipRoadYawRad: Math.PI / 2 },
    { id: 'left_hand', label: '左行四桶 (bloomsbury)', leftHand: true, curbZ: -curb_inset_m, roadCenterZ: schematic_half_width_m - curb_inset_m, tipRoadYawRad: -Math.PI / 2 },
  ];
  // Wait: verify tipYawRad for rotationAxisAngleMat4([0, 1, 0], yaw) on +X vector (1, 0, 0)!
  // [0,1,0] x [1,0,0] = [0,0,-1]. So yaw = +PI/2 takes +X -> -Z!
  // Let's check: RH array has curb at +Z, roadway toward -Z! So +X rotated by +PI/2 points to -Z (TOWARD ROADWAY)!
  // LH array has curb at -Z, roadway toward +Z! So +X rotated by -PI/2 points to +Z (TOWARD ROADWAY)!
  // Spot on!

  const results = {};
  for (const side of sides) {
    const arr = side.leftHand ? ENGINEERING_PARAMS.works.left_hand_array : ENGINEERING_PARAMS.works.right_hand_array;
    const coneSpecs = arr.map((c, idx) => ({
      encounterIndex: idx,
      x: c.x,
      z: c.z,
      knocked: idx === knocked_cone_index,
      tipYawRad: side.tipRoadYawRad,
    }));

    const modelResults = {};
    for (const modelKey of ['original_a', 'candidate_b']) {
      const mesh = models[modelKey];
      const matsRoad = coneSpecs.map((c) => buildWorksConeMatrix(mesh, flatPlane, c));
      const matAlongTravel = buildWorksConeMatrix(mesh, flatPlane, { ...coneSpecs[knocked_cone_index], tipYawRad: 0 });

      // Footprints & clearance gaps (in world metres relative to k=0 origin)
      const coneAABBs = matsRoad.map((mat) => projectMeshBounds(mesh, mat, makeCamera([-10, 3, 0], [0, 0, 0], 0.96, 1280, 720)).world_aabb);
      const knockedAlongAABB = projectMeshBounds(mesh, matAlongTravel, makeCamera([-10, 3, 0], [0, 0, 0], 0.96, 1280, 720)).world_aabb;
      const k1 = coneAABBs[knocked_cone_index];
      // traffic.cpp:378: lane = path.width - curbInset, where path.width is half-width (3.5 m -> 7.0 m full road).
      // Relative to k=0 (curbInset = +1.12 m inside own curb):
      //   - road centerline is at +/- (half_width - curb_inset) = -2.38 m (RH) / +2.38 m (LH)
      //   - opposite curb  is at +/- (roadW - curb_inset)      = -5.88 m (RH) / +5.88 m (LH)
      const laneCenterZ = side.leftHand ? schematic_half_width_m - curb_inset_m : -(schematic_half_width_m - curb_inset_m);
      const oppositeCurbZ = side.leftHand ? roadW - curb_inset_m : -(roadW - curb_inset_m);
      // Compare the same station before and after tipping. Adjacent cones differ by 0.28 m.
      const station = coneSpecs[knocked_cone_index];
      const upright = buildWorksConeMatrix(mesh, flatPlane, { ...station, knocked: false });
      const standing = projectMeshBounds(mesh, upright, makeCamera([-10, 3, 0], [0, 0, 0], 0.96, 1280, 720)).world_aabb;
      const lateralToCenterlineStanding = side.leftHand
        ? roundN(laneCenterZ - standing.max[2], 3)
        : roundN(standing.min[2] - laneCenterZ, 3);
      const lateralToCenterlineKnocked = side.leftHand
        ? roundN(laneCenterZ - k1.max[2], 3)
        : roundN(k1.min[2] - laneCenterZ, 3);
      const oppositeCurbClearanceStanding = side.leftHand
        ? roundN(oppositeCurbZ - standing.max[2], 3)
        : roundN(standing.min[2] - oppositeCurbZ, 3);
      const oppositeCurbClearanceKnocked = side.leftHand
        ? roundN(oppositeCurbZ - k1.max[2], 3)
        : roundN(k1.min[2] - oppositeCurbZ, 3);
      const k1ExtentTowardRoad = side.leftHand
        ? roundN(k1.max[2] - coneSpecs[knocked_cone_index].z, 3)
        : roundN(coneSpecs[knocked_cone_index].z - k1.min[2], 3);
      const gapToK0Long = roundN(knockedAlongAABB.min[0] - coneAABBs[0].max[0], 3);
      const gapToK2Long = roundN(coneAABBs[2].min[0] - knockedAlongAABB.max[0], 3);

      const viewMetrics = {};
      for (const v of views) {
        const k1Pos = coneSpecs[knocked_cone_index];
        const yawRad = (v.yawDeg * Math.PI) / 180;
        // Rider positioned distToK1 behind k1 along approach direction
        const riderLatSign = side.leftHand ? 1 : -1;
        const riderX = k1Pos.x - Math.cos(yawRad) * v.distToK1;
        const riderZ = k1Pos.z + riderLatSign * Math.sin(yawRad) * v.distToK1 + (v.yawDeg === 0 ? riderLatSign * 1.15 : 0);
        const heading = v.yawDeg === 0 ? 0 : -riderLatSign * yawRad;
        const f = [Math.cos(heading), 0, Math.sin(heading)];
        const s = [-f[2], 0, f[0]];
        let cam;
        if (v.mode === '3p') {
          const c3 = ENGINEERING_PARAMS.camera.third;
          const speed = ENGINEERING_PARAMS.assumptions.rider_cruise_speed_mps;
          const eye = add3([riderX, 0, riderZ], add3(scale3(f, -c3.distance_m), add3(scale3(s, c3.shoulder_m), [0, c3.height_m, 0])));
          const target = add3([riderX, 0, riderZ], add3(scale3(f, c3.look_ahead_m + speed * c3.speed_look_gain_s), [0, c3.look_height_m, 0]));
          cam = makeCamera(eye, target, c3.fov_rad, 1280, 720);
        } else {
          const c1 = ENGINEERING_PARAMS.camera.first;
          const eye = add3([riderX, 0, riderZ], add3(scale3(f, c1.forward_m), [0, c1.eye_h_bike_m, 0]));
          const gazeY = Math.tan((-c1.gaze_down_deg * Math.PI) / 180) * c1.look_m;
          const target = add3(eye, add3(scale3(f, c1.look_m), [0, gazeY, 0]));
          cam = makeCamera(eye, target, c1.fov_rad, 1280, 720);
        }
        const boxes = matsRoad.map((mat) => projectMeshBounds(mesh, mat, cam).screen_box);
        viewMetrics[v.id] = {
          label: v.label,
          camera_eye: eyeRound(cam.eye),
          camera_target: eyeRound(cam.target),
          fov_deg: roundN((cam.fovRad * 180) / Math.PI, 2),
          cones_screen: boxes,
          k1_overlap_over_k2: boxOverlapRatio(boxes[1], boxes[2]),
          k0_overlap_over_k1: boxOverlapRatio(boxes[0], boxes[1]),
        };
      }

      modelResults[modelKey] = {
        clearance_m: {
          assumed_road_width_m: roadW,
          spacing_m,
          taper_m,
          curb_inset_m,
          k1_roadward_extent_from_center_m: k1ExtentTowardRoad,
          extra_lane_encroachment_vs_standing_m: roundN(lateralToCenterlineStanding - lateralToCenterlineKnocked, 3),
          standing_to_centerline_m: lateralToCenterlineStanding,
          knocked_k1_roadward_to_centerline_m: lateralToCenterlineKnocked,
          standing_to_opposite_curb_m: oppositeCurbClearanceStanding,
          knocked_k1_roadward_to_opposite_curb_m: oppositeCurbClearanceKnocked,
          knocked_k1_along_travel_gap_to_k0_m: gapToK0Long,
          knocked_k1_along_travel_gap_to_k2_m: gapToK2Long,
        },
        knocked_k1_aabb_roadward: k1,
        knocked_k1_aabb_along_travel: knockedAlongAABB,
        views: viewMetrics,
      };
    }

    results[side.id] = {
      label: side.label,
      left_hand: side.leftHand,
      cones: coneSpecs,
      models: modelResults,
    };
  }
  return results;
}

function eyeRound(p) {
  return [roundN(p[0], 3), roundN(p[1], 3), roundN(p[2], 3)];
}

function makeGptInterfaceDoc(data) {
  const p = data.parity;
  const aFlatEdge = data.sweeps.original_a.find((s) => s.plane_id === 'flat' && s.direction === 'edge' && s.alignment === 'slope_aligned');
  const aFlatCorner = data.sweeps.original_a.find((s) => s.plane_id === 'flat' && s.direction === 'corner' && s.alignment === 'slope_aligned');
  const aUp8Vert = data.sweeps.original_a.find((s) => s.plane_id === 'long_up_8' && s.direction === 'edge' && s.alignment === 'world_vertical');
  const aCross4Corner = data.sweeps.original_a.find((s) => s.plane_id === 'cross_4' && s.direction === 'corner' && s.alignment === 'world_vertical');

  const ex1 = aFlatEdge.critical_poses.upright;
  const ex2 = aFlatEdge.critical_poses.side_lying;
  const ex3 = aUp8Vert.critical_poses.upright;
  const ex4 = aCross4Corner.critical_poses.side_lying;
  const rhA = data.works_analysis.right_hand.models.original_a;
  const lhA = data.works_analysis.left_hand.models.original_a;

  return `# 施工锥桶物理首接 · GPT 接口说明（ENV-2B-G1）

> **声明**：本文档与配套数据基于**离线刚体几何扫描**（未运行 \`FORZERO 2.exe\`，非游戏实拍，非动力学仿真）。几何包围盒/支撑面**不等于**真实质量、质心、转动惯量或碰撞求解。

## 1. 首接对象与源资产确认

- **首接对象：A（正式交通施工锥桶）**
  - 源码：\`tools/map-kit/src/world/assets/traffic-vehicles.js\` → \`emitCampusSignal({ kind: 'cone' }, { shape })\`
  - 导出链：\`tools/map-kit/src/world/campus-events.js:35-36\` → \`tools/traffic/export.mjs:108\` → \`assets/traffic/vehicles.fzms\`
  - 二进制校验：**FZMS v${p.version}**，\`events.cone = ${p.cone_mesh_index}\`（\`${p.cone_mesh_name}\`），\`${p.vertex_count}\` 顶点 / \`${p.index_count / 3}\` 三角面，与源码生成结果位置误差 \`maxPosDiff = ${p.max_pos_diff_m} m\`，\`indexDiffs = ${p.index_diffs}\`（\`PASS\`）。
  - 共用地图：\`whut\`（\`pitch=true\`, 右行）、\`bloomsbury\`（\`pitch=true\`, 左行）、\`gdut\`、\`zzu\`。
- **不共用 / 非首接资产**：
  - 离线候选 B（\`cone-candidate.mjs\`，444v/256t）：仅作对照，未入正式包。
  - 工坊/编辑器内置 \`cone\`（\`src/world/scenery_models.cpp:63-71\`）：尺寸 \`0.50×0.785×0.50 m\`，静态碰撞块 \`0.44×0.44×0.78 m\`，**完全独立实现**。
  - 测试抽象几何（\`src/tools/traffic_check.cpp:379\`、\`impacts.json\`）：仅 2D OBB，无 3D 网格。

## 2. 单位、坐标轴、顶点布局与矩阵约定

- **单位**：长度 **米（m）**，角度 **弧度（rad）** / 输出附带 **度（deg）**。
- **坐标系**：右手笛卡尔系，\`+X\` 前进、\`+Y\` 向上、\`+Z\` 向右（与 \`src/render/camera.cpp\` 一致）。
- **本地原点**：\`(0, 0, 0)\` = 底座底面中心，底座 footprint \`[-0.27, +0.27] × [-0.27, +0.27] m\`，高度 \`[0, 0.86] m\`。
- **顶点布局**：交错 **11-float**（44 B/顶点）：\`[px, py, pz, nx, ny, nz, r, g, b, u, v]\`，\`uint32\` 三角索引。
- **变换矩阵 \`M\`**：列主序 16-float 数组（与 \`src/render/camera.cpp:41-69\` 一致）：
  \`\`\`
  p_world = [
    m[0]*px + m[4]*py + m[8]*pz  + m[12],
    m[1]*px + m[5]*py + m[9]*pz  + m[13],
    m[2]*px + m[6]*py + m[10]*pz + m[14]
  ]
  \`\`\`
- **地面平面与有符号距离**（过原点）：\`y(x, z) = g_x * x + g_z * z\`，单位法向 \`n_g = normalize(-g_x, 1, -g_z)\`：
  - \`d_i = dot(p_world_i, n_g)\`（\`< 0\` 为穿地，\`= 0\` 为贴地，\`> 0\` 为悬空）
  - **未校正残差先输出**：\`max_penetration_m = max(0, -min d_i)\`，\`min_clearance_hover_m = max(0, min d_i)\`
  - **建议支撑偏移另列**：\`offset_along_normal_m = -min d_i\`；若只做竖直 Y 补偿，\`offset_vertical_y_m = -min d_i / n_g.y\`。

## 3. 2A 基线的高度与接触查询（行号为交付时快照，2B 动态路径见末节）

| 项目 | 数值 | 代码位置 | 实际语义 |
| --- | --- | --- | --- |
| 视觉高度 | \`0.86 m\` | \`vehicles.fzms#30\` | 网格顶点最高 Y |
| 配置高度 \`actor.height\` | \`0.90 m (+0.04 m)\` | \`src/world/traffic.cpp:396\` | **仅用于**视锥剔除 \`visible()\` 与提示箭头 \`cue()\` 抬高，**不参与碰撞** |
| 放置 Y 偏移 / 俯仰 | \`p.y = 0.042 + traffic_elevation\`；\`roll = 0\` | \`traffic.cpp:82\`、\`render/traffic.cpp:74,77-78\` | 统一硬编码抬高 \`0.042 m\`；仅 \`pitch=true\` 地图随纵坡俯仰，横坡恒 \`roll=0\` |
| 接触查询 | 2D OBB \`±0.27 m\`；\`\\|Δy\\| ≤ 2.2 m\` | \`src/world/traffic_contact.cpp:242,253\` | 不读 \`0.90 m\`；2A 采用 \`mutual = responses_ && role != Cone\`，\`mass("cone")\` 默认落入 \`13\` |

## 4. 可直接复算的数值样例（A · \`traffic_30\`）

### 样例 1：平地直立（\`0°\`）vs 运行态硬编码 \`+0.042 m\` 抬高
- 未校正矩阵 \`M = I\`：\`min_signed_dist_m = ${ex1.uncorrected.min_signed_dist_m} m\`（\`${ex1.uncorrected.contact_state}\`）
- 在离线零平面上加 0.042 m，得到相对该平面的 +42 mm。**这不代表游戏里悬空 42 mm，也不能直接减掉 42 mm。** 应按当地路层的实际支撑面和法向复算。若路面相对同一高程为 kRoadY = 0.041 m，则平地差 1 mm，若为 kCityAsphalt = 0.037 m 则差 5 mm。两例仅为条件计算，未在施工位置实测。

### 样例 2：平地绕底座边 \`+X\`（枢轴 \`[${aFlatEdge.pivot_local.join(', ')}]\`，转轴 \`[0, 0, -1]\`）侧躺几何参考
- 解析侧躺倾角：**\`${ex2.tilt_deg}°\`**（超过 \`90°\` 因橡胶底座侧面竖直高 \`0.10 m\`，底裙棱与锥顶沿同时触地）
- **未校正** 4×4 矩阵（绕底边 \`(0.27, 0, 0)\` 纯旋转，未抬高）：
  \`[${ex2.pose_matrix.join(', ')}]\`
- **未校正残差**：\`min_signed_dist_m = ${ex2.uncorrected.min_signed_dist_m} m\`，\`max_penetration_m = ${ex2.uncorrected.max_penetration_m} m\`（底座上角刺入地面）
- **建议支撑偏移**：\`along_normal_m = ${ex2.recommended_support_offset.along_normal_m} m\`（\`vertical_y_m = ${ex2.recommended_support_offset.vertical_y_m} m\`）
- 偏移后接触点：\`${JSON.stringify(ex2.recommended_support_offset.post_offset_support_points_world)}\`

### 样例 3：纵坡 \`+8%\`（\`surfaces.js:10\`）\`world_vertical\` 直立（\`0°\`，模拟无俯仰或跨坡边界）
- 地面法向 \`n_g = [-0.079745, 0.996815, 0]\`
- **未校正残差**：\`min_signed_dist_m = ${ex3.uncorrected.min_signed_dist_m} m\`，\`max_penetration_m = ${ex3.uncorrected.max_penetration_m} m\`（\`+0.27 m\` 迎坡边刺入，\`-0.27 m\` 背坡边悬空 \`+21.53 mm\`）
- 若叠加 \`+0.042 m\`：\`min_signed_dist_m = ${ex3.with_extra_y_lift.min_signed_dist_m} m\`。此值以过原点的试验斜面为基准。

### 样例 4：横坡 \`+4%\`（离线假设）\`world_vertical\` 绕底座角 \`(+0.27, 0, +0.27)\` 侧躺
- 解析倾角：**\`${ex4.tilt_deg}°\`**（平地角倾参考：\`${aFlatCorner.side_lying_rest.restAngleDeg}°\`）
- **未校正残差**：\`min_signed_dist_m = ${ex4.uncorrected.min_signed_dist_m} m\`，\`max_penetration_m = ${ex4.uncorrected.max_penetration_m} m\`
- 建议支撑偏移：\`along_normal_m = ${ex4.recommended_support_offset.along_normal_m} m\`，\`vertical_y_m = ${ex4.recommended_support_offset.vertical_y_m} m\`

## 5. 四锥阵列一只倒地（\`k=1\`）关键间隙（假设路宽 \`7.0 m\`）

- **右行（whut）**：向路中 \`-Z\` 侧倒时，从原底面中心向路中延伸 \`${rhA.clearance_m.k1_roadward_extent_from_center_m} m\`（较直立多占 \`+${rhA.clearance_m.extra_lane_encroachment_vs_standing_m} m\`）；距**道路中心线**（\`-2.38 m\`）由直立 \`${rhA.clearance_m.standing_to_centerline_m} m\` 缩至 **\`${rhA.clearance_m.knocked_k1_roadward_to_centerline_m} m\`**，距**对侧路缘**（\`-5.88 m\`）余 \`${rhA.clearance_m.knocked_k1_roadward_to_opposite_curb_m} m\`（直立时 \`${rhA.clearance_m.standing_to_opposite_curb_m} m\`）。
- **左行（bloomsbury）**：镜像一致，距道路中心线余 \`${lhA.clearance_m.knocked_k1_roadward_to_centerline_m} m\`，距对侧路缘余 \`${lhA.clearance_m.knocked_k1_roadward_to_opposite_curb_m} m\`。
- **沿车流 \`+X\` 倒地**：按骑手遇到的顺序编号，k=1 对应生成循环 i=2。距身后 \`k=0\` 纵隙 \`${rhA.clearance_m.knocked_k1_along_travel_gap_to_k0_m} m\`，距前方 \`k=2\` 纵隙 \`${rhA.clearance_m.knocked_k1_along_travel_gap_to_k2_m} m\`。此处净空为几何投影，未扣骑手宽度。

## 6. 纯几何模块调用入口（零 I/O / 零依赖）

\`tools/whut-art-lab/cone-study/pose-review/pose-geometry.mjs\`
- \`validateMesh(mesh)\` / \`assertValidMesh(mesh)\`
- \`makeGroundPlane({ id, label, longGrade, crossGrade, source })\`
- \`computeTipPivot(mesh, 'edge' | 'corner')\`
- \`findSideLyingRestAngle(mesh, plane, pivotSpec, 'slope_aligned' | 'world_vertical')\`
- \`evaluatePoseOnPlane(mesh, plane, poseMatrix, meta)\`
- \`sweepRigidPoses(mesh, plane, direction, alignment, { stepDeg, extraLiftY })\`

## 7. 候选 B 审计与结论

- ${data.b_audit.findings.join('\n- ')}
- **候选改法（未修改原 A/B）**：${data.b_audit.candidate_fix}

## 8. 局限性

- 本工具**不提供**动力学、质量、质心、转动惯量、摩擦、弹性恢复系数、空气阻力或撞击响应动画。
- 2B 开发中的动态锥桶使用 src/world/traffic_objects.cpp 的 traffic_ground 和独立物件姿态。接地基准取 ride_elevation + kRoadY，结合纵横坡法向。对比时用同一支撑面，不能将 2A 的偏移再次叠加，也不要用几何参考角强制吸附。实际接触与渲染仍须在游戏中复验。
- 道路横坡 \`4%\`、路宽 \`7.0 m\`、巡航速度 \`8.0 m/s\`、斜向 \`15°\` 为显式离线假设；未在 \`FORZERO 2.exe\` 或移动端真机验证。
`;
}

async function main() {
  const { outDir } = parseArgs();
  await mkdir(outDir, { recursive: true });

  const models = loadConeModels();
  const slopes = ENGINEERING_PARAMS.slopes;
  const flatPlane = slopes[0];
  const directions = /** @type {const} */ (['edge', 'corner']);
  const alignments = /** @type {const} */ (['world_vertical', 'slope_aligned']);

  const sweeps = { original_a: [], candidate_b: [] };
  for (const key of ['original_a', 'candidate_b']) {
    const mesh = models[key];
    for (const plane of slopes) {
      for (const dir of directions) {
        for (const align of alignments) {
          sweeps[key].push(sweepRigidPoses(mesh, plane, dir, align, { stepDeg: 5, extraLiftY: 0.042 }));
        }
      }
    }
  }

  const worksAnalysis = buildWorksAnalysis(models, flatPlane);
  const bAudit = auditCandidateB(models.original_a, models.candidate_b, sweeps.original_a, sweeps.candidate_b, worksAnalysis.right_hand);

  const payload = {
    disclaimer: '离线几何姿态与视角示意（非游戏实拍 / 非动力学仿真）。几何包络不能当作真实动力学、质量或惯量。',
    generated_at: new Date().toISOString(),
    parity: models.parity,
    cone_maps: models.cone_maps,
    source_provenance: SOURCE_PROVENANCE,
    height_and_contact_semantics: HEIGHT_AND_CONTACT_SEMANTICS,
    engineering_params: ENGINEERING_PARAMS,
    models_meta: {
      original_a: {
        id: models.original_a.id,
        label: models.original_a.label,
        vertex_count: models.original_a.vertexCount,
        triangle_count: models.original_a.triangleCount,
      },
      candidate_b: {
        id: models.candidate_b.id,
        label: models.candidate_b.label,
        vertex_count: models.candidate_b.vertexCount,
        triangle_count: models.candidate_b.triangleCount,
      },
    },
    sweeps,
    works_analysis: worksAnalysis,
    b_audit: bAudit,
  };

  await writeFile(join(outDir, 'pose_sweep.json'), JSON.stringify(payload, null, 2) + '\n', 'utf8');

  // Compact summary.json for quick inspection
  const summary = {
    disclaimer: payload.disclaimer,
    parity: payload.parity,
    cone_maps: payload.cone_maps,
    b_audit: payload.b_audit,
    key_poses_original_a: sweeps.original_a
      .filter((s) => ['flat', 'long_up_8', 'cross_4'].includes(s.plane_id))
      .map((s) => ({
        plane_id: s.plane_id,
        direction: s.direction,
        alignment: s.alignment,
        side_lying_deg: s.side_lying_rest.restAngleDeg,
        upright_uncorrected_mm: roundN(s.critical_poses.upright.uncorrected.min_signed_dist_m * 1000, 2),
        side_uncorrected_mm: roundN(s.critical_poses.side_lying.uncorrected.min_signed_dist_m * 1000, 2),
        side_offset_normal_mm: roundN(s.critical_poses.side_lying.recommended_support_offset.along_normal_m * 1000, 2),
        inverted_uncorrected_mm: roundN(s.critical_poses.inverted.uncorrected.min_signed_dist_m * 1000, 2),
        worst_pen_mm: roundN(s.worst_uncorrected.max_penetration_m * 1000, 2),
        worst_pen_deg: s.worst_uncorrected.max_penetration_at_deg,
      })),
    works_clearance_a: {
      right_hand: worksAnalysis.right_hand.models.original_a.clearance_m,
      left_hand: worksAnalysis.left_hand.models.original_a.clearance_m,
    },
  };
  await writeFile(join(outDir, 'summary.json'), JSON.stringify(summary, null, 2) + '\n', 'utf8');
  await writeFile(join(outDir, 'gpt_interface.md'), makeGptInterfaceDoc(payload), 'utf8');

  console.log(`[SWEEP] parity=${models.parity.parity_passed} fzms=${models.parity.cone_mesh_name} (${models.parity.vertex_count}v/${models.parity.index_count / 3}t)`);
  console.log(`[SWEEP] generated ${sweeps.original_a.length} A sweeps + ${sweeps.candidate_b.length} B sweeps`);
  console.log(`[AUDIT-B] tris=${bAudit.triangle_ratio_b_over_a}x verts=${bAudit.vertex_ratio_b_over_a}x underside_tris=${bAudit.b_underside_hidden_tris} (${bAudit.b_underside_share_pct}%) far_28m_gap=${bAudit.far_28m_band_px_at_720p.b_mid_orange_gap_px}px`);
}

if (process.argv[1] && import.meta.url === pathToFileURL(resolve(process.argv[1])).href) {
  main().catch((err) => {
    console.error(err);
    process.exit(1);
  });
}
