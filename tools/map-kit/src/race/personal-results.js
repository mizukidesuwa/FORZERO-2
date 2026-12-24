// @ts-check
import { mapDefinition } from '../data/maps.js';
import { recordRules } from '../data/race.js';
import { hasExactParts, isBudgetClass } from '../data/solo-budget.js';
import { RIDE_RULES_REVISION, isKnownRideRulesRevision } from '../data/ride-controls.js';
import tuning from '../ride/tuning-rules.js';
import { recordingRules, validReplay } from '../replay/replay-core.js';
import { resolveRouteRef, routeRefForCourse } from '../world/route-resolver.js';
import { makeNetworkCourse, makeSeedCourse, networkForCampus } from '../world/seed-courses.js';
import { verifiedHistoricalTraffic,rideEnvironmentFromKey } from './environment-key.js';
import { readPersonalGroupKey, scoreGroupKey } from './score-group.js';
import { canonicalRouteKey } from './route-key.js';

/** @typedef {import('./score-group.js').CompetitionConditions} CompetitionConditions */
/** @typedef {import('./route-code.js').RouteRef} RouteRef */
/** @typedef {'author'|'gold'|'silver'|'bronze'} AwardTier */
/** @typedef {Record<AwardTier, number>} AwardThresholds */
/** @typedef {{ attemptId: string, time: number, tier: AwardTier, thresholds: AwardThresholds, revision: string }} RaceMedal */
/** @typedef {CompetitionConditions & { schemaVersion: 1, routeRef: RouteRef, attemptId: string, parts: Record<string, string>, personalEligible: true, raceMetres?: number, medalEnvironmentKey: string }} ScoreEvidence */
/** @typedef {{ time: number, splits: number[], samples: number[][], vehicle: string, environment: string, score: ScoreEvidence, medals: RaceMedal[], [key: string]: any }} ScoredRun */
/** @typedef {{ run: ScoredRun, conditions: CompetitionConditions, reason: string, medals: RaceMedal[] }} ReadScore */

export const groupMarker = ':group:';

/** @param {string} key */
export function personalGroupConditions(key) {
  const marker = key.lastIndexOf(groupMarker);
  if (!key.startsWith('checkpoints:') || marker < 0) return null;
  try {
    const encoded = key.slice(marker + groupMarker.length);
    const group = decodeURIComponent(encoded);
    return encodeURIComponent(group) === encoded ? readPersonalGroupKey(group) : null;
  } catch { return null; }
}

/**
 * @param {Parameters<typeof routeRefForCourse>[0]} event
 * @param {string} vehicle @param {string} environmentKey @param {string} [rulesRevision]
 * @param {import('../data/solo-budget.js').BudgetClass} [budgetClass]
 */
export function personalConditions(event, vehicle, environmentKey, rulesRevision = RIDE_RULES_REVISION, budgetClass = 'open') {
  const ref = routeRefForCourse(event);
  return ref?.route.mapRevision && ref.route.layout && ref.key ? {
    mapId: ref.route.campus, mapRevision: ref.route.mapRevision, routeKey: ref.key, layout: ref.route.layout,
    vehicle, environmentKey, rulesRevision, budgetClass,
  } : null;
}

/** @param {string} base @param {CompetitionConditions} conditions */
export function personalGroupStorageKey(base, conditions) {
  return base + groupMarker + encodeURIComponent(scoreGroupKey('personal', conditions));
}

/** @param {number} time @param {unknown} splits @param {number} [gateCount] @param {number | null} [endTolerance] */
export function validResultTiming(time, splits, gateCount, endTolerance = 0) {
  return Number.isFinite(time) && time > recordRules.minTime && Number.isSafeInteger(Math.ceil(time)) &&
    Array.isArray(splits) && splits.length >= 2 && (gateCount === undefined || splits.length === gateCount) &&
    (endTolerance === null || Math.abs(splits.at(-1) - time) <= endTolerance) &&
    splits.every((split, index) => Number.isFinite(split) && split >= 0 && split <= time + (endTolerance ?? 0) &&
      (index === 0 || split > splits[index - 1]));
}

/** @param {number} time @param {AwardThresholds} thresholds @returns {AwardTier | ''} */
export function awardTier(time, thresholds) {
  if (time <= thresholds.author) return 'author';
  if (time <= thresholds.gold) return 'gold';
  if (time <= thresholds.silver) return 'silver';
  return time <= thresholds.bronze ? 'bronze' : '';
}

/** @param {AwardThresholds} thresholds */
function thresholdRevision({ author, gold, silver, bronze }) {
  return 'medals-v1:' + [author, gold, silver, bronze].join(':');
}

/** @param {AwardThresholds} value */
function validThresholds(value) {
  return value && [value.author, value.gold, value.silver, value.bronze].every(threshold => Number.isFinite(threshold) && threshold > 0) &&
    value.author <= value.gold && value.gold <= value.silver && value.silver <= value.bronze;
}

/** @param {string} attemptId @param {number} time @param {AwardThresholds} thresholds @returns {RaceMedal | null} */
export function earnedMedal(attemptId, time, thresholds) {
  if (!validThresholds(thresholds)) return null;
  const tier = awardTier(time, thresholds);
  return tier ? { attemptId, time, tier, thresholds: { ...thresholds }, revision: thresholdRevision(thresholds) } : null;
}

/** @param {readonly RaceMedal[]} [existing] @param {readonly RaceMedal[]} [incoming] */
export function mergeRaceMedals(existing = [], incoming = []) {
  /** @type {Map<string, RaceMedal>} */
  const awards = new Map();
  for (const receipt of [...existing, ...incoming]) {
    if (!receipt?.attemptId || !Number.isFinite(receipt.time) || receipt.time <= recordRules.minTime) continue;
    const award = earnedMedal(receipt.attemptId, receipt.time, receipt.thresholds);
    if (!award || award.tier !== receipt.tier || award.revision !== receipt.revision) continue;
    const prior = awards.get(award.revision);
    if (!prior || prior.attemptId !== award.attemptId && award.time < prior.time) awards.set(award.revision, award);
  }
  return [...awards.values()];
}

/** @param {CompetitionConditions} old @param {CompetitionConditions} current */
export function scoreDifference(old, current) {
  if (old.mapRevision !== current.mapRevision) return '地图修订已变更';
  if (old.layout !== current.layout) return '赛道布局已变更';
  if (old.rulesRevision !== current.rulesRevision) return '玩法规则已变更';
  return '';
}

/**
 * Read proof from a stored array of finish times without requiring a track.
 * Group identity is derived again from the launch, then checked against key and installed route.
 * @param {string | null} raw @param {string} key
 * @param {any} [currentEvent] @returns {ReadScore | null}
 */
export function readGroupedPersonalResult(raw, key, currentEvent) {
  const conditions = personalGroupConditions(key);
  if (!conditions || !raw || raw.length > recordRules.maxBytes) return null;
  try {
    const run = /** @type {ScoredRun} */ (JSON.parse(raw));
    const score = run?.score;
    const workshop = score?.routeRef?.source==='network';
    const limit = recordingRules(conditions.vehicle,workshop,score?.raceMetres).limit;
    if (!score || score.schemaVersion !== 1 || score.personalEligible !== true || !score.attemptId ||
        run.unranked || run.blind || run.vehicle !== conditions.vehicle || run.environment !== score.environmentKey ||
        !Object.hasOwn(tuning.prices, conditions.vehicle) || !(run.time <= limit) ||
        score.budgetClass !== undefined && !isBudgetClass(score.budgetClass) ||
        scoreGroupKey('personal', score) !== scoreGroupKey('personal', conditions) ||
        !validResultTiming(run.time, run.splits) || !Array.isArray(run.samples) ||
        run.samples.length && !validReplay(run, run.splits.length)) return null;

    let reason = '';
    if (!isKnownRideRulesRevision(conditions.rulesRevision)) reason = '规则未核实';
    else if (!hasExactParts(conditions.vehicle, score.parts)) reason = '预算未核实';
    else if (tuning.violation(conditions.vehicle, score.parts, conditions.budgetClass)) return null;

    const ref = score.routeRef;
    if (!ref || ref.campus !== conditions.mapId || ref.mapRevision !== conditions.mapRevision || ref.layout !== conditions.layout) return null;
    const allowedMedals = !reason && score.medalEnvironmentKey === score.environmentKey && Array.isArray(run.medals)
      ? mergeRaceMedals(run.medals.filter(receipt => receipt?.time >= run.time &&
          receipt.time <= limit &&
          awardTier(receipt.time, receipt.thresholds) === receipt.tier))
      : [];
    if (!mapDefinition(conditions.mapId, conditions.mapRevision)) reason ||= '地图修订未安装';
    else {
      if (canonicalRouteKey(ref) !== conditions.routeKey) return null;
      const resolved = resolveRouteRef(ref, { makeNetworkCourse, makeSeedCourse, networkFor: networkForCampus });
      let event = resolved?.key === conditions.routeKey ? resolved.event : null;
      if (!event && currentEvent) {
        const current = personalConditions(currentEvent, conditions.vehicle, conditions.environmentKey, conditions.rulesRevision, conditions.budgetClass);
        if (current && scoreGroupKey('personal', current) === scoreGroupKey('personal', conditions)) event = currentEvent;
      }
      if (!event) reason ||= '赛道布局未核实';
      else {
        if (workshop && run.time > recordingRules(conditions.vehicle,true,event.length).limit) return null;
        if (!validResultTiming(run.time,run.splits,event.gates.length)) return null;
        if (verifiedHistoricalTraffic(event,conditions.environmentKey)) reason||='旧版车流';
        else if (!rideEnvironmentFromKey(event,score.environmentKey)) return null;
      }
      return { run, conditions, reason, medals: allowedMedals };
    }
    return { run, conditions, reason, medals: allowedMedals };
  } catch { return null; }
}

/** @param {string} key @param {string | null} current @param {string} incoming @param {any} [currentEvent] */
export function mergeGroupedPersonalResults(key, current, incoming, currentEvent = null) {
  const candidate = readGroupedPersonalResult(incoming, key, currentEvent);
  if (!candidate) return current;
  const existing = readGroupedPersonalResult(current, key, currentEvent);
  if (!existing) return incoming;
  if (candidate.reason || existing.run.score.attemptId === candidate.run.score.attemptId &&
      (existing.run.time !== candidate.run.time || JSON.stringify(existing.run.splits) !== JSON.stringify(candidate.run.splits))) return current;
  if (existing.reason) return incoming;
  const best = candidate.run.time < existing.run.time ? candidate.run : existing.run;
  const medals = mergeRaceMedals(existing.medals, candidate.medals);
  return JSON.stringify({ ...best, medals });
}

/**
 * Downsample replay samples cleanly while preserving start and finish points.
 * @param {readonly number[][]} samples
 * @param {number} maxSamples
 * @returns {number[][]}
 */
export function compactReplaySamples(samples, maxSamples) {
  if (!Array.isArray(samples) || samples.length === 0 || maxSamples <= 0) return [];
  if (samples.length <= maxSamples) return samples.map(sample => [...sample]);
  if (maxSamples === 1) return [[...samples[0]]];
  if (maxSamples === 2) return [[...samples[0]], [...samples[samples.length - 1]]];
  const result = [];
  const lastIndex = samples.length - 1;
  for (let i = 0; i < maxSamples; i++) {
    const index = i === maxSamples - 1 ? lastIndex : Math.round(i * lastIndex / (maxSamples - 1));
    const point = samples[index];
    if (!result.length || point[0] > result[result.length - 1][0]) {
      result.push([...point]);
    }
  }
  const end = samples[lastIndex];
  if (result.length < 2 || result[result.length - 1][0] !== end[0]) {
    if (result[result.length - 1]?.[0] >= end[0]) result[result.length - 1] = [...end];
    else result.push([...end]);
  }
  return result;
}

/**
 * Read current storage at commit time, merge competing runs/medals, and persist atomically with quota-safe trace fallback.
 * @param {{
 *   storage: import('../core/browser-storage.js').PlayerStorage | null | undefined,
 *   key: string,
 *   incomingRun: ScoredRun,
 *   inMemoryBest?: ScoredRun | null,
 *   currentEvent?: any,
 * }} params
 * @returns {{
 *   saved: boolean,
 *   persisted: boolean,
 *   isNewRecord: boolean,
 *   quotaCompacted: boolean,
 *   bestRun: ScoredRun | null,
 *   unsavedBestRun?: ScoredRun,
 *   error?: 'quota' | 'write-failed',
 * }}
 */
export function commitGroupedPersonalResult({ storage, key, incomingRun, inMemoryBest = null, currentEvent = null }) {
  let diskRaw = null;
  if (storage) {
    try { diskRaw = storage.getItem(key); } catch { diskRaw = null; }
  }
  const diskScore = diskRaw ? readGroupedPersonalResult(diskRaw, key, currentEvent) : null;
  let memoryScore = null;
  if (!diskScore && !storage && inMemoryBest) {
    memoryScore = readGroupedPersonalResult(JSON.stringify(inMemoryBest), key, currentEvent);
  }
  const existing = diskScore ?? memoryScore;
  const previousBest = existing && !existing.reason ? existing.run : null;
  const incomingScore = readGroupedPersonalResult(JSON.stringify(incomingRun), key, currentEvent);
  const incomingMedals = incomingScore?.medals ?? incomingRun.medals ?? [];
  const existingMedals = existing?.medals ?? [];
  const mergedMedals = mergeRaceMedals(existingMedals, incomingMedals);
  const sameAttemptConflict = Boolean(
    existing && existing.run?.score?.attemptId === incomingRun.score.attemptId &&
    (existing.run.time !== incomingRun.time || JSON.stringify(existing.run.splits) !== JSON.stringify(incomingRun.splits)),
  );
  if (sameAttemptConflict && previousBest) {
    const retained = { ...previousBest, medals: existingMedals, kind: '个人最佳影子' };
    return { saved: true, persisted: Boolean(diskScore), isNewRecord: false, quotaCompacted: false, bestRun: retained };
  }
  const isNewRecord = !previousBest || incomingRun.time < previousBest.time;
  const winner = isNewRecord ? incomingRun : previousBest;
  const medalsChanged = JSON.stringify(mergedMedals) !== JSON.stringify(existingMedals);
  const committed = { ...winner, medals: mergedMedals, kind: '个人最佳影子' };

  if (!isNewRecord && !medalsChanged) {
    return {
      saved: true,
      persisted: Boolean(diskScore),
      isNewRecord: false,
      quotaCompacted: false,
      bestRun: committed,
    };
  }
  if (!storage) {
    return {
      saved: true,
      persisted: false,
      isNewRecord,
      quotaCompacted: false,
      bestRun: committed,
    };
  }

  /** @param {ScoredRun} payload */
  const writeAttempt = payload => {
    storage.setItem(key, JSON.stringify(payload));
  };
  try {
    writeAttempt(committed);
    return {
      saved: true,
      persisted: true,
      isNewRecord,
      quotaCompacted: false,
      bestRun: committed,
    };
  } catch {
    if (Array.isArray(committed.samples) && committed.samples.length) {
      const limits = [...new Set([
        Math.min(128, Math.floor(committed.samples.length / 4)),
        32,
        8,
        2,
        0,
      ].filter(limit => limit >= 0 && limit < committed.samples.length))];
      for (const limit of limits) {
        const compacted = { ...committed, samples: compactReplaySamples(committed.samples, limit) };
        try {
          writeAttempt(compacted);
          return {
            saved: true,
            persisted: true,
            isNewRecord,
            quotaCompacted: true,
            bestRun: compacted,
          };
        } catch {}
      }
    }
    return {
      saved: false,
      persisted: false,
      isNewRecord: false,
      quotaCompacted: false,
      bestRun: previousBest ? { ...previousBest, kind: '个人最佳影子' } : null,
      unsavedBestRun: committed,
      error: 'quota',
    };
  }
}
