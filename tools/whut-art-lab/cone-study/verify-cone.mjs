// @ts-check
import assert from 'node:assert/strict';
import { mkdir, writeFile } from 'node:fs/promises';
import { join, resolve } from 'node:path';
import { pathToFileURL } from 'node:url';
import { readShapeGeometry } from '../../map-kit/src/core/shape.js';
import { encounterRules } from '../../map-kit/src/data/campus-events.js';
import { cross, dot, length, normalize, subtract } from '../../map-kit/src/core/math.js';
import {
  CONE_SPEC,
  buildCandidateCone,
  buildOriginalCone,
  computeRigidPoses,
  computeWorksConeArray,
  rigidTransformPoint,
} from './cone-candidate.mjs';
import { parseOutDirArgs } from './cli-args.mjs';

export const EXPECTED_BOUNDS = Object.freeze({
  min: [-0.27, 0.0, -0.27],
  max: [0.27, 0.86, 0.27],
  size: [0.54, 0.86, 0.54],
  baseCenter: [0.0, 0.0, 0.0],
  dimTol: 1e-4,
});

function parseArgs() {
  return parseOutDirArgs('verify-cone.mjs');
}

function degBetween(a, b) {
  const c = Math.max(-1, Math.min(1, dot(normalize(a), normalize(b))));
  return (Math.acos(c) * 180) / Math.PI;
}

/**
 * Validate 4-cone construction taper array against runtime formula.
 * @param {Array<{x:number,z:number}>} arr
 * @param {boolean} leftHand
 */
export function verifyWorksArray(arr, leftHand = false) {
  const errors = [];
  const { spacing, taper } = encounterRules;
  if (!Array.isArray(arr) || arr.length !== 4) {
    return { status: 'FAILED', errors: [`Expected 4 cones, got ${arr?.length}`] };
  }
  const signZ = leftHand ? 1 : -1;
  for (let k = 0; k < 4; k++) {
    if (!Number.isFinite(arr[k]?.x) || !Number.isFinite(arr[k]?.z)) {
      errors.push(`Cone[${k}] requires finite numeric x and z coordinates`);
      continue;
    }
    const expX = k * spacing;
    const expZ = signZ * k * taper;
    if (Math.abs(arr[k].x - expX) > 1e-5 || Math.abs(arr[k].z - expZ) > 1e-5) {
      errors.push(
        `Cone[${k}] (${arr[k].x}, ${arr[k].z}) != expected (${expX}, ${expZ}) for leftHand=${leftHand}`,
      );
    }
  }
  return { status: errors.length === 0 ? 'PASSED' : 'FAILED', left_hand: leftHand, errors, array: arr };
}

/**
 * Strictly verify cone geometry, dimensions, origin, normals, and rigid poses.
 * @param {string} name
 * @param {import('../../map-kit/src/core/shape.js').Shape} shape
 * @param {{ isCandidate?: boolean }} [opts]
 */
export function verifyConeMesh(name, shape, { isCandidate = false } = {}) {
  const { vertices, indices } = readShapeGeometry(shape);
  assert(vertices.length > 0 && vertices.length % 11 === 0, `${name}: invalid vertex stride`);
  assert(indices.length > 0 && indices.length % 3 === 0, `${name}: invalid index count`);

  const nVerts = vertices.length / 11;
  const nTris = indices.length / 3;
  let nonFiniteCount = 0;
  let badNormalLenCount = 0;
  let degenerateTris = 0;
  let windingMismatchTris = 0;
  let minArea = Infinity;

  let minX = Infinity, minY = Infinity, minZ = Infinity;
  let maxX = -Infinity, maxY = -Infinity, maxZ = -Infinity;
  let baseMinX = Infinity, baseMaxX = -Infinity, baseMinZ = Infinity, baseMaxZ = -Infinity;
  let baseVerts = 0;

  for (let i = 0; i < vertices.length; i++) {
    if (!Number.isFinite(vertices[i])) nonFiniteCount++;
  }
  for (let i = 0; i < nVerts; i++) {
    const o = i * 11;
    const x = vertices[o], y = vertices[o + 1], z = vertices[o + 2];
    const nx = vertices[o + 3], ny = vertices[o + 4], nz = vertices[o + 5];
    const nlen = Math.hypot(nx, ny, nz);
    if (nlen < 0.99 || nlen > 1.01) badNormalLenCount++;
    if (x < minX) minX = x;
    if (x > maxX) maxX = x;
    if (y < minY) minY = y;
    if (y > maxY) maxY = y;
    if (z < minZ) minZ = z;
    if (z > maxZ) maxZ = z;
    if (y <= 0.001) {
      baseVerts++;
      if (x < baseMinX) baseMinX = x;
      if (x > baseMaxX) baseMaxX = x;
      if (z < baseMinZ) baseMinZ = z;
      if (z > baseMaxZ) baseMaxZ = z;
    }
  }

  let maxFaceVertexDevDeg = 0;
  let maxFlatFaceDevDeg = 0;
  const skirtNormalsByPlane = { '+x': [], '-x': [], '+z': [], '-z': [] };
  const flatFaceDeviations = {};

  for (let t = 0; t < nTris; t++) {
    const ia = indices[t * 3];
    const ib = indices[t * 3 + 1];
    const ic = indices[t * 3 + 2];
    assert(ia < nVerts && ib < nVerts && ic < nVerts, `${name}: index out of bounds`);
    const pa = [vertices[ia * 11], vertices[ia * 11 + 1], vertices[ia * 11 + 2]];
    const pb = [vertices[ib * 11], vertices[ib * 11 + 1], vertices[ib * 11 + 2]];
    const pc = [vertices[ic * 11], vertices[ic * 11 + 1], vertices[ic * 11 + 2]];
    const e1 = subtract(pb, pa);
    const e2 = subtract(pc, pa);
    const cr = cross(e1, e2);
    const area = 0.5 * length(cr);
    if (area < minArea) minArea = area;
    if (area <= 1e-9) {
      degenerateTris++;
      continue;
    }
    const fn = normalize(cr);
    const na = [vertices[ia * 11 + 3], vertices[ia * 11 + 4], vertices[ia * 11 + 5]];
    const nb = [vertices[ib * 11 + 3], vertices[ib * 11 + 4], vertices[ib * 11 + 5]];
    const nc = [vertices[ic * 11 + 3], vertices[ic * 11 + 4], vertices[ic * 11 + 5]];
    const avgN = [na[0] + nb[0] + nc[0], na[1] + nb[1] + nc[1], na[2] + nb[2] + nc[2]];
    if (dot(cr, avgN) <= 0) windingMismatchTris++;

    const dev = Math.max(degBetween(fn, na), degBetween(fn, nb), degBetween(fn, nc));
    if (dev > maxFaceVertexDevDeg) maxFaceVertexDevDeg = dev;

    const ys = [pa[1], pb[1], pc[1]];
    const tMinY = Math.min(...ys);
    const tMaxY = Math.max(...ys);

    if (isCandidate) {
      // Base/underside (y <= 0.0561) and top opening/throat (y >= 0.7949) are planar faceted regions
      const isFlatRegion = tMaxY <= CONE_SPEC.baseTopY + 1e-4 || tMinY >= CONE_SPEC.throatBottomY - 1e-4;
      if (isFlatRegion) {
        if (dev > maxFlatFaceDevDeg) maxFlatFaceDevDeg = dev;
        if (dev > 0.5) {
          const key = `(${tMinY.toFixed(3)},${tMaxY.toFixed(3)})`;
          (flatFaceDeviations[key] ??= []).push(Number(dev.toFixed(2)));
        }
      }
      // Track coplanar outer skirt side-face vertex normals across both halves
      if (tMaxY <= CONE_SPEC.baseSkirtY + 1e-4) {
        const xs = [pa[0], pb[0], pc[0]];
        const zs = [pa[2], pb[2], pc[2]];
        if (xs.every((v) => Math.abs(v - CONE_SPEC.baseHalf) < 1e-4)) skirtNormalsByPlane['+x'].push(na, nb, nc);
        else if (xs.every((v) => Math.abs(v + CONE_SPEC.baseHalf) < 1e-4)) skirtNormalsByPlane['-x'].push(na, nb, nc);
        else if (zs.every((v) => Math.abs(v - CONE_SPEC.baseHalf) < 1e-4)) skirtNormalsByPlane['+z'].push(na, nb, nc);
        else if (zs.every((v) => Math.abs(v + CONE_SPEC.baseHalf) < 1e-4)) skirtNormalsByPlane['-z'].push(na, nb, nc);
      }
    }
  }

  let maxCoplanarSkirtDiffDeg = 0;
  for (const normals of Object.values(skirtNormalsByPlane)) {
    if (normals.length >= 2) {
      const ref = normals[0];
      for (const n of normals) {
        const d = degBetween(ref, n);
        if (d > maxCoplanarSkirtDiffDeg) maxCoplanarSkirtDiffDeg = d;
      }
    }
  }

  // Dimension, bounds & origin enforcement
  const sizeX = maxX - minX;
  const sizeY = maxY - minY;
  const sizeZ = maxZ - minZ;
  const baseWidthX = baseMaxX - baseMinX;
  const baseDepthZ = baseMaxZ - baseMinZ;
  const baseCenter = [(baseMinX + baseMaxX) * 0.5, 0, (baseMinZ + baseMaxZ) * 0.5];
  const tol = EXPECTED_BOUNDS.dimTol;
  const dimensionErrors = [];

  if (Math.abs(sizeX - EXPECTED_BOUNDS.size[0]) > tol) {
    dimensionErrors.push(`AABB sizeX=${sizeX.toFixed(5)} m != expected ${EXPECTED_BOUNDS.size[0]} m (tol=${tol})`);
  }
  if (Math.abs(sizeY - EXPECTED_BOUNDS.size[1]) > tol) {
    dimensionErrors.push(`AABB sizeY=${sizeY.toFixed(5)} m != expected ${EXPECTED_BOUNDS.size[1]} m (tol=${tol})`);
  }
  if (Math.abs(sizeZ - EXPECTED_BOUNDS.size[2]) > tol) {
    dimensionErrors.push(`AABB sizeZ=${sizeZ.toFixed(5)} m != expected ${EXPECTED_BOUNDS.size[2]} m (tol=${tol})`);
  }
  for (const [axis, got, exp] of [
    ['minX', minX, EXPECTED_BOUNDS.min[0]],
    ['minY', minY, EXPECTED_BOUNDS.min[1]],
    ['minZ', minZ, EXPECTED_BOUNDS.min[2]],
    ['maxX', maxX, EXPECTED_BOUNDS.max[0]],
    ['maxY', maxY, EXPECTED_BOUNDS.max[1]],
    ['maxZ', maxZ, EXPECTED_BOUNDS.max[2]],
  ]) {
    if (Math.abs(got - exp) > tol) {
      dimensionErrors.push(`Bounds ${axis}=${got.toFixed(5)} m != expected ${exp} m (tol=${tol})`);
    }
  }
  if (Math.abs(baseWidthX - EXPECTED_BOUNDS.size[0]) > tol || Math.abs(baseDepthZ - EXPECTED_BOUNDS.size[2]) > tol) {
    dimensionErrors.push(`Base footprint at y=0 is ${baseWidthX.toFixed(5)}x${baseDepthZ.toFixed(5)} m != expected 0.54x0.54 m`);
  }
  if (Math.hypot(baseCenter[0] - EXPECTED_BOUNDS.baseCenter[0], baseCenter[2] - EXPECTED_BOUNDS.baseCenter[2]) > tol) {
    dimensionErrors.push(`Base center (${baseCenter[0].toFixed(5)}, ${baseCenter[2].toFixed(5)}) != expected (0, 0)`);
  }

  // Normal quality enforcement
  const normalErrors = [];
  if (isCandidate) {
    if (maxFlatFaceDevDeg > 0.5) {
      normalErrors.push(`Flat/throat face-vertex normal deviation ${maxFlatFaceDevDeg.toFixed(2)} deg > 0.5 deg: ${JSON.stringify(flatFaceDeviations)}`);
    }
    if (maxCoplanarSkirtDiffDeg > 0.5) {
      normalErrors.push(`Coplanar base skirt normal split ${maxCoplanarSkirtDiffDeg.toFixed(2)} deg > 0.5 deg`);
    }
    if (maxFaceVertexDevDeg > 25.0) {
      normalErrors.push(`Max shaft face-vertex normal deviation ${maxFaceVertexDevDeg.toFixed(2)} deg > 25 deg`);
    }
  } else {
    if (maxFaceVertexDevDeg > 32.0) {
      normalErrors.push(`Original A face-vertex normal deviation ${maxFaceVertexDevDeg.toFixed(2)} deg > 32 deg`);
    }
  }

  // Distinct vertex colors summary
  const colorSet = new Set();
  for (let i = 0; i < nVerts; i++) {
    const r = Math.round(vertices[i * 11 + 6] * 255);
    const g = Math.round(vertices[i * 11 + 7] * 255);
    const b = Math.round(vertices[i * 11 + 8] * 255);
    colorSet.add(`#${r.toString(16).padStart(2, '0')}${g.toString(16).padStart(2, '0')}${b.toString(16).padStart(2, '0')}`);
  }

  // Rigid-body poses & edge-length preservation check
  const poses = computeRigidPoses(shape);
  const poseChecks = {};
  for (const [poseName, pose] of Object.entries(poses)) {
    let pMinY = Infinity;
    let maxEdgeLenDiff = 0;
    for (let t = 0; t < nTris; t++) {
      const idx = [indices[t * 3], indices[t * 3 + 1], indices[t * 3 + 2]];
      const orig = idx.map((k) => [vertices[k * 11], vertices[k * 11 + 1], vertices[k * 11 + 2]]);
      const xform = orig.map((p) => rigidTransformPoint(p, pose.angle_rad, pose.pivot, pose.offset_y));
      for (const p of xform) if (p[1] < pMinY) pMinY = p[1];
      for (let e = 0; e < 3; e++) {
        const l0 = length(subtract(orig[(e + 1) % 3], orig[e]));
        const l1 = length(subtract(xform[(e + 1) % 3], xform[e]));
        const diff = Math.abs(l1 - l0);
        if (diff > maxEdgeLenDiff) maxEdgeLenDiff = diff;
      }
    }
    poseChecks[poseName] = {
      tilt_deg: pose.tilt_deg,
      pivot: pose.pivot,
      offset_y: Number(pose.offset_y.toFixed(6)),
      min_y: Number(pMinY.toFixed(8)),
      contact_error_m: Number(Math.abs(pMinY).toFixed(8)),
      max_edge_len_diff_m: Number(maxEdgeLenDiff.toFixed(8)),
      contact_count: pose.contact_count,
      contacts: pose.contacts,
      bounds: pose.bounds,
      passed: Math.abs(pMinY) < 1e-6 && maxEdgeLenDiff < 1e-6,
    };
  }

  const allPosesPassed = Object.values(poseChecks).every((p) => p.passed);
  const passed =
    nonFiniteCount === 0 &&
    badNormalLenCount === 0 &&
    degenerateTris === 0 &&
    windingMismatchTris === 0 &&
    baseVerts >= 4 &&
    dimensionErrors.length === 0 &&
    normalErrors.length === 0 &&
    allPosesPassed;

  return {
    name,
    passed,
    vertex_count: nVerts,
    triangle_count: nTris,
    vertex_stride_floats: 11,
    material_batches: 1,
    textures: 0,
    custom_shaders: 0,
    unique_colors: Array.from(colorSet).sort(),
    non_finite_values: nonFiniteCount,
    bad_normal_lengths: badNormalLenCount,
    degenerate_triangles: degenerateTris,
    winding_mismatch_triangles: windingMismatchTris,
    max_face_vertex_normal_dev_deg: Number(maxFaceVertexDevDeg.toFixed(3)),
    max_flat_face_normal_dev_deg: Number(maxFlatFaceDevDeg.toFixed(3)),
    max_coplanar_skirt_normal_diff_deg: Number(maxCoplanarSkirtDiffDeg.toFixed(3)),
    dimension_errors: dimensionErrors,
    normal_errors: normalErrors,
    min_triangle_area_m2: Number(minArea.toExponential(3)),
    aabb: {
      min: [Number(minX.toFixed(5)), Number(minY.toFixed(5)), Number(minZ.toFixed(5))],
      max: [Number(maxX.toFixed(5)), Number(maxY.toFixed(5)), Number(maxZ.toFixed(5))],
      size: [Number(sizeX.toFixed(5)), Number(sizeY.toFixed(5)), Number(sizeZ.toFixed(5))],
    },
    base_footprint_at_y0: {
      min_x: Number(baseMinX.toFixed(5)),
      max_x: Number(baseMaxX.toFixed(5)),
      min_z: Number(baseMinZ.toFixed(5)),
      max_z: Number(baseMaxZ.toFixed(5)),
      width_x: Number(baseWidthX.toFixed(5)),
      depth_z: Number(baseDepthZ.toFixed(5)),
      center: [Number(baseCenter[0].toFixed(5)), 0, Number(baseCenter[2].toFixed(5))],
    },
    poses: poseChecks,
    raw_poses: poses,
  };
}

function makeHandoffMarkdown(report) {
  const a = report.original_a;
  const b = report.candidate_b;
  const dTris = b.triangle_count - a.triangle_count;
  const dVerts = b.vertex_count - a.vertex_count;
  const rh = report.works_arrays.right_hand.array.map((p) => `(${p.x}, ${p.z})`).join(' → ');
  const lh = report.works_arrays.left_hand.array.map((p) => `(${p.x}, ${p.z})`).join(' → ');
  return `# 施工锥桶离线样件 · GPT 模型交接表

> 声明：本表与预览图均为**离线刚体几何样件与姿态示意**，未接入玩家版本，未做物理仿真或客户端碰撞实测。

## 一、源数据核对与四锥收窄阵列（只读追踪）

| 项目 | 数值 / 状态 | 来源 |
| --- | --- | --- |
| 道路施工锥桶（原件 A）视觉尺寸 | \`${a.aabb.size[0]} × ${a.aabb.size[2]} × ${a.aabb.size[1]} m\` | \`tools/map-kit/src/world/assets/traffic-vehicles.js\` \`emitCampusSignal({ kind: 'cone' })\` |
| 运行时碰撞盒尺寸（施工锥桶） | \`halfL=0.27 m, halfW=0.27 m, height=0.90 m\`（总 \`0.54 × 0.54 × 0.90 m\`，比视觉高 \`+0.04 m\`） | \`tools/map-kit/src/world/campus-events.js:138\`、\`src/world/traffic.cpp:334-335\` |
| 运行时 Y 偏移 | \`p.y = 0.042 + traffic_elevation(world, *pose)\` | \`src/world/traffic.cpp:82\`、\`src/render/traffic.cpp:74\` |
| 现行接触默认质量分支 | \`traffic_contact.cpp\` \`mass("cone")\` 未单列，落入默认 \`return 13\` | \`src/world/traffic_contact.cpp:17-25\` |
| 定时施工与赛事关系 | 比赛入口（\`race_version != 0\`）跳过定时施工锥桶（\`if (race_version && works) continue\`） | \`src/world/traffic.cpp:322\` |
| 右行四锥阵列（\`+X\` 前进，首锥为原点） | \`${rh}\`（向路中 \`-Z\` 收窄） | \`campus-events.js:134-142\`、\`traffic.cpp:82,329-338\` |
| 左行镜像四锥阵列 | \`${lh}\`（向路中 \`+Z\` 收窄） | \`traffic.cpp\` \`leftHand\` 镜像规则 |
| 地图编辑器内置 \`cone\` | **不共用实现**：\`0.50 × 0.50 × 0.785 m\`，碰撞盒 \`0.44 × 0.44 × 0.78 m\` | \`src/world/scenery_models.cpp:63-71\` |

## 二、A（原件）与 B（候选）几何交接表

| 属性 | A · 原件 \`emitCampusSignal\` | B · 候选 \`emitConstructionConeCandidate\` |
| --- | --- | --- |
| 单位 / 坐标轴 | 米（m），右手系，\`+Y\` 向上，\`+X\` 向前，\`+Z\` 向右 | 同左 |
| 本地原点 | \`(0, 0, 0)\`（底座底面中心） | 同左 |
| 实测包围盒 (min → max) | \`[${a.aabb.min.join(', ')}]\` → \`[${a.aabb.max.join(', ')}]\` | \`[${b.aabb.min.join(', ')}]\` → \`[${b.aabb.max.join(', ')}]\` |
| 底座贴地中心 (\`y=0\`) | \`[${a.base_footprint_at_y0.center.join(', ')}]\` (\`${a.base_footprint_at_y0.width_x} × ${a.base_footprint_at_y0.depth_z} m\`) | \`[${b.base_footprint_at_y0.center.join(', ')}]\` (\`${b.base_footprint_at_y0.width_x} × ${b.base_footprint_at_y0.depth_z} m\`) |
| 材质 / 批次 / 贴图 | 1 批次纯顶点色（11-float），0 贴图，0 新着色器 | 1 批次纯顶点色（11-float），0 贴图，0 新着色器 |
| 顶点数 / 三角面数 | \`${a.vertex_count}\` 顶点 / \`${a.triangle_count}\` 面 | \`${b.vertex_count}\` 顶点 / \`${b.triangle_count}\` 面（\`${dVerts >= 0 ? '+' : ''}${dVerts}\` 顶点，\`${dTris >= 0 ? '+' : ''}${dTris}\` 面） |
| 倾倒支点 / 边（朝 \`+X\`） | 边 \`x=+0.27, y=0, z∈[-0.27,+0.27]\`（枢轴 \`[${a.poses.tipping.pivot.join(', ')}]\`） | 同左（枢轴 \`[${b.poses.tipping.pivot.join(', ')}]\`） |
| 侧躺稳态倾角（刚体凸包解析） | \`${a.poses.side_lying.tilt_deg}°\`，接地点数 \`${a.poses.side_lying.contact_count}\`，误差 \`${a.poses.side_lying.contact_error_m} m\` | \`${b.poses.side_lying.tilt_deg}°\`，接地点数 \`${b.poses.side_lying.contact_count}\`，误差 \`${b.poses.side_lying.contact_error_m} m\` |
| 侧躺接地点（世界地面 \`y=0\`） | \`${JSON.stringify(a.poses.side_lying.contacts)}\` | \`${JSON.stringify(b.poses.side_lying.contacts)}\` |
| 法线偏差审计（最大角） | 面-顶点 \`${a.max_face_vertex_normal_dev_deg}°\`（6 棱柱圆台） | 平面/顶口内壁 \`${b.max_flat_face_normal_dev_deg}°\` / 底裙同平面差 \`${b.max_coplanar_skirt_normal_diff_deg}°\` / 锥身 \`${b.max_face_vertex_normal_dev_deg}°\` |
| 几何与尺寸检查 | 非有限 \`${a.non_finite_values}\` / 退化 \`${a.degenerate_triangles}\` / 绕序错误 \`${a.winding_mismatch_triangles}\` / 尺寸错误 \`${a.dimension_errors.length}\` | 非有限 \`${b.non_finite_values}\` / 退化 \`${b.degenerate_triangles}\` / 绕序错误 \`${b.winding_mismatch_triangles}\` / 尺寸错误 \`${b.dimension_errors.length}\` |
| 可复用生成入口 | \`tools/map-kit/src/world/assets/traffic-vehicles.js\` → \`emitCampusSignal({ kind: 'cone' }, { shape })\` | \`tools/whut-art-lab/cone-study/cone-candidate.mjs\` → \`emitConstructionConeCandidate({ shape })\` |

## 三、待 GPT 后续决定（本轮未实现）

- 质量、质心、转动惯量、摩擦、反弹、休眠阈值、消失与倒回策略。
- 运行时物理 API、网络同步及 \`p.y = 0.042\` / \`height = 0.90 m\` 是否与模型对齐。
- 是否将候选 B 合入正式 \`traffic-vehicles.js\` 并重新导出 \`assets/traffic/vehicles.fzms\`。
`;
}

async function main() {
  const { outDir } = parseArgs();
  await mkdir(outDir, { recursive: true });

  const shapeA = buildOriginalCone();
  const shapeB = buildCandidateCone();
  const aFull = verifyConeMesh('original_a', shapeA, { isCandidate: false });
  const bFull = verifyConeMesh('candidate_b', shapeB, { isCandidate: true });
  const rightArrCheck = verifyWorksArray(computeWorksConeArray({ leftHand: false }), false);
  const leftArrCheck = verifyWorksArray(computeWorksConeArray({ leftHand: true }), true);

  const { raw_poses: rawA, ...a } = aFull;
  const { raw_poses: rawB, ...b } = bFull;

  const sourceDiscrepancies = {
    traffic_cone_visual_size_m: a.aabb.size,
    runtime_box_half_l: 0.27,
    runtime_box_half_w: 0.27,
    runtime_box_height_m: 0.90,
    runtime_height_minus_visual_m: Number((0.90 - a.aabb.size[1]).toFixed(4)),
    runtime_traffic_y_offset_m: 0.042,
    traffic_contact_default_mass_for_cone: 13,
    race_skips_timed_works_cones: true,
    editor_scenery_cone_shared: false,
    editor_scenery_cone_visual_size_m: [0.50, 0.785, 0.50],
    editor_scenery_cone_collider_size_m: [0.44, 0.78, 0.44],
    works_array_count: 4,
    works_spacing_m: encounterRules.spacing,
    works_taper_m: encounterRules.taper,
  };

  const passed = a.passed && b.passed && rightArrCheck.status === 'PASSED' && leftArrCheck.status === 'PASSED';
  const report = {
    disclaimer: 'Offline geometry verification & rigid-body pose study only (NOT physics simulation, NOT client collision test).',
    passed,
    original_a: a,
    candidate_b: b,
    works_arrays: {
      right_hand: rightArrCheck,
      left_hand: leftArrCheck,
    },
    cost_delta: {
      vertices_delta: b.vertex_count - a.vertex_count,
      triangles_delta: b.triangle_count - a.triangle_count,
      material_batches_delta: 0,
      textures_delta: 0,
      custom_shaders_delta: 0,
    },
    source_discrepancies: sourceDiscrepancies,
    cone_spec: CONE_SPEC,
  };

  const geomA = readShapeGeometry(shapeA);
  const geomB = readShapeGeometry(shapeB);
  await writeFile(join(outDir, 'cone_report.json'), JSON.stringify(report, null, 2) + '\n', 'utf8');
  await writeFile(join(outDir, 'handoff.md'), makeHandoffMarkdown(report), 'utf8');
  await writeFile(join(outDir, 'cones_mesh.json'), JSON.stringify({
    original_a: {
      vertices: Array.from(geomA.vertices),
      indices: Array.from(geomA.indices),
      poses: rawA,
    },
    candidate_b: {
      vertices: Array.from(geomB.vertices),
      indices: Array.from(geomB.indices),
      poses: rawB,
    },
  }), 'utf8');

  console.log(`[CONE-A] verts=${a.vertex_count} tris=${a.triangle_count} size=${a.aabb.size.join('x')} side_tilt=${a.poses.side_lying.tilt_deg}deg err=${a.poses.side_lying.contact_error_m} normal_dev=${a.max_face_vertex_normal_dev_deg}deg passed=${a.passed}`);
  console.log(`[CONE-B] verts=${b.vertex_count} tris=${b.triangle_count} size=${b.aabb.size.join('x')} side_tilt=${b.poses.side_lying.tilt_deg}deg err=${b.poses.side_lying.contact_error_m} flat_dev=${b.max_flat_face_normal_dev_deg}deg skirt_diff=${b.max_coplanar_skirt_normal_diff_deg}deg shaft_dev=${b.max_face_vertex_normal_dev_deg}deg passed=${b.passed}`);
  console.log(`[ARRAY-RH] status=${rightArrCheck.status} ${rightArrCheck.array.map((p) => `(${p.x},${p.z})`).join(' ')}`);
  console.log(`[ARRAY-LH] status=${leftArrCheck.status} ${leftArrCheck.array.map((p) => `(${p.x},${p.z})`).join(' ')}`);
  console.log(`[DELTA] verts=${report.cost_delta.vertices_delta >= 0 ? '+' : ''}${report.cost_delta.vertices_delta} tris=${report.cost_delta.triangles_delta >= 0 ? '+' : ''}${report.cost_delta.triangles_delta}`);
  if (!passed) {
    console.error('[FAIL] Cone verification failed!', JSON.stringify({
      a_dim_errors: a.dimension_errors,
      a_normal_errors: a.normal_errors,
      b_dim_errors: b.dimension_errors,
      b_normal_errors: b.normal_errors,
      rh_errors: rightArrCheck.errors,
      lh_errors: leftArrCheck.errors,
    }, null, 2));
    process.exit(1);
  }
}

if (process.argv[1] && import.meta.url === pathToFileURL(resolve(process.argv[1])).href) {
  main().catch((err) => {
    console.error(err);
    process.exit(1);
  });
}
