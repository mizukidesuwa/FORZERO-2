import { courseVariantSuffix, resolveCourseVariant } from './course-rules.js';
export { courseIsLoop, courseSupportsReverse, courseVariantSuffix } from './course-rules.js';
import { along, makeCourse, travelTable } from '../world/geometry.js';
import { initCourseBenchmarks } from './course-benchmarks.js';

const variants = new WeakMap();

export function deriveCourseVariant(event, options = {}) {
  const base = event.baseCourse ?? event;
  return buildVariant(base, resolveCourseVariant(base, options));
}

function buildVariant(base, variant) {
  const reverse = variant.direction === 'reverse', count = variant.laps;
  if (!reverse && count === 1) return base;
  const length = base.length;
  const positions = [along(base.path, 0), ...base.path.rows.filter(row => row.distance > 0 && row.distance < length)
    .map(row => row.p), along(base.path, length)];
  if (reverse) positions.reverse();
  const repeated = positions.slice();
  for (let lap = 1; lap < count; lap++) repeated.push(...positions.slice(1));
  const path = travelTable(repeated, base.path.width);
  const scaled = path.length / (length * count);
  const reverseSpec = reverse && base.reverseWorkshopGates;
  const inputGates = reverseSpec ? reverseSpec.map(([distance,name,half])=>({distance,name,half})) :
    reverse ? base.gates.slice().reverse() : base.gates;
  const sourceGates = [];
  const spec = [];
  for (let lap = 0; lap < count; lap++) {
    for (const [i, gate] of inputGates.entries()) {
      if (lap && i === 0) continue;
      const station = reverse && !reverseSpec ? (base.reverseGateDistances?.[gate.index] ?? length - gate.distance) : gate.distance;
      const distance = (station + lap * length) * scaled;
      const lapGate = count > 1 && i === inputGates.length - 1;
      spec.push([distance, lapGate ? `第 ${lap + 1} 圈` : gate.name, gate.half]);
      sourceGates.push(gate);
    }
  }
  spec[0][1] = '起点';
  spec.at(-1)[0] = path.length;
  spec.at(-1)[1] = '终点';
  const suffix = [reverse && '反向', count > 1 && count + ' 圈'].filter(Boolean);
  const derived = makeCourse(base.id, [base.name, ...suffix].join(' · '), base.description, path, spec, path.length, {
    absolute: true, campus: base.campus, mapRevision: base.mapRevision, cityAccess: base.cityAccess,
    flyover: base.flyover, thresholds: base.thresholds, revision: base.revision,
  });
  derived.baseCourse = base;
  if (base.hasPhysicalStartGate) derived.hasPhysicalStartGate = true;
  if (base.supportsReverse === false) derived.supportsReverse = false;
  if (base.seed) derived.seed = base.seed;
  if (base.networkRevision) {
    derived.networkRevision = base.networkRevision;
    derived.networkEdges = base.networkEdges?.map(edge => ({ ...edge }));
  }
  if (base.networkApproach) Object.assign(derived, base.networkApproach[variant.direction]);
  derived.variant = variant;
  derived.environment = base.environment;
  derived.shortcut = base.shortcut;
  if (base.londonLines) {
    derived.londonLines = base.londonLines.map(cut => reverse ? {
      from: (length - cut.to) * scaled, to: (length - cut.from) * scaled,
      path: travelTable(cut.path.rows.slice().reverse().map(row => row.p), cut.path.width),
    } : cut);
  }
  for (const [i, gate] of derived.gates.entries()) {
    const original = sourceGates[i];
    if (original.minCross === undefined || original.maxCross === undefined) continue;
    gate.minCross = reverse ? -original.maxCross : original.minCross;
    gate.maxCross = reverse ? -original.minCross : original.maxCross;
  }
  if (base.elevation) {
    const { profile, gain, loss } = base.elevation;
    const points = reverse ? profile.slice().reverse().map(([distance, height]) => [length - distance, height]) : profile;
    derived.elevation = {
      profile: Array.from({ length: count }, (_, lap) =>
        points.map(([distance, height]) => [(distance + lap * length) * scaled, height])).flat(),
      gain: (reverse ? loss : gain) * count, loss: (reverse ? gain : loss) * count,
    };
  }
  if (count > 1) {
    const intervals = inputGates.length - 1;
    derived.stages = Array.from({ length: count }, (_, index) => {
      const startGate = index * intervals, finishGate = startGate + intervals;
      return { index, startGate, finishGate, name: `第 ${index + 1} 圈`,
        from: derived.gates[startGate].distance, to: derived.gates[finishGate].distance };
    });
  } else if (base.stages?.length) {
    const last = base.gates.length - 1;
    const stages = reverse ? base.stages.slice().reverse() : base.stages;
    derived.stages = stages.map((stage, index) => {
      const startGate = reverse ? last - stage.finishGate : stage.startGate;
      const finishGate = reverse ? last - stage.startGate : stage.finishGate;
      return { ...stage, index, startGate, finishGate,
        from: derived.gates[startGate].distance, to: derived.gates[finishGate].distance };
    });
  }
  // Race support lines use the same derived path and time stations as the timing gates.
  initCourseBenchmarks([derived]);
  return derived;
}

export function getCourseVariant(event, options = {}) {
  const base = event.baseCourse ?? event;
  const variant = resolveCourseVariant(base, options);
  const suffix = courseVariantSuffix(variant);
  if (!suffix) return base;
  let cache = variants.get(base);
  if (!cache) variants.set(base, cache = new Map());
  if (!cache.has(suffix)) cache.set(suffix, buildVariant(base, variant));
  return cache.get(suffix);
}
