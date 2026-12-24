// @ts-check
'use strict';

const { mapDefinition } = require('./maps.cjs');
const { districtRules } = require('./district-rules.cjs');

/** @typedef {'trigger' | 'exit'} DistrictZoneKind */
/** @typedef {{id: string, name: string, kind: DistrictZoneKind, x: number, z: number, radius: number}} DistrictZone */
/** @typedef {{sceneId: string, sceneRevision: string, mapId: string, mapRevision: string, courseId: string, rulesId: string, rulesRevision: string}} DistrictSceneRef */
/** @typedef {DistrictSceneRef & {start: Readonly<{x: number, z: number, heading: number}>, zones: readonly Readonly<DistrictZone>[]}} DistrictScene */

/** @type {Map<string, Readonly<DistrictScene>>} */
const scenes = new Map();
const UCL_DISTRICT_SCENE = Object.freeze({ sceneId: 'ucl-district-chase', sceneRevision: '1' });
const SZU_DISTRICT_SCENE = Object.freeze({ sceneId: 'szu-district-chase', sceneRevision: '1' });
const SHUNDE2_DISTRICT_SCENE = Object.freeze({ sceneId: 'shunde2-district-chase', sceneRevision: '1' });
const sceneToken = /^[a-zA-Z0-9][a-zA-Z0-9._-]{0,63}$/;
/** @type {{sceneId:string, sceneRevision:string}} */
let defaultScene = SHUNDE2_DISTRICT_SCENE;

/** @param {DistrictScene} scene @param {{starting?:boolean}} [options] @returns {Readonly<DistrictScene>} */
function registerDistrictScene(scene, {starting = false} = {}) {
  const { sceneId, sceneRevision, mapId, mapRevision, courseId, rulesId, rulesRevision, start, zones } = scene;
  const key = sceneId + '@' + sceneRevision;
  const map = mapDefinition(mapId, mapRevision);
  if (!sceneToken.test(sceneId) || !sceneToken.test(sceneRevision) || scenes.has(key) ||
      !map?.fixedCourses.includes(courseId) || !map.online.includes('fixed') || !districtRules(rulesId, rulesRevision) ||
      ![start.x, start.z, start.heading].every(Number.isFinite)) {
    throw new Error('Invalid district scene: ' + key);
  }
  if (new Set(zones.map(zone => zone.id)).size !== zones.length ||
      !zones.some(zone => zone.kind === 'trigger') || !zones.some(zone => zone.kind === 'exit') ||
      zones.some(zone => !sceneToken.test(zone.id) || !zone.name || !['trigger', 'exit'].includes(zone.kind) ||
        ![zone.x, zone.z, zone.radius].every(Number.isFinite) || zone.radius <= 0)) {
    throw new Error('Invalid district zones: ' + key);
  }
  const registered = Object.freeze({ ...scene, start: Object.freeze({ ...start }),
    zones: Object.freeze(zones.map(zone => Object.freeze({ ...zone }))) });
  scenes.set(key, registered);
  if (starting) defaultScene = registered;
  return registered;
}

/** @param {{sceneId: string, sceneRevision: string}} [ref] @returns {Readonly<DistrictScene> | null} */
function districtScene(ref = defaultScene) {
  return scenes.get(ref.sceneId + '@' + ref.sceneRevision) ?? null;
}

/** @param {DistrictScene} scene @returns {DistrictSceneRef} */
function districtSceneReference({ sceneId, sceneRevision, mapId, mapRevision, courseId, rulesId, rulesRevision }) {
  return { sceneId, sceneRevision, mapId, mapRevision, courseId, rulesId, rulesRevision };
}

/** @param {Readonly<DistrictScene>} scene @param {number} x @param {number} z @param {DistrictZoneKind} kind */
function districtChaseZoneAt(scene, x, z, kind) {
  if (!Number.isFinite(x) || !Number.isFinite(z)) return null;
  return scene.zones.find(zone => zone.kind === kind && Math.hypot(zone.x - x, zone.z - z) <= zone.radius) ?? null;
}

/** @returns {Readonly<DistrictScene>[]} */
function districtScenes() {
  return [...scenes.values()];
}

/** @param {string} mapId @returns {Readonly<DistrictScene> | null} */
function districtSceneForMap(mapId) {
  return [...scenes.values()].find(scene => scene.mapId === mapId) ?? null;
}

registerDistrictScene({
  ...SHUNDE2_DISTRICT_SCENE,
  mapId: 'shunde2', mapRevision: '2.6.6fork-b7', courseId: 'shunde2-lake',
  rulesId: 'district-chase', rulesRevision: '1',
  start: { x: 0, z: -14, heading: -Math.PI },
  zones: [
    { id: '1', kind: 'trigger', name: '栖霭西堤弯', x: -108, z: 106, radius: 10 },
    { id: '2', kind: 'trigger', name: '槿港引道', x: 210, z: 13, radius: 10 },
    { id: 'A', kind: 'exit', name: '苇汐桥口', x: 399, z: 90, radius: 10 },
    { id: 'B', kind: 'exit', name: '栖霭西堤北口', x: -78, z: 285, radius: 10 },
  ],
});

registerDistrictScene({
  sceneId:'gdut-district-chase', sceneRevision:'1',
  mapId:'gdut', mapRevision:'gdut-1', courseId:'tuanknot',
  rulesId:'district-chase', rulesRevision:'1',
  start:{x:381.6,z:6.36,heading:0},
  zones:[
    {id:'1',kind:'trigger',name:'教学中路',x:468.52,z:-114.48,radius:9},
    {id:'2',kind:'trigger',name:'勤奋广场南路',x:468.52,z:89.04,radius:9},
    {id:'A',kind:'exit',name:'教学西廊',x:235.32,z:-114.48,radius:9},
    {id:'B',kind:'exit',name:'工学三号馆',x:610.56,z:169.6,radius:9},
  ],
});

registerDistrictScene({
  sceneId:'zzu-district-chase', sceneRevision:'1',
  mapId:'zzu', mapRevision:'zzu-1', courseId:'heyuan',
  rulesId:'district-chase', rulesRevision:'1',
  start:{x:62.1,z:4.05,heading:-Math.PI/2},
  zones:[
    {id:'1',kind:'trigger',name:'毓秀路',x:66.15,z:-87.75,radius:9},
    {id:'2',kind:'trigger',name:'元和广场',x:178.2,z:12.15,radius:9},
    {id:'A',kind:'exit',name:'岁寒桥',x:-85.05,z:-183.6,radius:9},
    {id:'B',kind:'exit',name:'凌波桥东',x:-109.35,z:101.25,radius:9},
  ],
});

registerDistrictScene({
  sceneId:'whut-district-chase',sceneRevision:'1',mapId:'whut',mapRevision:'whut-1',courseId:'lake-ring',
  rulesId:'district-chase',rulesRevision:'1',
  start:{x:399.84,z:-10.88,heading:.16},
  zones:[
    {id:'1',kind:'trigger',name:'鉴湖东门',x:497.76,z:5.44,radius:9},
    {id:'2',kind:'trigger',name:'鉴湖站',x:242.08,z:-35.36,radius:9},
    {id:'A',kind:'exit',name:'北院球场',x:380.8,z:-227.12,radius:10},
    {id:'B',kind:'exit',name:'鉴湖大门',x:365.84,z:121.04,radius:9},
  ],
});

registerDistrictScene({
  sceneId:'yuehai-district-chase',sceneRevision:'1',mapId:'yuehai',mapRevision:'yuehai-p6',courseId:'wenshan',
  rulesId:'district-chase',rulesRevision:'1',
  start:{x:-61.9,z:33.7,heading:2.99},
  zones:[
    {id:'1',kind:'trigger',name:'文山湖北岸',x:-175.3,z:49.5,radius:10},
    {id:'2',kind:'trigger',name:'南馆东路口',x:49.2,z:12.8,radius:10},
    {id:'A',kind:'exit',name:'杜鹃山西坡',x:-109.4,z:165.5,radius:10},
    {id:'B',kind:'exit',name:'汇智楼东',x:153.3,z:-24.7,radius:10},
  ],
});

registerDistrictScene({
  sceneId:'bloomsbury-district-chase',sceneRevision:'1',mapId:'bloomsbury',mapRevision:'bloomsbury-p6',courseId:'quad',
  rulesId:'district-chase',rulesRevision:'1',
  start:{x:25.8,z:170.2,heading:-.584},
  zones:[
    {id:'1',kind:'trigger',name:'UCL 主门',x:-107,z:-27.6,radius:10},
    {id:'2',kind:'trigger',name:'戈登广场',x:125.2,z:10.4,radius:10},
    {id:'A',kind:'exit',name:'亨特利街',x:-116.3,z:114,radius:10},
    {id:'B',kind:'exit',name:'马利特街',x:123.5,z:188.5,radius:10},
  ],
});

module.exports = {
  UCL_DISTRICT_SCENE, SZU_DISTRICT_SCENE, SHUNDE2_DISTRICT_SCENE,
  districtScene, districtScenes, districtSceneForMap, districtSceneReference, districtChaseZoneAt, registerDistrictScene,
};
