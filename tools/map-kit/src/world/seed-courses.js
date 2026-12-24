import { add, clamp, dot, mix, scale } from '../core/math.js';
import { getActiveCampus, worldState } from '../core/state.js';
import { routeRules } from '../data/routes.js';
import { brakingCorners, makeBenchmark } from '../race/course-benchmarks.js';
import { isWeeklySeed, readSeedCode, seedRandom } from '../race/seed-code.js';
import { mapDefinition } from '../data/maps.js';
import { getCampusProvider } from './registry.js';
import { workshopLayout } from './workshop-course.js';
import { seedRoadNetwork } from './road-network.js';
import { referenceCornerScores } from '../replay/replay-core.js';
import { canonicalRouteKey, routeHash } from '../race/route-key.js';
import { weeklyEnvironment } from './environment.js';
import {
  along, courseFrame, joinTrack, makeCourse, offsetVertex, travelTable,
} from './geometry.js';
import { safeToRide, surfaceAt } from './query.js';

export { seedRoadNetwork };

export function networkForCampus(campus, mapRevision) {
  const map = mapDefinition(campus, mapRevision);
  if (!map?.workshop) return null;
  const buildNetwork = getCampusProvider(campus, map.mapRevision)?.buildNetwork;
  if (typeof buildNetwork !== 'function') return null;
  const network = buildNetwork();
  // Workshop routes use a longer limit than deterministic seed generation.
  network.maximum = routeRules.maxWorkshopLength;
  network.revision = map.workshop.revision;
  return network;
}

function publishedLayout(sections, network) {
  const first = sections[0], last = sections.at(-1);
  if (!first) return null;
  const approach = network.approach;
  const loop = first.from === last.to;
  const starts = [];
  let stitched = joinTrack(sections, starts);
  if (approach && loop) {
    // Join the closing bend the same way as the interior junctions. The lap
    // begins in the middle of that bend, with the launch on the incoming leg.
    const wrappedStarts = [];
    const wrapped = joinTrack([last, ...sections, first], wrappedStarts);
    const seam = wrappedStarts[1] - 4;
    stitched = travelTable(wrapped.rows.slice(seam, wrappedStarts.at(-1) - 3).map(row => row.p), stitched.width);
    for (let i = 1; i < starts.length; i++) starts[i] = wrappedStarts[i + 1] - seam;
  }
  if (!stitched.length || stitched.length < network.minimum || stitched.length > network.maximum) return null;
  const inset = approach && !loop ? approach.gateInset : 0;
  const end = stitched.length - inset;
  const path = inset ? travelTable([
    along(stitched, inset),
    ...stitched.rows.filter(row => row.distance > inset && row.distance < end).map(row => row.p),
    along(stitched, end),
  ], stitched.width) : stitched;
  const gateHalfWidth = network.gateHalfWidth;
  const spec = [[0, first.from, gateHalfWidth?.(first)]];
  for (let i = 1; i < starts.length; i++) {
    const row = stitched.rows[starts[i]];
    if (row && row.distance > inset && row.distance < end) {
      const half = gateHalfWidth ? Math.min(gateHalfWidth(sections[i - 1]), gateHalfWidth(sections[i])) : undefined;
      spec.push([row.distance - inset, sections[i].name ?? sections[i].to, half]);
    }
  }
  spec.push([path.length, last.to, gateHalfWidth?.(last)]);
  const front = approach && courseFrame(stitched, loop ? end - approach.rollIn : inset - approach.rollIn);
  const back = approach && courseFrame(stitched, loop ? approach.rollIn : end + approach.rollIn);
  return {path,forward:spec,front,back,gateStations:network.gateStations};
}

// Published seeds must keep their original road seams and timing stations.
export function makeNetworkCourse(route, network = networkForCampus(route?.campus, route?.mapRevision), publishedSeed = false) {
  if (!route || !network || !Array.isArray(route.edges) || !route.edges.length) return null;
  const sections = route.edges.map(ref=>network.edgeById?.(ref.id,ref.direction));
  if (sections.some(edge=>!edge)) return null;
  const first=sections[0],last=sections.at(-1);
  const layout = network.approach && !publishedSeed ? workshopLayout(sections,network) : publishedLayout(sections,network);
  if (!layout) return null;
  const {path,forward:spec,front,back}=layout;
  const startName = network.endpoints[first.from] ?? network.roadNames?.[first.from] ?? first.from;
  const finishName = network.endpoints[last.to] ?? network.roadNames?.[last.to] ?? last.to;
  spec[0][1]=startName;
  spec.at(-1)[1]=finishName;
  const provider = getCampusProvider(route.campus, route.mapRevision);
  const cityAccess = provider?.requiresCityAccess?.(path) ?? false;
  const id = `network-${routeHash(canonicalRouteKey(route))}`;
  const event = makeCourse(id, `道路路线 · ${startName} → ${finishName}`,
    `${startName} → ${finishName} · ${Math.round(path.length)} 米`, path, spec, path.length,
    { absolute: true, campus: route.campus, mapRevision: route.mapRevision, cityAccess, gateStations: layout.gateStations,
      flyover:sections.some(e=>network.elevated?.(e)), thresholds: [.965, 1.11, 1.29] });
  event.networkRevision = route.networkRevision;
  event.networkEdges = route.edges.map(edge => ({ ...edge }));
  if (layout.reverse) event.reverseWorkshopGates = layout.reverse;
  if (front && back) {
    event.networkApproach = {
      forward: { spawn: front.p, heading: Math.atan2(front.f[2], front.f[0]) },
      reverse: { spawn: back.p, heading: Math.atan2(-back.f[2], -back.f[0]) },
    };
    Object.assign(event, event.networkApproach.forward);
  }
  // Network edge order is the canonical forward path.  The resolver applies
  // the requested direction and lap variant through course-variants.js.
  event.variant = { direction: 'forward', laps: 1 };
  event.corners = brakingCorners(event);
  event.benchmark = makeBenchmark(event);
  event.benchmark.corners = referenceCornerScores(event, event.benchmark);
  event.medalTimes = Object.fromEntries(['gold', 'silver', 'bronze'].map((name, i) =>
    [name, Math.round(event.benchmark.time * event.thresholds[i] / 10) * 10]));
  provider?.refineCourse?.(event);
  return event;
}
const loadedSeedNetworks = new Map();

export function viableSeedTrack(path, network, campus = getActiveCampus()) {
  if (path.length < network.minimum || path.length > network.maximum) return false;
  const access = Boolean(network.cityAccess);
  const seedGrade = getCampusProvider(campus)?.seedGrade;
  const clear = (x, z) => safeToRide(x, z, access, false, campus) && surfaceAt(x, z, access, campus);
  const start = courseFrame(path, 0), finish = courseFrame(path, path.length);
  for (const [frame, offset] of [[start, -5.2], [start, -2.6], [finish, .8]]) {
    const [x, , z] = add(frame.p, scale(frame.f, offset));
    if (!clear(x, z)) return false;
  }
  const occupied = new Map();
  for (let distance = 0; distance < path.length; distance += 2.4) {
    const frame = courseFrame(path, distance), [x, , z] = frame.p;
    const grade = seedGrade ? Math.abs(seedGrade(x, z, frame.f[0], frame.f[2])) : 0;
    const turn = dot(courseFrame(path, distance - 2.8).f, courseFrame(path, distance + 2.8).f);
    if (turn < -.31 || grade > .149 || turn < .66 && grade > .082) return false;
    const a = Math.floor(x / 3), b = Math.floor(z / 3);
    for (let i = a - 1; i <= a + 1; i++) for (let j = b - 1; j <= b + 1; j++) {
      const nearby = occupied.get(i + ',' + j) ?? [];
      if (nearby.some(p => distance - p.distance > 15 && Math.hypot(x - p.x, z - p.z) < 2.9)) return false;
    }
    const key = a + ',' + b;
    if (!occupied.has(key)) occupied.set(key, []);
    occupied.get(key).push({ x, z, distance });
  }
  for (let distance = 0; distance <= path.length; distance += .75) {
    const frame = courseFrame(path, distance);
    for (const offset of [-.48, .48]) {
      const [x, , z] = offsetVertex(frame, offset, 0);
      const deck = network.deckAligned?.(frame.f,x,z) && network.deckAt(x,z)!=null;
      if (!deck && !clear(x, z)) return false;
    }
  }
  return clear(finish.p[0], finish.p[2]);
}

export function searchSeedTrack(network, random, campus = getActiveCampus()) {
  const { points, edges, endpoints, minimum, maximum } = network;
  const targets = Object.keys(endpoints);
  const separation = (a, b) => Math.hypot(points[a][0] - points[b][0], points[a][1] - points[b][1]);
  for (let attempt = 0; attempt < 24; attempt++) {
    const start = targets[Math.floor(random() * targets.length)];
    const goals = targets.filter(node => separation(node, start) > minimum * .45);
    if (!goals.length) continue;
    const goal = goals[Math.floor(random() * goals.length)];
    const visited = new Set([start]), route = [];
    const preferredLength = mix(minimum, maximum, .21 + random() * .53);
    let budget = 340, checks = 0;
    function visit(node, length) {
      if (--budget < 0 || checks >= 7 || length + separation(node, goal) > maximum + 16) return null;
      if (node === goal) {
        if (route.length < 4 || length < minimum) return null;
        checks++;
        const starts = [], path = joinTrack(route, starts);
        if (viableSeedTrack(path, network, campus)) return { path, route: route.slice(), starts, start, goal };
        return null;
      }
      if (route.length >= 22) return null;
      const previous = route.at(-1);
      const options = edges.get(node).filter(edge => !edge.workshopOnly && !visited.has(edge.to) &&
        (!previous || dot(previous.exit, edge.entry) > -.57));
      const pull = length + separation(node, goal) > preferredLength ? 1.32 : .22;
      const choices = options.map(edge => ({ edge, score: random() + pull * separation(edge.to, goal) / minimum }));
      choices.sort((a, b) => a.score - b.score);
      for (const { edge } of choices) {
        route.push(edge);
        visited.add(edge.to);
        const candidate = visit(edge.to, length + edge.span);
        if (candidate) return candidate;
        visited.delete(edge.to);
        route.pop();
      }
      return null;
    }
    const course = visit(start, 0);
    if (course) return course;
  }
  return null;
}

export function straightGateDistance(path, target, minDist, maxDist) {
  let bestDist = clamp(target, minDist, maxDist), bestScore = -Infinity;
  const lo = Math.max(minDist, target - 30);
  const hi = Math.min(maxDist, target + 30);
  for (let d = lo; d <= hi; d += 2) {
    const f0 = courseFrame(path, d).f;
    let minDot = 1;
    for (const step of [-10, -5, 5, 10]) {
      const q = clamp(d + step, 0, path.length);
      minDot = Math.min(minDot, dot(f0, courseFrame(path, q).f));
    }
    const score = minDot - Math.abs(d - target) * 0.003;
    if (score > bestScore) { bestScore = score; bestDist = d; }
  }
  return bestDist;
}

export function makeSeedCourse(code, campus, mapRevision) {
  const map = mapDefinition(campus, mapRevision);
  if (!map?.seed || readSeedCode(code, campus, map.mapRevision) !== code) return null;
  const provider = getCampusProvider(campus, map.mapRevision);
  if (provider?.makeSeedCourse) return provider.makeSeedCourse(code);
  if (provider?.getSeedRoutes) {
    const pool = provider.getSeedRoutes(), random = seedRandom(code);
    const selection = Math.floor(random() * pool.length * 2);
    const ids = pool[selection % pool.length];
    if (!ids?.length) return null;
    const direction = selection < pool.length ? 1 : -1;
    const refs = direction === 1 ? ids : [...ids].reverse();
    const generated = makeNetworkCourse({
      campus, mapRevision:map.mapRevision, source:'network', networkRevision:map.workshop?.revision,
      variant:{direction:'forward',laps:1}, edges:refs.map(id=>({id,direction})),
    }, undefined, true);
    if (!generated) return null;
    delete generated.networkRevision;
    delete generated.networkEdges;
    const environment = weeklyEnvironment(code);
    return Object.assign(generated,{ id:'seed-' + code, seed:code, environment, name:(environment ? '每周挑战 ' : '种子赛 ') + code });
  }
  const current = mapDefinition(campus);
  const buildNetwork = provider?.buildNetwork;
  if (map !== current || !buildNetwork || getActiveCampus() !== campus) return null;
  const key = campus + '@' + map.mapRevision;
  if (!loadedSeedNetworks.has(key)) loadedSeedNetworks.set(key, buildNetwork());
  const network = loadedSeedNetworks.get(key);
  let candidate = searchSeedTrack(network, seedRandom(code), campus);
  const weekly = isWeeklySeed(code);
  if (weekly && !candidate) candidate = searchSeedTrack(network, seedRandom(readSeedCode('326', campus)), campus);
  if (!candidate) return null;
  const { path, route, starts, start, goal } = candidate;
  const startName = network.endpoints[start], goalName = network.endpoints[goal];
  const spec = [[0, startName]], count = Math.max(3, Math.round(path.length / 112));
  let prevDist = 0;
  for (let i = 1; i <= count; i++) {
    const raw = path.length * i / (count + 1);
    const minAllowed = Math.max(prevDist + 45, 45);
    const maxAllowed = Math.max(minAllowed, path.length - (count - i + 1) * 45);
    const distance = straightGateDistance(path, raw, minAllowed, maxAllowed);
    prevDist = distance;
    let part = 0;
    while (part < starts.length - 1 && path.rows[starts[part + 1]].distance <= distance) part++;
    spec.push([distance, route[part].name]);
  }
  spec.push([path.length, goalName]);
  const cityAccess = provider?.requiresCityAccess?.(path) ?? false;
  const event = makeCourse('seed-' + code, (weekly ? '每周挑战 ' : '种子赛 ') + code,
    startName + ' → ' + goalName + ' · ' + Math.round(path.length) + ' 米', path, spec, path.length,
    { absolute: true, campus, cityAccess, flyover:route.some(e=>network.elevated?.(e)), thresholds: [.965, 1.11, 1.29] });
  event.seed = code;
  event.environment = weekly ? weeklyEnvironment(code) : null;
  event.corners = brakingCorners(event);
  event.benchmark = makeBenchmark(event);
  event.benchmark.corners = referenceCornerScores(event, event.benchmark);
  event.medalTimes = Object.fromEntries(['gold', 'silver', 'bronze'].map((name, i) =>
    [name, Math.round(event.benchmark.time * event.thresholds[i] / 10) * 10]));
  provider?.refineCourse?.(event);
  return event;
}

worldState.hooks.makeSeedCourse = makeSeedCourse;

export function availableCourses(campus) {
  const list = [...(worldState.coursesByCampus?.[campus] ?? [])];
  for (const extra of [worldState.customCourses?.[campus], worldState.seedCourses?.[campus]]) {
    if (extra && !list.some(item => item.id === extra.id)) list.push(extra);
  }
  return list;
}
