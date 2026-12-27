// Static reference lines and medal targets for native course assets.
import { add, clamp, cross, dot, scale } from '../core/math.js';
import { benchmarkRules, recordRules, MEDAL_LABELS } from '../data/race.js';
import { bicycleBase, trailBase } from '../data/vehicles.js';
import { courseFrame, plannedSpeed } from '../world/geometry.js';
import { createWorldQuery } from '../world/query.js';

function packPose(t, r, heightAt) {
  const q = (/** @type {number} */ x, /** @type {number} */ f) => Math.round(x * f) / f;
  return [
    q(t, 1000), q(r.position[0], 1000), q(r.position[1] - heightAt(r.position[0], r.position[2]), 1000), q(r.position[2], 1000),
    q(r.heading, 10000), q(r.speed, 1000), q(r.travel, 1000), q(r.steering, 1000),
  ];
}

function makeBenchmark(event, vehicle = 'bike') {
  const samples = [], splits = [], dt = benchmarkRules.step, path = event.path;
  const cycling = vehicle === 'bike';
  const tuning = cycling ? bicycleBase : trailBase;
  const top = cycling ? benchmarkRules.stockBikeSpeed : tuning.roadSpeed * benchmarkRules.poweredSpeedScale;
  const acceleration = cycling ? benchmarkRules.bikeAcceleration : benchmarkRules.poweredAcceleration * tuning.force;
  const query = createWorldQuery(event.campus, event.mapRevision);
  const variedSurface = query.hasSurfaceKinds;
  const gravelTop = cycling ? benchmarkRules.stockBikeGravelSpeed : Math.min(tuning.roadSpeed, tuning.grassSpeed * 1.18);
  const interval = 112;
  const cornerPace = cycling ? 1 : Math.sqrt(tuning.roadGrip / bicycleBase.roadGrip);
  const braking = benchmarkRules.braking;
  // Pre-compute backward braking envelope for high-speed vehicles so narrow hairpins are anticipated early.
  let plannedCap = null;
  if (!cycling && event.plan?.raw?.length) {
    const raw = event.plan.raw;
    const ds = event.plan.spacing;
    const decel = braking * .86;
    plannedCap = new Float64Array(raw.length);
    for (let i = 0; i < raw.length; i++) {
      plannedCap[i] = Math.min(top, raw[i] * .96 * cornerPace + .22);
    }
    for (let i = raw.length - 2; i >= 0; i--) {
      const prev = plannedCap[i + 1];
      plannedCap[i] = Math.min(plannedCap[i], Math.sqrt(prev * prev + 2 * decel * ds));
    }
  }
  let distance = -benchmarkRules.startOffset, speed = 0, time = 0, last = 0, gateIndex = 0;
  /** @param {number} at @param {number} velocity @param {number} t */
  const pose = (at, velocity, t) => {
    const f = courseFrame(path, Math.max(0, at));
    const p = at < 0 ? add(event.gates[0].p, scale(event.gates[0].f, at)) : f.p;
    const next = courseFrame(path, Math.max(0, at) + 5).f;
    const turn = Math.atan2(cross(f.f, next)[1], dot(f.f, next));
    return packPose(t, {
      position: query.courseGround(event, add(p, scale(f.side, .92)), null, f.f), heading: Math.atan2(f.f[2], f.f[0]), speed: velocity,
      travel: at + benchmarkRules.startOffset, steering: clamp(-turn * 2.2, -.86, .86),
    }, query.rideElevation);
  };
  samples.push(pose(distance, speed, 0));
  while (distance < event.length) {
    const sample = courseFrame(path, distance + 1.2);
    const grade = variedSurface && !event.flyover
      ? (query.rideElevation(sample.p[0] + sample.f[0] * .5, sample.p[2] + sample.f[2] * .5) -
        query.rideElevation(sample.p[0] - sample.f[0] * .5, sample.p[2] - sample.f[2] * .5))
      : event.elevation || event.flyover ? query.riderGrade(query.courseGround(event, sample.p, null, sample.f), Math.atan2(sample.f[2], sample.f[0])) : 0;
    const material = query.courseSurfaceKind(event, sample.p);
    const surfaceTop = material === 'paved' ? top : material === 'gravel' ? gravelTop : tuning.grassSpeed;
    const rawCorner = plannedCap
      ? plannedCap[clamp(Math.round((distance + 1.2) / event.plan.spacing), 0, plannedCap.length - 1)]
      : plannedSpeed(event, distance + 1.2) * .96 * cornerPace + .22;
    const pace = Math.min(surfaceTop * (1 - clamp(grade * 1.45, 0, .23)), rawCorner);
    speed += clamp(pace - speed, -braking * dt, (acceleration - 9.81 * grade) * dt);
    const next = distance + speed * dt;
    while (event.gates[gateIndex] && event.gates[gateIndex].distance <= next) {
      const f = clamp((event.gates[gateIndex].distance - distance) / Math.max(.00001, next - distance), 0, 1);
      splits.push(time + f * dt * 1000); gateIndex++;
    }
    distance = next; time += dt * 1000;
    if (time - last >= interval && distance < event.length) {
      samples.push(pose(distance, speed, time)); last = time;
    }
  }
  time = splits.at(-1) ?? 0;
  samples.push(pose(event.length, 0, time));
  return { time, splits, samples };
}

export function initCourseBenchmarks(courseList) {
  for (const event of courseList) {
    event.benchmark = makeBenchmark(event);
    event.medalTimes = Object.fromEntries(recordRules.medalOrder.map((m, i) =>
      [m, Math.round(event.benchmark.time * event.thresholds[i] / 10) * 10]));
  }
}

const motorBenchmarks = new WeakMap();

export function vehicleBenchmark(event, vehicle) {
  if (vehicle === 'bike') return { run: event.benchmark, medals: event.medalTimes };
  if (vehicle !== 'trail') throw Error('Unsupported reference vehicle');
  let cache = motorBenchmarks.get(event);
  if (!cache) { cache = new Map(); motorBenchmarks.set(event, cache); }
  if (!cache.has(vehicle)) {
    const run = makeBenchmark(event, vehicle);
    const medals = Object.fromEntries(recordRules.medalOrder.map((name, i) =>
      [name, Math.round(run.time * recordRules.poweredMedalScales[i] / 10) * 10]));
    cache.set(vehicle, { run, medals });
  }
  return cache.get(vehicle);
}

export function deferCourseBenchmarks(event) {
  for (const name of ['benchmark', 'medalTimes']) {
    Object.defineProperty(event, name, {
      configurable: true, enumerable: true,
      get() {
        initCourseBenchmarks([event]);
        return event[name];
      },
      set(value) {
        Object.defineProperty(event, name, { configurable: true, enumerable: true, writable: true, value });
      },
    });
  }
}

export function authorMedalTime(event, vehicle = 'bike') {
  const { medals } = vehicleBenchmark(event, vehicle);
  return Math.round(medals.gold * recordRules.authorScale / 10) * 10;
}

export function medalTier(event, ms, vehicle = 'bike') {
  if (!Number.isFinite(ms)) return '';
  const targets = courseMedalThresholds(event, vehicle);
  return ['author','gold','silver','bronze'].find(tier => ms <= targets[tier]) ?? '';
}

export function courseMedalThresholds(event, vehicle = 'bike') {
  const { medals } = vehicleBenchmark(event, vehicle);
  return { author: authorMedalTime(event, vehicle), gold: medals.gold, silver: medals.silver, bronze: medals.bronze };
}

export function medalName(event, ms, vehicle = 'bike') {
  return MEDAL_LABELS[medalTier(event, ms, vehicle)] ?? '';
}
