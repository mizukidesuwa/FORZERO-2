import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { readdirSync } from 'node:fs';
import { resolve } from 'node:path';
import { withRandom } from '../src/core/math.js';
import * as emitters from '../src/world/assets/index.js';
import { mapAssetCatalogVersion, mapAssetDefinitions } from '../src/data/map-authoring.js';
import { parseMapPackage } from '../src/world/map-package-format.js';
import { Shape } from '../src/core/shape.js';
import { structureIssues } from '../src/ui/asset-structure.js';
import { worldShapes, treeSites, lampSites, transitSites } from '../src/world/geometry.js';
import { exampleMap, inspectMap } from '../src/ui/asset-inspection.js';
import { assetIndex, search } from './lib/asset-index.mjs';
import { internalSample, recipes } from './lib/asset-examples.mjs';

// Starting from the index alone would silently miss a newly exported emitter.
const assets = new URL('../src/world/assets/', import.meta.url);
for (const name of readdirSync(assets)) {
  if (name === 'index.js' || !name.endsWith('.js')) continue;
  const category = await import(new URL(name, assets));
  for (const [symbol, emit] of Object.entries(category)) {
    if (/^emit[A-Z]/.test(symbol)) assert.equal(emitters[symbol], emit, name + ' missing from assets/index.js: ' + symbol);
  }
}
const noSharedRandom = () => assert.fail('An independent preview consumed the world random stream');
const rows=assetIndex(), available=rows.filter(r=>r.kind==='public'), internal=rows.filter(r=>r.kind==='internal');
const layout=()=>[...worldShapes.map(s=>[s.vertices.length,s.indices.length]),treeSites.length,lampSites.length,transitSites.length];
const before=layout();
assert.equal(available.length,35);
assert.equal(mapAssetCatalogVersion,9);
assert.deepEqual(available.map(r=>r.id).sort(),Object.keys(mapAssetDefinitions).sort());
assert.deepEqual(internal.map(r=>r.symbol).sort(),Object.keys(recipes).sort());
assert.deepEqual([...available,...internal].map(r=>r.symbol).sort(),Object.keys(emitters).filter(s=>s.startsWith('emit')).sort());
for(const {id,definition,source} of available) {
  assert.equal(source.split(':')[0],definition.source);
  const map=exampleMap(id), json=JSON.stringify(map);
  const [report]=withRandom(noSharedRandom, () => inspectMap(json));
  assert.equal(report.asset,id);
  assert.deepEqual(report.issues,[]);
  if(definition.since>1) assert.throws(()=>parseMapPackage(JSON.stringify({...map,assetVersion:definition.since-1})),/catalogue version/);
  for(const [name,rule] of Object.entries(definition.parameters)) if(rule.required) {
    const broken=JSON.parse(json);
    delete broken.assets[0][name];
    assert.throws(()=>parseMapPackage(JSON.stringify(broken)),/assets\[0\]/,id+'.'+name);
  }
}
for(const {symbol} of internal) {
  const {report}=withRandom(noSharedRandom, () => internalSample(symbol));
  assert.deepEqual(report.issues,[]);
  const map=exampleMap('park-bench');
  assert.throws(()=>parseMapPackage(JSON.stringify({...map,assets:[{id:symbol,x:10,z:12}]})),/unknown public asset/);
}
assert.deepEqual(layout(),before,'Independent previews must leave live geometry and sites untouched');
for(const [query,want] of [['长椅','park-bench'],['public crane','portal-crane'],['双鲤','emitLeapingCarp'],['倒角','Shape.beveledBox'],
  ['智苑食堂','emitWhutCanteenFrontage'],['智园服务站','emitWhutServiceFrontage'],['智园二舍','emitWhutDormFrontage'],['智园 铺装','emitWhutZhiyuanGrounds']]) {
  assert.ok(search(rows,query).some(r=>r.id===want),query);
}

function cli(args,input,success=true) {
  const result=spawnSync(process.execPath,['scripts/assets.mjs',...args,'--json'],{cwd:resolve(import.meta.dirname,'..'),encoding:'utf8',input});
  assert.equal(result.status,success?0:1,result.stderr+result.stdout.slice(0,300));
  return JSON.parse(result.stdout);
}
assert.ok(cli(['describe','park-bench']).calls.some(f=>f.includes('src/world/map-package-scene.js:')));
const sample=cli(['example','masonry-arch']);
assert.equal(cli(['check','-'],JSON.stringify(sample)).results[0].footprints,1);
for(const [bad,part] of [[{...sample,width:undefined},'width'],[{...sample,yaw:90},'yaw'],[{...sample,typo:3},'typo'],[{...sample,id:'emitLeapingCarp'},'id']]) {
  const result=cli(['check','-'],JSON.stringify(bad),false);
  assert.equal(result.ok,false);
  const error=result.issues?.[0]??result.results[0].issues[0];
  assert.equal(error.part,'assets[0].'+part);
  for(const field of ['code','asset','part','input','actual','expected','hint']) assert.ok(Object.hasOwn(error,field));
}
console.log('Checked '+available.length+' public map assets and '+internal.length+' internal examples, strict input and isolated geometry.');

const full=cli(['check','all']);
assert.equal(full.cases,21);
assert.equal(full.count,available.length+internal.length);
const damaged=new Shape();
const spec={id:'emitCourtyardBench',x:0,z:0,yaw:Math.PI/4};
emitters.emitCourtyardBench(spec,{scenery:damaged});
for(let i=2;i<24*11;i+=11) damaged.vertices[i]+=3;
assert.equal(structureIssues(spec,damaged,[],()=>0)[0].code,'SEAT_CONTACT');
assert.throws(()=>emitters.localFrame({x:0,z:0,scale:0}),RangeError);
console.log('Verified 21 rotation, slope and crane clearance scenarios, including a detached-seat negative control.');

for(const symbol of ['emitLeapingCarp','emitWhutCanteenFrontage','emitWhutZhiyuanGrounds','localModel','loftRings']) {
  const {code}=cli(['example',symbol]);
  const sample=spawnSync(process.execPath,['--input-type=module','-'],{cwd:resolve(import.meta.dirname,'..'),input:code,encoding:'utf8'});
  assert.equal(sample.status,0,sample.stderr);
}
const profile=[[0,0,.2,.1],[1,.4,.4,.3],[2,.5,.1,.1]];
const rings=emitters.ellipseSections(profile,8);
const part=new Shape(), target=new Shape();
emitters.loftRings(part,rings,side=>side<2?'#ab8146':'#477866');
assert.equal(part.indices.length,32*3);
assert.throws(()=>emitters.ellipseSections(profile,2),RangeError);
assert.throws(()=>emitters.ellipseSections([...profile,profile.at(-1)],8),RangeError);
assert.throws(()=>emitters.loftRings(part,[rings[0],rings[1].slice(1)],()=>''),RangeError);
assert.throws(()=>emitters.appendModel(part,part,{x:0,z:0}),/itself/);
target.box([0,0,0],[1,1,1],'#778899');
const offset=target.vertices.length/11, start=target.indices.length;
part.vertices[9]=2;
part.vertices[10]=-32;
emitters.appendModel(target,part,{x:10,y:3,z:8,yaw:Math.PI/2,scale:2});
assert.deepEqual(target.indices.slice(start),part.indices.map(i=>i+offset));
for(let i=0;i<part.vertices.length;i+=11) {
  const [x,y,z,nx,ny,nz]=part.vertices.slice(i,i+6);
  const out=target.vertices.slice(offset*11+i,offset*11+i+11);
  [10+2*z,3+2*y,8-2*x,nz,ny,-nx].forEach((expected,j)=>assert.ok(Math.abs(out[j]-expected)<1e-8));
  assert.deepEqual(out.slice(6),part.vertices.slice(i+6,i+11));
}
console.log('Executable helper examples and cached, transformed, indexed ring meshes passed.');
