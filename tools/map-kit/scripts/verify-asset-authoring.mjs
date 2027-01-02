import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { readdirSync } from 'node:fs';
import { resolve } from 'node:path';
import { cross, dot, subtract, withRandom } from '../src/core/math.js';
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
// The limbs are open tubes. Only the leaves are closed and single-sided.
function checkLeafFans({vertices,indices,leafStart}) {
  const {index,vertex}=leafStart;
  assert.ok(index>0 && index<indices.length && index%3===0);
  assert.ok(indices.slice(0,index).every(i=>i<vertex));
  assert.ok(indices.slice(index).every(i=>i>=vertex && i<vertices.length/11));
  const edges=new Map();
  for(let i=index;i<indices.length;i+=3) {
    const tri=indices.slice(i,i+3);
    const [a,b,c]=tri.map(j=>vertices.slice(j*11,j*11+3));
    const normal=cross(subtract(b,a),subtract(c,a));
    const facing=tri.reduce((sum,j)=>sum+dot(normal,vertices.slice(j*11+3,j*11+6)),0);
    assert.ok(facing>0,'Inverted or degenerate leaf triangle');
    for(let k=0;k<3;k++) {
      const u=tri[k], v=tri[(k+1)%3];
      const edge=u+','+v;
      assert.ok(!edges.has(edge),'Duplicate leaf edge');
      edges.set(edge,v+','+u);
    }
  }
  for(const reverse of edges.values()) assert.ok(edges.has(reverse),'Open leaf fan');
}

// The street-life sample covers the bike rack. Check all three avenue trees
// separately, including the two tubes read by the trunk and limewash exporters.
for(const index of [0,1,2]) {
  const tree=new Shape(), tubes=[];
  tree.tube=(...args)=>{tubes.push(args);Shape.prototype.tube.apply(tree,args);};
  withRandom(noSharedRandom,()=>emitters.emitCampusStreetLife({mode:'plane',index},{scenery:tree}));
  const lean=.27*(index-1);
  assert.deepEqual(tubes[0].slice(0,4),[[0,-.14,0],[lean,3.5,0],.41,.26]);
  assert.deepEqual(tubes[1],[[0,.1,0],[lean*.31,1.08,0],.415,.37,'#d4cfc1',7,false]);
  assert.deepEqual(tubes[0].slice(5),[7,false]);
  checkLeafFans(tree);
  // Original prototype budget before the limewash rebuild. Keep the space
  // beside the trunk clear even on the smallest (0.64 scale) plantings.
  assert.ok(tree.vertices.length<=485*11 && tree.indices.length<=452*3);
  for(let i=32*11;i<tree.vertices.length;i+=11) {
    const [x,y,z]=tree.vertices.slice(i,i+3);
    assert.ok(y>=3.15 && (Math.hypot(x,z)<=1.2 || y>=4.25),'Low branch on plane '+index);
  }
}
// The street trees share a planting site and lower stem with the hillside
// version. The exporter measures the first upward tube at each site.
for(const roadside of [true,false]) for(const habitat of ['grove','bank']) {
  for(const height of [6.48,9.405]) for(const canopyCeiling of [Infinity,5.63,4.28]) {
    const spec={x:3.5,y:1.31,z:-8,height,roadside,habitat,canopyClearance:3.57};
    const scenery=new Shape(), foliage=new Shape(), stems=[], reference=[];
    const tubes=[];
    scenery.tube=(...args)=>{tubes.push(args); Shape.prototype.tube.apply(scenery,args);};
    withRandom(noSharedRandom,()=>{
      emitters.emitMountainTree(spec,{scenery:new Shape(),foliage:new Shape(),trunkFootprint:(...a)=>reference.push(a)});
      emitters.emitMountainTree({...spec,compactBranches:true,canopyCeiling},
        {scenery,foliage,trunkFootprint:(...a)=>stems.push(a)});
    });
    assert.deepEqual(stems,[tubes[0].slice(0,3)]);
    assert.deepEqual(stems[0][0],reference[0][0]);
    assert.equal(stems[0][2],reference[0][2]);
    const budget=roadside?(habitat==='bank'?118:72):38;
    assert.ok(foliage.indices.length && scenery.indices.length+foliage.indices.length<=budget*3);
    for(const layer of [scenery,foliage]) {
      assert.ok(layer.vertices.every(Number.isFinite));
      for(let i=1;i<layer.vertices.length;i+=11) {
        const y=layer.vertices[i]-spec.y;
        if(layer===foliage) assert.ok(y>=spec.canopyClearance-1e-6,'Low avenue crown');
        assert.ok(y<=canopyCeiling+1e-6,'Tree intersects a gate beam');
      }
    }
  }
}
// One collision footprint covers both cars and scooters. At any orientation
// the paint, lights and handlebars must stay inside the existing slab.
for (const [yaw,scale] of [[0,1],[.83,.72],[-1.25,1.4]]) {
  const scenery = new Shape(), footprints = [], wheels = [];
  const spec = { x:3, y:1.5, z:-7, yaw, scale, mode:'parking', index:0, accent:'#147a78', collides:true };
  scenery.tube = (...args) => {
    const start = scenery.vertices.length;
    Shape.prototype.tube.apply(scenery,args);
    if (args[2] > .2 * scale) {
      const ring = scenery.vertices.slice(start);
      wheels.push(Math.min(...ring.filter((_,i) => i % 11 === 1)));
    }
  };
  withRandom(noSharedRandom, () => emitters.emitTransitBay(spec,{scenery,footprint:(...a)=>footprints.push(a)}));
  assert.deepEqual(footprints, [[spec.x,spec.z,11*scale,2.6*scale,yaw,spec.y+1.5*scale]]);
  assert.equal(wheels.length,12);
  for (const base of wheels) assert.ok(Math.abs(base - spec.y - .09*scale) < 1e-6, 'Parking tyre off the slab');
  const c = Math.cos(yaw), s = Math.sin(yaw), v = scenery.vertices;
  for (let i=0; i<v.length; i+=11) {
    const dx = (v[i]-spec.x)/scale, dz = (v[i+2]-spec.z)/scale, y = (v[i+1]-spec.y)/scale;
    assert.ok(Math.abs(c*dx-s*dz)<=5.5+1e-6 && Math.abs(s*dx+c*dz)<=1.3+1e-6 && y>=-1e-6 && y<=1.5+1e-6);
  }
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
