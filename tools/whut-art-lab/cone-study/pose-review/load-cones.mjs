// @ts-check
/**
 * Model loader & engineering provenance auditor for ENV-2B-G1.
 * Reads unmodified Original A from both source generator and shipped FZMS v3 binary
 * (assets/traffic/vehicles.fzms at whut.json events.cone), and Candidate B from
 * tools/whut-art-lab/cone-study/cone-candidate.mjs.
 */
import { readFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { readShapeGeometry } from '../../../map-kit/src/core/shape.js';
import { encounterRules } from '../../../map-kit/src/data/campus-events.js';
import { alternateCamera } from '../../../map-kit/src/data/interface.js';
import { surfacePhysics } from '../../../map-kit/src/data/surfaces.js';
import {
  CONE_SPEC,
  buildCandidateCone,
  buildOriginalCone,
  computeWorksConeArray,
} from '../cone-candidate.mjs';
import { makeGroundPlane } from './pose-geometry.mjs';

export const REPO_ROOT = resolve(import.meta.dirname, '../../../..');

/**
 * Parse a specific mesh index from FZMS v3 binary pack (tools/traffic/export.mjs:47-63).
 * @param {string} fzmsPath
 * @param {number} meshIndex
 */
export function readFzmsMesh(fzmsPath, meshIndex) {
  const buf = readFileSync(fzmsPath);
  const dv = new DataView(buf.buffer, buf.byteOffset, buf.byteLength);
  const magic = buf.subarray(0, 4).toString('ascii');
  if (magic !== 'FZMS') throw new Error(`Invalid FZMS magic: ${magic}`);
  const version = dv.getUint32(4, true);
  if (version !== 3) throw new Error(`Expected FZMS v3, got v${version}`);
  const meshCount = dv.getUint32(8, true);
  if (!Number.isInteger(meshIndex) || meshIndex < 0 || meshIndex >= meshCount) {
    throw new Error(`FZMS mesh index ${meshIndex} out of range [0, ${meshCount})`);
  }
  const base = 140 + 64 * meshIndex;
  const nameRaw = buf.subarray(base, base + 32);
  const nul = nameRaw.indexOf(0);
  const meshName = nameRaw.subarray(0, nul >= 0 ? nul : nameRaw.length).toString('ascii');
  const vertexCount = dv.getUint32(base + 36, true);
  const indexCount = dv.getUint32(base + 40, true);
  const vOff = Number(dv.getBigUint64(base + 48, true));
  const iOff = Number(dv.getBigUint64(base + 56, true));
  const vertices = new Float32Array(buf.buffer.slice(buf.byteOffset + vOff, buf.byteOffset + vOff + vertexCount * 11 * 4));
  const indices = new Uint32Array(buf.buffer.slice(buf.byteOffset + iOff, buf.byteOffset + iOff + indexCount * 4));
  return { magic, version, meshCount, meshIndex, meshName, vertexCount, indexCount, vertices, indices, stride: 11 };
}

/**
 * Load Original A (verifying parity with shipped assets/traffic/vehicles.fzms)
 * and Candidate B (offline art candidate).
 */
export function loadConeModels() {
  const whutTraffic = JSON.parse(readFileSync(join(REPO_ROOT, 'assets/traffic/whut.json'), 'utf8'));
  const coneIndex = whutTraffic.events?.cone;
  if (!Number.isInteger(coneIndex)) {
    throw new Error('Could not find integer events.cone in assets/traffic/whut.json');
  }

  const fzmsPath = join(REPO_ROOT, 'assets/traffic/vehicles.fzms');
  const fzmsA = readFzmsMesh(fzmsPath, coneIndex);
  const srcA = readShapeGeometry(buildOriginalCone());
  const srcB = readShapeGeometry(buildCandidateCone());

  // Cross-check binary FZMS vs source generator for Original A
  let maxPosDiff = 0;
  let maxNormDiff = 0;
  let maxColDiff = 0;
  let indexDiffs = 0;
  const countMatch =
    fzmsA.vertexCount === srcA.vertices.length / 11 &&
    fzmsA.indexCount === srcA.indices.length;
  if (countMatch) {
    for (let i = 0; i < fzmsA.vertexCount; i++) {
      const o = i * 11;
      for (let k = 0; k < 3; k++) maxPosDiff = Math.max(maxPosDiff, Math.abs(fzmsA.vertices[o + k] - srcA.vertices[o + k]));
      for (let k = 3; k < 6; k++) maxNormDiff = Math.max(maxNormDiff, Math.abs(fzmsA.vertices[o + k] - srcA.vertices[o + k]));
      for (let k = 6; k < 9; k++) maxColDiff = Math.max(maxColDiff, Math.abs(fzmsA.vertices[o + k] - srcA.vertices[o + k]));
    }
    for (let i = 0; i < fzmsA.indexCount; i++) {
      if (fzmsA.indices[i] !== srcA.indices[i]) indexDiffs++;
    }
  }
  const parityPassed = countMatch && maxPosDiff < 1e-6 && maxNormDiff < 1e-6 && maxColDiff < 1e-6 && indexDiffs === 0;
  if (!parityPassed) {
    throw new Error(`FZMS parity check failed for Original A: ${JSON.stringify({ countMatch, maxPosDiff, maxNormDiff, maxColDiff, indexDiffs })}`);
  }

  // Inspect which shipped maps use events.cone
  const mapIds = ['tai-tam-tuk', 'shunde', 'shunde2', 'bloomsbury', 'yuehai', 'gdut', 'whut', 'zzu'];
  const coneMaps = [];
  for (const id of mapIds) {
    const j = JSON.parse(readFileSync(join(REPO_ROOT, `assets/traffic/${id}.json`), 'utf8'));
    if (j.events && Number.isInteger(j.events.cone)) {
      coneMaps.push({
        id,
        coneMeshIndex: j.events.cone,
        leftHand: Boolean(j.events.leftHand),
        pitch: Boolean(j.pitch),
        sites: j.events.sites?.length ?? 0,
      });
    }
  }

  return {
    original_a: {
      id: 'original_a',
      label: 'A · 正式施工原件 (vehicles.fzms#30)',
      vertices: fzmsA.vertices,
      indices: fzmsA.indices,
      stride: 11,
      vertexCount: fzmsA.vertexCount,
      triangleCount: fzmsA.indexCount / 3,
    },
    candidate_b: {
      id: 'candidate_b',
      label: 'B · 离线候选样件 (cone-candidate.mjs)',
      vertices: Float32Array.from(srcB.vertices),
      indices: Uint32Array.from(srcB.indices),
      stride: 11,
      vertexCount: srcB.vertices.length / 11,
      triangleCount: srcB.indices.length / 3,
    },
    parity: {
      fzms_path: 'assets/traffic/vehicles.fzms',
      magic: fzmsA.magic,
      version: fzmsA.version,
      total_meshes: fzmsA.meshCount,
      cone_mesh_index: coneIndex,
      cone_mesh_name: fzmsA.meshName,
      vertex_count: fzmsA.vertexCount,
      index_count: fzmsA.indexCount,
      max_pos_diff_m: Number(maxPosDiff.toExponential(3)),
      max_norm_diff: Number(maxNormDiff.toExponential(3)),
      max_color_diff: Number(maxColDiff.toExponential(3)),
      index_diffs: indexDiffs,
      parity_passed: parityPassed,
    },
    cone_maps: coneMaps,
    cone_spec: CONE_SPEC,
  };
}

export const SOURCE_PROVENANCE = Object.freeze([
  {
    id: 'traffic_cone_a',
    category: '正式交通施工锥桶（物理首接对象 A）',
    source: 'tools/map-kit/src/world/assets/traffic-vehicles.js → emitCampusSignal({kind:"cone"}) → assets/traffic/vehicles.fzms (traffic_30)',
    size_m: '0.54 × 0.86 × 0.54',
    collider_or_query: '2A 基线 2D OBB half_l=half_w=0.27 m；垂直 |Δy|≤2.2 m（traffic_contact.cpp:253）；mutual=false',
    verts_tris: '124 / 60',
    shared_with_editor: false,
    notes: 'whut/bloomsbury/gdut/zzu 四个校区的定时施工事件共用此模型。',
  },
  {
    id: 'offline_candidate_b',
    category: '离线美术候选样件（对照 B）',
    source: 'tools/whut-art-lab/cone-study/cone-candidate.mjs → emitConstructionConeCandidate',
    size_m: '0.54 × 0.86 × 0.54',
    collider_or_query: '未接入运行时（同 A 尺寸包络与原点）',
    verts_tris: '444 / 256',
    shared_with_editor: false,
    notes: '未进入 vehicles.fzms；含双反光带、8 棱锥身、倒角底座及底部凹腔。',
  },
  {
    id: 'editor_scenery_cone',
    category: '工坊/地图编辑器内置摆件（不共用）',
    source: 'src/world/scenery_models.cpp:63-71 → Builder::cone()',
    size_m: '0.50 × 0.785 × 0.50',
    collider_or_query: '静态块 0.44 × 0.44 × 0.78 m',
    verts_tris: '5 层 10 棱圆台 + 方底座',
    shared_with_editor: true,
    notes: '仅用于工坊/自定义地图静态摆件，与交通施工锥桶完全独立。',
  },
  {
    id: 'test_abstract_geometry',
    category: '测试 / 抽象几何',
    source: 'src/tools/traffic_check.cpp:379、tools/traffic/export.mjs:159 (impacts.json)、pose-geometry.test.mjs',
    size_m: '无 3D 网格（2D OBB 0.54×0.54 m） / 合成单位立方体与棱台',
    collider_or_query: 'traffic_check 断言赛道不出现 Cone；2A 的 mass("cone") 落入默认 13',
    verts_tris: 'N/A（skin_spec.cpp:203 "cone" 仅指车架管件图元映射）',
    shared_with_editor: false,
    notes: '单元负例测试独立使用合成几何，不依赖 A/B 模型加载。',
  },
]);

export const HEIGHT_AND_CONTACT_SEMANTICS = Object.freeze([
  {
    item: '视觉高度（Visual height）',
    value: '0.86 m',
    source: 'vehicles.fzms#30 / emitCampusSignal',
    meaning: '模型实际最高顶点 Y 坐标（含顶口）。',
  },
  {
    item: '配置高度（actor.height）',
    value: '0.90 m (+0.04 m)',
    source: 'src/world/traffic.cpp:396 / campus-events.js:138',
    meaning: '仅用于视锥剔除 visible()（src/render/traffic.cpp:13,20）与警示箭头抬高 cue()（p.y += height + 1.2*scale）；不参与碰撞判断。',
  },
  {
    item: '放置 Y 抬高与坡度俯仰',
    value: 'p.y = 0.042 + traffic_elevation；roll = 0',
    source: 'src/world/traffic.cpp:82 / src/render/traffic.cpp:74,77-78',
    meaning: '2A 交通放置相对高程参考偏移 0.042 m；pitch 仅在 traffic.pitch()==true（whut/bloomsbury）时随道路纵坡倾斜，roll 恒为 0。',
  },
  {
    item: '接触查询（Contact query）',
    value: '2D OBB ±0.27 m；|Δy| ≤ 2.2 m',
    source: 'src/world/traffic_contact.cpp:242,253',
    meaning: '不读取 actor.height=0.90；仅检查水平 OBB 重叠与地面高差≤2.2 m。2A 基线 mutual = responses_ && role != Cone，尚未走 TrafficBody 动力响应。',
  },
]);

export const ENGINEERING_PARAMS = Object.freeze({
  works: {
    count: 4,
    spacing_m: encounterRules.spacing,
    taper_m: encounterRules.taper,
    curb_inset_m: encounterRules.curbInset,
    half_l_m: 0.27,
    half_w_m: 0.27,
    configured_height_m: 0.90,
    runtime_y_lift_m: 0.042,
    vertical_check_band_m: 2.2,
    default_mass_fallback: 13,
    source: 'tools/map-kit/src/data/campus-events.js:134-142, src/world/traffic.cpp:82,391-396, src/world/traffic_contact.cpp:17-25,253',
    right_hand_array: computeWorksConeArray({ leftHand: false }),
    left_hand_array: computeWorksConeArray({ leftHand: true }),
  },
  camera: {
    third: {
      distance_m: alternateCamera.third.distance,
      shoulder_m: alternateCamera.third.shoulder,
      height_m: alternateCamera.third.height,
      look_ahead_m: alternateCamera.third.lookAhead,
      look_height_m: alternateCamera.third.lookHeight,
      speed_look_gain_s: 0.087,
      fov_rad: 0.96,
      fov_deg: Number(((0.96 * 180) / Math.PI).toFixed(2)),
      source: 'src/render/camera.cpp:355-361,408 & tools/map-kit/src/data/interface.js:97-105',
    },
    first: {
      eye_h_bike_m: alternateCamera.first.eye.bike,
      eye_h_trail_m: alternateCamera.first.eye.trail,
      forward_m: alternateCamera.first.forward,
      look_m: alternateCamera.first.look,
      gaze_down_deg: 6.0,
      fov_rad: alternateCamera.first.fov,
      fov_deg: Number(((alternateCamera.first.fov * 180) / Math.PI).toFixed(2)),
      source: 'src/render/camera.cpp:283-303 & tools/map-kit/src/data/interface.js:80-86',
    },
  },
  assumptions: {
    schematic_road_width_m: 7.0,
    schematic_half_width_m: 3.5,
    cross_slope_grade: 0.04,
    rider_cruise_speed_mps: 8.0,
    oblique_approach_yaw_deg: 15.0,
    knocked_cone_index: 1,
    notes: '道路示意宽 7.0 m（半宽 3.5 m）、横坡 4%（仓库无全局横坡常量，shunde2-road.js:95 仅有一处局部 gradeZ=0.028）、骑行巡航 8.0 m/s、斜向接近 15°、倒地选第 2 桶（k=1）均为显式离线验证假设。',
  },
  slopes: [
    makeGroundPlane({
      id: 'flat',
      label: '平地 0%',
      longGrade: 0,
      crossGrade: 0,
      source: '基准平面 y = 0',
      isAssumption: false,
    }),
    makeGroundPlane({
      id: 'long_up_8',
      label: '纵坡 +8% (上坡)',
      longGrade: surfacePhysics.uphill.comparisonGrade,
      crossGrade: 0,
      source: 'tools/map-kit/src/data/surfaces.js:10 (comparisonGrade=0.08)',
      isAssumption: false,
    }),
    makeGroundPlane({
      id: 'long_down_8',
      label: '纵坡 -8% (下坡)',
      longGrade: -surfacePhysics.uphill.comparisonGrade,
      crossGrade: 0,
      source: 'tools/map-kit/src/data/surfaces.js:10 (-comparisonGrade=-0.08)',
      isAssumption: false,
    }),
    makeGroundPlane({
      id: 'cross_4',
      label: '横坡 +4% (假设)',
      longGrade: 0,
      crossGrade: 0.04,
      source: '离线假设：典型城市道路横坡 4%（仓库无全局横坡常量）',
      isAssumption: true,
    }),
  ],
});
