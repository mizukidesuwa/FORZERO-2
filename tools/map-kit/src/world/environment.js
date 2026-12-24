import { ROAD_Y, TAU, UP, mix } from '../core/math.js';
import { Shape } from '../core/shape.js';
import { getActiveCampus, getPreferences, worldState } from '../core/state.js';
import { knownWeather, rideWeather } from '../data/weather.js';
import { isWeeklySeed } from '../race/seed-code.js';
import { getActiveWeatherId } from './weather.js';
import { courseFrame } from './geometry.js';
import { createWorldQuery, rideElevation } from './query.js';
import { createSpatialGrid } from './spatial-grid.js';
import { createRideEnvironment, knownWindMode, makeCustomWind } from './ride-environment.js';
import { sessionSeed } from '../data/traffic-session.js';
import { raceTrafficTime,liveTraffic,liveTide } from './traffic.js';

import { WEEKLY_WEATHERS, WIND_LABELS, puddleCourseStations, puddleRadius } from '../data/environment.js';
import { windPhysics } from '../data/surfaces.js';

export { WEEKLY_SEED_PATTERN, WEEKLY_WEATHERS, WIND_LABELS } from '../data/environment.js';
export { knownWindMode, makeCustomWind } from './ride-environment.js';

const puddleCache = new Map();
const puddleGridCache = new Map();

export function clearPuddleCache() {
  puddleCache.clear();
  puddleGridCache.clear();
}

export function rainPuddleSites(campus, coursesMap = worldState.coursesByCampus) {
  if (puddleCache.has(campus)) return puddleCache.get(campus);
  const sites = [];
  for (const [id, ...stations] of puddleCourseStations[campus] ?? []) {
    const path = coursesMap?.[campus]?.find(event => event.id === id)?.path;
    if (!path) continue;
    for (const fraction of stations) {
      const { p: [x, , z] } = courseFrame(path, path.length * fraction);
      const r = puddleRadius.base + (sites.length % puddleRadius.repeats) * puddleRadius.spread;
      sites.push({ x, z, r, r2: r * r });
    }
  }
  puddleCache.set(campus, sites);
  const grid = createSpatialGrid(32);
  for (const site of sites) grid.add(site, site.x, site.z, site.r);
  puddleGridCache.set(campus, grid);
  return sites;
}

export function rainPuddleAt(campus, x, z, rain) {
  if (!rain) return false;
  rainPuddleSites(campus);
  return (puddleGridCache.get(campus)?.query(x, z, puddleRadius.spread + puddleRadius.base) ?? [])
    .some(site => (x - site.x) ** 2 + (z - site.z) ** 2 <= site.r2);
}

export function rainPuddleShape(campus) {
  const shape = new Shape();
  const segments = 12;
  for (const { x, z, r } of rainPuddleSites(campus)) {
    const vertex = (dx, dz, offset = 0) => [x + dx, rideElevation(x + dx, z + dz, campus) + ROAD_Y + .007 + offset, z + dz];
    const center = vertex(0, 0, .001);
    const seed = Math.abs(Math.sin(x * .37 + z * .71));
    const tone = seed > .5 ? '#4c5960' : '#455158';
    const inner = [];
    const outer = [];
    for (let i = 0; i < segments; i++) {
      const a = i * TAU / segments;
      const ca = Math.cos(a), sa = Math.sin(a);
      const organic = .86 + .12 * Math.sin(i * 2.1 + x * .45) + .06 * Math.cos(i * 3.4 - z * .35);
      const ir = r * organic;
      const or = ir + .26;
      const ou = or / r;
      inner.push({ p: vertex(ca * ir, sa * ir, .001), uv: [ca * organic, sa * organic] });
      outer.push({ p: vertex(ca * or, sa * or, 0), uv: [ca * ou, sa * ou] });
    }
    const pushTri = (a, b, c, uvA, uvB, uvC) => {
      shape.triangle(a, b, c, tone, UP, [uvA, uvB, uvC]);
    };
    for (let i = 0; i < segments; i++) {
      const next = (i + 1) % segments;
      const i0 = inner[i], i1 = inner[next];
      const o0 = outer[i], o1 = outer[next];
      pushTri(center, i1.p, i0.p, [0, 0], i1.uv, i0.uv);
      pushTri(i0.p, i1.p, o1.p, i0.uv, i1.uv, o1.uv);
      pushTri(i0.p, o1.p, o0.p, i0.uv, o1.uv, o0.uv);
    }
  }
  return shape;
}

export function weeklyEnvironment(seedCode) {
  if (!isWeeklySeed(seedCode)) return null;
  let h = 2166136261 >>> 0;
  for (let i = 0; i < seedCode.length; i++) {
    h ^= seedCode.charCodeAt(i);
    h = Math.imul(h, 16777619) >>> 0;
  }
  const weather = WEEKLY_WEATHERS[h % WEEKLY_WEATHERS.length];
  const dirIdx = (h >>> 3) & 7;
  const angle = dirIdx * (Math.PI / 4);
  const speed = Number((1.0 + ((h >>> 6) % 15) * 0.1).toFixed(1));
  return {
    seed: seedCode,
    weather,
    angle,
    vector: [Math.cos(angle), Math.sin(angle)],
    speed,
    label: WIND_LABELS[dirIdx],
    grade: speed < 1.6 ? '1级风' : '2级风',
  };
}

/**
 * @param {import('./ride-environment.js').RideEnvironmentCourse} event
 * @param {Parameters<typeof createRideEnvironment>[3]} [raceTraffic]
 * @param {Parameters<typeof createRideEnvironment>[4]} [options]
 */
export function captureRideEnvironment(event, raceTraffic = null, options = {}) {
  const prefs=getPreferences();
  const input=prefs?.traffic==='auto'?{...prefs,traffic:isWeeklySeed(event.seed)?'standard':liveTraffic('auto')}:prefs;
  const environment=createRideEnvironment(event, input, worldState.onlineRoom?.state ?? null, raceTraffic, options);
  if (raceTraffic || worldState.onlineRoom || isWeeklySeed(event.seed) || environment.trafficMode==='off') return environment;
  return Object.freeze({...environment,trafficSeed:sessionSeed(liveTide(),0)});
}

export function gustWind(base, clock, seed, mode) {
  if (!base || knownWindMode(mode) === 'steady') return base;
  const text = String(seed ?? 0);
  let hash = 2166136261;
  for (let i = 0; i < text.length; i++) hash = Math.imul(hash ^ text.charCodeAt(i), 16777619);
  const phase = (hash >>> 0) / 4294967296 * TAU;
  const t = Number.isFinite(clock) ? clock : 0;
  const { gust } = windPhysics;
  const a = Math.sin(t * gust.frequencyA + phase), b = Math.sin(t * gust.frequencyB + phase * gust.phaseB);
  const angle = base.angle + (gust.angleMixB * b + gust.angleMixA * a) * Math.PI / gust.angleDivisor;
  return { ...base, angle, vector: [Math.cos(angle), Math.sin(angle)], speed: base.speed * (1 + gust.strengthA * a + gust.strengthB * b) };
}

export function shelteredWind(wind, rider, dt, worldQuery = null) {
  if (!wind) {
    rider.windExposure = 1;
    return null;
  }
  const query = worldQuery ?? createWorldQuery(getActiveCampus());
  const campus = query.campus;
  const [x, y, z] = rider.position, [dx, dz] = wind.vector;
  const { shelter } = windPhysics;
  const sheltered = shelter.distances.some(distance => {
    const px = x - dx * distance, pz = z - dz * distance;
    return query.buildingAt(px, pz, 0, y + shelter.wallClearance) || query.cityWallAt(px, pz, y + shelter.wallClearance) ||
      ((campus === 'shunde' || campus === 'shunde2') && query.rideElevation(px, pz) > y + shelter.terrainClearance);
  });
  rider.windExposure = mix(rider.windExposure ?? 1, sheltered ? shelter.exposure : 1, 1 - Math.exp(-shelter.response * dt));
  return { ...wind, speed: wind.speed * rider.windExposure };
}

export function activeWind(raceObj = worldState.race, clock = raceObj ? raceTrafficTime(raceObj) : 0) {
  const frozen = raceObj?.rideEnvironment;
  if (frozen) return gustWind(frozen.wind, clock, frozen.windSeed, frozen.windMode);
  const room = worldState.onlineRoom;
  if (room) {
    const st = room.state;
    const w = knownWeather(st?.weather);
    return gustWind(makeCustomWind(st?.windSpeed ?? 0, st?.windDir ?? 0, w), clock, st?.round?.windSeed ?? st?.windSeed, st?.round?.windMode ?? st?.windMode);
  }
  if (raceObj?.event?.environment) {
    const environment = raceObj.event.environment;
    return gustWind(environment, clock, environment.seed, 'gust');
  }
  const prefs = getPreferences();
  if (prefs?.windSpeed > 0) {
    const w = getActiveWeatherId() ?? prefs.weather;
    return gustWind(makeCustomWind(prefs.windSpeed, prefs.windDir ?? 0, w ?? 'day'), clock,
      getActiveCampus(), prefs.windMode);
  }
  return null;
}

export function windEffectLabel(raceObj, label = text => text) {
  const wind = activeWind(raceObj);
  if (!wind || !raceObj?.rider) return '';
  const along = Math.cos(raceObj.rider.heading) * wind.vector[0] + Math.sin(raceObj.rider.heading) * wind.vector[1];
  const rel = along > 0.35 ? '顺风' : along < -0.35 ? '逆风' : '侧风';
  const exposure = raceObj.rider.windExposure ?? 1;
  const speed = (wind.speed * exposure).toFixed(1);
  const shelter = exposure < .70 ? ' ' + label('背风') : '';
  const direction = `${label(wind.label)} ${speed}m/s ${label(rel)}${shelter}`;
  if (wind.custom) return direction;
  const weatherName = label(rideWeather[wind.weather]?.name ?? wind.weather);
  return `${weatherName} ${direction}`;
}
