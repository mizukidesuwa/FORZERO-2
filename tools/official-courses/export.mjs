// @ts-check
// node tools/official-courses/export.mjs [--check]
import assert from 'node:assert/strict';
import { mkdir, readFile, writeFile } from 'node:fs/promises';
import { join, resolve } from 'node:path';
import '../../../FORZERO-6/src/world/bundled-maps.js';
import { ROAD_Y } from '../../../FORZERO-6/src/core/math.js';
import { mapDefinitions } from '../../../FORZERO-6/src/data/maps.js';
import { courseVariantRules, MEDAL_LABELS, recordRules } from '../../../FORZERO-6/src/data/race.js';
import { courseIsLoop, courseSupportsReverse } from '../../../FORZERO-6/src/race/course-rules.js';
import { courseMedalThresholds, medalName, vehicleBenchmark } from '../../../FORZERO-6/src/race/records.js';
import { plannedSpeed } from '../../../FORZERO-6/src/world/geometry.js';
import { createWorldQuery } from '../../../FORZERO-6/src/world/query.js';
import { resolveRouteRef, routeRefForCourse } from '../../../FORZERO-6/src/world/route-resolver.js';
import { coursesByCampus } from '../../../FORZERO-6/src/world/scene-builder.js';
import { makeNetworkCourse, networkForCampus } from '../../../FORZERO-6/src/world/seed-courses.js';
import { designedCourses } from './designed.mjs';

const root = resolve(import.meta.dirname, '../../assets/maps');
const check = process.argv[2] === '--check';
assert.equal(process.argv.length, check ? 3 : 2, 'Usage: node tools/official-courses/export.mjs [--check]');
assert.deepEqual(courseVariantRules.laps, [1, 2, 3]);
assert.equal(courseVariantRules.loopTolerance, .6);
assert.equal(recordRules.minTime, 4000);

/** @param {string} label */
function display(label) {
  return label.replace(/\s*[·•‧・∙⋅／/]+\s*/gu, ' ').trim();
}

/** @param {any} event @param {'bike'|'trail'} vehicle */
function targets(event, vehicle) {
  const { run } = vehicleBenchmark(event, vehicle);
  const thresholds = courseMedalThresholds(event, vehicle);
  assert.equal(run.splits.length, event.gates.length);
  assert.equal(run.splits.at(-1), run.time);
  for (const tier of /** @type {const} */ (['author', 'gold', 'silver', 'bronze'])) {
    assert.equal(medalName(event, thresholds[tier], vehicle), MEDAL_LABELS[tier]);
  }
  return { benchmark: run.time, ...thresholds, splits: run.splits };
}

/** @param {any} base @param {ReturnType<typeof createWorldQuery>} world
 * @param {'forward'|'reverse'} direction @param {number} laps */
function variant(base, world, direction, laps) {
  const ref = routeRefForCourse(base, { direction, laps });
  assert.ok(ref);
  const resolved = resolveRouteRef(ref.code, { coursesByCampus, networkFor: networkForCampus, makeNetworkCourse });
  assert.ok(resolved && resolved.route.source === (base.networkRevision ? 'network' : 'fixed') && resolved.code === ref.code);
  const { event, code } = resolved;
  assert.equal(event.gates.length, (base.gates.length - 1) * laps + 1);
  const gates = event.gates.map(/** @param {any} g */ g => {
    // The native gate uses an axis in XZ, a symmetric span and road-relative height.
    assert.equal(g.minCross ?? -g.half, -g.half);
    assert.equal(g.maxCross ?? g.half, g.half);
    assert.ok(Math.abs(g.p[1] - ROAD_Y) < 1e-9 && Math.abs(g.f[1]) < 1e-9);
    return { name: display(g.name), x: g.p[0], z: g.p[2], fx: g.f[0], fz: g.f[2],
      half: g.half, rise: g.rise, distance: g.distance,
      height: world.courseGround(event, g.p, g.rise, g.f)[1] };
  });
  const name = base.networkRevision
    ? [base.name, direction === 'reverse' && '反向', laps > 1 && laps + ' 圈'].filter(Boolean).join(' ')
    : display(event.name);
  return { code, direction, laps, name, length: event.length,
    spawn: world.courseGround(event, event.spawn), heading: event.heading,
    gates, bike: targets(event, 'bike'), trail: targets(event, 'trail') };
}

/** @param {any} base @param {ReturnType<typeof createWorldQuery>} world */
function snapshot(base, world) {
  const loop = courseIsLoop(base);
  const supportsReverse = courseSupportsReverse(base);
  const variants = [];
  for (const laps of loop ? courseVariantRules.laps : [1]) {
    variants.push(variant(base, world, 'forward', laps));
    if (supportsReverse) variants.push(variant(base, world, 'reverse', laps));
  }
  // As in the workshop, only the overview is decimated. All variants use the same road.
  const preview = [];
  for (const [i, row] of base.path.rows.entries()) {
    if (row.distance >= base.length) break;
    if (i % 5 === 0) preview.push([row.p[0], row.p[2]]);
  }
  const finish = base.gates.at(-1).p;
  preview.push([finish[0], finish[2]]);
  return { id: base.id, loop, supportsReverse, preview, variants };
}

/** @param {string} path @param {unknown} value */
async function save(path, value) {
  const body = JSON.stringify(value, (key, value) => {
    assert.ok(typeof value !== 'number' || Number.isFinite(value), key);
    return value;
  }) + '\n';
  if (check) {
    const saved = await readFile(path, 'utf8');
    if (saved !== body) {
      let i = 0;
      while (saved[i] === body[i]) ++i;
      assert.fail(path + ' differs at character ' + i + ', expected ' + body.slice(i, i + 60)
        + ', got ' + saved.slice(i, i + 60));
    }
  } else {
    await mkdir(resolve(path, '..'), { recursive: true });
    await writeFile(path, body);
  }
}

/** @type {Map<string,string>} */
const designedIds = new Map();
for (const { id: campus, mapRevision, fixedCourses } of mapDefinitions()) {
  const world = createWorldQuery(campus, mapRevision);
  assert.ok(world.available);
  const bases = coursesByCampus[campus];
  assert.deepEqual(bases.map(/** @param {any} base */ base => base.id), fixedCourses);
  const courses = bases.map(/** @param {any} base */ base => snapshot(base, world));
  await save(join(root, campus, 'official.json'), { version: 1, campus, mapRevision, courses });
  console.log(check ? 'Checked' : 'Exported', campus, mapRevision, courses.length, 'courses',
    courses.flatMap(/** @param {ReturnType<typeof snapshot>} course */ course => course.variants).length, 'variants');
  const designed = designedCourses(campus, mapRevision).map(({ id, event }) => {
    const course = snapshot(event, world);
    for (const v of course.variants) designedIds.set(v.code, id);
    return { ...course, id };
  });
  if (designed.length) {
    await save(join(root, campus, 'designed.json'), { version: 1, campus, mapRevision, courses: designed });
    for (const course of designed) console.log(course.id, course.variants[0].length, 'm', course.variants.length, 'variants');
  }
}

// Unabridged centerline and speed plan for the keyboard driver. Not a runtime asset.
const rides = [
  'R1.tai-tam-tuk.f.pumping-station-flyover.forward.1',
  'R1.tai-tam-tuk.f.pumping-station-flyover.reverse.1',
  'R1.zzu.f.meihu.forward.2',
  'R1.zzu.f.meihu.reverse.3',
  ...designedIds.keys(),
].map(code => {
  const ref = resolveRouteRef(code, { coursesByCampus, networkFor: networkForCampus, makeNetworkCourse });
  assert.ok(ref && ref.code === code);
  const { event, route: { campus, id, variant: { direction, laps } } } = ref;
  const rows = event.path.rows.map(/** @param {any} row */ row =>
    [row.p[0], row.p[2], row.distance, plannedSpeed(event, row.distance + .65)]);
  assert.equal(event.length, rows.at(-1)[2]);
  return { campus, id: designedIds.get(code) ?? id, designed: designedIds.has(code),
    code, reverse: direction === 'reverse', laps, rows };
});
await save(resolve(import.meta.dirname, '../../build/official-courses/ride.json'), rides);
