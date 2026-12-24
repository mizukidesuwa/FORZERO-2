// @ts-check
import { workshopDurationMs } from '../data/routes.js';
import { MAX_RUN_MS, SAMPLE_MS } from '../core/clock.js';
import { dot, lerpPoint, mix, subtract } from '../core/math.js';
import { maxBikeSpeed, vehicleChoices } from '../ride/vehicles.js';
import { rideElevation } from '../world/query.js';
import { poseJump } from './pose-jump.js';

export const MAX_REPLAY_SAMPLES = 8200;

/** Prefer interpolating straights over losing direction changes. Remove only
 * non-adjacent poses in one pass so that both interpolation anchors survive.
 * @param {number[][]} frames Chronological packed workshop poses.
 * @returns {number[][]} Always retains the first and the latest pose.
 */
export function compactWorkshopReplay(frames) {
  const candidates=[];
  for(let i=1;i<frames.length-1;i++) {
    const a=frames[i-1],b=frames[i],c=frames[i+1];
    const span=c[0]-a[0], t=(b[0]-a[0])/span;
    const dx=b[1]-mix(a[1],c[1],t), dz=b[3]-mix(a[3],c[3],t);
    const speed=b[5]-mix(a[5],c[5],t);
    const error=dx*dx+dz*dz+.01*speed*speed+(span/4000)**2+
      (poseJump(a,b)||poseJump(b,c)?1e6:0);
    candidates.push({i,error});
  }
  candidates.sort((a,b)=>a.error-b.error);
  const remove=new Uint8Array(frames.length);
  let remaining=Math.floor(frames.length/3);
  for(const {i} of candidates) {
    if(!remaining) break;
    if(!remove[i-1]&&!remove[i+1]) { remove[i]=1; remaining--; }
  }
  return frames.filter((_,i)=>!remove[i]);
}

/** @param {string} vehicle @param {boolean} [workshop] @param {number} [metres] Total race distance, including all laps. */
export function recordingRules(vehicle,workshop=false,metres=0) {
  const choice = /** @type {{ recordLimit?: number, recordInterval?: number } | undefined} */ (
    /** @type {Record<string, any>} */ (vehicleChoices)[vehicle]
  );
  return {
    limit: workshop ? workshopDurationMs(metres) : choice?.recordLimit ?? MAX_RUN_MS,
    interval: choice?.recordInterval ?? SAMPLE_MS,
  };
}

/**
 * Compute fractional crossing in [0, 1] across a checkpoint or corner gate plane.
 * @param {{ p: number[], f: number[], side: number[], half: number, rise?: number, minCross?: number, maxCross?: number }} gate
 * @param {number[]} previous
 * @param {number[]} next
 * @param {number} [margin]
 * @param {number} [baseY] Road surface before deck rise, in the same coordinates as the samples.
 * @returns {number | null}
 */
export function crossesGate(gate, previous, next, margin = 0, baseY = gate.p[1]) {
  const a = dot(subtract(previous, gate.p), gate.f), b = dot(subtract(next, gate.p), gate.f);
  if (a > 0 || b <= 0) return null;
  const at = -a / (b - a), hit = lerpPoint(previous, next, at);
  if ((gate.rise ?? 0) > .4 && Math.abs(hit[1] - baseY - (gate.rise ?? 0)) > .85) return null;
  const offset = dot(subtract(hit, gate.p), gate.side);
  return offset >= (gate.minCross ?? -gate.half) - margin && offset <= (gate.maxCross ?? gate.half) + margin ? at : null;
}

/**
 * Pack a runtime rider pose into an 8-element compact replay sample.
 * @param {number} t
 * @param {{ position: number[], heading: number, speed: number, travel: number, steering: number }} r
 * @param {(x: number, z: number) => number} [heightAt]
 * @returns {number[]}
 */
export function packPose(t, r, heightAt = (x, z) => rideElevation(x, z)) {
  const q = (/** @type {number} */ x, /** @type {number} */ f) => Math.round(x * f) / f;
  return [
    q(t, 1000), q(r.position[0], 1000), q(r.position[1] - heightAt(r.position[0], r.position[2]), 1000), q(r.position[2], 1000),
    q(r.heading, 10000), q(r.speed, 1000), q(r.travel, 1000), q(r.steering, 1000),
  ];
}

/**
 * @param {any} record
 * @param {number} gateCount
 * @returns {boolean}
 */
export function validReplayTiming(record, gateCount) {
  return Boolean(record && Number.isFinite(record.time) && record.time > 0 && Number.isSafeInteger(Math.ceil(record.time)) &&
    gateCount >= 2 && Array.isArray(record.splits) && record.splits.length === gateCount &&
    record.splits.every((/** @type {number} */ time, /** @type {number} */ i) =>
      Number.isFinite(time) && time >= 0 && time <= record.time && (i === 0 || time > record.splits[i - 1])));
}

/**
 * @param {any} record
 * @param {number} gateCount
 * @returns {boolean}
 */
export function validReplay(record, gateCount) {
  return Boolean(validReplayTiming(record, gateCount) &&
    Array.isArray(record.samples) && record.samples.length >= 2 && record.samples.length <= MAX_REPLAY_SAMPLES &&
    record.samples.every((/** @type {any} */ sample, /** @type {number} */ i) =>
      Array.isArray(sample) && sample.length === 8 && sample.every(Number.isFinite) &&
      sample[0] >= 0 && sample[0] <= record.time + 1 && (i === 0 || sample[0] > record.samples[i - 1][0])));
}

/**
 * @param {any} run
 * @param {{ minX: number, maxX: number, minZ: number, maxZ: number } | undefined} bounds
 * @returns {boolean}
 */
export function validGhostRun(run, bounds) {
  return Boolean(bounds && validReplay(run, run?.splits?.length) && run.samples[0][0] === 0 &&
    Math.abs(run.samples.at(-1)[0] - run.time) <= 1 && Math.abs(run.splits.at(-1) - run.time) <= 1 &&
    run.samples.every((/** @type {number[]} */ [, x, y, z, heading, speed, travel, steer]) =>
      x >= bounds.minX - 10 && x <= bounds.maxX + 10 && z >= bounds.minZ - 10 && z <= bounds.maxZ + 10 &&
      Math.abs(y) <= 40 && Math.abs(heading) <= Math.PI + .01 && Math.abs(speed) <= 50 &&
      Math.abs(travel) <= run.time * .05 + 10 && Math.abs(steer) <= 1.01));
}

/**
 * Compute per-corner exit speed & duration against a recorded benchmark or reference replay.
 * @param {any} event
 * @param {{ splits: number[], samples: number[][] }} record
 * @param {'bike' | 'ebike' | 'chair' | 'trail'} [vehicle]
 */
export function referenceCornerScores(event, record, vehicle = 'bike') {
  const sampleGap = Math.max(300, recordingRules(vehicle).interval * 1.75);
  /** @param {any} mark */
  const locate = mark => {
    const i = event.gates.findIndex((/** @type {any} */ gate) => gate.distance >= mark.distance);
    const earliest = (record.splits[i - 1] ?? 0) - 350;
    const latest = record.splits[i] + 350;
    const samples = record.samples;
    let lo=1,hi=samples.length;
    while(lo<hi) {
      const mid=(lo+hi)>>>1;
      if(samples[mid][0]<earliest) lo=mid+1;
      else hi=mid;
    }
    for (let j = lo; j < samples.length; j++) {
      const a = samples[j - 1], b = samples[j];
      if (b[0] < earliest) continue;
      if (a[0] > latest) break;
      if (b[0] - a[0] > sampleGap || b[6] <= a[6]) continue;
      const fraction = crossesGate(mark, [a[1], a[2], a[3]], [b[1], b[2], b[3]]);
      if (fraction !== null) return { time: mix(a[0], b[0], fraction), speed: mix(a[5], b[5], fraction) };
    }
    return null;
  };
  return event.corners.map((/** @type {any} */ corner) => {
    const entry = locate(corner.entry), exit = locate(corner.exit);
    if (!exit) return null;
    return { speed: exit.speed, duration: entry && exit.time > entry.time ? exit.time - entry.time : null };
  });
}

/**
 * @param {any} scores
 * @param {number} count
 * @param {number} total
 * @returns {boolean}
 */
export function validCornerScores(scores, count, total) {
  return Array.isArray(scores) && scores.length === count && scores.every(score => score === null ||
    (score && Number.isFinite(score.speed) && score.speed >= 0 && score.speed <= maxBikeSpeed + 1 &&
      (score.duration === null || (Number.isFinite(score.duration) && score.duration > 0 && score.duration <= total))));
}
