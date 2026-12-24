import { worldState } from '../core/state.js';
import { readShapeGeometry } from '../core/shape.js';
import { terrainIndexCellLimit } from '../data/surfaces.js';
import {
  campusFixtures, citySolid, closeToBlock, indexFootprint, indexStreets,
  putObstacle, streetCell, streetGapSquared, terrain, terrainSpans, treeSites, uclFixtures,
} from './geometry.js';
import { indexSceneTerrain, preparedTerrainIndex } from './mesh-surface.js';
import { getCampusProvider } from './registry.js';
import { trunkInCell } from './spatial-grid.js';

export const OBSTACLE_MARGIN = 2;

export function resetStreetIndex() {
  worldState.indexedRoads = null;
}

function indexBuildings(lots) {
  const buildings = new Map();
  for (const lot of lots) {
    for (const part of lot.parts ?? [lot]) {
      indexFootprint(buildings, { lot, part }, part, part.obstacleMargin ?? OBSTACLE_MARGIN);
    }
  }
  return buildings;
}

export function indexRidingObstacles(region, mapRevision = null) {
  const trees = new Map(), fixtures = new Map(), city = new Map();
  const provider = getCampusProvider(region, mapRevision);
  const lots = provider?.getBuildings?.() ?? campusFixtures;
  // Some fixed surveys already have their own polygon index. Keep the
  // generic rectangle view available to tools without duplicating it on
  // every ride. Mutable fixtures still require a snapshot during build.
  let buildings = provider?.immutableLayout && lots !== campusFixtures ? null : indexBuildings(lots);
  for (const tree of treeSites) putObstacle(trees, tree, tree.x, tree.z, .31, .31);
  if (region === 'ucl') for (const lot of uclFixtures) indexFootprint(fixtures, lot, lot, .28);
  if (region === 'szu') for (const b of citySolid) {
    if (b.depth === undefined) putObstacle(city, b, b.x, b.z, b.w / 2 + .34, b.d / 2 + .34);
    else indexFootprint(city, b, b, .34);
  }
  const maxCellsPerFace = terrainIndexCellLimit;
  const grid = terrain.prefix && !terrainSpans.length && !terrain.uploadLayer?.used && provider?.terrainGrid;
  const geometry = grid ? null : readShapeGeometry(terrain);
  // A cached index is complete. Additional scene spans must be appended to a private index.
  const ground = grid || (terrain.borrowedGeometry && !terrainSpans.length
    ? preparedTerrainIndex(terrain.borrowedGeometry, maxCellsPerFace)
    : indexSceneTerrain([
      { mesh: geometry, from: 0, to: geometry.indices.length },
      ...terrainSpans.map(({mesh, from, to}) => ({ mesh: readShapeGeometry(mesh), from, to })),
    ], maxCellsPerFace));
  return { region, mapRevision, get buildings() { return buildings ??= indexBuildings(lots); }, trees, fixtures, city, ground };
}

export function uclFixtureAt(x, z, scene = worldState) {
  const nearby = scene.ridingObstacles?.region === 'ucl'
    ? scene.ridingObstacles.fixtures.get(streetCell(x, z))
    : uclFixtures;
  return nearby?.some(lot => closeToBlock(x, z, lot, .28)) ?? false;
}

export function treeBlocks(x, z, margin, scene = worldState) {
  const candidates = scene.ridingObstacles?.region === scene.activeCampus
    ? scene.ridingObstacles.trees.get(streetCell(x, z))
    : treeSites;
  return trunkInCell(candidates, x, z, margin);
}

export function nearestStreet(x, z, skip = null, scene = worldState) {
  if (!scene.indexedRoads) {
    const roads = getCampusProvider(scene.activeCampus)?.getRoads?.() ?? [];
    scene.indexedRoads = indexStreets(roads);
  }
  const candidates = scene.indexedRoads.get(streetCell(x, z)) ?? [];
  let best = Infinity, street = null;
  for (const s of candidates) {
    if (s.path === skip) continue;
    const d = streetGapSquared(s, x, z);
    if (d < best) { best = d; street = s.path; }
  }
  return { distance: Math.sqrt(best), street };
}
