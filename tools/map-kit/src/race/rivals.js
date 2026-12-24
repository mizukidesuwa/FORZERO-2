// @ts-check

import { add, clamp, dot, mix, scale, subtract } from '../core/math.js';
import { packPose, replayAt } from '../replay/ghost.js';
import { encounterRules as traffic } from '../data/campus-events.js';
import { cachedTrafficPosition, trafficCandidates } from '../world/traffic.js';
import { courseFrame } from '../world/geometry.js';
import { createWorldQuery } from '../world/query.js';
import { getCampusProvider } from '../world/registry.js';
import { vehicleBenchmark } from './records.js';

import { rivalPaceProfile } from './rival-pace.js';
import { advanceDraft, findWake } from '../ride/drafting.js';
import { rivalContactAt, rivalImpact } from '../ride/rival-contact.js';
import { riderBodyDimensions } from '../ride/rider-contact.js';
import { benchmarkRules, draftingRules, rivalDrivers, rivalRules, rivalStartProtection } from '../data/race.js';

export { rivalDrivers, rivalStartProtection } from '../data/race.js';

/** @typedef {import('./time-trial.js').TimeTrial} TimeTrial */
/** @typedef {{until:number,shift:number,rate:number}} Avoidance */
/** @type {WeakMap<Rival,Avoidance>} */
const avoidance=new WeakMap();

/** @param {TimeTrial} trial @param {Rival} actor @param {RivalPose} old @param {number} t @param {number} maxLane */
function readTraffic(trial,actor,old,t,maxLane) {
  if(!trial.rideEnvironment?.collision || !trial.raceTraffic?.vehicles.length) return null;
  const prior=avoidance.get(actor);
  if(prior && prior.until>t) return prior;
  const [x,y,z]=old.position,fx=Math.cos(old.heading),fz=Math.sin(old.heading);
  let nearest=Number(traffic.avoidanceLook);
  const result={until:t+traffic.avoidancePeriod,shift:0,rate:1};
  for(const van of trafficCandidates(trial.raceTraffic.vehicles,t,x,z,nearest)) {
    const pose=cachedTrafficPosition(van,t);
    if(!pose || pose.entering || pose.opacity<(van.collisionOpacity??0)) continue;
    const [px,,pz]=pose.point,dx=px-x,dz=pz-z;
    const gap=dx*fx+dz*fz,side=dz*fx-dx*fz;
    if(gap<0 || gap>nearest || Math.abs(side)>van.halfW+traffic.avoidanceGap ||
      Math.abs((trial.worldQuery.trafficElevation??trial.worldQuery.rideElevation)(px,pz,pose.frame.f)-y)>rivalRules.maxHeight) continue;
    nearest=gap;
    const move=(side>=0?-1:1)*(van.halfW+traffic.avoidanceGap-Math.abs(side));
    const target=actor.lanePosition+move;
    if(Math.abs(target)<=maxLane) result.shift=target-actor.lane;
    else result.rate=clamp((gap-van.halfL)/traffic.avoidanceLook,.25,1);
  }
  avoidance.set(actor,result);
  return result;
}
/** @typedef {keyof typeof rivalRules.difficulty} AiDifficulty */
/** @typedef {keyof typeof draftingRules.vehicles} Vehicle */
/** @typedef {'aggressive' | 'drafter' | 'steady'} RivalStyle */
/** @typedef {{ position: number[], heading: number, speed: number }} RidePose */
/** @typedef {import('../ride/rival-contact.js').RivalContactPeer & RidePose & { name: string, vehicle: Vehicle, progress: number, travel: number, steering: number, nominalSpeed: number, side: number[], skill: string, style?: RivalStyle, contactShake?: number }} RivalPose */
/** @typedef {{ lead: number, lane: number }} GridSlot */
/** @typedef {import('../ride/rival-contact.js').RivalImpact} RivalImpact */
/** @typedef {(progress:number,offset:number,seconds:number)=>number} LaneLimit */
/** @typedef {{ limitLane?:LaneLimit, name: string, paint: string, lane: number, style?: RivalStyle, apexBias?: number, defendGain?: number, skillAffinity?: number, id: string, vehicle: Vehicle, difficulty: AiDifficulty, clock: number, place: number, nextGate: number, splits: number[], samples: number[][], run: ReturnType<typeof rivalPaceProfile>, target: number, reaction: number, grid: GridSlot, behavior: typeof rivalRules.behavior.standard, lineBias: number, progress: number, lanePosition: number, apexOffset: number, contactOffset: number, lateralVel: number, speedOffset: number, contactShake: number, contactUntil: number, prevAhead: boolean, wasInCorner: boolean, skillBoostUntil: number, skillBoostRate: number, skillBoostName: string, skillCooldownUntil: number, pose: RivalPose | null, finished: number | null, draft: ReturnType<typeof advanceDraft> | null }} Rival */

/** @param {unknown} value */
export const knownAiCount = value => {
  const count = Math.round(Number(value));
  return count === 1 || count === 2 ? count : 3;
};

/** @param {unknown} value @returns {AiDifficulty} */
export const knownAiDifficulty = value => typeof value === 'string' && Object.hasOwn(rivalRules.difficulty, value)
  ? /** @type {AiDifficulty} */ (value) : 'standard';

/** @param {RidePose} rider @param {RidePose[]} others */
export function draftingFrom(rider, others) {
  return Boolean(findWake(rider, others));
}

/** @param {TimeTrial['event']} event */
function roadHalfWidth(event) {
  return event.path.width ?? rivalRules.defaultRoadHalf;
}

/** @param {TimeTrial['event']} event @param {number} progress */
function rivalFrame(event, progress) {
  if (progress >= 0) return courseFrame(event.path, progress);
  const gate = event.gates[0];
  return { p: add(gate.p, scale(gate.f, progress)), f: gate.f, side: gate.side };
}

/** @param {TimeTrial} trial @param {Vehicle} vehicle @param {number} count */
function startGrid(trial, vehicle, count) {
  const { event, worldQuery: query } = trial, gate = event.gates[0];
  const rules = rivalRules.grid;
  const { front, rear, halfWidth } = riderBodyDimensions(vehicle);
  const edge = halfWidth + rules.edgeClearance;
  const roadHalf = roadHalfWidth(event);
  const minCross = Math.max(-roadHalf, gate.minCross ?? -gate.half) + edge;
  const maxCross = Math.min(roadHalf, gate.maxCross ?? gate.half) - edge;
  const preferred = rules.slots.map(({ lead, side }) => ({ lead, lane: clamp(side * rules.lane, minCross, maxCross) }))
    .filter(({ lane }) => Math.abs(lane) >= rules.sideGap);
  const center = rules.fallbackRows.map(row => ({ lead: row * rules.rowGap, lane: 0 }));
  /** @type {GridSlot[]} */
  const slots = [{ lead: 0, lane: 0 }];

  const gap = (/** @type {GridSlot} */ slot) => slots.every(other => Math.abs(slot.lead - other.lead) + 1e-6 >= rules.rowGap ||
    Math.abs(slot.lane - other.lane) >= rules.sideGap);
  const fits = (/** @type {GridSlot} */ { lead, lane }, /** @type {boolean} */ pavedOrGravel) => {
    const progress = lead - benchmarkRules.startOffset;
    if (progress + front >= event.length) return false;
    const frame = rivalFrame(event, progress);
    const footprint = add(frame.p, scale(frame.side, lane));
    const onDeck = event.flyover && getCampusProvider(event.campus,event.mapRevision)?.deckAligned?.(frame.f,footprint[0],footprint[2])!==false && query.flyoverAt(footprint[0], footprint[2], event.id) !== null;
    // Check the center and both ends of the vehicle, including its outer edge on each side.
    return [0, front, -rear].every(along => [-edge, 0, edge].every(across => {
      const point = add(add(footprint, scale(frame.f, along)), scale(frame.side, across));
      const rideable = onDeck ? query.flyoverAt(point[0], point[2], event.id) !== null
        : query.safeToRide(point[0], point[2], event.campus === 'szu');
      return rideable && (!pavedOrGravel || query.courseSurfaceKind(event, point) !== 'grass');
    }));
  };
  for (const pavedOrGravel of [true, false]) {
    for (const slot of [...preferred, ...center]) {
      if (slots.length > count) return slots.slice(1).sort((a, b) => b.lead - a.lead);
      if (gap(slot) && fits(slot, pavedOrGravel)) slots.push(slot);
    }
  }
  // The recorded route center provides the last available start rows on unusual imported routes.
  for (const slot of center.filter(slot => slot.lead > 0)) {
    if (slots.length > count) break;
    if (gap(slot)) slots.push(slot);
  }
  return slots.slice(1).sort((a, b) => b.lead - a.lead);
}

/** @param {TimeTrial} trial @returns {Rival[]} */
export function prepareRivals(trial) {
  if (trial.raceMode !== 'team' || trial.online || trial.opponent || trial.practice) return [];
  const { rider, event } = trial;
  const { vehicle } = rider;
  const { run, medals } = vehicleBenchmark(trial.event, vehicle);
  const difficultyName = knownAiDifficulty(trial.aiDifficulty);
  const difficulty = rivalRules.difficulty[difficultyName];
  const behaviorName = difficultyName === 'standard' ? 'standard' : 'strong';
  const behavior = rivalRules.behavior[behaviorName];
  const referenceTime = medals.gold * difficulty;
  const targetTime = difficultyName === 'personal' ? Math.min(referenceTime, trial.best ?? Infinity) : referenceTime;
  const roster = rivalDrivers.slice(0, knownAiCount(trial.aiCount));
  const maxLane = clamp(roadHalfWidth(event) - rivalRules.laneClearance, 0, rivalRules.maxLane);
  const slots = startGrid(trial, vehicle, roster.length);
  const limitLane=getCampusProvider(event.campus,event.mapRevision)?.prepareRivalLine?.(
    event.path,trial.worldQuery,riderBodyDimensions(vehicle),trial.rideEnvironment?.weather);
  return roster.map((driver, i) => {
    const reaction = rivalRules.reaction + i * rivalRules.reactionSpacing;
    const target = targetTime * driver.target;
    const initialLane = clamp(driver.lane, -maxLane, maxLane);
    return {
      ...driver, id: 'rival-' + i, vehicle, difficulty: difficultyName, clock: 0, place: i, nextGate: 0, splits: [], samples: [],
      style: /** @type {RivalStyle} */ (driver.style ?? 'steady'),
      run: rivalPaceProfile(event, run, vehicle, target - reaction * 1000, behaviorName, i),
      target, reaction, grid: slots[i], limitLane,
      behavior, lineBias: behavior.laneBias * (i % 2 ? -1 : 1),
      progress: -benchmarkRules.startOffset, lane: initialLane, lanePosition: initialLane, apexOffset: 0,
      contactOffset: 0, lateralVel: 0, speedOffset: 0, contactShake: 0, contactUntil: -Infinity,
      prevAhead: false, wasInCorner: false, skillBoostUntil: -Infinity, skillBoostRate: 1,
      skillBoostName: '', skillCooldownUntil: -Infinity,
      pose: null, finished: null, draft: null,
    };
  });
}

/** @param {TimeTrial['event']} event @param {Rival} actor @param {ReturnType<typeof createWorldQuery>} [query] @param {number} [seconds] @returns {RivalPose} */
export function rivalPose(event, actor, query = createWorldQuery(event.campus, event.mapRevision), seconds=actor.clock/1000) {
  const step = replayAt(actor.run, actor.clock, event.campus);
  if (!step) throw new Error('Rival clock is outside its pace profile');
  const merge = clamp(step.travel / rivalRules.gridMerge, 0, 1);
  const progress = step.travel - benchmarkRules.startOffset + actor.grid.lead * (1 - merge);
  const frame = rivalFrame(event, progress), base = frame.p;
  const line = (actor.lineBias ?? 0) + (actor.behavior?.lineResponse ?? 0) * clamp(step.steering, -1, 1) +
    (actor.apexOffset ?? 0);
  const requested = mix(actor.grid.lane, actor.lanePosition + line, merge);
  const lane = actor.limitLane?.(progress, requested, seconds) ?? requested;
  const shove = actor.limitLane && actor.contactOffset
    ? actor.limitLane(progress, requested + actor.contactOffset, seconds) - lane : actor.contactOffset;
  const provider = getCampusProvider(event.campus, event.mapRevision);
  const followsDeck = Boolean(event.flyover && provider?.deckAligned?.(frame.f,base[0],base[2])!==false && query.flyoverAt(base[0], base[2], event.id) !== null);
  const safe = (/** @type {number[]} */ [x, , z]) => provider?.rivalLineAt?.(x, z, followsDeck) ??
    (followsDeck ? query.flyoverAt(x, z, event.id) !== null : query.safeToRide(x, z, event.campus === 'szu'));
  const linePoint = add(base, scale(frame.side, lane));
  const shifted = add(linePoint, scale(frame.side, shove));
  let position = shifted;
  if (!safe(shifted)) {
    position = safe(linePoint) ? linePoint : base;
    if (shove) {
      // Stop a shove at the safe edge instead of snapping the rival back to the centerline.
      let near = 0, far = 1;
      for (let i = 0; i < 6; i++) {
        const mid = (near + far) * .5;
        const probe = add(linePoint, scale(frame.side, shove * mid));
        if (safe(probe)) { position = probe; near = mid; } else far = mid;
      }
    }
  }
  const baseSkill = actor.run.bursts.some(({ start, end }) => actor.clock >= start && actor.clock < end) ? actor.run.skill : '';
  const tacticalSkill = actor.skillBoostName && actor.skillBoostRate > 1 ? actor.skillBoostName : '';
  /** @type {RivalPose} */
  return {
    id: actor.id, name: actor.name, vehicle: actor.vehicle,
    position: query.courseGround(event, position, null, frame.f),
    progress, heading: progress < 0 ? Math.atan2(frame.f[2], frame.f[0]) : step.heading,
    travel: step.travel - actor.grid.lead * merge,
    steering: step.steering, nominalSpeed: step.speed, side: frame.side, speed: 0,
    skill: tacticalSkill || baseSkill,
    style: /** @type {RivalStyle} */ (actor.style ?? 'steady'),
    contactShake: actor.contactShake ?? 0,
  };
}

/**
 * @param {Rival} actor @param {RivalImpact} impact @param {number} timelineMs
 */
function applyRivalImpact(actor, { dvx, dvz, speedLoss, strength }, timelineMs) {
  const { pose } = actor;
  if (!pose || actor.finished !== null) return;
  const { maxImpulse, maxSpeedLoss, maxSpeedGain, fullImpactSpeed, cooldownMs } = rivalRules.contact;
  const forward = dvx * Math.cos(pose.heading) + dvz * Math.sin(pose.heading);
  actor.lateralVel = clamp(actor.lateralVel + dvx * pose.side[0] + dvz * pose.side[2], -maxImpulse, maxImpulse);
  actor.speedOffset = clamp((1 + actor.speedOffset + forward / Math.max(fullImpactSpeed, pose.speed)) * (1 - speedLoss) - 1,
    -maxSpeedLoss, maxSpeedGain);
  actor.contactShake = Math.max(actor.contactShake, strength);
  actor.contactUntil = timelineMs + cooldownMs;
}

/** @param {RivalPose} pose @param {RidePose} rider */
export function rivalPlayerAhead(pose, rider) {
  const [x, y, z] = rider.position;
  const dx = x - pose.position[0], dz = z - pose.position[2];
  if (Math.abs(y - pose.position[1]) > rivalRules.maxHeight || Math.cos(pose.heading - rider.heading) < rivalRules.headingDot) return null;
  const gap = dx * Math.cos(pose.heading) + dz * Math.sin(pose.heading);
  const side = dx * pose.side[0] + dz * pose.side[2];
  return gap >= rivalRules.minFollowGap && gap < rivalRules.maxFollowGap && Math.abs(side) < rivalRules.maxFollowSide ? { gap, side } : null;
}

/** @param {RivalPose} pose @param {RidePose} rider */
function rivalPlayerBehind(pose, rider) {
  const [x, y, z] = rider.position;
  const dx = x - pose.position[0], dz = z - pose.position[2];
  if (Math.abs(y - pose.position[1]) > rivalRules.maxHeight || Math.cos(pose.heading - rider.heading) < rivalRules.headingDot) return null;
  const gap = -(dx * Math.cos(pose.heading) + dz * Math.sin(pose.heading));
  const side = dx * pose.side[0] + dz * pose.side[2];
  return gap > .2 && gap <= rivalRules.defendDistance && Math.abs(side) <= rivalRules.defendSideWindow ? { gap, side } : null;
}

/** @param {Rival} actor @param {RivalPose} pose @param {RidePose} rider @param {number} roadHalf @param {number} time */
function pressLane(actor, pose, rider, roadHalf, time) {
  const rules = rivalRules.contact;
  if (actor.style !== 'aggressive' || pose.travel < rivalRules.gridMerge || time < actor.contactUntil ||
      Math.abs(pose.steering) > rules.pressMaxCurve || roadHalf < rules.pressMinRoadHalf ||
      Math.min(pose.speed, rider.speed) < rules.pressMinSpeed || Math.cos(pose.heading - rider.heading) < rivalRules.headingDot) return null;
  const offset = subtract(rider.position, pose.position);
  if (Math.abs(offset[1]) > rivalRules.maxHeight ||
      Math.abs(offset[0] * Math.cos(pose.heading) + offset[2] * Math.sin(pose.heading)) > rules.pressMaxAhead) return null;
  const side = dot(offset, pose.side);
  return Math.abs(side) <= rules.pressMaxSide ? actor.lanePosition + side : null;
}

/** @param {Rival[]} rivals @param {number} time */
function collideRivals(rivals, time) {
  for (const [i, first] of rivals.entries()) {
    if (!first.pose || first.finished !== null || time < first.contactUntil) continue;
    for (const second of rivals.slice(i + 1)) {
      if (!second.pose || second.finished !== null || time < second.contactUntil) continue;
      const contact = rivalContactAt(first.pose, second.pose);
      const impact = contact && rivalImpact(first.pose, second.pose, contact);
      if (!impact) continue;
      applyRivalImpact(first, impact.first, time);
      applyRivalImpact(second, impact.second, time);
      break;
    }
  }
}

/** @param {TimeTrial} trial @param {number} dt */
export function stepRivals(trial, dt) {
  const rivals = trial.rivals;
  if (!rivals?.length) return;
  const poses = rivals.map(actor => actor.pose);
  const sinceGo = trial.trafficElapsed ?? 0;
  const elapsedMs = trial.elapsed ?? 0;
  const contactTime = sinceGo * 1000;
  const contactEnabled = trial.rideEnvironment?.collision && sinceGo >= rivalStartProtection;
  const courseLength = trial.event.length ?? 0;
  const roadHalf = roadHalfWidth(trial.event);
  const maxLane = clamp(roadHalf - rivalRules.laneClearance, 0, rivalRules.maxLane);
  for (const [i, actor] of rivals.entries()) {
    if (actor.finished !== null) continue;
    const old = actor.pose;
    if (old) {
      const activeTime = clamp(sinceGo - actor.reaction, 0, dt);
      if (dt > 0) {
        const { springStiffness, springDamping, maxOffset, speedRecoveryRate, shakeDecay } = rivalRules.contact;
        actor.lateralVel += (-springStiffness * actor.contactOffset - springDamping * actor.lateralVel) * dt;
        actor.contactOffset = clamp(actor.contactOffset + actor.lateralVel * dt, -maxOffset, maxOffset);
        actor.speedOffset = mix(actor.speedOffset, 0, 1 - Math.exp(-speedRecoveryRate * dt));
        actor.contactShake = Math.max(0, actor.contactShake - shakeDecay * dt);
      }
      const others = poses.filter((_, j) => i !== j);
      const turn = Math.min(1, Math.abs(old.steering));
      const apexLimit = Math.min(rivalRules.apexMaxOffset, maxLane * .65);
      const lookStep = replayAt(actor.run, Math.min(actor.run.time, actor.clock + rivalRules.apexLookAheadMs), trial.event.campus);
      const futureSteer = lookStep?.steering ?? old.steering;
      const apexBias = actor.apexBias ?? .7;
      const apexTarget = Math.abs(old.steering) >= .07
        ? clamp(old.steering * rivalRules.apexTurnGain * apexBias, -apexLimit, apexLimit)
        : Math.abs(futureSteer) >= .14
          ? -Math.sign(futureSteer) * rivalRules.apexEntrySwing * apexBias
          : 0;
      actor.apexOffset = mix(actor.apexOffset ?? 0, apexTarget, 1 - Math.exp(-4.2 * dt));

      const crowded = others.some(other => other && Math.abs(other.progress - old.progress) < 2.2 &&
        Math.hypot(other.position[0] - old.position[0], other.position[2] - old.position[2]) < 1.15);
      const player = trial.nextGate === 0 && old.progress > 30 ? null : rivalPlayerAhead(old, trial.rider);
      const behind = player ? null : rivalPlayerBehind(old, trial.rider);
      const wake = findWake(old, [trial.rider, ...others], actor.draft?.wake?.id);
      actor.draft = advanceDraft(actor.draft, wake, activeTime, true);
      const slingshotCut = actor.draft.charge === 1 || actor.draft.burst > 0
        ? (actor.place % 2 ? -1 : 1) * rivalRules.slingshotCutOffset : 0;
      const canDefend = behind && actor.difficulty !== 'standard' && roadHalf >= rivalRules.defendMinRoadHalf &&
        behind.gap >= rivalRules.defendMinGap && (actor.defendGain ?? 0) > .35;
      const defendShift = canDefend ? clamp(behind.side, -1, 1) * (actor.defendGain ?? 0) * rivalRules.defendMaxShift : 0;
      const yieldShift = behind && behind.gap < rivalRules.defendMinGap ? (behind.side >= 0 ? -1 : 1) * rivalRules.yieldSideShift : 0;
      const passOffset = player ? (player.side >= 0 ? -Math.min(1.5, maxLane) : Math.min(1.5, maxLane))
        : slingshotCut || defendShift || yieldShift || (crowded ? (actor.place % 2 ? -.45 : .45) : 0);
      const press = contactEnabled ? pressLane(actor, old, trial.rider, roadHalf, contactTime) : null;
      const trafficPlan=readTraffic(trial,actor,old,sinceGo,maxLane);
      const desired = clamp(press ?? actor.lane + (trafficPlan?.shift || passOffset), -maxLane, maxLane) * (1 - turn * .35);
      actor.lanePosition = mix(actor.lanePosition, desired, 1 - Math.exp(-3.4 * dt));

      const inCorner = Math.abs(old.steering) >= rivalRules.maximumCurve;
      const exitingCorner = actor.wasInCorner && !inCorner;
      actor.wasInCorner = inCorner;
      const nearFinish = courseLength > 0 && courseLength - old.progress <= rivalRules.tactics.finalSprintMeters;
      const playerJustPassed = Boolean(player && !actor.prevAhead);
      actor.prevAhead = Boolean(player);
      if (elapsedMs >= actor.skillCooldownUntil && sinceGo > rivalRules.tactics.minStartSeconds && old.progress > rivalRules.gridMerge) {
        if (nearFinish) {
          actor.skillBoostUntil = elapsedMs + rivalRules.tactics.counterDurationMs;
          actor.skillBoostRate = rivalRules.tactics.finalSprintRate;
          actor.skillBoostName = actor.run.skill;
          actor.skillCooldownUntil = elapsedMs + rivalRules.tactics.cooldownMs;
        } else if (actor.difficulty !== 'standard' && playerJustPassed && (actor.skillAffinity ?? 1) >= .95) {
          actor.skillBoostUntil = elapsedMs + rivalRules.tactics.counterDurationMs;
          actor.skillBoostRate = rivalRules.tactics.counterRate;
          actor.skillBoostName = actor.run.skill;
          actor.skillCooldownUntil = elapsedMs + rivalRules.tactics.cooldownMs;
        } else if (exitingCorner && (actor.skillAffinity ?? 1) >= 1) {
          actor.skillBoostUntil = elapsedMs + rivalRules.tactics.exitBoostDurationMs;
          actor.skillBoostRate = rivalRules.tactics.exitBoostRate;
          actor.skillBoostName = actor.run.skill;
          actor.skillCooldownUntil = elapsedMs + rivalRules.tactics.cooldownMs;
        }
      }
      if (elapsedMs >= actor.skillBoostUntil) {
        actor.skillBoostRate = 1;
        actor.skillBoostName = '';
      }

      const followGain = actor.behavior?.followGain ?? rivalRules.followGain;
      const followSpeed = Math.max(0, trial.rider.speed) + Math.max(0, (player?.gap ?? 0) - rivalRules.followGap) * followGain;
      const wakeTuning = draftingRules.vehicles[actor.vehicle];
      const rawBoost = (actor.draft.burst > 0 ? wakeTuning.burstLimit : wake?.inside ? wakeTuning.draftLimit : 1) * (actor.skillBoostRate ?? 1);
      const boost = actor.clock > elapsedMs + rivalRules.tactics.scheduleLeadMarginMs ? 1 + (rawBoost - 1) * .25 : rawBoost;
      const maxRate = boost * Math.max(.55, 1 + (actor.speedOffset ?? 0));
      const rate = player ? Math.min(maxRate, followSpeed / Math.max(1, old.speed)) : maxRate;
      actor.clock = Math.min(actor.run.time, actor.clock + activeTime * 1000 * rate * (trafficPlan?.rate??1));
    }
    const pose = actor.pose = rivalPose(trial.event, actor, trial.worldQuery, sinceGo);
    pose.startProtected = sinceGo < rivalStartProtection;
    if (old && dt > 0 && actor.clock < actor.run.time) {
      pose.speed = Math.max(0, (pose.progress - old.progress) / dt);
      if (contactEnabled) {
        const sideSpeed = clamp(dot(subtract(pose.position, old.position), pose.side) / dt,
          -rivalRules.contact.maxImpulse, rivalRules.contact.maxImpulse);
        pose.contactDrift = [pose.side[0] * sideSpeed, pose.side[2] * sideSpeed];
      }
    }
    actor.progress = pose.progress;
    const time = trial.elapsed + dt * 1000;
    while (dt > 0 && trial.event.gates[actor.nextGate]?.distance <= actor.progress + .002) actor.splits[actor.nextGate++] = time;
    if (actor.clock >= actor.run.time) actor.finished = time;
    if (time - (actor.samples.at(-1)?.[0] ?? -Infinity) >= 100 || actor.finished !== null) {
      actor.samples.push(packPose(actor.samples.length ? time : 0, pose));
    }
  }
  if (contactEnabled) collideRivals(rivals, contactTime);
  trial.rider.rivalPoses = rivals.filter(actor => actor.finished === null).map(actor => actor.pose);
  trial.rider.onRivalContact ??= /** @type {import('../ride/rival-contact.js').ReceiveRivalImpact} */ ((rivalId, impact, time) => {
    const actor = rivals.find(item => item.id === rivalId);
    if (actor) applyRivalImpact(actor, impact, time);
  });
}

/** @param {TimeTrial} trial */
export function aiRank(trial) {
  if (!trial.rivals?.length) return null;
  const done = trial.phase === 'done';
  const progress = trial.nextGate === 0 ? -benchmarkRules.startOffset : trial.progressEstimate;
  const ahead = trial.rivals.filter(actor => actor.finished !== null
    ? !done || actor.finished < trial.elapsed : !done && actor.progress > progress).length;
  return { rank: 1 + ahead, total: 1 + trial.rivals.length };
}

/** @param {TimeTrial} trial */
export function rivalComparison(trial) {
  const rival = trial.rivals?.reduce((/** @type {Rival | null} */ best, x) => !best || x.progress > best.progress ||
    (x.finished !== null && (best.finished === null || x.finished < best.finished)) ? x : best, null);
  if (!rival || rival.samples.length < 2) return null;
  return { name: rival.name, kind: rival.name, samples: rival.samples, splits: rival.splits, time: rival.samples[rival.samples.length - 1][0] };
}
