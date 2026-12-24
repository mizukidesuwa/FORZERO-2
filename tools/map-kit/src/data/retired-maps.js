// @ts-check
// Explicit historical fixtures only. No player or server entry imports this file.
import { registerMapDefinition } from './maps.js';
import { registerDistrictScene, UCL_DISTRICT_SCENE, SZU_DISTRICT_SCENE } from './modes.js';

registerMapDefinition({
  id: 'szu', mapRevision: '2.6.6',
  display: { name: '深圳大学 · 粤海校区', station: '深大站', arrival: [309.29844249539167, .041, -221.60334527996855], heading: 0,
    bounds: { minX: -448, maxX: 437, minZ: -448, maxZ: 485 } },
  labels: { title: '校园俯视地图', button: '校园小地图', free: '校内外道路', zoom: '看全校', freeZoom: '看校外', stationHint: '沿校门可接入校外公路' },
  fixedCourses: ['libraries', 'lakes', 'teaching', 'ring', 'endurance', 'dujuan-climb', 'dujuan-descent', 'lixiang-park', 'canghai-tech'],
  workshop: { revision: 'szu-network-v1' }, seed: { prefix: 'S', version: 2, generator: 'shenzhen' },
  online: ['fixed', 'seed', 'network'],
}, { starting: true });
registerMapDefinition({
  id: 'ucl', mapRevision: '2.6.6',
  display: { name: '伦敦 · Bloomsbury', station: 'UCL 旅行站', arrival: [11, .041, 0], heading: 0,
    bounds: { minX: -273, maxX: 453, minZ: -194, maxZ: 566 } },
  labels: { title: 'Bloomsbury 地图', button: '街区小地图', free: 'Bloomsbury 街道', zoom: '看街区', stationHint: '旅行站位于 Gower Street 校门旁', rotation: .56 },
  fixedCourses: ['quad-sprint', 'square-circuit', 'bloomsbury-endurance', 'medical-chicane', 'st-pancras-squares', 'store-museum-gp', 'alleyway-slalom'],
  workshop: { revision: 'ucl-network-v1' }, seed: { prefix: 'U', version: 2, generator: 'london' },
  online: ['fixed', 'seed', 'network'], sceneSeed: 248091, recordPrefix: 'london-bloomsbury-2:',
});

registerDistrictScene({
  ...UCL_DISTRICT_SCENE,
  mapId: 'ucl', mapRevision: '2.6.6', courseId: 'square-circuit',
  rulesId: 'district-chase', rulesRevision: '1',
  start: { x: 120, z: 180, heading: -Math.PI / 2 },
  zones: [
    { id: '1', kind: 'trigger', name: 'Gordon Square 西北角', x: 120, z: 79, radius: 8 },
    { id: '2', kind: 'trigger', name: 'Gordon Square 东北角', x: 213, z: 79, radius: 8 },
    { id: 'A', kind: 'exit', name: 'Gower Place 西口', x: 1, z: -81, radius: 8 },
    { id: 'B', kind: 'exit', name: 'Upper Woburn Place 东口', x: 335, z: -51, radius: 8 },
  ],
}, { starting: true });

registerDistrictScene({
  ...SZU_DISTRICT_SCENE,
  mapId: 'szu', mapRevision: '2.6.6', courseId: 'libraries',
  rulesId: 'district-chase', rulesRevision: '1',
  start: { x: -52, z: 15, heading: -0.23 },
  zones: [
    { id: '1', kind: 'trigger', name: '汇智楼南侧广场', x: -2, z: 91, radius: 9 },
    { id: '2', kind: 'trigger', name: '中部教学路', x: 78, z: -23, radius: 9 },
    { id: 'A', kind: 'exit', name: '东侧联络道口', x: 139, z: 53, radius: 9 },
    { id: 'B', kind: 'exit', name: '立德门内侧口', x: -92, z: 39, radius: 9 },
  ],
});
