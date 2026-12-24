// Hong Kong decoration trial. Use the same import and geometry checks as the first-generation lab.
import assert from 'node:assert/strict';
import {mkdir,readFile,writeFile} from 'node:fs/promises';
import {join,resolve,relative} from 'node:path';
import {parseArgs} from 'node:util';
import {spawnSync} from 'node:child_process';
import {Shape} from '../../src/core/shape.js';
import {courseLayoutFingerprint} from '../../src/race/route-layout.js';
import {parseMapPackage} from '../../src/world/map-package-format.js';
import {createMapPackageScene} from '../../src/world/map-package-scene.js';
import {compileScene} from '../../scripts/native/compile.mjs';
import {stockBike} from '../../scripts/native/bike.mjs';
import {compileSeries,hash} from './compile-scenery.mjs';
import {replacementRenderer} from './place-roadside.js';

const {values:{trial,input,only,ride}}=parseArgs({options:{
  trial:{type:'string'},input:{type:'string'},only:{type:'string',default:'all'},ride:{type:'boolean'}
}});
if(!trial || !/^[a-z0-9][a-z0-9-]{0,43}$/.test(trial))
  throw Error('Use --trial=coast-01 [--input=<models>] [--only=all|original|park-bench|street-lamp|road-chevron] [--ride]');
const root=resolve(import.meta.dirname,'../../../..');
const out=join(root,'build/map-art',trial);
const batch=await compileSeries(input);
if(!['all','original',...Object.keys(batch.models)].includes(only)) throw Error('Unknown decoration: '+only);
const pack=parseMapPackage(await readFile(new URL('../../src/world/maps/packs/tai-tam-tuk.json',import.meta.url),'utf8'));
pack.id='art-'+trial;
const selected=Object.fromEntries(Object.entries(batch.models).filter(([id])=>only==='all'||id===only));
const counts={};
const original=createMapPackageScene(pack);
const updated=createMapPackageScene(pack,{decorate:replacementRenderer(selected,counts)});
assert.deepEqual(updated.authoring.footprints,original.authoring.footprints,'碰撞占地变更');
const tracks=updated.events.map(courseLayoutFingerprint);
assert.deepEqual(tracks,original.events.map(courseLayoutFingerprint),'赛线布局变更');
assert.equal(tracks.length,4);
let triangles=0,originalTriangles=0;
for(const [i,spec] of pack.assets.entries()) {
  if(!Object.hasOwn(selected,spec.id))continue;
  const before=new Shape(),after=new Shape();
  assert.deepEqual(original.authoring.drawAsset(i,before),[]);
  assert.deepEqual(updated.authoring.drawAsset(i,after),[]);
  assert.ok(after.vertices.every(Number.isFinite));
  assert.ok(after.indices.every((/** @type {number} */ n)=>n>=0 && n<after.vertices.length/11));
  const times=spec.id==='road-chevron'?spec.count:1;
  assert.equal(after.indices.length,batch.models[spec.id].indices.length*times,spec.id);
  triangles+=after.indices.length/3;
  originalTriangles+=before.indices.length/3;
}
const bike=stockBike(join(root,'assets/maps/tai-tam-tuk/scene.fzmesh'));
const baseline=compileScene(pack,bike);
const placed={};
const result=compileScene(pack,bike,{decorate:replacementRenderer(selected,placed)});
assert.ok(baseline.world.buf.equals(result.world.buf),'Collision or reset data changed');
assert.deepEqual(result.scene.events.map(courseLayoutFingerprint),tracks);
const expected={};
for(const item of pack.assets) if(Object.hasOwn(selected,item.id))
  expected[item.id]=(expected[item.id]??0)+(item.id==='road-chevron'?item.count:1);
assert.deepEqual(counts,expected);
assert.deepEqual(placed,expected);
assert.equal(baseline.mesh.buf.equals(result.mesh.buf),only==='original');
await mkdir(join(root,'build/map-art'),{recursive:true});
await mkdir(out);
await mkdir(join(out,'models'));
for(const [name,data] of Object.entries(batch.files))
  await writeFile(join(out,'models',name),data,{flag:'wx'});
const report={trial,only,placed,tracks,triangles,originalTriangles,models:batch.report,
  footprints:original.authoring.footprints.length,
  world:hash(result.world.buf),mesh:hash(result.mesh.buf)};
for(const [name,data] of [['world.fzwq',result.world.buf],['scene.fzmesh',result.mesh.buf],
    ['models/manifest.json',JSON.stringify(batch.manifest,null,2)],['report.json',JSON.stringify(report,null,2)]])
  await writeFile(join(out,name),data,{flag:'wx'});
console.log('Trial',out,placed,tracks);
if(ride) {
  const exe=join(root,'build',process.platform==='win32'?'FORZERO 2.exe':'FORZERO 2');
  const child=spawnSync(exe,['--preview-map='+relative(root,out)],{cwd:root,stdio:'inherit'});
  if(child.error)throw child.error;
  process.exitCode=child.status??1;
}
