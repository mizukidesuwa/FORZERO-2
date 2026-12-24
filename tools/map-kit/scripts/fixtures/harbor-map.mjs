import { ROAD_Y } from '../../src/core/math.js';
import { registerMapDefinition } from '../../src/data/maps.js';
import { emitBarrier } from '../../src/world/assets/index.js';
import { campusFootprint, closeToBlock, emitTerrain, joinTrack, makeCourse, nearestPathSpot, ribbon, road, scenery, street } from '../../src/world/geometry.js';
import { registerCampus } from '../../src/world/registry.js';
import { refreshPlayableMaps } from '../../src/world/scene-builder.js';

export function installHarbor({ mapRevision = '1', height = 0, rotation = 0, barrierX = 180, makeCurrent = true } = {}) {
  const id = 'harbor';
  const display = { name: 'Harbor', station: 'Pier', arrival: [4, height + ROAD_Y, 0], heading: 0,
    bounds: { minX: 0, maxX: 200, minZ: -12, maxZ: 12 } };
  const map = registerMapDefinition({
    id, mapRevision, display,
    labels: { title: 'Harbor map', button: 'Harbor map', free: 'Harbor free ride', zoom: 'Full harbor', stationHint: 'Travel from the pier', rotation },
    fixedCourses: ['ring'],
    online: ['fixed'],
  }, { makeCurrent });
  const lane = street([[0, 0], [75, 0], [195, 0]], 3.5);
  const path = joinTrack([{ path: lane, start: 18, end: 150 }], []);
  const lots = [];
  const buildScene = () => {
    const { minX, maxX, minZ, maxZ } = display.bounds;
    emitTerrain(mesh => mesh.quad([minX, height, minZ], [maxX, height, minZ],
      [maxX, height, maxZ], [minX, height, maxZ], '#8b9b78'));
    ribbon(road, lane, -lane.width, lane.width, height + ROAD_Y, '#435058', 0, lane.length);
    lots.length = 0;
    emitBarrier({ x: barrierX, z: 0, width: 7, yaw: Math.PI / 2 }, {
      scenery: { box: ([x, y, z], ...args) => scenery.box([x, y + height, z], ...args) },
      footprint: (x, z, w, depth, yaw, top) => lots.push(campusFootprint(x, z, w, depth, yaw, height + top)),
    });
  };
  const buildingAt = (x, z, margin = .38) => lots.find(lot => closeToBlock(x, z, lot, margin)) ?? null;
  registerCampus(id, {
    buildScene,
    getCourses: () => courses,
    getReplayPaths: () => [lane],
    getBuildings: () => lots,
    buildingAt,
    safeToRide: (x, z) => x >= display.bounds.minX && x <= display.bounds.maxX &&
      z >= display.bounds.minZ && z <= display.bounds.maxZ && !buildingAt(x, z, .24),
    surfaceAt: (_x, z) => Math.abs(z) <= lane.width,
    rideElevation: () => height,
    nearestSafeRoad: (x, z) => nearestPathSpot([lane], x, z, () => height),
  }, mapRevision);
  const course = makeCourse('ring', 'Harbor Straight', 'Follow the pier road.',
    path, [[0, 'Pier', 3], [66, 'Breakwater', 3], [path.length, 'Harbor mouth', 3]], path.length,
    { campus: id, mapRevision, absolute: true });
  const courses = [course];
  if (makeCurrent) refreshPlayableMaps();
  return { map, course };
}
