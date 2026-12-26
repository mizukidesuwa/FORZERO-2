// Deterministic maps. No padding or unknown fields are used to cross the old byte limit.
import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {mkdir,readFile,writeFile} from 'node:fs/promises';
import {dirname,join} from 'node:path';
import {starter} from '../src/data/asset-examples.js';
import {mapAuthoringLimits as limits} from '../src/data/map-authoring.js';
import {parseMapPackage,validateMapPackage} from '../src/world/map-package-format.js';
import {createMapPackageScene} from '../src/world/map-package-scene.js';

const rows=(n,fn)=>Array.from({length:n},(_,i)=>fn(i));
const road=(id,points)=>({id,halfWidth:3.5,surface:'paved',points});
const gates=n=>rows(n,i=>({name:'G'+i,at:i/(n-1)}));
const bounds=(x,z=x)=>({minX:-x,maxX:x,minZ:-z,maxZ:z});
const course=(id,road,n=2)=>({id,name:id,sections:[{road,start:.06,end:.94}],gates:gates(n)});
function quarry() {
  const span=32, cell=16, edge=span*cell/2;
  const roads=[road('main-road',[[-edge,0],[edge,0]])];
  for (let i=-4;i<=4;i++) {
    if (i) roads.push(road('row-'+i,[[-edge,cell*i*4],[edge,cell*i*4]]));
    roads.push(...rows(8,j=>road('col-'+i+'-'+j,[[i*cell*4,-edge+j*64],[i*cell*4,-edge+(j+1)*64]])));
  }
  const assets=rows(span*span,i=>({
    id:'quarry-block',x:i%span*cell+cell/2-edge,z:Math.floor(i/span)*cell+cell/2-edge,
    width:4+Math.sin(i),depth:3+Math.cos(i),height:1.6+Math.cos(2*i),yaw:Math.sin(3*i),collides:true
  }));
  const heights=rows(97*97,i=>6+Math.cos(i%97/9)*Math.sin(Math.floor(i/97)/8)*4);
  return {...starter(),id:'quarry-grid',name:'采石场方格路',assetVersion:2,bounds:bounds(288),
    roads,assets,terrain:{rows:97,columns:97,heights,color:'#8d9b75'},
    spawn:{point:[-236,0],heading:0},courses:[course('sprint','main-road',6)]};
}

// Exercise distant coordinates in the same import, ride and restart flow as quarry.
function highland() {
  const m=quarry(), offset=63000, n=129;
  m.schemaVersion=3;
  m.bounds={minX:offset-288,maxX:offset+288,minZ:-offset-288,maxZ:-offset+288};
  const shift=([x,z])=>[x+offset,z-offset];
  m.spawn.point=shift(m.spawn.point);
  for (const r of m.roads) r.points=r.points.map(shift);
  for (const a of m.assets) { a.x+=offset; a.z-=offset; }
  m.terrain={...m.terrain,rows:n,columns:n,
    heights:rows(n*n,i=>600+Math.cos(i%n/12)*Math.sin(Math.floor(i/n)/11)*4)};
  m.cliffs=rows(33,i=>({minX:offset-256+i*15,maxX:offset-254+i*15,minZ:-offset-280,maxZ:-offset-278}));
  m.traffic={leftHand:false,routes:[{id:'line',road:'row-1',direction:'forward',vehicleKinds:['bike']}],works:[]};
  return m;
}

async function save(path,draft) {
  const text=JSON.stringify(draft);
  const pack=parseMapPackage(text);
  const scene=createMapPackageScene(pack);
  const bytes=Buffer.byteLength(JSON.stringify(pack));
  const meters=Math.round(scene.authoring.lanes.reduce((s,x)=>s+x.path.length,0));
  if (pack.id==='quarry-grid' || pack.id==='cycle-crossing') assert.ok(bytes>240000);
  if (pack.id==='district') {
    assert.equal(scene.authoring.traffic.routes.length,512);
    assert.equal(pack.courierSites.length,512);
    assert.equal(pack.resetPoints.length,512);
    assert.equal(scene.events.length,256);
  }
  if (pack.id==='switchbacks') {
    assert.equal(meters,199960);
    assert.ok(scene.events[0].length>94000);
    assert.equal(scene.events[0].gates.length,1024);
  }
  if (pack.id==='stone-yard') assert.equal(scene.authoring.footprints.length,20000);
  console.log(JSON.stringify({path,sourceBytes:Buffer.byteLength(text),canonicalBytes:bytes,roads:pack.roads.length,meters,
    assets:pack.assets.length,courses:scene.events.length,firstCourseMeters:Math.round(scene.events[0].length)}));
  await mkdir(dirname(path),{recursive:true});
  await writeFile(path,text);
}

function district() {
  const roads=rows(limits.roads,i=>{
    const x=i%32*50-800,z=(Math.floor(i/32)-16)*15;
    return road('link-'+i,[[x,z],[x+50,z]]);
  });
  const routes=rows(limits.trafficRoutes,i=>({id:'line-'+i,road:roads[i].id,direction:'forward',vehicleKinds:['bike']}));
  const courses=rows(limits.courses,i=>course('ride-'+i,roads[i].id));
  // 50 metres leave just enough space for two 6 metre start approaches.
  for (const c of courses) Object.assign(c.sections[0],{start:.12,end:.88});
  const resetPoints=rows(limits.resetPoints,i=>({point:roads[i].points[0],heading:0}));
  const courierSites=rows(limits.courierSites,i=>({id:'drop-'+i,name:'Stop '+i,
    courseId:courses[Math.floor(i/2)].id,gateIndex:i%2}));
  return {...starter(),id:'district',schemaVersion:3,bounds:bounds(850,270),roads,courses,resetPoints,
    courierSites,traffic:{routes,works:[],leftHand:false}};
}
function switchbacks() {
  // Forty parallel five-kilometre roads. Connect the first nineteen to
  // make one continuous timing route with a gate roughly every 92 m.
  const roads=[],sections=[];
  for (let i=0;i<40;i++) {
    const x=i%2 ? 2495 : -2495, z=i*20;
    const id='leg-'+i;
    const points=i ? [[-x,z],[x,z]] : rows(limits.roadNodes,j=>[-x+2*x*j/(limits.roadNodes-1),z]);
    roads.push(road(id,points));
    if (i<19) sections.push({road:id,start:i?0:.01,end:i===18?.99:1});
    if (i<18) {
      roads.push(road('corner-'+i,[[x,z],[x,z+20]]));
      sections.push({road:'corner-'+i});
    }
  }
  return {...starter(),id:'switchbacks',bounds:bounds(2600,840),roads,
    courses:[{id:'endurance',name:'Endurance',sections,gates:gates(limits.gates)}]};
}
function stoneYard() {
  const assets=rows(limits.assets,i=>({
    id:'quarry-block',x:(i%200-100)*4,z:12+Math.floor(i/200)*4,
    width:2,depth:2,height:.8,yaw:0,collides:true
  }));
  return {...starter(),assetVersion:2,id:'stone-yard',bounds:bounds(420),assets};
}
function expectFailures() {
  const base=starter();
  const parse=patch=>validateMapPackage({...base,...patch});
  assert.throws(()=>parseMapPackage(' '.repeat(limits.bytes+1)),/file exceeds/);
  assert.throws(()=>parse({schemaVersion:99}),/schemaVersion/);
  assert.throws(()=>parse({resetPoints:Array(limits.resetPoints+1).fill({})}),/resetPoints/);
  assert.throws(()=>parse({courierSites:Array(limits.courierSites+1).fill({})}),/courierSites/);
  assert.throws(()=>parse({courses:Array(limits.courses+1).fill({})}),/courses/);
  assert.throws(()=>parse({courses:[course('long','main-road',limits.gates+1)]}),/gates/);
  assert.throws(()=>parse({roads:[road('long',Array(limits.roadNodes+1).fill([0,0]))]}),/points/);
  assert.throws(()=>parse({assets:Array(limits.assets+1).fill({})}),/assets/);
  assert.throws(()=>parse({roads:Array(limits.roads+1).fill({})}),/roads/);
  assert.throws(()=>parse({roads:rows(1+Math.floor(limits.totalRoadNodes/limits.roadNodes),i=>road('r-'+i,rows(limits.roadNodes,j=>[j%99,0])))}),/total road nodes/);
  assert.throws(()=>parse({courses:rows(17,i=>course('c-'+i,'main-road',limits.gates))}),/total gates/);
  assert.throws(()=>parse({courses:rows(33,i=>({...course('c-'+i,'main-road'),
    sections:Array(limits.sections).fill({road:'main-road'})}))}),/total sections/);
  const long=switchbacks();
  const scene=()=>createMapPackageScene(validateMapPackage(long));
  long.roads.push(road('extra',[[0,0],[100,0]]));
  assert.throws(scene,/total paved and gravel/);
  long.roads.pop();
  long.courses.push({...long.courses[0],id:'extra'});
  assert.throws(scene,/total course length/);
}
const [flag,path,checker]=process.argv.slice(2);
if(flag==='--fixture' && path) await save(path,quarry());
else if(flag==='--highland' && path) await save(path,highland());
else if(flag==='--room-fixture' && path) {
  // Keep the original bridge and race line clear for the two-client SDL driver.
  const bridge=JSON.parse(await readFile(new URL('./fixtures/cycle-crossing-ugc.json',import.meta.url),'utf8'));
  bridge.bounds=bounds(680,300);
  for (const block of quarry().assets)
    for (const offset of [-340,340]) bridge.assets.push({...block,x:block.x+offset});
  await save(path,bridge);
}
else if(flag==='--suite' && path) {
  expectFailures();
  for (const draft of [quarry(),district(),switchbacks(),stoneYard()]) {
    const file=join(path,draft.id+'.json');
    await save(file,draft);
    if (checker) {
      const start=performance.now();
      execFileSync(checker,['--compile',file,join(path,draft.id)],{stdio:'inherit',timeout:120000});
      console.log(draft.id,'native compilation and preview validation',Math.round(performance.now()-start),'ms');
    }
  }
} else throw Error('Usage: node tools/map-kit/scripts/verify-capacity.mjs --fixture FILE | --highland FILE | --room-fixture FILE | --suite DIR [NATIVE_CHECKER]');
