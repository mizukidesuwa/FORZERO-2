// @ts-check
import { mapPackageFormat, mapPackageVersion } from './map-authoring.js';

/** @typedef {{parameters: Record<string, {type:string,default?:unknown, min?:number, max?:number}>}} AssetDefinition */

/**
 * Only for creating a draft. The importer must still reject missing required fields.
 * @param {string} id @param {AssetDefinition} asset @param {number[]} point
 * @returns {{id:string,x:number,z:number} & Record<string,unknown>}
 */
export function initialPlacement(id, asset, [x,z]) {
  /** @type {{id:string,x:number,z:number} & Record<string,unknown>} */
  const spec = {id,x,z};
  for (const [key,rule] of Object.entries(asset.parameters)) {
    if (key==='x' || key==='z') continue;
    spec[key] = rule.default ?? Math.min(rule.max ?? 2,Math.max(rule.min ?? 0,2));
  }
  return spec;
}

/** Shared straight course for the offline editor and executable examples. */
export function starter() {
  return {
    format:mapPackageFormat, schemaVersion:mapPackageVersion, assetVersion:1, id:'new-map', mapRevision:'1',
    name:'新地图', station:'出发站', bounds:{minX:-100,maxX:100,minZ:-70,maxZ:70}, rotation:0,
    terrain:{ rows:9, columns:13, heights:Array(117).fill(0), color:'#8d9b75' },
    spawn:{point:[-65,0],heading:0}, resetPoints:[],
    roads:[{id:'main-road',halfWidth:3.5,surface:'paved',points:[[-80,0],[80,0]]}],
    courses:[{id:'straight',name:'主路计时',sections:[{road:'main-road',start:.15,end:.9}],
      gates:[{at:0,name:'起点',halfWidth:3},{at:1,name:'终点',halfWidth:3}]}],
    assets:[],
  };
}
