import { storageId } from '../core/browser-storage.js';
import { clamp, mix } from '../core/math.js';
import { getActiveCampus } from '../core/state.js';
import { campusIndex, courseIndex, replaySeedCourse, scheduleSave } from '../core/ride-services.js';
import { mapDefinition } from '../data/maps.js';
import { recordRules } from '../data/race.js';
import { validSoloBuild } from '../data/solo-budget.js';
import { RIDE_RULES_REVISION, isLegacyRideRulesRevision } from '../data/ride-controls.js';
import { getCourseVariant } from '../race/course-variants.js';
import { parseRouteCode } from '../race/route-code.js';
import { courseLayoutFingerprint as ghostCourseKey } from '../race/route-layout.js';
export { courseLayoutFingerprint as ghostCourseKey } from '../race/route-layout.js';
import { courseVariantRules } from '../data/race.js';
import { readSeedCode } from '../race/seed-code.js';
import { knownRaceEnvironmentKey, legacyRaceEnvironmentKey } from '../race/environment-key.js';
import {
  bicycleAppearance, bicycleStyle, frameChoices, knownPaint,
  riderName, tyreChoices, vehicleChoices,
} from '../ride/vehicles.js';
import { normalizeSkinSpec, skinForProfile, skinSpecHash } from '../ride/rider-skin.js';
import { onCampusGround } from '../world/query.js';
import { getCampusProvider } from '../world/registry.js';
import { resolveRouteRef, routeRefForCourse } from '../world/route-resolver.js';
import { makeNetworkCourse, networkForCampus } from '../world/seed-courses.js';
import { poseJump } from './pose-jump.js';
import {
  MAX_REPLAY_SAMPLES, crossesGate, packPose, recordingRules,
  referenceCornerScores, validCornerScores, validGhostRun, validReplay, validReplayTiming,
} from './replay-core.js';

export {
  MAX_REPLAY_SAMPLES, crossesGate, packPose, recordingRules,
  referenceCornerScores, validCornerScores, validGhostRun, validReplay, validReplayTiming,
};

export const GHOST_FORMAT = 'litchi-ghost';
export const GHOST_VERSION = 1;
export const MAX_GHOST_BYTES = recordRules.maxBytes;

export function replayAt(record, time, campus = getActiveCampus()) {
  if (!record || time < 0 || time > record.time + 1400) return null;
  const points = record.samples, t = clamp(time, 0, record.time);
  let lo = 0, hi = points.length - 1;
  while (hi - lo > 1) {
    const mid = (lo + hi) >> 1;
    if (points[mid][0] <= t) lo = mid;
    else hi = mid;
  }
  const a = points[lo], b = points[hi];
  const f = clamp((t - a[0]) / Math.max(.00001, b[0] - a[0]), 0, 1);
  const q = poseJump(a,b) ? (f < 1 ? 0 : 1) : f;
  const angle = Math.atan2(Math.sin(b[4] - a[4]), Math.cos(b[4] - a[4]));
  return {
    position: onCampusGround([mix(a[1], b[1], q), mix(a[2], b[2], q), mix(a[3], b[3], q)], campus),
    heading: a[4] + angle * q, speed: mix(a[5], b[5], q), travel: mix(a[6], b[6], q), steering: mix(a[7], b[7], q),
  };
}

export function makeGhostFile(event, run, profile) {
  if (run?.unranked) throw new GhostFileError('这场成绩仅用于娱乐或独立结算，无法导出官方影子。');
  const appearance = run.appearance ?? (run.vehicle === 'bike' && profile.look ? bicycleAppearance(profile, run.bike) : null);
  const skin = appearance?.skin ?? (profile?.skinId || profile?.skinSpec ? skinForProfile(profile) : null);
  const environment = knownRaceEnvironmentKey(run.environment) ?? legacyRaceEnvironmentKey(event, { trafficSeed: run.trafficSeed });
  const routeCode = event.networkEdges?.length && routeRefForCourse(event, event.variant)?.code;
  if (event.networkEdges?.length && !routeCode) throw new GhostFileError('找不到影子文件指定的赛道或种子。');
  const revision = run.replayRecord?.segments[0]?.mapRevision ?? run.score?.mapRevision;
  const rulesRevision = run.replayRecord?.rulesRevision ?? run.score?.rulesRevision;
  const budgetClass = run.score?.budgetClass;
  if (budgetClass !== undefined && !validSoloBuild(run.vehicle, run.score.parts, budgetClass)) {
    throw new GhostFileError('预算未核实');
  }
  return {
    format: GHOST_FORMAT, version: GHOST_VERSION,
    course: {
      campus: event.campus, id: event.id, seed: event.seed ?? null, layout: ghostCourseKey(event), environment,
      ...(revision && { mapRevision: revision }),
      ...(rulesRevision && { rulesRevision }),
      ...(budgetClass && { budgetClass }),
      ...(event.variant && { variant: event.variant }),
      ...(routeCode && { routeCode }),
    },
    rider: {
      name: riderName(profile.name), vehicle: run.vehicle, paint: knownPaint(appearance?.paint ?? profile.paint),
      ...(budgetClass && { parts: { ...run.score.parts } }),
      ...(skin ? {
        skinId: skin.id,
        skinVersion: skin.schemaVersion,
        skinSpecHash: appearance?.skinSpecHash ?? skinSpecHash(skin),
        ...(skin.class === 'model' ? { skinSpec: skin } : {}),
      } : {}),
      ...(appearance ? { look: bicycleStyle(appearance.look), bike: { tyres: appearance.tyres, frame: appearance.frame } } : {}),
    },
    run: { time: run.time, splits: run.splits, samples: run.samples, corners: run.corners },
  };
}

export class GhostFileError extends Error {}

export function parseGhostEnvelope(text) {
  let file;
  try { file = JSON.parse(text); }
  catch { throw new GhostFileError('文件内容无法读取，请选择游戏导出的影子文件。'); }
  if (file?.format !== GHOST_FORMAT) throw new GhostFileError('请选择 FORZERO: BUDGET（或荔园环骑）导出的影子文件。');
  if (file.version !== GHOST_VERSION) throw new GhostFileError('这个影子文件需要兼容的游戏版本。');
  return file;
}

/** @param {string} text @param {Record<string,readonly {id:string}[]> | null} [coursesMap]
 * @param {Record<string,{bounds?: import('../data/maps.cjs').MapBounds}> | null} [campusesMap]
 */
export function readGhostFile(text, coursesMap = courseIndex(), campusesMap = campusIndex()) {
  const file = parseGhostEnvelope(text);

  const { course, rider, run } = file;
  if (typeof course?.campus !== 'string' ||
      typeof course.id !== 'string' || typeof course.layout !== 'string' || !/^[0-9a-f]{8}$/.test(course.layout)) {
    throw new GhostFileError('影子文件里的地图信息不完整。');
  }
  const { campus, id, seed, variant, routeCode, mapRevision } = course;
  const historical = typeof mapRevision === 'string' && mapRevision !== mapDefinition(campus)?.mapRevision
    ? mapDefinition(campus, mapRevision) : null;
  if (!historical && (!campusesMap || !Object.hasOwn(campusesMap, campus))) {
    throw new GhostFileError('影子文件里的地图信息不完整。');
  }
  if (variant !== undefined && (seed !== null || !variant ||
      !['forward', 'reverse'].includes(variant.direction) || !courseVariantRules.laps.includes(variant.laps))) {
    throw new GhostFileError('影子文件的方向或圈数无效。');
  }
  const revision = historical?.mapRevision;
  const courses = revision ? getCampusProvider(campus, revision)?.getCourses?.() : coursesMap?.[campus];
  const network = routeCode === undefined ? null : parseRouteCode(routeCode, revision);
  const knownCourse = routeCode !== undefined
    ? network?.source === 'network' && network.campus === campus && seed === null &&
      network.variant.direction === (variant?.direction ?? 'forward') && network.variant.laps === (variant?.laps ?? 1)
    : seed === null
    ? (courses ?? []).some(event => event.id === id)
    : typeof seed === 'string' && seed.length <= 15 && readSeedCode(seed, campus, revision) === seed && id === 'seed-' + seed;
  if (!knownCourse) throw new GhostFileError('找不到影子文件指定的赛道或种子。');
  if (typeof rider?.name !== 'string' || rider.name.length > 48 ||
      typeof rider.vehicle !== 'string' || !Object.hasOwn(vehicleChoices, rider.vehicle) || !vehicleChoices[rider.vehicle].race) {
    throw new GhostFileError('影子文件里的骑手或车型信息无效。');
  }
  if (course.budgetClass !== undefined && !validSoloBuild(rider.vehicle, rider.parts, course.budgetClass)) {
    throw new GhostFileError('预算未核实');
  }
  if (rider.skinSpec !== undefined && (!normalizeSkinSpec(rider.skinSpec) || rider.skinSpec.id !== rider.skinId || rider.skinSpec.class !== 'model')) {
    throw new GhostFileError('影子文件里的骑手皮肤模型无效。');
  }
  if (!validGhostRun(run,historical?.display.bounds ?? campusesMap?.[campus]?.bounds)) {
    throw new GhostFileError('影子文件里的骑行轨迹或计时数据无效。');
  }
  return file;
}

/** @param {unknown} revision */
export function friendGhostRulesIssue(revision) {
  if (revision === undefined || revision === RIDE_RULES_REVISION) return '';
  return isLegacyRideRulesRevision(revision) ? '玩法规则已变更' : '规则未核实';
}

export function resolveFriendGhostCourse(course, gateCount) {
  if (!course || !Number.isInteger(gateCount)) return null;
  const { campus, id, seed, layout, routeCode } = course;
  if (friendGhostRulesIssue(course.rulesRevision) ||
      (course.mapRevision !== undefined && course.mapRevision !== mapDefinition(campus)?.mapRevision)) return null;
  let event;
  if (routeCode !== undefined) {
    const route = parseRouteCode(routeCode);
    event = route?.source === 'network' && route.campus === campus &&
      resolveRouteRef(route, { networkFor: networkForCampus, makeNetworkCourse })?.event;
  } else {
    const base = seed === null ? courseIndex()?.[campus]?.find(item => item.id === id) :
      replaySeedCourse(campus, seed);
    event = base && course.variant ? getCourseVariant(base, course.variant) : base;
  }
  return event && event.id === id && event.campus === campus && ghostCourseKey(event) === layout && event.gates.length === gateCount ? event : null;
}

export function loadFriendGhost({ course, rider, run }, activeCampus = getActiveCampus()) {
  const event = course.campus === activeCampus ? resolveFriendGhostCourse(course, run.splits.length) : null;
  if (event?.networkEdges && run.time > recordingRules(rider.vehicle,true,event.length).limit) {
    throw new GhostFileError('工坊比赛已超时');
  }
  if (!event) {
    throw new GhostFileError('影子的赛道布局与当前版本不同。');
  }
  const name = riderName(rider.name), vehicle = rider.vehicle;
  const corners = validCornerScores(run.corners, event.corners.length, run.time)
    ? run.corners : referenceCornerScores(event, run, vehicle);
  return {
    event,
    opponent: {
      name, vehicle, paint: typeof rider.paint === 'string' ? knownPaint(rider.paint) : 'classic',
      ...(rider.skinId ? {
        skinId: rider.skinId,
        skinVersion: Number(rider.skinVersion) || 1,
        ...(rider.skinSpec ? { skinSpec: normalizeSkinSpec(rider.skinSpec), skinSpecHash: rider.skinSpecHash ?? skinSpecHash(rider.skinSpec) } : {}),
      } : {}),
      ...(vehicle === 'bike' && rider.look ? {
        look: bicycleStyle(rider.look),
        bike: {
          tyres: Object.hasOwn(tyreChoices, rider.bike?.tyres) ? rider.bike.tyres : 'stock',
          frame: Object.hasOwn(frameChoices, rider.bike?.frame) ? rider.bike.frame : 'stock',
        },
      } : {}),
      kind: name + '的影子', time: run.time, splits: run.splits, samples: run.samples, corners,
      budgetClass: course.budgetClass ?? 'open',
      ...(course.budgetClass && { parts: { ...rider.parts } }),
      environment: knownRaceEnvironmentKey(course.environment),
    },
  };
}

export const friendScoreKey = ['campus', 'courseId', 'layout', 'vehicle', 'name', 'time'];
let friendArchive;
let friendArchiveRevision = 0;

export function getFriendArchiveRevision() {
  return friendArchiveRevision;
}

export function bumpFriendArchiveRevision() {
  friendArchiveRevision++;
  return friendArchiveRevision;
}

export function openFriendArchive() {
  if (!friendArchive) {
    friendArchive = new Promise((resolve, reject) => {
      const archiveName = storageId ? `szu-litchi-friends-${storageId}` : 'szu-litchi-friends';
      const request = indexedDB.open(archiveName, 1);
      request.onupgradeneeded = () => {
        const db = request.result;
        db.createObjectStore('scores', { keyPath: 'id', autoIncrement: true }).createIndex('result', friendScoreKey);
        db.createObjectStore('replays');
      };
      request.onerror = () => reject(request.error);
      let blocked = false;
      request.onblocked = () => {
        blocked = true;
        reject(new Error('The friend archive is blocked by another tab.'));
      };
      request.onsuccess = () => {
        const db = request.result;
        if (blocked) { db.close(); return; }
        db.onversionchange = () => {
          db.close();
          friendArchive = undefined;
        };
        resolve(db);
      };
    }).catch(error => {
      friendArchive = undefined;
      throw error;
    });
  }
  return friendArchive;
}

export async function friendArchiveTransaction(stores, mode, operate) {
  const db = await openFriendArchive();
  return new Promise((resolve, reject) => {
    const transaction = db.transaction(stores, mode);
    let result;
    transaction.oncomplete = () => resolve(result?.result);
    transaction.onabort = () => reject(transaction.error ?? new Error('The friend archive transaction was aborted.'));
    try { result = operate(transaction); }
    catch (error) {
      transaction.abort();
      reject(error);
    }
  });
}

export async function saveFriendGhost(ghost) {
  const { campus, id: courseId, seed, layout } = ghost.course;
  const environment = knownRaceEnvironmentKey(ghost.course.environment);
  const score = { campus, courseId, seed, layout, name: riderName(ghost.rider.name), vehicle: ghost.rider.vehicle, time: ghost.run.time, environment };
  const replay = JSON.stringify(ghost);
  const result = await friendArchiveTransaction(['scores', 'replays'], 'readwrite', transaction => {
    const scores = transaction.objectStore('scores'), replays = transaction.objectStore('replays');
    const matches = scores.index('result').openKeyCursor(friendScoreKey.map(field => score[field]));
    matches.onsuccess = () => {
      const match = matches.result;
      if (!match) {
        const write = scores.add(score);
        write.onsuccess = () => replays.add(replay, write.result);
        return;
      }
      const existing = replays.get(match.primaryKey);
      existing.onsuccess = () => { if (existing.result !== replay) match.continue(); };
    };
  });
  bumpFriendArchiveRevision();
  scheduleSave();
  return result;
}

export function readFriendScores() {
  return friendArchiveTransaction('scores', 'readonly', transaction => transaction.objectStore('scores').getAll());
}

export function readSavedFriendGhost(id) {
  return friendArchiveTransaction('replays', 'readonly', transaction => transaction.objectStore('replays').get(id));
}

export async function removeSavedFriendGhost(id) {
  const result = await friendArchiveTransaction(['scores', 'replays'], 'readwrite', transaction => {
    transaction.objectStore('scores').delete(id);
    transaction.objectStore('replays').delete(id);
  });
  bumpFriendArchiveRevision();
  scheduleSave();
  return result;
}
