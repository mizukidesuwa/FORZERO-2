// @ts-check
import { routeRules } from '../../../data/routes.js';
import { shunde2Names } from '../../../data/shunde2-places.js';
import { shunde2Workshop } from '../../../data/shunde2-road.js';
import { seedRoadNetwork } from '../../road-network.js';
import { park2BridgePath, park2LocalRoads, park2Path, park2RoadAnchor } from './layout.js';

/** Build the first published road network from the same paths used to ride the map. */
export function buildShunde2Network() {
  const { junctions, labels, roads, minimum, gateClearance, approach } = shunde2Workshop;
  const points = Object.fromEntries(Object.entries(junctions).map(([id, anchor]) => [id, park2RoadAnchor(anchor)]));
  const endpoints = Object.fromEntries(Object.entries(labels).map(([id, place]) => [id, shunde2Names[place]]));
  /** @type {Map<string, typeof park2Path>} */
  const paths = new Map(park2LocalRoads.map(({ name, path }) => [name, path]));
  paths.set(shunde2Names.map, park2Path);
  paths.set(shunde2Names.bridge, park2BridgePath);
  const roadSpecs = roads.map(([key, ...stops]) => {
    const name = key === 'main' ? shunde2Names.map : shunde2Names[key];
    const path = paths.get(name);
    if (!path) throw new Error('Missing workshop road: ' + key);
    return /** @type {const} */ ([path, name, ...stops]);
  });
  const network = seedRoadNetwork(points, roadSpecs, endpoints, minimum, routeRules.maxWorkshopLength);
  return { ...network, approach, gateHalfWidth: (/** @type {{path: {width: number}}} */ edge) => edge.path.width - gateClearance };
}
