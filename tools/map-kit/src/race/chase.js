// @ts-check

import { ROAD_Y, clamp } from '../core/math.js';
import { getActiveCampus } from '../core/state.js';
import { scheduleSave } from '../core/ride-services.js';
import { bindGameplayProfile, getGameplayProfileId } from '../core/gameplay-profiles.js';
import { chaseRules } from '../data/modes.js';
import { replayAt } from '../replay/ghost.js';
import { createWorldQuery, nearestSafeRoad, rideElevation } from '../world/query.js';
import { chaseContact } from './chase-contact.js';
import { createNetworkEvader } from './chase-evade.js';
import { courseIsLoop, courseVariantSuffix } from './course-variants.js';

/** @typedef {import('./time-trial.js').TimeTrial} TimeTrial */
/** @typedef {TimeTrial['event']} ChaseCourse */
/** @typedef {TimeTrial['rider']} Rider */
/** @typedef {ReturnType<typeof bindGameplayProfile>} Profile */
/** @typedef {{time: number, samples: number[][], kind?: string}} ChaseRecord */
/** @typedef {{name: string, vehicle: string, skin?: unknown}} RunnerProfile */
/** @typedef {{wins: number, attempts: number, bestByKey: Record<string, number>}} ChaseProgress */
/** @typedef {{position: number[], heading: number, atMs: number, landmark: string | null}} ChasePing */
/** @typedef {(campus: string, x: number, z: number) => string | null} LandmarkLookup */
/** @typedef {(key: string) => void} PlaySound */

/** @param {ChaseCourse} event @param {string} [vehicle] @param {string | null} [environmentKey] @param {string} [difficulty] */
export function chaseCourseKey(event, vehicle = 'bike', environmentKey = null, difficulty = 'standard') {
  const base = event?.baseCourse ?? event;
  const campus = event?.campus ?? getActiveCampus();
  const course = `${campus}:${base?.id ?? 'route'}:${vehicle}` + courseVariantSuffix(event?.variant) + `:${chaseRules.rulesRevision}:${difficulty}`;
  return environmentKey ? `${course}:${environmentKey}` : course;
}

/** @returns {ChaseProgress} */
export function defaultChaseProgress() {
  return { wins: 0, attempts: 0, bestByKey: {} };
}

/** @param {Profile['storage']} [storage] @returns {ChaseProgress} */
export function readChaseProgress(storage = bindGameplayProfile().storage) {
  try {
    const raw = JSON.parse(storage?.getItem(chaseRules.storageKey) ?? 'null');
    if (!raw || typeof raw !== 'object' || Array.isArray(raw)) return defaultChaseProgress();
    /** @type {Record<string, number>} */
    const bestByKey = {};
    if (raw.bestByKey && typeof raw.bestByKey === 'object' && !Array.isArray(raw.bestByKey)) {
      for (const [key, value] of Object.entries(raw.bestByKey)) {
        if (typeof value === 'number' && Number.isFinite(value) && value > 0) bestByKey[key] = value;
      }
    }
    return {
      wins: Number.isInteger(raw.wins) && raw.wins >= 0 ? raw.wins : 0,
      attempts: Number.isInteger(raw.attempts) && raw.attempts >= 0 ? raw.attempts : 0,
      bestByKey,
    };
  } catch {
    return defaultChaseProgress();
  }
}

/** @param {ChaseProgress} progress @param {Profile['storage']} [storage] */
export function saveChaseProgress(progress, storage = bindGameplayProfile().storage) {
  try { storage?.setItem(chaseRules.storageKey, JSON.stringify(progress)); } catch {}
  scheduleSave();
}

/** @param {ChaseCourse} event @param {ChaseRecord | null} record @param {number} runnerElapsedMs @param {string} [campus] */
export function sampleChaseRunner(event, record, runnerElapsedMs, campus = event?.campus ?? getActiveCampus()) {
  if (!record?.samples?.length) return null;
  const lapDuration = Math.max(1000, record.time ?? 1000);
  const looped = Boolean(event && courseIsLoop(event.baseCourse ?? event));
  const maxMs = looped ? lapDuration * chaseRules.loopLaps : lapDuration;
  const escaped = runnerElapsedMs >= maxMs;
  const lapTime = looped && !escaped ? runnerElapsedMs % lapDuration : Math.min(lapDuration, Math.max(0, runnerElapsedMs));
  const pose = replayAt(record, lapTime, campus);
  if (!pose) return null;
  return {
    ...pose,
    progressRatio: clamp(runnerElapsedMs / maxMs, 0, 1),
    escaped,
  };
}

/** Pure state machine for solo Shadow Chase mode across all 3 open campuses. */
export function createShadowChase() {
  /** @type {Map<string, ChaseProgress>} */
  const profiles = new Map();
  /** @type {((outcome: 'caught' | 'escaped' | 'cancelled') => void) | null} */
  let report = null;
  /** @param {'caught' | 'escaped' | 'cancelled'} outcome */
  function notify(outcome) {
    const listener = report;
    report = null;
    listener?.(outcome);
  }
  /** @param {Profile} profile */
  function progressFor(profile) {
    let progress = profiles.get(profile.id);
    if (!progress) profiles.set(profile.id, progress = readChaseProgress(profile.storage));
    return progress;
  }
  let sightQuery = createWorldQuery();
  /** @type {ReturnType<typeof createNetworkEvader>} */
  let networkEvader = null;
  return {
    phase: 'idle',
    event: null,
    environmentKey: /** @type {string | null} */ (null),
    campus: getActiveCampus(),
    vehicle: 'bike',
    difficulty: /** @type {keyof typeof chaseRules.difficulties} */ ('standard'),
    rules: /** @type {(typeof chaseRules.difficulties)[keyof typeof chaseRules.difficulties]} */ (chaseRules.difficulties.standard),
    record: /** @type {ChaseRecord | null} */ (null),
    runnerProfile: /** @type {RunnerProfile | null} */ (null),
    unranked: false,
    headStartTotalSec: 0,
    headStartRemainingMs: 0,
    elapsedMs: 0,
    runnerElapsedMs: 0,
    paceScale: 1,
    runnerPose: /** @type {ReturnType<typeof sampleChaseRunner>} */ (null),
    lastPing: /** @type {ChasePing | null} */ (null),
    lockMs: 0,
    distance: Infinity,
    visible: false,
    proximity: 'far',
    isBest: false,
    bestMs: /** @type {number | null} */ (null),
    rejoinAtMs: -Infinity,
    profile: /** @type {Profile | null} */ (null),
    get progress() { return progressFor(bindGameplayProfile()); },

    get active() {
      return this.phase !== 'idle';
    },

    isRunning() {
      return this.phase === 'headstart' || this.phase === 'active';
    },

    refreshProgress(profileId = getGameplayProfileId()) {
      profiles.delete(profileId);
      return progressFor(bindGameplayProfile(profileId));
    },

    /** @param {LandmarkLookup | null} [landmarkAt] */
    refreshPing(landmarkAt = null) {
      if (!this.runnerPose) return null;
      const [px, , pz] = this.runnerPose.position;
      this.lastPing = {
        position: this.runnerPose.position.slice(),
        heading: this.runnerPose.heading,
        atMs: this.elapsedMs,
        landmark: landmarkAt ? landmarkAt(this.campus, px, pz) : null,
      };
      return this.lastPing;
    },

    /** @param {{ event: ChaseCourse, vehicle?: string, difficulty?: string, reference: ChaseRecord,
     * targetMs?: number, runnerProfile?: RunnerProfile | null, unranked?: boolean, campus?: string,
     * environmentKey?: string | null, profile?: Profile, reportResult?: typeof report,
     * network?: Parameters<typeof createNetworkEvader>[0]['network'] | null, seed?: number }} options */
    start({
      event, vehicle = 'bike', difficulty = 'standard', reference,
      targetMs = reference?.time,
      runnerProfile = null, unranked = false, campus = event?.campus ?? getActiveCampus(),
      environmentKey = null, network = null, seed = 1, profile = bindGameplayProfile(), reportResult = null,
    }) {
      if (!event || !reference?.samples?.length || !(targetMs > 0)) return false;
      this.profile = profile;
      report = reportResult;
      this.difficulty = difficulty === 'strong' ? 'strong' : 'standard';
      this.rules = chaseRules.difficulties[this.difficulty] ?? chaseRules.difficulties.standard;
      this.event = event;
      this.environmentKey = environmentKey;
      this.campus = campus;
      sightQuery = createWorldQuery(campus, event.mapRevision);
      this.vehicle = vehicle;
      this.record = reference;
      this.paceScale = reference.time / targetMs;
      this.runnerProfile = runnerProfile ?? { name: reference.kind ?? '逃跑影子', vehicle };
      this.unranked = Boolean(unranked);
      const totalSec = targetMs / 1000;
      const leadSec = clamp(totalSec * this.rules.leadRatio, this.rules.leadMinSec, this.rules.leadMaxSec);
      this.headStartTotalSec = this.rules.countdownSec;
      this.headStartRemainingMs = this.headStartTotalSec * 1000;
      this.elapsedMs = 0;
      this.runnerElapsedMs = Math.min(reference.time * 0.28, leadSec * 1000 * this.paceScale);
      this.lockMs = 0;
      this.lastPing = null;
      this.distance = Infinity;
      this.visible = false;
      this.proximity = 'far';
      this.isBest = false;
      this.bestMs = progressFor(this.profile).bestByKey[chaseCourseKey(event, vehicle, environmentKey, this.difficulty)] ?? null;
      this.rejoinAtMs = -Infinity;
      const looped = Boolean(event && courseIsLoop(event.baseCourse ?? event));
      const maxMs = looped ? targetMs * chaseRules.loopLaps : targetMs;
      const avgSpeed = Math.max(6, (event.length ?? 800) / Math.max(10, totalSec));
      networkEvader = network ? createNetworkEvader({
        network,
        campus,
        startPos: event.spawn ?? event.gates?.[0]?.p ?? [0, 0, 0],
        targetSpeed: avgSpeed,
        maxMs,
        seed,
        query: sightQuery,
      }) : null;
      if (networkEvader) {
        this.runnerPose = networkEvader.advance(leadSec * 1000, event.spawn ?? event.gates?.[0]?.p ?? [0, 0, 0], false);
      } else {
        this.runnerPose = sampleChaseRunner(event, reference, this.runnerElapsedMs, campus);
      }
      this.phase = 'headstart';
      return true;
    },

    stop() {
      this.phase = 'idle';
      this.profile = null;
      this.environmentKey = null;
      networkEvader = null;
      this.runnerPose = null;
      this.lastPing = null;
      this.lockMs = 0;
      this.distance = Infinity;
      this.visible = false;
      this.proximity = 'far';
      notify('cancelled');
    },

    /** @param {number} dt @param {Rider} rider @param {{playSound?: PlaySound | null, landmarkAt?: LandmarkLookup | null, query?: import('./chase-contact.js').SightQuery}} [options] */
    tick(dt, rider, { playSound = null, landmarkAt = null, query = sightQuery } = {}) {
      if (!this.isRunning() || !rider) return this.phase;
      const stepMs = Math.max(0, dt) * 1000;
      if (networkEvader) {
        this.runnerPose = networkEvader.advance(stepMs, rider.position, this.phase === 'active');
      } else {
        this.runnerElapsedMs += stepMs * this.paceScale;
        this.runnerPose = sampleChaseRunner(this.event, this.record, this.runnerElapsedMs, this.campus);
      }
      if (this.phase === 'headstart') {
        const beforeSec = Math.ceil(this.headStartRemainingMs / 1000);
        this.headStartRemainingMs = Math.max(0, this.headStartRemainingMs - stepMs);
        const afterSec = Math.ceil(this.headStartRemainingMs / 1000);
        if (this.headStartRemainingMs <= 0) {
          this.phase = 'active';
          this.elapsedMs = 0;
          playSound?.('go');
        } else if (afterSec < beforeSec && afterSec > 0) {
          playSound?.('countdown');
        }
        return this.phase;
      }

      this.elapsedMs += stepMs;
      if (!this.runnerPose) {
        this.finishEscaped(playSound);
        return this.phase;
      }
      const contact = chaseContact(rider.position, this.runnerPose.position, {
        ...chaseRules, revealDistance: this.rules.revealDistance,
      }, query);
      this.distance = contact.distance;
      this.visible = contact.visible;
      this.proximity = this.visible ? 'locked' : 'far';
      if (this.visible) this.refreshPing(landmarkAt);

      const canLock = this.visible && this.distance <= this.rules.catchDistance;
      this.lockMs = canLock ? this.lockMs + stepMs : 0;
      if (canLock && (this.distance <= chaseRules.immediateCatchDistance || this.lockMs >= chaseRules.lockDurationMs)) {
        this.finishCaught(playSound);
        return this.phase;
      }
      if (this.runnerPose.escaped) {
        this.finishEscaped(playSound);
        return this.phase;
      }
      return this.phase;
    },

    /** @param {PlaySound | null} [playSound] */
    finishCaught(playSound) {
      if (this.phase !== 'active') return;
      this.phase = 'caught';
      this.visible = true;
      playSound?.('catch');
      if (!this.unranked) {
        const profile = this.profile ?? bindGameplayProfile();
        const progress = progressFor(profile);
        const key = chaseCourseKey(this.event, this.vehicle, this.environmentKey, this.difficulty);
        const prev = progress.bestByKey[key];
        this.isBest = prev === undefined || this.elapsedMs < prev;
        if (this.isBest) progress.bestByKey[key] = this.elapsedMs;
        this.bestMs = progress.bestByKey[key];
        progress.wins += 1;
        progress.attempts += 1;
        saveChaseProgress(progress, profile.storage);
      }
      notify('caught');
    },

    /** @param {PlaySound | null} [playSound] */
    finishEscaped(playSound) {
      if (this.phase !== 'active') return;
      this.phase = 'escaped';
      this.visible = false;
      playSound?.('rejoin');
      if (!this.unranked) {
        const profile = this.profile ?? bindGameplayProfile();
        const progress = progressFor(profile);
        progress.attempts += 1;
        saveChaseProgress(progress, profile.storage);
      }
      notify('escaped');
    },

    /** @param {Rider} rider @param {ReturnType<typeof createWorldQuery> | null} [query] @param {PlaySound | null} [playSound] */
    rejoin(rider, query = null, playSound = null) {
      if (this.phase !== 'active' || !rider) return false;
      const spot = query?.nearestSafeRoad
        ? query.nearestSafeRoad(rider.position[0], rider.position[2], rider.position[1])
        : nearestSafeRoad(rider.position[0], rider.position[2], this.campus, rider.position[1]);
      if (!spot) return false;
      const safe = 'p' in spot ? spot.p : spot;
      const y = 'p' in spot && Number.isFinite(safe[1]) ? safe[1] : (query?.rideElevation ? query.rideElevation(safe[0], safe[2]) : rideElevation(safe[0], safe[2], this.campus)) + ROAD_Y;
      rider.position = [safe[0], y, safe[2]];
      if ('heading' in spot && Number.isFinite(spot.heading)) rider.heading = spot.heading;
      rider.speed = 0;
      rider.yawRate = 0;
      rider.throttle = 0;
      rider.brake = 0;
      this.lockMs = 0;
      this.elapsedMs += chaseRules.rejoinPenaltyMs;
      this.rejoinAtMs = this.elapsedMs;
      playSound?.('rejoin');
      return true;
    },

    visibleGhostPose() {
      if (this.phase !== 'active' || !this.visible || !this.runnerPose) return null;
      return {
        ...this.runnerPose,
        id: 'chase-runner',
        name: this.runnerProfile?.name ?? '逃跑影子',
        vehicle: this.vehicle,
        skin: this.runnerProfile?.skin ?? null,
      };
    },

    mapOverlay() {
      if (!this.isRunning()) return null;
      return {
        hideCourse: true,
        chasePing: !this.visible && this.lastPing ? {
          ...this.lastPing,
          ageMs: Math.max(0, this.elapsedMs - this.lastPing.atMs),
          fadeMs: chaseRules.pingFadeMs,
        } : null,
      };
    },
  };
}

export const ShadowChase = createShadowChase();
