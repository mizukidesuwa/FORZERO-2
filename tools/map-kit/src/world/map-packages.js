// Map-production registry. Player libraries are owned by the native client.
import { mapContentKey } from '../core/content-identity.js';
import { mapDefinition, registerMapDefinition } from '../data/maps.js';
import { MapPackageError, validateMapPackage } from './map-package-format.js';
import { createMapPackageScene } from './map-package-scene.js';
import { registerCampus } from './registry.js';
import { refreshPlayableMaps } from './scene-builder.js';

export function registerBundledMapPackage(source) {
  const pack = validateMapPackage(source);
  if (mapDefinition(pack.id)) throw new MapPackageError(pack.id, 'duplicate map ID');
  const key = mapContentKey(pack.id, pack.mapRevision);
  const scene = createMapPackageScene(pack);
  registerMapDefinition({
    id: pack.id, mapRevision: pack.mapRevision,
    display: {
      name: pack.name, station: pack.station, arrival: scene.arrival.p, heading: scene.arrival.heading, bounds: pack.bounds,
    },
    labels: {
      title: pack.name, button: '地图', free: pack.name, zoom: '看全图', stationHint: pack.station, rotation: pack.rotation,
    },
    fixedCourses: pack.courses.map(course => course.id),
    online: ['fixed'],
    recordPrefix: key + ':', packageMap: true,
  }, { makeCurrent: !mapDefinition(pack.id) });
  registerCampus(pack.id, scene.provider, pack.mapRevision);
  refreshPlayableMaps();
  return pack;
}
