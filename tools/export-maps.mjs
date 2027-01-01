// @ts-check
import assert from 'node:assert/strict';
import {bakeContent} from './bake-content.mjs';
import { mkdir, readFile, rename, writeFile } from 'node:fs/promises';
import { join, resolve } from 'node:path';
import {clearAthletics,pruneDecks} from './roadside/clearance.mjs';
import {measureStems} from './roadside/trunks.mjs';
import {buildEllipsePolyLot} from './roadside/rock-colliders.mjs';
import { encodeProps } from './roadside/props.mjs';
import { fixPalmTips } from './roadside/palms.mjs';
import { expandPuddleOuterRing } from './roadside/puddles.mjs';
import { dressReservoir } from './roadside/reservoir.mjs';
import { intakeGallery, outerBay } from './roadside/tai-tam-bay.mjs';
import { waterworksGarden } from './roadside/waterworks.mjs';
import { buildShoreBank, buildShoreWater } from './roadside/shore.mjs';

import './map-kit/src/world/bundled-maps.js';
import { CITY_ASPHALT, ROAD_Y, clamp, lerpPoint, mix } from './map-kit/src/core/math.js';
import { setActiveCampus } from './map-kit/src/core/state.js';
import { mapColliderMargin } from './map-kit/src/data/map-authoring.js';
import { campusGeometry } from './map-kit/src/data/campus-survey.js';
import { shundeSummitStyle, groundCover as coverLayout } from './map-kit/src/data/map-assets.js';
import { shunde2Road } from './map-kit/src/data/shunde2-road.js';
import { flyoverClearance } from './map-kit/src/data/traffic.js';
import { rainPuddleShape, rainPuddleSites } from './map-kit/src/world/environment.js';
import { buildRidingScene } from './map-kit/src/world/scene-builder.js';
import {
  along, campusFixtures, campusFootprint, courseFrame, foliage, indexStreets, lampSites, masonry, pavement,
  road, scenery, street, streetCell, streetGapSquared, terrain, treeSites, urban, water,
} from './map-kit/src/world/geometry.js';
import { getCampusProvider } from './map-kit/src/world/registry.js';
import { createMapPackageScene } from './map-kit/src/world/map-package-scene.js';
import { validateMapPackage } from './map-kit/src/world/map-package-format.js';
import { campusLayout } from './map-kit/src/world/maps/campuses/layout.js';
import { ridgelines } from './map-kit/src/render/ridgelines.js';
import { sculptFoliageShape } from './map-kit/src/render/foliage-sculpt.js';
import { groundCoverPixels } from './map-kit/src/render/ground-cover.js';
import { readShapeGeometry } from './map-kit/src/core/shape.js';
import { FRONT, makeRider, REAR, TYRE_RADIUS } from './map-kit/src/ride/models.js';
import { mapDefinition } from './map-kit/src/data/maps.js';

import {
  mountainIsGravel, parkWaterPoly, parkWidth,
} from './map-kit/src/world/maps/shunde.js';
import {
  guihaiWalk, mountainRoads, orchidIslandRim, parkBounds, parkHills, parkPath,
  parkPavilion, parkTower, pavilionRim, pavilionWalk, shundeHighRiskShortcuts,
} from './map-kit/src/world/maps/shunde/layout.js';
import { summitCenter } from './map-kit/src/world/maps/shunde/overlook.js';

import { park2WidthAt } from './map-kit/src/world/maps/shunde2.js';
import {
  park2Bounds, park2BridgePath, park2CanalPoly, park2LakePoly, park2LocalRoads,
  park2Path, park2RoadDistance, park2WestWalk,
} from './map-kit/src/world/maps/shunde2/layout.js';

import * as bData from './map-kit/src/data/bloomsbury.js';
import { terrainGrid as bTerrainGrid } from './map-kit/src/data/bloomsbury-altitude.js';
import { stations as bStations } from './map-kit/src/data/bloomsbury-stations.js';
import { makeLayout as makeBloomsburyLayout } from './map-kit/src/world/maps/bloomsbury-layout.js';
import { elevation as bElevation } from './map-kit/src/world/maps/bloomsbury-terrain.js';

import * as yData from './map-kit/src/data/yuehai.js';
import { cityObstacles } from './map-kit/src/data/yuehai-city.js';
import { campusFixtures as yCampusFixtures } from './map-kit/src/world/maps/yuehai-gates.js';
import { makeLayout as makeYuehaiLayout } from './map-kit/src/world/maps/yuehai-layout.js';
import { elevation as yElevation, terrainGrid as yTerrainGrid } from './map-kit/src/world/maps/yuehai-terrain.js';

const REPO_ROOT = resolve(import.meta.dirname, '..');
const MAP_SOURCE = resolve(REPO_ROOT, 'tools/map-kit');

import {encodeMesh, encodeWorld} from './map-kit/scripts/native/formats.mjs';
import {packageWorld} from './map-kit/scripts/native/package-world.mjs';
// Per-map authoring data. Runtime queries consume only the serialized features.
const officialFeatures = {
  'tai-tam-tuk': ['strictHeight'],
  bloomsbury: ['defaultPaved', 'wideGrade', 'largestNetwork', 'streetNavigation', 'ephemeralStops',
               'busRoutes'],
  yuehai: ['deckEdgeAtRider', 'largestNetwork', 'busRoutes'],
  shunde: ['ridgeMargins', 'windShelter', 'longDetours'],
  shunde2: ['roundTrunks', 'grassDrop', 'windShelter', 'longDetours'],
  gdut: ['wideGrade'], zzu: ['wideGrade'], whut: ['wideGrade', 'busRoutes'],
};

const DECK_FLAG_IS_START = 1 << 0;
const DECK_FLAG_IS_END = 1 << 1;
const DECK_FLAG_FORK_START = 1 << 2;

function ringBounds(pts) {
  let x0 = Infinity, x1 = -Infinity, z0 = Infinity, z1 = -Infinity;
  for (const [x, z] of pts) {
    if (x < x0) x0 = x;
    if (x > x1) x1 = x;
    if (z < z0) z0 = z;
    if (z > z1) z1 = z;
  }
  return { x0, x1, z0, z1, pts };
}

function collectSceneSubmeshes(mapId, rig) {
  const ridgeShape = ridgelines(mapId);
  const puddles = rainPuddleShape(mapId);
  expandPuddleOuterRing(puddles, rainPuddleSites(mapId), mapId);
  if (mapId === 'tai-tam-tuk') {
    // map-package-scene.js raises the lane above ROAD_Y. Preserve the
    // original puddle clearance relative to that lane, including its rim.
    const provider = getCampusProvider(mapId);
    const v = puddles.vertices;
    for (let i = 0; i < v.length; i += 11) {
      v[i + 1] += provider.surfaceKindAt(v[i], v[i + 2]) === 'paved' ? .012 : .005;
    }
  }
  foliage.expand?.();
  const sculptedFoliage = sculptFoliageShape(foliage, true);
  const candidates = [
    { name: 'terrain', materialId: 1, shape: terrain },
    { name: 'road', materialId: 2, shape: road },
    { name: 'pavement', materialId: 10, shape: pavement },
    { name: 'masonry', materialId: 0, shape: masonry },
    { name: 'scenery', materialId: 0, shape: scenery },
    { name: 'urban', materialId: 0, shape: urban },
    { name: 'foliage', materialId: 3, shape: sculptedFoliage },
    { name: 'water', materialId: 4, shape: water },
    { name: 'rain_puddles', materialId: 12, shape: puddles },
    ...(ridgeShape ? [{ name: 'ridgelines', materialId: 7, shape: ridgeShape }] : []),
    { name: 'bike_frame', materialId: 5, shape: rig.frame },
    { name: 'bike_wheel', materialId: 5, shape: rig.wheels },
    { name: 'bike_steering', materialId: 5, shape: rig.steering },
    { name: 'bike_fork_lower', materialId: 5, shape: rig.forkLower },
    { name: 'bike_body', materialId: 5, shape: rig.body },
  ];
  return candidates.filter(c => {
    const ic = c.shape.indexCount ?? c.shape.indices?.length ?? 0;
    const vc = c.shape.vertexCount ?? Math.floor((c.shape.vertices?.length ?? 0) / 11);
    return ic > 0 && vc > 0;
  });
}

function buildYuehaiCrossingsData(layout) {
  const kerb = 0.20, slab = 0.32, railHeight = 1.18;
  const point = (frame, v, y) => [
    frame.p[0] + frame.side[0] * v,
    frame.p[1] + y + (v < 0 ? frame.leftSlope : frame.rightSlope) * v,
    frame.p[2] + frame.side[2] * v,
  ];
  const insidePaths = paths => {
    const grid = indexStreets(paths);
    return (x, z) => grid.get(streetCell(x, z))?.some(s => streetGapSquared(s, x, z) < (s.path.width - kerb / 2) ** 2) ?? false;
  };
  // A completed crossing includes its own piers. Test the pre-bridge lots instead.
  const occupied = layout.pierOccupied;
  const flyoverDecks = [];
  const bridgeFootprints = [];

  const emitCrossing = (spec, fork) => {
    const { from, via = [], to, width, clearance, piers, riseEnd = 0.25 } = spec;
    const half = width / 2, edge = half - kerb / 2;
    const ramp = fork?.ramp;
    const path = ramp?.path ?? street([from, ...via, to], half);
    const start = yElevation(from[0], from[1]) + ROAD_Y;
    const end = yElevation(to[0], to[1]) + ROAD_Y;
    let high = -Infinity;
    for (const { p, distance } of path.rows) {
      if (distance >= path.length * 0.25 && distance <= path.length * 0.8) {
        high = Math.max(high, yElevation(p[0], p[2]));
      }
    }
    const top = high + ROAD_Y + clearance + slab;
    const flat = (ramp?.flat ?? 0) / path.length;
    const profile = !ramp ? [
      [0, start], [0.02, mix(start, top, 0.04)],
      [riseEnd - 0.02, mix(start, top, 0.96)], [riseEnd, top],
      [0.8, top], [0.816, mix(end, top, 0.96)], [0.984, mix(end, top, 0.04)], [1, end],
    ] : [
      [0, ramp.level], [flat, ramp.level],
      [flat + 0.52 * (1 - flat), mix(ramp.level, end, ramp.drop)],
      [0.976, mix(ramp.level, end, 0.976)], [1, end],
    ];
    const section = t => {
      const frame = courseFrame(path, t * path.length);
      for (let i = 1; i < profile.length; i++) {
        const [b, h1] = profile[i];
        if (t > b) continue;
        const [a, h0] = profile[i - 1];
        frame.p[1] = mix(h0, h1, (t - a) / (b - a));
        break;
      }
      const blend = 1 - Math.min(ramp ? 1 : t, 1 - t) * path.length / 7;
      const slope = offset => {
        if (blend <= 0) return 0;
        const x = frame.p[0] + frame.side[0] * offset;
        const z = frame.p[2] + frame.side[2] * offset;
        return (yElevation(x, z) - yElevation(frame.p[0], frame.p[2])) * blend / offset;
      };
      const tyre = half - 0.55;
      return { ...frame, leftSlope: slope(-tyre), rightSlope: slope(tyre) };
    };
    const rows = [section(0)];
    for (let i = 1; i < profile.length; i++) {
      const a = profile[i - 1][0], b = profile[i][0];
      const count = Math.ceil((b - a) * path.length / 2.8);
      for (let j = 1; j <= count; j++) rows.push(section(mix(a, b, j / count)));
    }
    if (fork) {
      const trimmed = [rows[0]];
      for (let i = 1; i < rows.length; i++) {
        const left = rows[i - 1], right = rows[i];
        const splits = [];
        for (const side of [-edge, edge]) {
          const [a, , b] = point(left, side, 0), [c, , d] = point(right, side, 0);
          const startOpen = fork.open(a, b);
          if (startOpen === fork.open(c, d)) continue;
          let lo = 0, hi = 1;
          for (let k = 0; k < 10; k++) {
            const mid = (lo + hi) * 0.5;
            if (fork.open(mix(a, c, mid), mix(b, d, mid)) === startOpen) lo = mid;
            else hi = mid;
          }
          const f = (lo + hi) * 0.5;
          if (f < 0.015 || f > 0.985) continue;
          splits.push(f);
        }
        for (const f of [...new Set(splits)].sort((a, b) => a - b)) {
          trimmed.push({
            p: lerpPoint(left.p, right.p, f),
            f: lerpPoint(left.f, right.f, f),
            side: lerpPoint(left.side, right.side, f),
            leftSlope: mix(left.leftSlope, right.leftSlope, f),
            rightSlope: mix(left.rightSlope, right.rightSlope, f),
          });
        }
        trimmed.push(right);
      }
      rows.splice(0, rows.length, ...trimmed);
    }

    const deckHalf = half - kerb - mapColliderMargin;
    const forkStart = Boolean(ramp);
    for (let i = 1; i < rows.length; i++) {
      const a = rows[i - 1], b = rows[i];
      const dx = b.p[0] - a.p[0], dz = b.p[2] - a.p[2];
      const ratio = 1 / Math.max(1e-6, dx * dx + dz * dz);
      let flags = 0;
      if (i === 1) flags |= DECK_FLAG_IS_START;
      if (i === rows.length - 1) flags |= DECK_FLAG_IS_END;
      if (forkStart) flags |= DECK_FLAG_FORK_START;
      flyoverDecks.push({
        ax: a.p[0], az: a.p[2], bx: b.p[0], bz: b.p[2],
        ratio, halfWidth: deckHalf,
        y0: a.p[1], y1: b.p[1],
        leftSlope0: a.leftSlope, leftSlope1: b.leftSlope,
        rightSlope0: a.rightSlope, rightSlope1: b.rightSlope,
        fx0: a.f[0], fz0: a.f[2], fx1: b.f[0], fz1: b.f[2],
        flags,
      });
    }

    // Rails
    for (let i = 1; i < rows.length; i++) {
      for (const side of [-edge, edge]) {
        const [x, y, z] = point(rows[i - 1], side, 0);
        const [u, h, v] = point(rows[i], side, 0);
        const length = Math.hypot(u - x, v - z);
        const yaw = -Math.atan2(v - z, u - x);
        const lot = campusFootprint((u + x) / 2, (v + z) / 2, length, kerb, yaw, Math.max(y, h) + railHeight);
        if (fork?.open(lot.x, lot.z)) continue;
        bridgeFootprints.push({
          ...lot,
          low: Math.min(y, h) - flyoverClearance.obstructionHeight,
          bridgeIndex: -1,
        });
      }
    }
    // Piers
    for (const t of piers ?? [0.125, 0.25, 0.375, 0.625, 0.75, 0.9]) {
      const { p: [x, y, z], f } = section(t);
      const base = yElevation(x, z) - 0.12, cap = y - slab;
      if (cap - base < 1 || occupied(x, z, Math.hypot(0.43, width * 0.18))) continue;
      const lot = campusFootprint(x, z, 0.86, width * 0.36, -Math.atan2(f[2], f[0]), cap);
      bridgeFootprints.push({ ...lot, low: -Infinity, bridgeIndex: -1 });
    }
    if (ramp) {
      for (const metre of [ramp.flat + 14, ramp.flat + 35]) {
        const frame = section(metre / path.length), cap = frame.p[1] - slab;
        if (cap - yElevation(frame.p[0], frame.p[2]) < 3.88) continue;
        for (const side of [-1, 1]) {
          const x = frame.p[0] + frame.side[0] * side * (half + 2.7);
          const z = frame.p[2] + frame.side[2] * side * (half + 2.7);
          const base = yElevation(x, z) - 0.12;
          if (occupied(x, z, 0.84) || fork?.open(x, z) || cap - base < 3.88) continue;
          const lot = campusFootprint(x, z, 1.16, 1.12, -Math.atan2(frame.f[2], frame.f[0]), cap);
          bridgeFootprints.push({ ...lot, low: -Infinity, bridgeIndex: -1 });
          break;
        }
      }
    }
    return { path, top };
  };

  const slip = (id, reverse, flat, drop) => {
    const way = yData.survey.lines.find(line => line[0] === id);
    assert.ok(way, `Missing ramp ${id}`);
    const nodes = reverse ? [...way[3]].reverse() : way[3];
    const spec = { from: nodes[0], via: nodes.slice(1, -1), to: nodes[nodes.length - 1], width: 2 * way[2], clearance: 0, piers: [] };
    return { id, flat, drop, spec, path: street(nodes, way[2]) };
  };

  const links = [slip(182832990, false, 37, 0.51), slip(374801333, true, 54, 0.38)];
  const west = yData.bridgeSpecs.find(spec => links.every(({ spec: { from } }) =>
    spec.via?.some(([x, z]) => x === from[0] && z === from[1])));
  const fork = { open: insidePaths(links.map(s => s.path)) };
  const bridges = yData.bridgeSpecs.map(spec => emitCrossing(spec, spec === west ? fork : undefined));
  const host = west && bridges[yData.bridgeSpecs.indexOf(west)];
  const onMain = host && insidePaths([host.path]);
  if (host && onMain) {
    for (const { spec, flat, drop, path } of links) {
      emitCrossing(spec, { ramp: { level: host.top, flat, drop, path }, open: onMain });
    }
  }

  // Cross-validate exported deck segments directly against layout.crossings.flyoverAt
  let maxDeckErr = 0;
  let checked = 0;
  for (let i = 0; i < flyoverDecks.length; i += 4) {
    const s = flyoverDecks[i];
    const mx = (s.ax + s.bx) * 0.5;
    const mz = (s.az + s.bz) * 0.5;
    const expected = layout.crossings.flyoverAt(mx, mz);
    if (expected === null) continue;
    const got = (s.y0 + s.y1) * 0.5;
    const err = Math.abs(got - expected);
    if (err > maxDeckErr) maxDeckErr = err;
    checked++;
  }
  assert.ok(checked > 50, `Too few Yuehai deck checks: ${checked}`);
  assert.ok(maxDeckErr < 1e-4, `Yuehai flyover deck mismatch vs campus layout: maxErr=${maxDeckErr}`);
  return { flyoverDecks, bridgeFootprints, maxDeckErr, checked };
}

function makeCourseSpawn(id, name, course, safeCheck) {
  const pt = course.start ?? course.points?.[0] ?? course.path?.rows?.[0]?.p;
  const pt2 = course.points?.[1] ?? course.path?.rows?.[1]?.p;
  assert.ok(pt, `Missing start point for course ${id}`);
  const x = pt[0], z = pt[2];
  const heading = pt2 ? Math.atan2(pt2[2] - z, pt2[0] - x) : (course.heading ?? 0);
  assert.ok(safeCheck(x, z), `Spawn ${id} (${x}, ${z}) failed safeToRide!`);
  return { id, name, x, z, heading };
}

function emitSplitPolylineRoads(path, halfWidthFn, surfaceAtFn, stepMeters = 3.0) {
  const out = [];
  const total = path.length;
  if (!(total > 0)) return out;
  const sampleCount = Math.max(1, Math.ceil(total / stepMeters));
  let curPts = [];
  let curSurface = null;
  let curHw = 0;

  const flush = () => {
    if (curPts.length >= 2) {
      out.push({ mode: 1, surface: curSurface, halfWidth: curHw, points: curPts });
    }
  };

  for (let i = 0; i <= sampleCount; i++) {
    const d = (i === sampleCount) ? total : Math.min(total, i * stepMeters);
    const p = along(path, d);
    const pt = [p[0], p[2]];
    if (i === sampleCount) {
      curPts.push(pt);
      flush();
      break;
    }
    const dMid = Math.min(total, d + Math.min(stepMeters, total - d) * 0.5);
    const pm = along(path, dMid);
    const surf = surfaceAtFn(dMid, pm[0], pm[2]);
    const hw = halfWidthFn(dMid, pm[0], pm[2]);
    if (curSurface === null) {
      curSurface = surf;
      curHw = hw;
      curPts = [pt];
    } else if (surf !== curSurface || Math.abs(hw - curHw) > 0.25) {
      curPts.push(pt);
      flush();
      curSurface = surf;
      curHw = hw;
      curPts = [pt];
    } else {
      curPts.push(pt);
    }
  }
  return out;
}

function triangulatePolygonFan(cx, cz, ring) {
  const tris = [];
  for (let i = 0; i < ring.length; i++) {
    const a = ring[i];
    const b = ring[(i + 1) % ring.length];
    tris.push([cx, cz, a[0], a[1], b[0], b[1]]);
  }
  return tris;
}

function rectToTris(cx, cz, rx, rz) {
  const x0 = cx - rx, x1 = cx + rx, z0 = cz - rz, z1 = cz + rz;
  return [
    [x0, z0, x1, z0, x1, z1],
    [x0, z0, x1, z1, x0, z1],
  ];
}

function ellipseToTris(cx, cz, rx, rz, segs = 16) {
  const ring = [];
  for (let i = 0; i < segs; i++) {
    const a = (i * Math.PI * 2) / segs;
    ring.push([cx + rx * Math.cos(a), cz + rz * Math.sin(a)]);
  }
  return triangulatePolygonFan(cx, cz, ring);
}

function sampleWorldGridHeight(w, x, z) {
  if (x < w.bounds.minX || x > w.bounds.maxX || z < w.bounds.minZ || z > w.bounds.maxZ) return 0;
  if (Array.isArray(w.tunnels)) {
    for (const tn of w.tunnels) {
      const length = Math.hypot(tn.bx - tn.ax, tn.bz - tn.az);
      const dx = (tn.bx - tn.ax) / length;
      const dz = (tn.bz - tn.az) / length;
      const d = (x - tn.ax) * dx + (z - tn.az) * dz;
      const off = (z - tn.az) * dx - (x - tn.ax) * dz;
      const width = tn.half + tn.shoulder;
      if (d >= tn.apron && d <= length - tn.apron && Math.abs(off) <= width) {
        const u = clamp((Math.min(d, length - d) - tn.apron) / tn.ramp, 0, 1);
        return -tn.drop * u * u * (3 - 2 * u);
      }
    }
  }
  const u = clamp((x - w.terrainWest) / w.terrainDx, 0, w.terrainCols);
  const v = clamp((z - w.terrainNorth) / w.terrainDz, 0, w.terrainRows);
  const i = Math.min(w.terrainCols - 1, Math.floor(u));
  const j = Math.min(w.terrainRows - 1, Math.floor(v));
  const s = u - i;
  const t = v - j;
  const stride = w.terrainCols + 1;
  const a = w.heights[j * stride + i];
  const c = w.heights[(j + 1) * stride + (i + 1)];
  return s < t
    ? a * (1 - t) + w.heights[(j + 1) * stride + i] * (t - s) + c * s
    : a * (1 - s) + w.heights[j * stride + (i + 1)] * (s - t) + c * t;
}

function crossValidateAndLogStarter(mapId, worldData, prov, courses, elevTolerance) {
  let maxErr = 0;
  let checked = 0;
  const errs = [];
  for (const c of courses) {
    const len = c.path?.length ?? 0;
    if (!(len > 0)) continue;
    const step = Math.max(8, Math.min(20, len / 40));
    for (let d = 0; d <= len; d += step) {
      const p = along(c.path, Math.min(d, len));
      const x = p[0], z = p[2];
      if (x < worldData.bounds.minX || x > worldData.bounds.maxX || z < worldData.bounds.minZ || z > worldData.bounds.maxZ) continue;
      const expected = prov.rideElevation(x, z);
      const got = sampleWorldGridHeight(worldData, x, z);
      const err = Math.abs(got - expected);
      if (err > maxErr) maxErr = err;
      errs.push(err);
      checked++;
    }
  }
  errs.sort((a, b) => a - b);
  const p99 = errs.length > 0 ? errs[Math.floor(errs.length * 0.99)] : 0;
  console.log(`  [${mapId}] elev cross-check: ${checked} pts, p99=${p99.toFixed(4)}m, max=${maxErr.toFixed(4)}m`);
  assert.ok(checked >= 150, `[${mapId}] Too few elev checks: ${checked}`);
  assert.ok(maxErr < elevTolerance, `[${mapId}] Elevation mismatch max=${maxErr.toFixed(4)}m >= ${elevTolerance}m`);

  const c0 = courses[0];
  if (c0?.path && c0.path.length >= 150) {
    const gates = [0, 45, 95, 145].map(d => {
      const f = courseFrame(c0.path, d);
      const x = f.p[0], z = f.p[2];
      const hdg = Math.atan2(f.f[2], f.f[0]);
      assert.ok(prov.safeToRide(x, z, false, false), `[${mapId}] starter gate d=${d} unsafe`);
      assert.equal(prov.surfaceKindAt(x, z, false, false), 'paved', `[${mapId}] starter gate d=${d} not paved`);
      return `{${x.toFixed(2)}, ${z.toFixed(2)}, ${hdg.toFixed(4)}}`;
    });
    console.log(`  [${mapId}] starter gates: ${gates.join(', ')}`);
  }
}

// Bedford Place. Keep original survey indices: London derives each tree's
// size, colour and branches from its index. Skip the site before the builder
// emits the trunk, foliage, canopy shade and collision data.
function buildLondonScene() {
  const {survey} = bData;
  const original = Object.getOwnPropertyDescriptor(survey, 'trees');
  assert.ok(original);
  const sites = survey.trees;
  const excluded = sites.findIndex(([x,z]) => x === 583.2 && z === 385.2);
  assert.ok(excluded >= 0, 'Bedford Place survey changed');
  const local = sites.slice();
  Object.defineProperty(local, 'entries', { value: function* () {
    for (const entry of sites.entries()) if (entry[0] !== excluded) yield entry;
  }});
  Object.defineProperty(survey, 'trees', { value:local, configurable:true });
  try {
    buildRidingScene('bloomsbury');
    assert.ok(!treeSites.some(t => t.x === 583.2 && t.z === 385.2));
  } finally {
    Object.defineProperty(survey, 'trees', original);
  }
}

async function exportMap(mapId, rig) {
  const t0 = performance.now();
  setActiveCampus(mapId);
  const stems=measureStems(scenery,mapId,()=>{
    if (mapId === 'bloomsbury') buildLondonScene();
    else buildRidingScene(mapId);
  });
  const prov = getCampusProvider(mapId);
  const def = mapDefinition(mapId);
  const courses = prov.getCourses();

  const outDir = join(REPO_ROOT, 'assets/maps', mapId);
  const propsPath = join(outDir, 'props.fzpr');
  // Preserve seeding of unrelated roadside clusters when transplanting a tree.
  const seeds=mapId==='whut'?treeSites.map(t=>({...t})):treeSites;
  const transplant=mapId==='whut'?clearAthletics(prov.getCampusPlan(),treeSites,prov):null;
  const props = encodeProps(mapId, seeds, transplant);
  const trunks = r => stems(treeSites,r);
  if (process.argv.includes('--check-props')) {
    assert.ok((await readFile(propsPath)).equals(props), 'Out of date: ' + propsPath);
    return;
  }
  await mkdir(outDir, { recursive: true });
  if (process.argv.includes('--props-only')) {
    await writeFile(propsPath, props);
    return;
  }

  let worldData;
  if (mapId === 'tai-tam-tuk') {
    const rawBuf = await readFile(join(MAP_SOURCE, 'src/world/maps/packs/tai-tam-tuk.json'));
    const pack = validateMapPackage(JSON.parse(rawBuf.toString('utf8')));
    const scene = createMapPackageScene(pack);
    const spawns = [
      { id: 'dam', name: 'Tai Tam Dam', x: -70.20842888112685, z: 116.66043727046285, heading: 0.09078166799256228 },
      { id: 'bend', name: 'Dam Exit Bend', x: 44.01181980057087, z: 155.92305033593516, heading: 0.6383393881110514 },
      { id: 'ridge', name: 'Mt. Parker Ridge', x: -183.91276346157375, z: -180.2608588223959, heading: 1.6083649067782826 },
    ];
    for (const sp of spawns) assert.ok(prov.safeToRide(sp.x, sp.z, false, false), `HK spawn ${sp.id} unsafe`);
    worldData = packageWorld(pack,scene,mapColliderMargin,spawns,
      rainPuddleSites('tai-tam-tuk').map(p => ({ x: p.x, z: p.z, r2: p.r2 })));
    dressReservoir(scene, pack.assets, {scenery, masonry, foliage});
    intakeGallery(masonry);
    outerBay(scenery);
    waterworksGarden(scene, pack.assets, {scenery, masonry, foliage});
  } else if (mapId === 'bloomsbury') {
    const layout = makeBloomsburyLayout();
    const { west, north, pitch, rows } = bTerrainGrid;
    const cols = rows[0].length - 1;
    const rowCount = rows.length - 1;
    const heights = [];
    for (let j = 0; j < rows.length; j++) for (let i = 0; i < rows[j].length; i++) heights.push(rows[j][i]);

    // Use the very same street fixtures as the live map, including the hospital forecourt.
    const footprints = layout.furniture.map(part => ({ ...part, low: -Infinity, bridgeIndex: -1 }));
    const polyLots = layout.lots.map(lot => ({
      x: lot.x, z: lot.z, w: lot.w, depth: lot.depth,
      low: lot.low, roof: lot.roof, rings: lot.block.walls,
    }));
    const safeCheck = (x, z) => layout.safeToRide(x, z, false, false, undefined);
    const spawns = [
      makeCourseSpawn('quad', 'UCL Main Quad', courses[0], safeCheck),
    ];
    for (const st of bStations.slice(0, 2)) {
      if (safeCheck(st.x, st.z)) spawns.push({ id: st.id, name: st.name, x: st.x, z: st.z, heading: 0.0 });
    }
    // Cross-validate terrain elevation
    for (const sp of spawns) {
      assert.ok(Number.isFinite(bElevation(sp.x, sp.z)), `Invalid elevation at ${sp.id}`);
    }
    worldData = {
      id: mapId,
      mapRevision: def.mapRevision,
      mapColliderMargin: 0.38,
      bounds: bData.survey.bounds,
      terrainInterp: 1,
      terrainWest: west,
      terrainNorth: north,
      terrainDx: pitch,
      terrainDz: pitch,
      terrainCols: cols,
      terrainRows: rowCount,
      spawns,
      heights,
      roads: bData.survey.lines.map(([, kind, half, pts]) => ({ mode: kind === 'path' ? 2 : 1, surface: 'paved', halfWidth: half, points: pts })),
      waterBoxes: [],
      waterPolys: [],
      waterIslands: [],
      grassPolys: bData.survey.parks.map(ring => ringBounds(ring)),
      pavedTris: [],
      cliffs: [],
      bridges: [],
      flyoverDecks: [],
      footprints,
      polyLots,
      trees: trunks(.31),
      puddles: rainPuddleSites('bloomsbury').map(p => ({ x: p.x, z: p.z, r2: p.r2 })),
    };
  } else if (mapId === 'yuehai') {
    const layout = makeYuehaiLayout();
    const { flyoverDecks, bridgeFootprints, maxDeckErr, checked } = buildYuehaiCrossingsData(layout);
    console.log(`  [yuehai] flyoverDeck cross-check: ${checked} pts, maxErr=${maxDeckErr.toExponential(3)} m`);

    const footprints = yCampusFixtures().map(lot => ({ ...lot, low: -Infinity, bridgeIndex: -1 }));
    for (const { x, z, w, depth, yaw, height } of cityObstacles) {
      footprints.push({ ...campusFootprint(x, z, w, depth, yaw, yElevation(x, z) + height), low: -Infinity, bridgeIndex: -1 });
    }
    for (const bf of bridgeFootprints) footprints.push(bf);

    const polyLots = layout.lots.map(lot => ({
      x: lot.x, z: lot.z, w: lot.w, depth: lot.depth,
      low: lot.low, roof: lot.roof, rings: lot.block.walls,
    }));

    const { points: wp, faces: wf } = yData.survey.walk;
    const pavedTris = [];
    for (let i = 0; i < wf.length; i += 3) {
      const a = wp[wf[i]], b = wp[wf[i + 1]], c = wp[wf[i + 2]];
      pavedTris.push([a[0], a[1], b[0], b[1], c[0], c[1]]);
    }

    const safeCheck = (x, z) => layout.safeToRide(x, z, false, false, undefined);
    const spawns = [
      makeCourseSpawn('wenshan', 'Wenshan Lake', courses[0], safeCheck),
    ];
    if (courses[1]) {
      const pt = courses[1].start ?? courses[1].points?.[0] ?? courses[1].path?.rows?.[0]?.p;
      if (pt && safeCheck(pt[0], pt[2])) {
        spawns.push(makeCourseSpawn(courses[1].id, courses[1].id, courses[1], safeCheck));
      }
    }

    worldData = {
      id: mapId,
      mapRevision: def.mapRevision,
      mapColliderMargin: 0.38,
      bounds: yData.survey.bounds,
      terrainInterp: 1,
      terrainWest: yTerrainGrid.west,
      terrainNorth: yTerrainGrid.north,
      terrainDx: yTerrainGrid.dx,
      terrainDz: yTerrainGrid.dz,
      terrainCols: yTerrainGrid.cols,
      terrainRows: yTerrainGrid.rows,
      spawns,
      heights: Array.from(yTerrainGrid.heights),
      roads: yData.survey.lines.map(([, kind, half, pts]) => ({ mode: kind === 'path' ? 2 : 1, surface: 'paved', halfWidth: half, points: pts })),
      waterBoxes: [],
      waterPolys: yData.survey.lakes.map(ring => ringBounds(ring)),
      waterIslands: yData.survey.islands.map(ring => ringBounds(ring)),
      grassPolys: [],
      pavedTris,
      cliffs: [],
      bridges: [],
      flyoverDecks,
      footprints,
      polyLots,
      trees: trunks(0.31),
      puddles: rainPuddleSites('yuehai').map(p => ({ x: p.x, z: p.z, r2: p.r2 })),
    };
  } else if (mapId === 'shunde') {
    const bounds = { ...parkBounds };
    const step = .5; // match the half-metre v8 grade probes on authored hills
    const cols = Math.ceil((bounds.maxX - bounds.minX) / step);
    const rows = Math.ceil((bounds.maxZ - bounds.minZ) / step);
    const heights = new Array((cols + 1) * (rows + 1));
    for (let j = 0; j <= rows; j++) {
      const z = bounds.minZ + j * step;
      for (let i = 0; i <= cols; i++) {
        const x = bounds.minX + i * step;
        heights[j * (cols + 1) + i] = prov.rideElevation(x, z);
      }
    }

    const roads = [
      ...emitSplitPolylineRoads(parkPath, (_d, x, z) => parkWidth(x, z), () => 'paved', 3.0),
      { mode: 1, surface: 'paved', halfWidth: pavilionWalk.width, points: pavilionWalk.rows.map(r => [r.p[0], r.p[2]]) },
      { mode: 1, surface: 'paved', halfWidth: guihaiWalk.width, points: guihaiWalk.rows.map(r => [r.p[0], r.p[2]]) },
    ];
    for (const lane of mountainRoads) {
      roads.push(...emitSplitPolylineRoads(
        lane.path,
        () => lane.path.width,
        d => (mountainIsGravel(lane, d) ? 'gravel' : 'paved'),
        2.5,
      ).map(road => ({...road, cliffMarginCm: 420})));
    }
    for (const cut of shundeHighRiskShortcuts) {
      roads.push({
        mode: 1,
        surface: cut.firm ? 'paved' : 'gravel',
        halfWidth: cut.width * 0.5, cliffMarginCm: 350,
        points: cut.points.map(p => [p[0], p[1]]),
      });
    }

    const pavedTris = [
      ...rectToTris(0, 0, 21, 26),
      ...triangulatePolygonFan(parkPavilion[0], parkPavilion[1], pavilionRim),
      ...ellipseToTris(summitCenter[0], summitCenter[2], shundeSummitStyle.radius, shundeSummitStyle.radius, 8),
    ];

    const footprints = campusFixtures.map(fp => ({
      x: fp.x, z: fp.z, w: fp.w, depth: fp.depth,
      yaw: fp.yaw ?? 0, low: -Infinity, height: fp.height ?? Infinity,
      c: fp.c ?? 1, s: fp.s ?? 0, bridgeIndex: -1,
    }));
    const polyLots = [
      buildEllipsePolyLot(parkTower[0], parkTower[1], 15, 14, -Infinity, 40, 16),
    ];
    for (const [hx, hz, rx, rz] of parkHills) {
      if (hx + rx * 0.7 < bounds.minX || hx - rx * 0.7 > bounds.maxX ||
          hz + rz * 0.7 < bounds.minZ || hz - rz * 0.7 > bounds.maxZ) continue;
      polyLots.push(buildEllipsePolyLot(hx, hz, rx * 0.7, rz * 0.7, -Infinity, Infinity, 16));
    }

    const safeCheck = (x, z) => prov.safeToRide(x, z, false, false);
    const spawns = [];
    for (const c of courses.slice(0, 3)) {
      const pt = c.start ?? c.points?.[0] ?? c.path?.rows?.[0]?.p;
      if (pt && safeCheck(pt[0], pt[2])) {
        spawns.push(makeCourseSpawn(c.id, c.name ?? c.id, c, safeCheck));
      }
    }
    assert.ok(spawns.length > 0, 'shunde has no safe spawns');

    worldData = {
      id: mapId,
      mapRevision: def.mapRevision,
      mapColliderMargin: 0.28,
      bounds,
      terrainInterp: 1,
      terrainWest: bounds.minX,
      terrainNorth: bounds.minZ,
      terrainDx: step,
      terrainDz: step,
      terrainCols: cols,
      terrainRows: rows,
      spawns,
      heights,
      roads,
      waterBoxes: [],
      waterPolys: [ringBounds(parkWaterPoly)],
      waterIslands: [ringBounds(orchidIslandRim)],
      grassPolys: [],
      pavedTris,
      cliffs: [],
      bridges: [],
      flyoverDecks: [],
      footprints,
      polyLots,
      trees: trunks(0.28),
      puddles: rainPuddleSites('shunde').map(p => ({ x: p.x, z: p.z, r2: p.r2 })),
    };
    crossValidateAndLogStarter(mapId, worldData, prov, courses, 0.25);
  } else if (mapId === 'shunde2') {
    const bounds = { ...park2Bounds };
    const step = .5; // match the half-metre v8 grade probes on authored hills
    const cols = Math.ceil((bounds.maxX - bounds.minX) / step);
    const rows = Math.ceil((bounds.maxZ - bounds.minZ) / step);
    const heights = new Array((cols + 1) * (rows + 1));
    for (let j = 0; j <= rows; j++) {
      const z = bounds.minZ + j * step;
      for (let i = 0; i <= cols; i++) {
        const x = bounds.minX + i * step;
        heights[j * (cols + 1) + i] = prov.rideElevation(x, z);
      }
    }

    const gravelStart = park2RoadDistance(shunde2Road.mountainGravel.from);
    const gravelEnd = park2RoadDistance(shunde2Road.mountainGravel.to);
    const roads = [
      ...emitSplitPolylineRoads(
        park2Path,
        d => park2WidthAt(d) * 0.5,
        d => (d >= gravelStart && d < gravelEnd ? 'gravel' : 'paved'),
        3.0,
      ),
      { mode: 1, surface: 'paved', halfWidth: park2BridgePath.width, points: park2BridgePath.rows.map(r => [r.p[0], r.p[2]]) },
      { mode: 1, surface: 'gravel', halfWidth: park2WestWalk.width, points: park2WestWalk.rows.map(r => [r.p[0], r.p[2]]) },
      ...park2LocalRoads.map(({ path, kind }) => ({
        mode: 1,
        surface: kind === 'paved' ? 'paved' : 'gravel',
        halfWidth: path.width,
        points: path.rows.map(r => [r.p[0], r.p[2]]),
      })),
    ];

    const footprints = campusFixtures.map(fp => ({
      x: fp.x, z: fp.z, w: fp.w, depth: fp.depth,
      round: fp.kind==='tree-trunk',
      yaw: fp.yaw ?? 0, low: fp.kind==='tree-trunk' ? fp.base-.2 : -Infinity, height: fp.height ?? Infinity,
      c: fp.c ?? 1, s: fp.s ?? 0, bridgeIndex: -1,
    }));

    const safeCheck = (x, z) => prov.safeToRide(x, z, false, false);
    const spawns = [];
    for (const c of courses.slice(0, 3)) {
      const pt = c.start ?? c.points?.[0] ?? c.path?.rows?.[0]?.p;
      if (pt && safeCheck(pt[0], pt[2])) {
        spawns.push(makeCourseSpawn(c.id, c.name ?? c.id, c, safeCheck));
      }
    }
    assert.ok(spawns.length > 0, 'shunde2 has no safe spawns');

    worldData = {
      id: mapId,
      mapRevision: def.mapRevision,
      mapColliderMargin: 0.28,
      bounds,
      terrainInterp: 1,
      terrainWest: bounds.minX,
      terrainNorth: bounds.minZ,
      terrainDx: step,
      terrainDz: step,
      terrainCols: cols,
      terrainRows: rows,
      spawns,
      heights,
      roads,
      waterBoxes: [],
      waterPolys: [ringBounds(park2LakePoly), ringBounds(park2CanalPoly)],
      waterIslands: [],
      grassPolys: [],
      pavedTris: [],
      cliffs: [],
      bridges: [],
      flyoverDecks: [],
      footprints,
      polyLots: [],
      trees: trunks(0.28),
      puddles: rainPuddleSites('shunde2').map(p => ({ x: p.x, z: p.z, r2: p.r2 })),
    };
    crossValidateAndLogStarter(mapId, worldData, prov, courses, 0.25);
  } else if (mapId === 'gdut' || mapId === 'zzu' || mapId === 'whut') {
    const bounds = { ...def.display.bounds };
    const plan = prov.getCampusPlan();
    const layout = campusLayout(plan);
    const g = layout.grid;
    const step = plan.hillStep;
    const baseWest = g[0][0].x;
    const baseNorth = g[0][0].z;

    const terrainCols = g.length - 1;
    const terrainRows = g[0].length - 1;
    const terrainWest = baseWest;
    const terrainNorth = baseNorth;
    const heights = [];
    for (let j = 0; j <= terrainRows; j++) {
      for (let i = 0; i <= terrainCols; i++) {
        heights.push(g[i][j].y);
      }
    }
    // Verify border cells are 0 so clamping outside grid returns exact 0
    for (let i = 0; i <= terrainCols; i++) {
      assert.equal(heights[i], 0, `${mapId} north border non-zero at i=${i}`);
      assert.equal(heights[terrainRows * (terrainCols + 1) + i], 0, `${mapId} south border non-zero at i=${i}`);
    }
    for (let j = 0; j <= terrainRows; j++) {
      assert.equal(heights[j * (terrainCols + 1)], 0, `${mapId} west border non-zero at j=${j}`);
      assert.equal(heights[j * (terrainCols + 1) + terrainCols], 0, `${mapId} east border non-zero at j=${j}`);
    }

    const roads = [];
    for (const line of layout.lines) {
      if (line.kind === 'deck') continue;
      roads.push({
        mode: line.kind === 'path' ? 2 : 1,
        sidewalkCm: ['path','bridge','tunnel'].includes(line.kind) ? 0 : Math.round(campusGeometry.walk * 100),
        surface: 'paved',
        halfWidth: line.half,
        points: line.path.rows.map(r => [r.p[0], r.p[2]]),
      });
    }
    for (const tr of layout.trails) {
      roads.push({
        mode: 1,
        surface: 'gravel',
        halfWidth: campusGeometry.trailHalf,
        points: tr.path.rows.map(r => [r.p[0], r.p[2]]),
      });
    }

    const pavedTris = [];
    for (const c of plan.courts) {
      if (c.form === 'ring') pavedTris.push(...ellipseToTris(c.x, c.z, c.rx, c.rz, 16));
      else pavedTris.push(...rectToTris(c.x, c.z, c.rx, c.rz));
    }
    for (const {corners:[a,b,c,d]} of [...layout.platforms,...layout.gardens]) {
      pavedTris.push([...a,...b,...c],[...a,...c,...d]);
    }

    const waterPolys = [...plan.lakes, ...(layout.stream.length ? [layout.stream] : [])].map(ring => ringBounds(ring));

    const flyoverDecks = [];
    for (const line of layout.lines) {
      if (line.kind !== 'deck') continue;
      const a = plan.nodes[line.nodes[0]];
      const b = plan.nodes[line.nodes[1]];
      const len = b[0] - a[0];
      const steps = Math.ceil(len / 2.0);
      const deckY = x => {
        const t = clamp(Math.min(x - a[0], b[0] - x) / campusGeometry.ramp, 0, 1);
        return CITY_ASPHALT + campusGeometry.clearance * t * t * (3 - 2 * t);
      };
      for (let k = 1; k <= steps; k++) {
        const x0 = mix(a[0], b[0], (k - 1) / steps);
        const x1 = mix(a[0], b[0], k / steps);
        const dx = x1 - x0;
        let flags = 0;
        if (k === 1) flags |= DECK_FLAG_IS_START;
        if (k === steps) flags |= DECK_FLAG_IS_END;
        flyoverDecks.push({
          ax: x0, az: a[1], bx: x1, bz: a[1],
          ratio: 1 / Math.max(1e-6, dx * dx),
          halfWidth: line.half,
          y0: deckY(x0), y1: deckY(x1),
          leftSlope0: 0, leftSlope1: 0, rightSlope0: 0, rightSlope1: 0,
          fx0: 1, fz0: 0, fx1: 1, fz1: 0,
          flags,
        });
      }
    }

    const footprints = prov.getBuildings().map(b => ({
      x: b.x, z: b.z, w: b.w, depth: b.depth,
      yaw: b.yaw ?? 0, low: b.low ?? -Infinity, height: b.height ?? Infinity,
      c: b.c ?? 1, s: b.s ?? 0, bridgeIndex: -1,
    }));

    const tSpec = campusGeometry.tunnel;
    const tunnels = layout.lines
      .filter(line => line.kind === 'tunnel')
      .map(line => {
        const a = plan.nodes[line.nodes[0]];
        const b = plan.nodes[line.nodes[1]];
        return {
          ax: a[0], az: a[1], bx: b[0], bz: b[1],
          half: line.half,
          apron: tSpec.apron, ramp: tSpec.ramp, drop: tSpec.drop,
          shoulder: tSpec.shoulder, wall: tSpec.wall,
        };
      });

    const safeCheck = (x, z) => prov.safeToRide(x, z, false, false);
    const spawns = [];
    for (const c of courses.slice(0, 3)) {
      const pt = c.start ?? c.points?.[0] ?? c.path?.rows?.[0]?.p;
      if (pt && safeCheck(pt[0], pt[2])) {
        spawns.push(makeCourseSpawn(c.id, c.name ?? c.id, c, safeCheck));
      }
    }
    assert.ok(spawns.length > 0, `${mapId} has no safe spawns`);

    worldData = {
      id: mapId,
      mapRevision: def.mapRevision,
      mapColliderMargin: 0.38,
      bounds,
      terrainInterp: 1,
      terrainWest,
      terrainNorth,
      terrainDx: step,
      terrainDz: step,
      terrainCols,
      terrainRows,
      spawns,
      heights,
      roads,
      waterBoxes: [],
      waterPolys,
      waterIslands: [],
      grassPolys: [],
      pavedTris,
      cliffs: [],
      bridges: [],
      flyoverDecks,
      footprints,
      polyLots: [],
      trees: trunks(0.28),
      puddles: rainPuddleSites(mapId).map(p => ({ x: p.x, z: p.z, r2: p.r2 })),
      tunnels,
    };
    crossValidateAndLogStarter(mapId, worldData, prov, courses, 1e-6);
  } else {
    throw new Error(`Unsupported map id: ${mapId}`);
  }

  worldData.features = [...officialFeatures[mapId]];
  if (getCampusProvider(mapId, worldData.mapRevision)?.rivalPaved) worldData.features.push('sampleClearance');
  if (process.argv.includes('--world-only')) {
    const path = join(outDir, 'world.fzwq');
    const temp = path + '.' + process.pid + '.tmp';
    const world = encodeWorld(worldData);
    await writeFile(temp, world.buf);
    await rename(temp, path);
    console.log('[OK]', mapId, 'world only, bytes:', world.buf.length);
    return;
  }
  const coverMeta = prov?.groundCover;
  let cover = null;
  let coverStats = 'none';
  if (coverMeta) {
    const cSize = coverMeta.size ?? coverLayout.size;
    const rawTrees = prov.groundCoverTrees?.() ?? treeSites;
    const safeTrees = Array.from(rawTrees, t => (
      t && Number.isFinite(t.r) ? t : { x: t.x, z: t.z, r: 1.2 }
    ));
    const pixels = groundCoverPixels(coverMeta, safeTrees, readShapeGeometry(road));
    let below = 0, above = 0;
    for (let i = 0; i < pixels.length; i++) {
      if (pixels[i] < 128) below++;
      else if (pixels[i] > 128) above++;
    }
    cover = { originX: coverMeta.x, originZ: coverMeta.z, size: cSize, pixels };
    coverStats = `${cSize}x${cSize} (canopy=${below}, verge=${above})`;
  }

  const entries = collectSceneSubmeshes(mapId, rig);
  const lake = entries.find(e => e.name === 'water');
  if (lake && worldData.terrainInterp === 0 && worldData.waterBoxes?.length) {
    lake.shape = buildShoreWater(lake.shape, worldData);
    const land = entries.find(e => e.name === 'terrain');
    if (land && lake.shape !== water && entries.some(e => e.shape === scenery))
      land.shape = buildShoreBank(land.shape, worldData, scenery);
  }
  const leaves=entries.find(e=>e.name==='foliage');
  if(leaves)leaves.shape=pruneDecks(leaves.shape,worldData.flyoverDecks)??leaves.shape;
  if(leaves && mapId==='tai-tam-tuk')leaves.shape=fixPalmTips(leaves.shape)??leaves.shape;
  const fzms = encodeMesh({
    mapId,
    mapRevision: worldData.mapRevision,
    bounds: worldData.bounds,
    entries,
    mounts: [...REAR, ...FRONT, ...rig.pivot, TYRE_RADIUS],
    lamps: lampSites,
    cover,
  });
  const fzwq = encodeWorld(worldData);

  const meshPath = join(outDir, 'scene.fzmesh');
  const worldPath = join(outDir, 'world.fzwq');
  if (process.argv.includes('--check-map')) {
    for (const [path,expected] of [[propsPath,props],[meshPath,fzms.buf],[worldPath,fzwq.buf]]) {
      assert.ok((await readFile(path)).equals(expected), 'Out of date: ' + path);
    }
    console.log('[OK]',mapId,'props, scene and world match');
    return;
  }
  if (process.argv.includes('--scene-only')) {
    const temp = meshPath + '.' + process.pid + '.tmp';
    await writeFile(temp, fzms.buf);
    await rename(temp, meshPath);
    console.log('[OK]', mapId, 'scene only, puddles:', worldData.puddles.length);
    return;
  }
  await writeFile(propsPath, props);
  await writeFile(meshPath, fzms.buf);
  await writeFile(worldPath, fzwq.buf);

  const dt = performance.now() - t0;
  console.log(
    `[OK] ${mapId} (rev=${worldData.mapRevision}) ${dt.toFixed(0)}ms | ` +
    `scene.fzmesh=${(fzms.buf.byteLength / 1048576).toFixed(2)} MiB (v4 crc=0x${fzms.crc.toString(16).padStart(8, '0')}, ${fzms.packed.length} submeshes, ${lampSites.length} lamps, cover=${coverStats}) | ` +
    `world.fzwq=${(fzwq.buf.byteLength / 1024).toFixed(1)} KiB (crc=0x${fzwq.crc.toString(16).padStart(8, '0')}, ${worldData.spawns.length} spawns, ${worldData.polyLots.length} polyLots, ${worldData.trees.length} trees)`
  );
  for (const m of fzms.packed) {
    if (m.name.startsWith('bike_')) continue;
    console.log(`    ${m.name.padEnd(12)} mat=${m.materialId} verts=${String(m.vCount).padStart(7)} tris=${String(m.iCount / 3).padStart(7)} cw=${String(m.winding.cw).padStart(6)} backCull=${m.winding.backCull}`);
  }
}

async function main() {
  const arg = process.argv.find(a => a.startsWith('--map='))?.slice(6) ?? 'all';
  const allMaps = ['tai-tam-tuk', 'bloomsbury', 'yuehai', 'shunde', 'shunde2', 'gdut', 'zzu', 'whut'];
  const targets = arg === 'all' ? allMaps : arg.split(',').map(s => s.trim()).filter(Boolean);
  if (!targets.length || targets.some(id => !allMaps.includes(id))) throw Error('Unknown map: '+arg);
  const check = process.argv.includes('--check-map');
  if (check && ['--world-only', '--scene-only', '--props-only', '--check-props'].some(k => process.argv.includes(k)))
    throw new Error('Use --check-map on a complete map');
  const rig = makeRider();
  for (const id of targets) {
    await exportMap(id, rig);
  }
  if (!process.argv.includes('--check-props') && !process.argv.includes('--defer-bake'))
    bakeContent('bake_content.py', check, ['--map=' + (arg === 'all' ? arg : targets.join(','))]);
}

main().catch(err => {
  console.error(err);
  process.exit(1);
});
