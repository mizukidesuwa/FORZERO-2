// @ts-check
import { ROAD_Y, add, clamp, cross, dot, lerpPoint, scale } from '../core/math.js';
import { Shape } from '../core/shape.js';
import { CORNER_SPEED_LIMIT, benchmarkRules, recordRules } from '../data/race.js';
import { MAX_ROAD_SPEED, bicycleGravelSpeed, stockBike, vehicleChoices } from '../ride/vehicles.js';
import { crossesGate, packPose, recordingRules, referenceCornerScores } from '../replay/replay-core.js';
import { along, courseFrame, plannedSpeed, ribbon, timingSpan, travelTable } from '../world/geometry.js';
import { createWorldQuery, safeToRide, surfaceAt } from '../world/query.js';

/**
 * Derive braking zones along a course from its target speed plan.
 * @param {any} event
 */
export function brakingCorners(event) {
  const { raw, spacing } = event.plan;
  /** @type {{ start: number, end: number, speed: number }[]} */
  const zones = [];
  for (let i = 0; i < raw.length; i++) {
    const distance = i * spacing;
    const speed = raw[i];
    if (speed > CORNER_SPEED_LIMIT || distance < 4 || distance > event.length - 3) continue;
    const last = zones.at(-1);
    if (last && distance - last.end <= 10.6) {
      last.end = distance;
      last.speed = Math.min(last.speed, speed);
    } else zones.push({ start: distance, end: distance, speed });
  }
  /** @param {number} distance */
  const waypoint = distance => {
    const frame = courseFrame(event.path, distance);
    return { ...frame, distance, ...timingSpan(frame, event.cityAccess, event.path.width, 0, event.campus) };
  };
  let previousExit = 0;
  return zones.map((zone, index) => {
    const brakeDistance = clamp((MAX_ROAD_SPEED ** 2 - zone.speed ** 2) / (2 * 4.65), 4, 14);
    const entry = Math.max(previousExit + .45, zone.start - brakeDistance);
    const exit = Math.min(event.length - .8, zone.end + 5.4);
    const approach = Math.max(previousExit, entry - 6.1);
    previousExit = exit;
    return {
      index, approach, entry: waypoint(entry), exit: waypoint(exit), speed: zone.speed,
      holdUntil: zone.end + 2.1,
      station: event.gates.find((/** @type {any} */ gate) => gate.distance >= exit).name,
    };
  });
}

/**
 * Emit ground racing/braking guideline ribbons for a course segment.
 * @param {any} event
 * @param {number} [from]
 * @param {number} [to]
 */
export function brakingPaint(event, from = 0, to = event.length) {
  const line = new Shape();
  const styles = {
    open: { width: .09, length: 1.25, color: '#a6e184' },
    lift: { width: .15, length: .92, color: '#ffd172' },
    brake: { width: .21, length: 1.65, color: '#ff8172' },
  };
  for (let d = Math.max(1.6, from); d < Math.min(event.length - 1.8, to); d += 2.28) {
    const corner = event.corners.find((/** @type {any} */ c) => d >= c.approach && d < c.holdUntil);
    const style = !corner ? styles.open : d < corner.entry.distance ? styles.lift : styles.brake;
    const end = Math.min(event.length - .6, d + style.length);
    const edge = style.width + .035;
    ribbon(line, event.path, -edge, edge, ROAD_Y + .018, '#324736', d, end);
    ribbon(line, event.path, -style.width, style.width, ROAD_Y + .020, style.color, d, end);
  }
  return line;
}

/**
 * Simulate deterministic pace-profile benchmark run for a course and vehicle class.
 * @param {any} event
 * @param {'bike' | 'ebike' | 'chair' | 'trail'} [vehicle]
 * @param {any} [drive]
 * @param {boolean} [useBuildPace]
 */
export function makeBenchmark(event, vehicle = 'bike', drive = null, useBuildPace = false) {
  const samples = [], splits = [], dt = benchmarkRules.step, path = event.path;
  const cycling = vehicle === 'bike', tuning = drive ?? (cycling ? stockBike : vehicleChoices[vehicle]);
  const top = cycling ? (drive ? drive.roadSpeed * benchmarkRules.tunedBikeSpeedScale : benchmarkRules.stockBikeSpeed) : tuning.roadSpeed * benchmarkRules.poweredSpeedScale;
  const acceleration = cycling ? benchmarkRules.bikeAcceleration * (drive?.force ?? 1) : benchmarkRules.poweredAcceleration * tuning.force;
  const query = createWorldQuery(event.campus, event.mapRevision);
  const variedSurface = query.hasSurfaceKinds;
  const gravelTop = cycling
    ? (drive ? bicycleGravelSpeed(drive) : benchmarkRules.stockBikeGravelSpeed)
    : tuning.gravelSpeed ?? Math.min(tuning.roadSpeed, tuning.grassSpeed * 1.18);
  const interval = recordingRules(vehicle).interval;
  const cornerPace = useBuildPace ? tuning.cornerPace : vehicle === 'trail' ? Math.sqrt(tuning.roadGrip / stockBike.roadGrip) : 1;
  const braking = benchmarkRules.braking * (useBuildPace ? tuning.brakePower : 1);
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
  return { time, splits, samples, kind: '基准影子' };
}

/**
 * Warm corners, stock benchmark replay, and medal target times on each course object.
 * @param {any[]} courseList
 */
export function initCourseBenchmarks(courseList) {
  for (const event of courseList) {
    event.corners = brakingCorners(event);
    event.benchmark = makeBenchmark(event);
    event.benchmark.corners = referenceCornerScores(event, event.benchmark);
    event.medalTimes = Object.fromEntries(recordRules.medalOrder.map((m, i) =>
      [m, Math.round(event.benchmark.time * event.thresholds[i] / 10) * 10]));
  }
}

/**
 * Validate whether a straight shortcut line across a corner stays safely rideable.
 * @param {number[]} start
 * @param {number[]} end
 * @param {number} distance
 * @param {boolean} [cityAccess]
 * @param {string} [campus]
 */
export function rideableCut(start, end, distance, cityAccess = false, campus) {
  const steps = Math.ceil(distance / .82);
  let totalVerge = 0, consecutiveVerge = 0;
  for (let i = 0; i <= steps; i++) {
    const [x, , z] = lerpPoint(start, end, i / steps);
    if (!safeToRide(x, z, cityAccess, false, campus)) return false;
    if (surfaceAt(x, z, cityAccess, campus)) consecutiveVerge = 0;
    else {
      totalVerge += distance / steps;
      consecutiveVerge += distance / steps;
      if (consecutiveVerge > 3.4 || totalVerge > Math.min(5, distance * .32)) return false;
    }
  }
  return true;
}

/**
 * Generate viable high-risk racing corner-cut segments for AI/city routes.
 * @param {any} event
 */
export function buildCornerCuts(event) {
  const cuts = [];
  const spacing = event.markerStep * .5;
  for (const bend of event.corners) {
    const first = Math.max(.5, bend.approach - spacing);
    const last = Math.min(event.length - 1, bend.exit.distance + 11);
    for (let from = first; from <= bend.holdUntil - 2; from += spacing) {
      const start = along(event.path, from);
      const gateIndex = event.gates.findIndex((/** @type {any} */ gate) => gate.distance > from);
      for (let to = from + 4 * spacing; to <= Math.min(last, from + (event.campus === 'ucl' ? 48 : 40)); to += spacing) {
        const end = along(event.path, to);
        const direct = Math.hypot(end[0] - start[0], end[2] - start[2]);
        const saved = to - from - direct;
        if (direct < 4 || saved < Math.min(2.65, (to - from) * .075)) continue;
        const gate = event.gates[gateIndex];
        const crossesCheckpoint = to >= gate.distance;
        if (crossesCheckpoint &&
            (to >= event.gates[gateIndex + 1].distance || crossesGate(gate, start, end) === null)) continue;
        if (!rideableCut(start, end, direct, event.cityAccess, event.campus)) continue;
        cuts.push({ from, to, path: travelTable([start, end], 2.4) });
      }
    }
  }
  return cuts;
}
