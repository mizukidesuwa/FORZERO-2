import { ROAD_Y, clamp, lerpPoint, mix } from '../core/math.js';
import { courseVariantSuffix } from './course-variants.js';
import { dynamicSeed, trafficGroup } from '../data/traffic-session.js';
import { readRaceEnvironmentKey, previousTrafficKey,knownRaceEnvironmentKey, raceEnvironmentKey } from './environment-key.js';
import { courseIndex, recordContext } from '../core/ride-services.js';
import { bindGameplayProfile } from '../core/gameplay-profiles.js';
import {
  crossesGate, recordingRules, referenceCornerScores, validCornerScores, validReplay,
} from '../replay/replay-core.js';
import {
  brakingCorners, brakingPaint, buildCornerCuts, initCourseBenchmarks, makeBenchmark, rideableCut,
} from './course-benchmarks.js';
import { bicyclePaints } from '../ride/vehicles.js';
import { selectedBudgetClass } from '../ride/budget.js';
import { indexStreets } from '../world/geometry.js';
import { streetCell } from '../world/spatial-grid.js';
import { createWorldQuery } from '../world/query.js';

import {
  MEDAL_LABELS, MEDAL_RANKS, recordRules,
} from '../data/race.js';
import { checkpointRecordEnvironment, checkpointRecordKey, environmentRecordMarker, legacyCheckpointRecordKey, recordKey } from './record-keys.js';
export { checkpointRecordEnvironment, checkpointRecordKey, legacyCheckpointRecordKey, recordKey };
import { RIDE_RULES_REVISION } from '../data/ride-controls.js';
import { awardTier, earnedMedal, personalConditions, personalGroupConditions, readGroupedPersonalResult,
  scoreDifference, validResultTiming } from './personal-results.js';

export { CORNER_SPEED_LIMIT, MEDAL_LABELS, MEDAL_RANKS } from '../data/race.js';
export {
  brakingCorners, brakingPaint, buildCornerCuts, initCourseBenchmarks, makeBenchmark, rideableCut,
};

/** @param {string | null} [environment] */
export function readRecord(event, key, vehicle = 'bike', environment = null, storage = bindGameplayProfile().storage, includeReplayDetails = true) {
  try {
    const raw = storage?.getItem(key);
    if (!raw || raw.length > recordRules.maxBytes) return null;
    const group = personalGroupConditions(key);
    const score = group && readGroupedPersonalResult(raw, key, event);
    const r = group ? score?.run : JSON.parse(raw);
    if (!r || r.unranked || r.blind || score?.reason || !validResultTiming(r.time, r.splits, event.gates.length, group ? 0 : null) ||
        r.time > recordingRules(vehicle,Boolean(event.networkEdges),event.length).limit) return null;
    if (environment !== null && (trafficGroup(r.environment) !== trafficGroup(environment) || r.vehicle !== vehicle)) return null;
    if (!group && !validReplay(r, event.gates.length)) return null;
    const result = { ...r, ...(score && { medals: score.medals }) };
    if (includeReplayDetails) {
      result.corners = validCornerScores(r.corners, event.corners.length, r.time)
        ? r.corners : r.samples?.length ? referenceCornerScores(event, r, vehicle) : [];
      result.kind = '个人最佳影子';
    }
    return result;
  } catch { return null; }
}

/** @param {string | null} [environment] */
export function loadBest(event, vehicle = 'bike', environment = null, storage = bindGameplayProfile().storage, includeReplayDetails = true, budgetClass = selectedBudgetClass()) {
  if (environment !== null) {
    if (!knownRaceEnvironmentKey(environment)) return null;
    const key = checkpointRecordKey(event, vehicle, environment, undefined, budgetClass);
    return personalGroupConditions(key) ? readRecord(event, key, vehicle, environment, storage, includeReplayDetails) : null;
  }
  if (budgetClass !== 'open') return null;
  return readRecord(event, checkpointRecordKey(event, vehicle), vehicle, null, storage, includeReplayDetails) ??
    readRecord(event, recordKey(event, vehicle), vehicle, null, storage, includeReplayDetails) ??
    (vehicle === 'bike' && event.oldKey ? readRecord(event, event.oldKey, vehicle, null, storage, includeReplayDetails) : null);
}

/** Read historical result metadata without promoting archived times into the active leaderboard. */
export function personalResultHistory(event, vehicle, environment, storage = bindGameplayProfile().storage, budgetClass = selectedBudgetClass()) {
  if (!storage) return [];
  const current = personalConditions(event, vehicle, environment, undefined, budgetClass);
  const activeKey = checkpointRecordKey(event, vehicle, environment, undefined, budgetClass);
  const base = legacyCheckpointRecordKey(event, vehicle);
  const keys = storage.keys?.() ?? Array.from({ length: storage.length }, (_, index) => storage.key(index));
  const rows = [];
  for (const key of keys) {
    if (!key || key === activeKey) continue;
    const group = personalGroupConditions(key);
    if (!group || group.budgetClass !== budgetClass || group.mapId !== current?.mapId || group.routeKey !== current?.routeKey ||
        (group.environmentKey !== trafficGroup(environment) && group.environmentKey!==previousTrafficKey(environment)) || group.vehicle !== vehicle) continue;
    const result = readGroupedPersonalResult(storage.getItem(key), key, event);
    if (result) rows.push({
      ...result, reason: result.reason || (current && scoreDifference(group, current)) || '规则未核实',
    });
  }
  if (budgetClass !== 'open') return rows.sort((a, b) => a.run.time - b.run.time);
  // Old ungrouped saves are keyed by the exact environment. Preserve their
  // medal evidence when the preview uses a different per-attempt nonce.
  const legacyKeys=[];
  for(const key of keys) {
    if(!key?.startsWith(base+environmentRecordMarker)) continue;
    const candidate=checkpointRecordEnvironment(key);
    const identity=readRaceEnvironmentKey(candidate);
    if(candidate && identity && dynamicSeed(identity.trafficSeed) &&
      (trafficGroup(candidate)===trafficGroup(environment) || raceEnvironmentKey(event,{...identity,
        trafficSeed:null,windMode:identity.wind?.mode,windSeed:identity.wind?.seed})===environment)) legacyKeys.push(key);
  }
  for (const key of new Set([...legacyKeys,legacyCheckpointRecordKey(event, vehicle, environment), base, recordKey(event, vehicle),
    ...(vehicle === 'bike' && event.oldKey ? [event.oldKey] : [])])) {
    try {
      const run = JSON.parse(storage.getItem(key));
      if (run && !run.unranked && !run.blind && (!run.vehicle || run.vehicle === vehicle) &&
          validResultTiming(run.time, run.splits, undefined, null) && run.time <= recordingRules(vehicle,Boolean(event.networkEdges),event.length).limit) {
        rows.push({ run, conditions: null, medals: [], reason: '规则未核实' });
      }
    } catch {}
  }
  return rows.sort((a, b) => a.run.time - b.run.time);
}

export function splitLabel(delta) {
  return Math.abs(delta) < 23 ? '与影子持平' : (delta < 0 ? '领先 ' : '落后 ') + (Math.abs(delta) / 1000).toFixed(2) + ' 秒';
}

const motorBenchmarks = new WeakMap();

export function vehicleBenchmark(event, vehicle) {
  if (vehicle === 'bike') return { run: event.benchmark, medals: event.medalTimes };
  let cache = motorBenchmarks.get(event);
  if (!cache) { cache = new Map(); motorBenchmarks.set(event, cache); }
  if (!cache.has(vehicle)) {
    const run = makeBenchmark(event, vehicle);
    run.corners = referenceCornerScores(event, run, vehicle);
    const medals = Object.fromEntries(recordRules.medalOrder.map((name, i) =>
      [name, Math.round(run.time * recordRules.poweredMedalScales[i] / 10) * 10]));
    cache.set(vehicle, { run, medals });
  }
  return cache.get(vehicle);
}

export function hasVehicleBenchmark(event, vehicle = 'bike') {
  return vehicle === 'bike' ? Boolean(event && Object.getOwnPropertyDescriptor(event, 'benchmark')?.value) : Boolean(motorBenchmarks.get(event)?.has(vehicle));
}

// Keep fixed-course properties compatible with existing replay, map and medal consumers.
export function deferCourseBenchmarks(event) {
  for (const name of ['corners', 'benchmark', 'medalTimes']) {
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
  return awardTier(ms, courseMedalThresholds(event, vehicle));
}

export function courseMedalThresholds(event, vehicle = 'bike') {
  const { medals } = vehicleBenchmark(event, vehicle);
  return { author: authorMedalTime(event, vehicle), gold: medals.gold, silver: medals.silver, bronze: medals.bronze };
}

export function medalName(event, ms, vehicle = 'bike') {
  return MEDAL_LABELS[medalTier(event, ms, vehicle)] ?? '';
}

export function trialMedal(trial) {
  return MEDAL_LABELS[trial.lastRun?.medals?.[0]?.tier] ?? '';
}

function currentCourseRuns(event, vehicle, storage, sessionRecords, includeDetails, budgetClass) {
  const current = personalConditions(event, vehicle, raceEnvironmentKey(event), RIDE_RULES_REVISION);
  const runs = new Map();
  const consider = (key, run, group) => {
    if (!run || !group || (budgetClass && group.budgetClass !== budgetClass) ||
        group.mapId !== current?.mapId || group.routeKey !== current?.routeKey ||
        group.vehicle !== vehicle || group.rulesRevision !== RIDE_RULES_REVISION) return;
    runs.set(key, run);
  };
  if (storage) {
    const keys = storage.keys?.() ?? Array.from({ length: storage.length }, (_, index) => storage.key(index));
    for (const key of keys) {
      if (!key) continue;
      const group = personalGroupConditions(key);
      if (!group || (budgetClass && group.budgetClass !== budgetClass) ||
          group.mapId !== current?.mapId || group.routeKey !== current?.routeKey ||
          group.vehicle !== vehicle || group.rulesRevision !== RIDE_RULES_REVISION) continue;
      const loaded = loadBest(event, vehicle, group.environmentKey, storage, includeDetails, group.budgetClass);
      if (loaded) consider(key, loaded, group);
    }
  }
  if (sessionRecords) {
    for (const [key, run] of sessionRecords) consider(key, run, personalGroupConditions(key));
  }
  return [...runs.values()];
}

function collectCourseAchievement(event, includeDetails, budgetClass) {
  let bestTier = '';
  let bestBike = null;
  let primaryRun = null;
  let primaryMedal = null;
  let currentTime = null;
  const history = [];
  const race = recordContext();
  const storage = bindGameplayProfile().storage;
  const environment = raceEnvironmentKey(event);
  const displayEnvironment = includeDetails && race?.event.campus === event.campus && race.event.id === event.id &&
    courseVariantSuffix(race.event.variant) === courseVariantSuffix(event.variant) ? race.recordEnvironment ?? environment : environment;
  for (const veh of ['bike', 'ebike', 'chair', 'trail']) {
    const allCurrent = currentCourseRuns(event, veh, storage, race?.sessionRecords, includeDetails, budgetClass);
    // Paint unlocks survive changing classes. The medal board always shows one class.
    const related = personalResultHistory(event, veh, displayEnvironment, storage, budgetClass ?? 'open');
    const allCurrentAwards = allCurrent.flatMap(run => (run.medals ?? []).map(award => ({ run, award })));
    const bestCurrentAward = allCurrentAwards.sort((a, b) =>
      MEDAL_RANKS[b.award.tier] - MEDAL_RANKS[a.award.tier] || a.award.time - b.award.time)[0];
    const verifiedMedal = bestCurrentAward?.award ?? null;
    const verifiedTier = verifiedMedal?.tier ?? '';
    const earnedHistory = displayEnvironment === environment ? related : personalResultHistory(event, veh, environment, storage, budgetClass ?? 'open');
    const recordedAwards = earnedHistory.flatMap(item => item.medals.map(award => ({ run: item.run, award })));
    let thresholds = null;
    const getThresholds = () => (thresholds ??= courseMedalThresholds(event, veh));
    const legacyAwards = earnedHistory.flatMap(item => {
      if (item.conditions || !item.run || item.run.unranked || item.medals.length) return [];
      const award = earnedMedal('legacy', item.run.time, getThresholds());
      return award ? [{ run: item.run, award }] : [];
    });
    const bestRecorded = recordedAwards.sort((a, b) =>
      MEDAL_RANKS[b.award.tier] - MEDAL_RANKS[a.award.tier] || a.award.time - b.award.time)[0];
    const bestLegacy = legacyAwards.sort((a, b) =>
      MEDAL_RANKS[b.award.tier] - MEDAL_RANKS[a.award.tier] || a.award.time - b.award.time)[0];
    const historicalMedal = bestLegacy && (!bestRecorded || MEDAL_RANKS[bestLegacy.award.tier] > MEDAL_RANKS[bestRecorded.award.tier])
      ? bestLegacy : bestRecorded;
    const historical = historicalMedal?.run ?? related[0]?.run;
    const historicalTier = historicalMedal?.award.tier ?? '';
    const keepHistorical = MEDAL_RANKS[historicalTier] > MEDAL_RANKS[verifiedTier];
    const tier = keepHistorical ? historicalTier : verifiedTier;
    if (!includeDetails) {
      if (MEDAL_RANKS[tier] > MEDAL_RANKS[bestTier]) bestTier = tier;
      continue;
    }
    const key = checkpointRecordKey(event, veh, environment, undefined, budgetClass);
    const bestCurrent = allCurrent.reduce((best, run) => !best || run.time < best.time ? run : best, null) ??
      race?.sessionRecords?.get(key) ?? loadBest(event, veh, environment, storage, true, budgetClass);
    const displayed = displayEnvironment === environment ? bestCurrent : loadBest(event, veh, displayEnvironment, storage, true, budgetClass) ?? bestCurrent;
    history.push(...related.map(item => ({ ...item, vehicle: veh })));
    if (displayed && (currentTime === null || displayed.time < currentTime)) currentTime = displayed.time;
    const run = keepHistorical ? historical : bestCurrentAward?.run ?? bestCurrent ?? historical;
    if (!run) continue;
    if (veh === 'bike') bestBike = run;
    const receipt = keepHistorical ? historicalMedal?.award : verifiedMedal;
    const previousThresholds = receipt && JSON.stringify(receipt.thresholds) !== JSON.stringify(getThresholds());
    if (MEDAL_RANKS[tier] > MEDAL_RANKS[bestTier] || (!primaryRun && !bestTier)) {
      bestTier = tier;
      primaryRun = run;
      primaryMedal = receipt ? { ...receipt, historical: keepHistorical || previousThresholds } : null;
    } else if (MEDAL_RANKS[tier] === MEDAL_RANKS[bestTier] && tier && primaryRun && run.time < primaryRun.time) {
      primaryRun = run;
      primaryMedal = receipt ? { ...receipt, historical: keepHistorical || previousThresholds } : null;
    }
  }
  if (!includeDetails) return { tier: bestTier };
  const displayRun = bestBike ?? primaryRun;
  return {
    tier: bestTier,
    label: MEDAL_LABELS[bestTier] ?? '',
    time: displayRun?.time ?? null,
    currentTime,
    medal: primaryMedal,
    history: history.sort((a, b) => a.run.time - b.run.time),
    authorMs: authorMedalTime(event, 'bike'),
    goldMs: event.medalTimes.gold,
  };
}

export function bestCourseAchievement(event, budgetClass = selectedBudgetClass()) {
  return collectCourseAchievement(event, true, budgetClass);
}

export function courseMedalSummary(coursesMap = courseIndex(), budgetClass = selectedBudgetClass()) {
  const rows = Object.fromEntries(Object.keys(coursesMap ?? {}).map(id => [id, []]));
  let total = 0, cleared = 0, bronzePlus = 0, silverPlus = 0, goldPlus = 0, authorCount = 0;
  for (const campus of Object.keys(rows)) {
    for (const event of coursesMap?.[campus] ?? []) {
      total++;
      const res = bestCourseAchievement(event, budgetClass);
      if (res.time !== null) cleared++;
      const rank = MEDAL_RANKS[res.tier];
      if (rank >= 1) bronzePlus++;
      if (rank >= 2) silverPlus++;
      if (rank >= 3) goldPlus++;
      if (rank >= 4) authorCount++;
      rows[campus].push({ event, ...res });
    }
  }
  return { total, cleared, bronzePlus, silverPlus, goldPlus, authorCount, rows };
}

/**
 * Count eligible medals without opening replay details or comparing saved awards against today's thresholds.
 * @param {ReturnType<typeof courseIndex>} [coursesMap]
 * @returns {{ goldPlus: number, authorCount: number }}
 */
export function coursePaintStats(coursesMap = courseIndex()) {
  let goldPlus = 0, authorCount = 0;
  for (const courses of Object.values(coursesMap ?? {})) {
    for (const event of courses ?? []) {
      const { tier } = collectCourseAchievement(event, false, null);
      if (MEDAL_RANKS[tier] >= MEDAL_RANKS.gold) goldPlus++;
      if (tier === 'author') authorCount++;
    }
  }
  return { goldPlus, authorCount };
}

/** @param {string} paintId @param {{ goldPlus: number, authorCount: number } | null} [summary] */
export function isPaintUnlocked(paintId, summary = null) {
  const paint = bicyclePaints?.[paintId];
  if (!paint?.unlock) return true;
  const stats = summary ?? coursePaintStats();
  if (paintId === 'amethyst') return stats.goldPlus >= 6 || stats.authorCount >= 1;
  if (paintId === 'obsidian') return stats.authorCount >= 1;
  return true;
}

const courseGuideIndexes = new WeakMap();

export function guideProgressAt(event, position, heading, previousDistance, nextGate, worldQuery = null) {
  const radius = event.cityAccess ? 15 : 8.5;
  let guide = courseGuideIndexes.get(event);
  if (!guide) {
    const finish = event.gates.at(-1);
    const rows = event.markers.at(-1).distance < finish.distance
      ? [...event.markers, finish] : event.markers;
    guide = indexStreets([{ rows, width: radius }]);
    courseGuideIndexes.set(event, guide);
  }

  const [x, y, z] = position, hx = Math.cos(heading), hz = Math.sin(heading);
  const rise = event.flyover ? y - (worldQuery ?? createWorldQuery(event.campus, event.mapRevision)).rideElevation(x, z) - ROAD_Y : 0;
  const from = event.gates[nextGate - 1]?.distance ?? 0;
  const to = event.gates[nextGate].distance;
  let best = Infinity, progress = null;
  for (const segment of guide.get(streetCell(x, z)) ?? []) {
    const { dx, dz, ratio, path, row } = segment;
    const a = path.rows[row - 1], b = path.rows[row];
    if (b.distance < from || a.distance > to) continue;
    const span = b.distance - a.distance;
    const first = Math.max(0, (from - a.distance) / span);
    const last = Math.min(1, (to - a.distance) / span);
    const ox = x - segment.x, oz = z - segment.z;
    const t = clamp((ox * dx + oz * dz) * ratio, first, last);
    const gap = (ox - dx * t) ** 2 + (oz - dz * t) ** 2;
    if (gap > radius ** 2) continue;
    if (event.flyover && Math.abs(rise - mix(a.rise, b.rise, t)) > 1.25) continue;
    const distance = mix(a.distance, b.distance, t);
    const alignment = (hx * dx + hz * dz) * Math.sqrt(ratio);
    const score = gap + 17 * (1 - alignment) + Math.min(28, ((distance - previousDistance) / 12) ** 2);
    if (score < best) {
      best = score;
      progress = distance;
    }
  }
  return progress;
}

export function crossesRaceLine(gate, previous, position, event, query) {
  const margin = gate.rise > .4 ? .6 : 1.6;
  const dx = position[0] - gate.p[0], dz = position[2] - gate.p[2];
  if (dx * dx + dz * dz > (gate.half + margin + .35) ** 2) return null;
  // A gate can already carry terrain height. Live poses always use the world road surface.
  const baseY = gate.rise > .4 ? query.rideElevation(gate.p[0], gate.p[2]) + ROAD_Y : gate.p[1];
  const crossed = crossesGate(gate, previous, position, margin, baseY);
  if (crossed === null) return null;
  const [x, y, z] = lerpPoint(previous, position, crossed);
  if (gate.rise > .4 && query.flyoverAt(x, z) === null) return null;
  const gateY = query.courseGround(event, [x, ROAD_Y, z], gate.rise)[1];
  return Math.abs(y - gateY) <= recordRules.checkpointHeightTolerance ? crossed : null;
}

function sampleTravelAtTime(samples, time) {
  let lo = 0, hi = samples.length - 1;
  if (time <= samples[0][0]) return { idx: 0, travel: samples[0][6] };
  if (time >= samples[hi][0]) return { idx: hi, travel: samples[hi][6] };
  while (hi - lo > 1) {
    const mid = (lo + hi) >> 1;
    if (samples[mid][0] <= time) lo = mid;
    else hi = mid;
  }
  const a = samples[lo], b = samples[hi];
  const f = clamp((time - a[0]) / Math.max(1e-5, b[0] - a[0]), 0, 1);
  return { idx: lo, travel: mix(a[6], b[6], f) };
}

function sampleTimeAtTravel(samples, targetTravel, loIdx, hiIdx) {
  let lo = loIdx, hi = hiIdx;
  if (targetTravel <= samples[lo][6]) return samples[lo][0];
  if (targetTravel >= samples[hi][6]) return samples[hi][0];
  while (hi - lo > 1) {
    const mid = (lo + hi) >> 1;
    if (samples[mid][6] <= targetTravel) lo = mid;
    else hi = mid;
  }
  const a = samples[lo], b = samples[hi];
  const f = clamp((targetTravel - a[6]) / Math.max(1e-5, b[6] - a[6]), 0, 1);
  return mix(a[0], b[0], f);
}

export function liveDeltaMs(raceObj) {
  if (!raceObj || raceObj.phase !== 'race') return null;
  const gates = raceObj.event?.gates;
  const refSplits = raceObj.reference?.splits;
  const next = raceObj.nextGate;
  if (!gates || !refSplits || next <= 0 || next >= gates.length) return null;
  const prevGate = gates[next - 1], nextGate = gates[next];
  const refPrev = refSplits[prevGate.index], refNext = refSplits[nextGate.index];
  if (!Number.isFinite(refPrev) || !Number.isFinite(refNext) || refNext <= refPrev) return null;
  const span = Math.max(1, nextGate.distance - prevGate.distance);
  const frac = clamp((raceObj.progressEstimate - prevGate.distance) / span, 0, 1);
  let refTime = mix(refPrev, refNext, frac);
  const samples = raceObj.reference?.samples;
  if (Array.isArray(samples) && samples.length >= 2) {
    const start = sampleTravelAtTime(samples, refPrev);
    const end = sampleTravelAtTime(samples, refNext);
    const hiIdx = Math.min(samples.length - 1, end.idx + 1);
    if (end.travel > start.travel + 0.5 && hiIdx > start.idx) {
      const targetTravel = mix(start.travel, end.travel, frac);
      refTime = clamp(sampleTimeAtTravel(samples, targetTravel, start.idx, hiIdx), refPrev, refNext);
    }
  }
  const practiceOffset = (raceObj.practice?.fromGate > 0) ? (refSplits[raceObj.practice.fromGate] ?? 0) : 0;
  return raceObj.elapsed - (refTime - practiceOffset);
}
