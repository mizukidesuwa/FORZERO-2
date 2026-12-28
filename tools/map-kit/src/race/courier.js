// Static landmarks and marker geometry for the asset exporters.
import { ROAD_Y, TAU } from '../core/math.js';
import { Shape } from '../core/shape.js';
import { COURIER_SITE_SPECS } from '../data/courier-sites.js';
import { getCampusProvider } from '../world/registry.js';

const resolvedCourierSites = new WeakMap();

function landmarkSpecs(campus, provider = getCampusProvider(campus)) {
  return provider?.courierSites ?? COURIER_SITE_SPECS[campus] ?? [];
}

/** @returns {readonly {id:string,name:string,district:string,courseId:string,p:readonly number[]}[]} */
export function courierLandmarks(campus, coursesMap, mapRevision) {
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
