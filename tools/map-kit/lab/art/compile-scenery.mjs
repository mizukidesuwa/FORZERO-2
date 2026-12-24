// @ts-check
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {readFile,stat} from 'node:fs/promises';
import {join} from 'node:path';
import {importStaticModel,release} from './asset.js';
import {preflight,limits} from './contract.js';
import {save} from './export.mjs';
import {designs,dimensions} from './roadside.js';

/** @typedef {keyof typeof designs} PropId */
/** @typedef {{file:string,license:string,source:string}} Credit */
/** @param {Uint8Array | string} bytes */
export const hash=bytes=>createHash('sha256').update(bytes).digest('hex');
/** @param {Buffer} source */
const buffer=source=>Uint8Array.from(source).buffer;
/** @param {number} v */
function srgb(v) {
  if(v<0 || v>1) throw Error('模型颜色超出线性 RGB 范围');
  return v<=.0031308 ? 12.92*v : 1.055*v**(1/2.4)-.055;
}

/** @param {PropId} id @param {Buffer} file */
export async function compilePrototype(id,file) {
  const bytes=buffer(file),spec=preflight(bytes);
  if(spec.images?.length || spec.textures?.length || spec.extensionsRequired?.length ||
     spec.materials?.some((/** @type {{alphaMode?:string,extensions?:unknown,pbrMetallicRoughness?:{baseColorFactor?:number[]}}} */m)=>
       m.extensions || (m.alphaMode??'OPAQUE')!=='OPAQUE'||(m.pbrMetallicRoughness?.baseColorFactor?.[3]??1)!==1))
    throw Error(id+' 试骑只接受不透明顶点色模型');
  const {root,budget}=await importStaticModel(bytes,{opaque:true});
  try {
    const rule=dimensions[id];
    assert.equal(budget.draws,1,id+' 只允许一个静态三角图元');
    assert.equal(budget.colored,1,id+' 需要 COLOR_0 顶点色');
    assert.ok(budget.triangles<=rule.faces,id+' 超过三角形预算');
    assert.ok(Math.abs(budget.ground)<1e-4,id+' 地面原点偏移');
    assert.ok(Math.abs(budget.size[0]-rule.width)<.025,id+' 宽度不符');
    const vertices=Array.from(root[0].vertices),indices=Array.from(root[0].indices);
    let contacts=0;
    const feet=new Set();
    for(let i=0;i<vertices.length;i+=11) {
      if(Math.abs(vertices[i+1])<1e-4) {
        contacts++;
        if(Math.abs(vertices[i])>.35&&Math.abs(vertices[i+2])>.04)feet.add(2*Number(vertices[i]>0)+Number(vertices[i+2]>0));
      }
      for(let k=0;k<3;k++) {
        assert.ok(vertices[i+k]>=rule.min[k]-.0001 && vertices[i+k]<=rule.max[k]+.0001,id+' 顶点超出模型放置范围');
        vertices[i+6+k]=srgb(vertices[i+6+k]);
      }
      // UV tags in gameplay geometry select surface families. This colour-only
      // profile does not forward untrusted UV tags into the renderer.
      vertices[i+9]=0;
      vertices[i+10]=0;
    }
    assert.ok(contacts>=3,id+' 接地不足');
    if(id==='park-bench')assert.equal(feet.size,4,id+' 需要在座面四角下方接地');
    return {mesh:{vertices,indices},budget:{...budget,contacts,forward:rule.forward,collision:false}};
  } finally {
    release(root);
  }
}

/** @param {string|undefined} input */
export async function compileSeries(input) {
  /** @type {PropId[]} */
  const ids=['road-chevron','street-lamp','park-bench'];
  /** @type {Record<string,Credit>} */
  const manifest=input?JSON.parse(await readFile(join(input,'manifest.json'),'utf8')):{};
  if(input) assert.deepEqual(Object.keys(manifest).sort(),ids.slice().sort(),'清单须包含三种既定装饰资产');
  const assets=await Promise.all(ids.map(async id=>{
    /** @type {Record<string,Buffer>} */
    const files={};
    const {file,source,license}=input?manifest[id]:{file:id+'.glb',source:'FORZERO',license:'PolyForm Noncommercial 1.0.0'};
    const credit={file,source,license};
    if(typeof credit.source!=='string'||!credit.source.trim()||typeof credit.license!=='string'||!credit.license.trim())throw Error(id+' 缺少作者或许可说明');
    if(credit.file!==id+'.glb' && credit.file!==id+'.gltf') throw Error(id+' 文件名与清单不符');
    if(input) {
      const path=join(input,credit.file);
      if((await stat(path)).size>limits.bytes)throw Error(id+' 超过 2 MiB');
      files[credit.file]=await readFile(path);
    } else {
      const product=designs[id]();
      const binary=save(product,true);
      assert.ok(Buffer.isBuffer(binary));
      files[id+'.glb']=binary;
      files[id+'.gltf']=Buffer.from(JSON.stringify(save(product,false)));
      for(const piece of product)piece.dispose();
    }
    const {mesh,budget}=await compilePrototype(id,files[credit.file]);
    if(!input) {
      const gltf=await compilePrototype(id,files[id+'.gltf']);
      assert.deepEqual(gltf.mesh,mesh,id+' GLB 与 glTF 回读不一致');
    }
    const hashes=Object.fromEntries(Object.entries(files).map(([file,bytes])=>[file,hash(bytes)]));
    return {id,mesh,files,credit,budget,hashes};
  }));
  return {models:Object.fromEntries(assets.map(({id,mesh})=>[id,mesh])),
    files:Object.assign({},...assets.map(item=>item.files)),
    manifest:Object.fromEntries(assets.map(({id,credit})=>[id,credit])),
    report:assets.map(({id,credit,budget,hashes})=>({id,...credit,...budget,hashes}))};
}
