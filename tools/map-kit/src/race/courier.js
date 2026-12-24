import { ROAD_Y, TAU, randomSource } from '../core/math.js';
import { Shape } from '../core/shape.js';
import { getActiveCampus } from '../core/state.js';
import { canRideFreely, courseIndex, courierRider, liveEventSeed, playRideSound, scheduleSave } from '../core/ride-services.js';
import { bindGameplayProfile, getGameplayProfileId } from '../core/gameplay-profiles.js';
import { COURIER_SITE_SPECS, courierMultiOrderRules, courierProgressId } from '../data/courier-sites.js';
import { mapDefinitions } from '../data/maps.js';
import { stockBike } from '../ride/vehicles.js';
import { getCampusProvider } from '../world/registry.js';

export const COURIER_KEY = 'szu-litchi-explorer-1';

const resolvedCourierSites = new WeakMap();

export function courierSeedFor(campus, sessionSeed = '') {
  let hash = 2166136261 >>> 0;
  for (const ch of `${campus}:${sessionSeed}`) hash = Math.imul(hash ^ ch.charCodeAt(0), 16777619) >>> 0;
  return hash;
}

export function pickCourierTarget(sites, pos, seenIds = [], excludeId = null, randomFn = randomSource(1)) {
  if (!sites?.length) return null;
  const seen = new Set(seenIds);
  const candidates = sites.filter(site => site.id !== excludeId &&
    Math.hypot(site.p[0] - pos[0], site.p[2] - pos[2]) >= 90);
  const pool = candidates.length ? candidates : sites.filter(site => site.id !== excludeId);
  const list = pool.length ? pool : sites;
  const unseen = list.filter(site => !seen.has(site.id));
  const chosenPool = unseen.length && randomFn() < .72 ? unseen : list;
  return chosenPool[Math.min(chosenPool.length - 1, Math.floor(randomFn() * chosenPool.length))];
}

function landmarkSpecs(campus, provider = getCampusProvider(campus)) {
  return provider?.courierSites ?? COURIER_SITE_SPECS[campus] ?? [];
}

/** @returns {readonly {id:string,name:string,district:string,courseId:string,p:readonly number[]}[]} */
export function courierLandmarks(campus, coursesMap = courseIndex(), mapRevision) {
  const provider = getCampusProvider(campus, mapRevision);
  const events = mapRevision ? provider?.getCourses?.() : coursesMap?.[campus];
  if (!events || !provider?.rideElevation) return [];
  const cached = resolvedCourierSites.get(events);
  if (cached) return cached;
  const items = landmarkSpecs(campus, provider).flatMap(spec => {
    // Built-in venues use their roadside entrance, independent of race gates.
    const gate = spec.entry ? null : events.find(event => event.id === spec.courseId)?.gates[spec.gateIndex];
    if (!spec.entry && !gate) return [];
    const [x, z] = spec.entry ?? [gate.p[0], gate.p[2]];
    const p = Object.freeze([x, provider.rideElevation(x, z) + ROAD_Y, z]);
    return [Object.freeze({ id: spec.id, name: spec.name, district: spec.district, courseId: spec.courseId ?? '', p })];
  });
  const result = Object.freeze(items);
  resolvedCourierSites.set(events, result);
  return result;
}

export function courierLandmarkAt(campus, id, mapRevision) {
  return courierLandmarks(campus, undefined, mapRevision).find(site => site.id === id) ?? null;
}

export function nearestCourierLandmark(campus, x, z, maxDist = 42) {
  let best = null, bestD2 = maxDist * maxDist;
  for (const site of courierLandmarks(campus)) {
    const dx = site.p[0] - x, dz = site.p[2] - z, d2 = dx * dx + dz * dz;
    if (d2 < bestD2) { bestD2 = d2; best = site.name; }
  }
  return best;
}

export function defaultExplorerProgress() {
  return { bestStreak: 0, totalDeliveries: 0, discovered: Object.fromEntries(mapDefinitions().map(map => [map.id, []])) };
}

export function readExplorerProgress(storage = bindGameplayProfile().storage) {
  try {
    const raw = JSON.parse(storage?.getItem(COURIER_KEY));
    if (!raw || typeof raw !== 'object') return defaultExplorerProgress();
    const ids = new Set([...mapDefinitions().map(map => map.id), ...Object.keys(raw.discovered ?? {})]);
    const discovered = Object.fromEntries(Array.from(ids, mapId => {
      const names = raw.discovered?.[mapId];
      const values = Array.isArray(names) ? names.filter(name => typeof name === 'string') : [];
      return [mapId, [...new Set(values.map(value => courierProgressId(mapId, value, landmarkSpecs(mapId))))]];
    }));
    return {
      bestStreak: Number.isInteger(raw.bestStreak) && raw.bestStreak >= 0 ? raw.bestStreak : 0,
      totalDeliveries: Number.isInteger(raw.totalDeliveries) && raw.totalDeliveries >= 0 ? raw.totalDeliveries : 0,
      discovered,
    };
  } catch { return defaultExplorerProgress(); }
}

const explorerProfiles = new Map();

function explorerProgressFor(profile) {
  if (!explorerProfiles.has(profile.id)) explorerProfiles.set(profile.id, readExplorerProgress(profile.storage));
  return explorerProfiles.get(profile.id);
}

export const CampusCourier = {
  active: false,
  campus: getActiveCampus(),
  storyOnly: false,
  /** @type {ReturnType<typeof courierLandmarkAt>} */
  target: null,
  orders: [],
  remaining: 0,
  deliveries: 0,
  streak: 0,
  lastLegDist: 0,
  lastCollisionCount: 0,
  penaltyCooldownUntil: 0,
  summaryText: '',
  summaryUntil: 0,
  sessionSeed: null,
  randomFn: null,
  get progress() { return explorerProgressFor(bindGameplayProfile()); },
  set progress(value) { explorerProfiles.set(getGameplayProfileId(), value); },

  activeOrders() {
    if (!this.active) return [];
    if (this.fixedTarget) return this.target ? [this.target] : [];
    return this.orders.length ? this.orders : (this.target ? [this.target] : []);
  },

  nearestOrder(pos, orders = this.orders) {
    if (!orders?.length || !pos) return orders?.[0] ?? null;
    let best = orders[0], bestD2 = Infinity;
    for (const order of orders) {
      const dx = order.p[0] - pos[0], dz = order.p[2] - pos[2], d2 = dx * dx + dz * dz;
      if (d2 < bestD2) { bestD2 = d2; best = order; }
    }
    this.lastLegDist = Math.sqrt(bestD2);
    return best;
  },

  pickBatch(campus, pos, count, excludeIds = [], randomFn = this.randomFn) {
    const sites = courierLandmarks(campus);
    if (!sites.length) return [];
    const excluded = new Set(excludeIds);
    const batch = [];
    while (batch.length < count && excluded.size < sites.length) {
      const candidatePool = sites.filter(site => !excluded.has(site.id));
      if (!candidatePool.length) break;
      const fallbackSeed = `${this.sessionSeed ?? campus}:${Math.round(pos[0] * 10)}:${Math.round(pos[2] * 10)}:${batch.length}:${[...excluded].join(',')}`;
      const progress = this.profile ? explorerProgressFor(this.profile) : this.progress;
      const picked = pickCourierTarget(candidatePool, pos, campus==='bloomsbury'?[]:progress.discovered[campus] ?? [], null,
        randomFn ?? randomSource(courierSeedFor(campus, fallbackSeed)));
      if (!picked || excluded.has(picked.id)) break;
      excluded.add(picked.id);
      batch.push(picked);
    }
    return batch;
  },

  refreshProgress(profileId = getGameplayProfileId()) {
    explorerProfiles.delete(profileId);
    return explorerProgressFor(bindGameplayProfile(profileId));
  },

  saveProgress(profile) {
    try { profile.storage?.setItem(COURIER_KEY, JSON.stringify(explorerProgressFor(profile))); } catch {}
    scheduleSave();
  },

  discoveredCount(campus) {
    return this.progress.discovered[campus]?.length ?? 0;
  },

  pickTarget(campus, pos, excludeId = null, randomFn = this.randomFn) {
    const sites = courierLandmarks(campus);
    if (!sites.length) return null;
    const fallbackSeed = `${this.sessionSeed ?? campus}:${Math.round(pos[0] * 10)}:${Math.round(pos[2] * 10)}:${excludeId ?? ''}`;
    const progress = this.profile ? explorerProgressFor(this.profile) : this.progress;
    const picked = pickCourierTarget(sites, pos, campus==='bloomsbury'?[]:progress.discovered[campus] ?? [], excludeId,
      randomFn ?? randomSource(courierSeedFor(campus, fallbackSeed)));
    if (!picked) return null;
    this.lastLegDist = Math.hypot(picked.p[0] - pos[0], picked.p[2] - pos[2]);
    return picked;
  },

  allowance(rider, target = this.target) {
    const drive = rider?.vehicle === 'bike' ? rider.bike : rider?.tuning;
    const cruise = Math.max(3.6, (drive?.roadSpeed ?? stockBike.roadSpeed) * .65);
    const detour = this.campus === 'shunde' || this.campus === 'shunde2' ? 2.1 : 1.75;
    const climb = Math.max(0, (target?.p?.[1] ?? 0) - (rider?.position?.[1] ?? 0));
    return Math.ceil(Math.max(18, this.lastLegDist / cruise * (detour - Math.min(.15, this.streak * .015)) + climb * .55 + 12));
  },

  /**
   * @param {string} campus
   * @param {readonly number[]} pos
   * @param {unknown} rider
   * @param {{ target?: ReturnType<typeof courierLandmarkAt>, storyOnly?: boolean, profile?: import('../core/gameplay-profiles.js').GameplayProfile,
   * record?: (elapsedMs: number, position: readonly number[], terminal?: boolean) => void,
   * report?: ((status: import('./gameplay-session.js').GameplayStatus, facts: import('./gameplay-session.js').GameplayFields) => void) | null }} [context]
   */
  start(campus = getActiveCampus(), pos = courierRider()?.position, rider = courierRider(),
    { target = null, profile = bindGameplayProfile(), report = null, record, storyOnly = false } = {}) {
    if (!pos || !canRideFreely()) return false;
    // A story may meet the player at a surveyed stop. The race gate can
    // be beyond the junction. Keep the ordinary courier and replay target.
    if (storyOnly && target) {
      const provider = getCampusProvider(campus);
      const node = landmarkSpecs(campus,provider).find(site=>site.id===target.id)?.storyNode;
      const stop = node && provider?.getCampusPlan?.().nodes[node];
      if (stop) {
        const [x,z]=stop;
        target={...target,p:[x,provider.rideElevation(x,z)+ROAD_Y,z]};
      }
    }
    const eventSeed = liveEventSeed() ?? campus;
    this.sessionSeed = `${eventSeed}:${Math.round(pos[0] * 10)}:${Math.round(pos[2] * 10)}`;
    this.randomFn = randomSource(courierSeedFor(campus, this.sessionSeed));
    this.profile = profile;
    const orders = target ? [target] : this.pickBatch(campus, pos, courierMultiOrderRules.maxActiveOrders, [], this.randomFn);
    const picked = target ?? this.nearestOrder(pos, orders);
    if (!picked) return false;
    if (target) this.lastLegDist = Math.hypot(target.p[0] - pos[0], target.p[2] - pos[2]);
    this.active = true;
    this.campus = campus;
    this.orders = orders;
    this.target = picked;
    this.fixedTarget = target?.id ?? null;
    this.storyOnly=storyOnly;
    this.report = report;
    this.record = record;
    this.elapsedMs = 0;
    this.deliveries = 0;
    this.streak = 0;
    this.lastCollisionCount = rider?.collisionCount ?? 0;
    this.penaltyCooldownUntil = 0;
    this.remaining = this.allowance(rider, picked);
    this.summaryText = '';
    this.summaryUntil = 0;
    this.record?.(0,pos);
    playRideSound('go');
    return true;
  },

  stop(showSummary = false, now = performance.now()) {
    if (!this.active) return;
    if (showSummary) {
      const progress = explorerProgressFor(this.profile);
      this.summaryText = `闪送结束 · 完成 ${this.deliveries} 单 · 最高连单 ${progress.bestStreak}`;
      if(this.campus!=='bloomsbury')this.summaryText+=`（探索 ${progress.discovered[this.campus]?.length ?? 0}/${courierLandmarks(this.campus).length || 10}）`;
      this.summaryUntil = now + 4200;
      playRideSound('rejoin');
    }
    this.active = false;
    this.target = null;
    this.orders = [];
    this.remaining = 0;
    this.lastCollisionCount = 0;
    this.penaltyCooldownUntil = 0;
    this.randomFn = null;
    this.profile = null;
    this.fixedTarget = null;
    this.record = undefined;
    const report = this.report;
    this.report = null;
    report?.('cancelled', { reason: 'courier-stopped' });
  },

  tick(dt, rider, campus, now) {
    if (!this.active || !this.target) return;
    if (!canRideFreely() || campus !== this.campus) {
      this.stop(false, now);
      return;
    }
    this.elapsedMs += dt * 1000;
    this.remaining = Math.max(0, this.remaining - dt);

    if (!this.fixedTarget) {
      const collisions = rider?.collisionCount ?? 0;
      const collided = collisions > this.lastCollisionCount;
      this.lastCollisionCount = collisions;
      const jolted = (rider?.contactImpulse ?? 0) >= courierMultiOrderRules.joltThreshold;
      if ((collided || jolted) && this.elapsedMs >= this.penaltyCooldownUntil) {
        const penalty = collided ? courierMultiOrderRules.collisionPenaltySec : courierMultiOrderRules.joltPenaltySec;
        this.remaining = Math.max(0, this.remaining - penalty);
        this.penaltyCooldownUntil = this.elapsedMs + courierMultiOrderRules.penaltyCooldownMs;
        this.summaryText = collided ? `碰撞损耗 −${penalty}s` : `重颠簸损耗 −${penalty}s`;
        this.summaryUntil = now + 2000;
        playRideSound('hazard');
      }
    }

    const activeList = this.activeOrders();
    const delivered = activeList.find(order =>
      Math.hypot(rider.position[0] - order.p[0], rider.position[2] - order.p[2]) <= 7.8 &&
      Math.abs(rider.position[1] - order.p[1]) < 3);
    if (delivered) {
      this.deliveries++;
      this.streak++;
      if (!this.storyOnly) {
        const progress = explorerProgressFor(this.profile);
        progress.totalDeliveries++;
        if (this.streak > progress.bestStreak) progress.bestStreak = this.streak;
        if(campus!=='bloomsbury'){
          const list = progress.discovered[campus] ?? (progress.discovered[campus] = []);
          if (!list.includes(delivered.id)) list.push(delivered.id);
        }
        this.saveProgress(this.profile);
      }
      this.summaryText = `已送达 ${delivered.name}`;
      this.summaryUntil = now + 2200;
      playRideSound('checkpoint');
      if (this.fixedTarget) {
        this.record?.(this.elapsedMs,rider.position,true);
        const facts = { landmarkId: delivered.id, timeMs: this.elapsedMs, mapId: campus };
        const report = this.report;
        this.report = null;
        this.stop(false, now);
        report?.('completed', facts);
        return;
      }
      this.orders = this.orders.filter(order => order.id !== delivered.id);
      const needed = courierMultiOrderRules.maxActiveOrders - this.orders.length;
      if (needed > 0) {
        const exclude = [delivered.id, ...this.orders.map(order => order.id)];
        this.orders.push(...this.pickBatch(campus, rider.position, needed, exclude));
      }
      if (!this.orders.length) {
        this.orders = this.pickBatch(campus, rider.position, courierMultiOrderRules.maxActiveOrders, [delivered.id]);
      }
      this.target = this.nearestOrder(rider.position);
      if (this.target) {
        this.remaining = Math.max(this.remaining + courierMultiOrderRules.streakBonusSec, this.allowance(rider, this.target));
      }
      return;
    }
    if (!this.fixedTarget && this.orders.length > 1) {
      this.target = this.nearestOrder(rider.position);
    }
    this.record?.(this.elapsedMs,rider.position);
    if (this.remaining <= 0) {
      const report = this.report;
      this.report = null;
      this.stop(true, now);
      report?.('failed', { reason: 'courier-timeout' });
    }
  },
};

export function makeCourierBeaconShape() {
  const shape = new Shape();
  shape.tube([0, 0.05, 0], [0, 6.3, 0], 0.28, 0.13, '#59e4b4', 8);
  shape.ellipsoid([0, 6.65, 0], [0.7, 0.78, 0.7], '#f7dd78', 10, 6);
  for (let i = 0; i < 8; i++) {
    const a0 = (i / 8) * TAU, a1 = ((i + 1) / 8) * TAU;
    shape.tube([Math.cos(a0) * 2.8, 0.09, Math.sin(a0) * 2.8], [Math.cos(a1) * 2.8, 0.09, Math.sin(a1) * 2.8], 0.09, 0.09, '#7ff5cb', 6);
  }
  return shape;
}
