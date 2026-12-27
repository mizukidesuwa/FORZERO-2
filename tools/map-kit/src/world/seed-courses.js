import { routeRules } from '../data/routes.js';
import { initCourseBenchmarks } from '../race/course-benchmarks.js';
import { mapDefinition } from '../data/maps.js';
import { getCampusProvider } from './registry.js';
import { workshopLayout } from './workshop-course.js';
import { canonicalRouteKey, routeHash } from '../race/route-key.js';
import { along, courseFrame, joinTrack, makeCourse, travelTable } from './geometry.js';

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
  initCourseBenchmarks([event]);
  provider?.refineCourse?.(event);
  return event;
}
