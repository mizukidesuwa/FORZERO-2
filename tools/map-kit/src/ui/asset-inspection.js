// @ts-check
import { structureIssues } from './asset-structure.js';
import { Shape } from '../core/shape.js';
import { shapeBounds } from '../render/bounds.js';
import { initialPlacement, starter } from '../data/asset-examples.js';
import { mapAssetDefinitions } from '../data/map-authoring.js';
import { parseMapPackage } from '../world/map-package-format.js';
import { createMapPackageScene } from '../world/map-package-scene.js';

/** @typedef {import('./asset-structure.js').AssetScene} AssetScene */
/** @typedef {import('./asset-structure.js').Footprints} Footprints */
/** @typedef {import('./asset-structure.js').Diagnostic} Diagnostic */

/** @param {keyof typeof mapAssetDefinitions} id */
export function exampleMap(id) {
  const definition = mapAssetDefinitions[id];
  const asset = initialPlacement(id,definition,[10,12]);
  return {...starter(), assetVersion:definition.since, assets:[asset]};
}

/** @param {string} asset @param {unknown} input @param {Shape} mesh @param {Footprints} solids */
export function inspectGeometry(asset, input, mesh, solids) {
  /** @type {Diagnostic[]} */
  const issues = [];
  const {vertices,indices} = mesh, count = vertices.length/11;
  if (!Number.isInteger(count) || !count || !vertices.every(Number.isFinite)) {
    issues.push({code:'VERTICES',asset,part:'vertices',input,actual:vertices.findIndex(v=>!Number.isFinite(v)),
      expected:'finite XYZ, normal, RGB, UV',hint:'检查尺寸、截面、局部坐标和地面采样。'});
  }
  if (!indices.length || indices.length%3 || indices.some(i=>!Number.isInteger(i) || i<0 || i>=count)) {
    issues.push({code:'INDICES',asset,part:'indices',input,actual:indices.length,expected:'valid indexed triangles',
      hint:'检查三角面和追加网格的起始顶点。'});
  }
  for (const [i,lot] of solids.entries()) {
    if (![lot.x,lot.z,lot.yaw,lot.w,lot.depth,lot.height].every(Number.isFinite) || lot.w<=0 || lot.depth<=0) {
      issues.push({code:'FOOTPRINT',asset,part:'footprints['+i+']',input,actual:lot,expected:'positive width and depth, finite pose',
        hint:'碰撞和网格应共用同一个放置变换。'});
    }
  }
  return {asset,vertices:count,triangles:indices.length/3,bounds:shapeBounds(vertices),footprints:solids.length,issues};
}

/** @param {AssetScene} scene @param {number} index @param {import('../world/map-package-format.js').MapAsset} spec */
export function inspectPlacement(scene,index,spec) {
  const mesh = new Shape();
  const solids = scene.authoring.drawAsset(index,mesh);
  const report = inspectGeometry(spec.id,spec,mesh,solids);
  if (!report.issues.length) report.issues.push(...structureIssues(spec,mesh,solids,scene.provider.rideElevation));
  if (spec.collides !== Boolean(solids.length)) report.issues.push({
    code:'COLLISION',asset:spec.id,part:'footprints',input:spec,actual:solids.length,expected:spec.collides?'one or more':0,
    hint:'核对目录碰撞规则与 footprint 回调。'
  });
  return {mesh,solids,report};
}

/** @param {string} json */
export function inspectMap(json) {
  const pack = parseMapPackage(json);
  const scene = createMapPackageScene(pack);
  return pack.assets.map((spec,index)=>inspectPlacement(scene,index,spec).report);
}
