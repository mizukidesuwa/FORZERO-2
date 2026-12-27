// Compare CPU geometry from the actual upload boundary. No GL context, driver
// memory or GPU throughput is inferred from the byte totals in this report.
import assert from 'node:assert/strict';
import { readFile, writeFile, mkdir } from 'node:fs/promises';
import { join } from 'node:path';
import { createHash } from 'node:crypto';
import { buildRidingScene } from '../src/world/scene-builder.js';
import { setActiveCampus } from '../src/core/state.js';
import { frontageMaterial } from '../src/data/map-assets.js';
import { mapDefinitions } from '../src/data/maps.js';
import { IDENTITY, add, cross, dot, subtract } from '../src/core/math.js';
import { Shape, SceneShape, PreparedShape, readShapeGeometry } from '../src/core/shape.js';
import { packChannels, writeChannels } from '../src/core/mesh-channels.js';
import { registerBundledMapPackage } from '../src/world/map-packages.js';
import { rainPuddleShape, rainPuddleSites } from '../src/world/environment.js';
import { uploadRidingScene, disposeRidingScene } from '../src/render/scene-upload.js';
import { packStaticMesh } from '../src/render/static-vertices.js';
import { visibleStatic } from '../src/render/static-visibility.js';
import { makeRider, makeTrailBike, trailRiderBody } from '../src/ride/models.js';
import { convert, subGeometry, streamPose } from './geometry.js';
import { createRangeDrawer } from '../src/render/range-drawer.js';

const out = join(import.meta.dirname,'../dist-v2/geometry');
const file = join(out,'native-geometry.json');
const report = {status:'running',scope:'CPU upload payload only, no GPU memory estimate',maps:[]};
const metrics = () => ({
  owners:0,released:0,cellOwners:0,cells:0,instances:0,prototypeOwners:0,
  inputVertices:0,outputVertices:0,triangles:0,facadeUV:0,roadChainage:0,
  inputBytes:0,legacyPackedVertexBytes:0,legacyIndexBytes:0,splitVertexBytes:0,splitIndexBytes:0,
  staticBytesReleased:0,indices16:0,indices32:0,
});
const fail = (label,what,i)=>assert.fail(label+' '+what+' at '+i);
const bytes = a => Buffer.from(a.buffer,a.byteOffset,a.byteLength);
function sameValues(a,b,label) {
  assert.equal(a.length,b.length,label+' length');
  for(let i=0;i<a.length;i++) if(a[i]!==b[i]) fail(label,'value',i);
}
function checkFloat(g,expected,label) {
  for (const [name,offset,size] of [['position',0,3],['normal',3,3],['color',6,3],['uv',9,2]]) {
    const attr=g.attributes[name];
    assert.ok(attr?.isInterleavedBufferAttribute && attr.data.stride===11 && attr.offset===offset && attr.itemSize===size && !attr.normalized,label+' '+name+' layout');
    assert.equal(attr.data,g.attributes.position.data,label+' shared buffer');
  }
  const actual=g.attributes.position.data.array;
  if (!bytes(actual).equals(bytes(expected))) {
    sameValues(actual,expected,label+' float attribute');
    assert.fail(label+' float attribute changed sign bit');
  }
}

function checkPacked(g,ref,v,material,stats,label) {
  const {position,normal,color,wallSeed,uv}=g.attributes;
  const {data,stride}=ref;
  const count=data.length/stride;
  assert.equal(g.userData.vertices,count,label+' compressed count');
  for(const a of [position,normal,color]) assert.ok(a.count===count&&a.itemSize===3,label+' attribute length');
  assert.ok(position.array instanceof Float32Array && !position.normalized);
  assert.ok(normal.array instanceof Int8Array && normal.normalized);
  assert.ok(color.array instanceof Uint8Array && color.normalized);
  // The classic shader multiplies normalized alpha by 255; the new
  // frontend passes the unnormalized byte as a separate float attribute.
  assert.ok(wallSeed.array instanceof Uint8Array && !wallSeed.normalized && wallSeed.itemSize===1 && wallSeed.count===count);
  assert.ok(stride===28||stride===20&&[1,4,6].includes(material));
  if(stride===28) assert.ok(uv.array instanceof Float32Array && uv.itemSize===2 && uv.count===count && !uv.normalized);
  else assert.equal(uv,undefined);
  const xyz=position.array, n=normal.array,c=color.array,t=uv?.array,seed=wallSeed.array;
  const signed=new Int8Array(data.buffer,data.byteOffset,data.byteLength);
  for(let i=0,b=0,j=0;i<count;i++,b+=stride,j+=3) {
    const k=b/4;
    for(let d=0;d<3;d++) {
      if(xyz[j+d]!==v[k+d]) fail(label,'position',i);
      if(n[j+d]!==signed[b+12+d]) fail(label,'normal',i);
      if(c[j+d]!==data[b+16+d]) fail(label,'display RGB',i);
    }
    if(seed[i]!==data[b+19]) fail(label,'wall seed',i);
    if(t) {
      if(t[2*i]!==v[k+5]||t[2*i+1]!==v[k+6]) fail(label,'special UV',i);
      if(material===0 && t[2*i+1]<=-frontageMaterial.origin) stats.facadeUV++;
      if(material===8 && (t[2*i+1]>1.0001 || t[2*i+1]<-.5)) stats.roadChainage++;
    }
  }
}

// The old uploader compacts in place. Give each implementation a distinct
// exclusive staging allocation and compare after the split-channel owner takes over.
function checked(shape,material,stats,label) {
  const source=readShapeGeometry(shape);
  const exclusive=source.cellBuffer===true;
  const indices=new Uint32Array(source.indices), layers=source.layers?.slice();
  const v=source.channels?new Float32Array(source.channels[0].ids.length*11):new Float32Array(source.vertices);
  if(source.channels) writeChannels(source.channels,v);
  stats.inputVertices+=v.length/11;
  stats.inputBytes+=v.byteLength+indices.byteLength;
  const originalIndices=layers&&indices.slice();
  const ref=exclusive&&packStaticMesh(v,indices,material,layers);
  const inputV=source.vertices?.buffer, inputI=source.indices.buffer;
  const g=convert(shape,material);
  assert.deepEqual(g.userData.layers,layers,label+' surface partitions');
  assert.equal(g.userData.packed,Boolean(ref),label+' packing mode');
  const count=g.attributes.position.count;
  assert.equal(count,g.userData.vertices);
  const narrow=count<=65535;
  assert.ok(g.index.array instanceof (narrow?Uint16Array:Uint32Array),label+' index width');
  if(narrow) stats.indices16++; else stats.indices32++;
  if(ref) {
    checkPacked(g,ref,v,material,stats,label);
    assert.equal(inputV.byteLength,0,label+' exclusive vertex staging retained');
    stats.staticBytesReleased+=v.byteLength;
    stats.cellOwners++;
    if(narrow) {
      assert.equal(inputI.byteLength,0,label+' temporary uint32 indices retained');
      stats.staticBytesReleased+=indices.byteLength;
    } else assert.equal(g.index.array.buffer,inputI,label+' exclusive uint32 ownership');
  } else {
    checkFloat(g,v,label);
    if(exclusive) {
      assert.equal(inputV,g.attributes.position.data.array.buffer,label+' extended colors require float ownership');
    } else {
      if(inputV) assert.notEqual(inputV,g.attributes.position.data.array.buffer,label+' borrowed vertices retained');
      if(inputI) assert.notEqual(inputI,g.index.array.buffer,label+' borrowed indices retained');
    }
  }
  const result=g.index.array;
  stats.legacyIndexBytes+=ref&&narrow ? indices.length*2 : indices.byteLength;
  assert.equal(result.length,indices.length,label+' index length');
  for(let i=0;i<indices.length;i++) {
    // Equality of all three ordered references and their XYZ fixes winding
    // exactly, including deliberately degenerate source triangles.
    const a=result[i];
    if(a!==indices[i]||a>=count) fail(label,'triangle order or index bounds',i);
    if(layers) {
      const original=originalIndices[i];
      if((original>=source.layers[0])!==(a>=layers[0]) || (original>=source.layers[1])!==(a>=layers[1])) fail(label,'road/paving/water layer',i);
    }
  }
  stats.outputVertices+=count;
  stats.triangles+=indices.length/3;
  stats.legacyPackedVertexBytes+=ref?ref.data.byteLength:v.byteLength;
  const arrays = new Set(Object.values(g.attributes).map(a=>a.isInterleavedBufferAttribute?a.data.array:a.array));
  stats.splitVertexBytes+=[...arrays].reduce((sum,a)=>sum+a.byteLength,0);
  stats.splitIndexBytes+=result.byteLength;
  return g;
}

// Exercise the actual native multi-draw adapter. Its public ranges are always
// expressed in source uint32 bytes, even for uint16 element buffers.
function checkRanges(entries,stats,label) {
  const owner=entries[0]?.[0].owner;
  if(!owner) return;
  const g=owner.geometry;
  const indices=g.index.array, pos=g.attributes.position.array;
  let start=0;
  for (const [part] of entries) {
    assert.equal(part.owner,owner,label+' owner');
    assert.ok(part.offset===start*4 && part.count>0 && part.count%3===0,label+' contiguous triangle range');
    const end=start+part.count;
    const low=[Infinity,Infinity,Infinity],high=[-Infinity,-Infinity,-Infinity];
    for(let i=start;i<end;i++) {
      const k=indices[i]*3;
      for(let axis=0;axis<3;axis++) {
        const value=pos[k+axis];
        low[axis]=Math.min(low[axis],value);
        high[axis]=Math.max(high[axis],value);
      }
    }
    sameValues(low,part.bounds.low,label+' cell low');
    sameValues(high,part.bounds.high,label+' cell high');
    start=end;
    stats.cells++;
  }
  assert.equal(start,indices.length,label+' complete coverage');
  const width=indices.BYTES_PER_ELEMENT;
  owner.shortIndices=width===2;
  const runs=[];
  const draw=createRangeDrawer({
    UNSIGNED_SHORT:5123,UNSIGNED_INT:5125,TRIANGLES:4,
    bindVertexArray(){},
    getExtension(){return {multiDrawElementsWEBGL(mode,counts,c,type,starts,o,n){
      for(let i=0;i<n;i++) record(counts[i+c],type,starts[i+o]);
    }};},
    drawElements(mode,count,type,offset){record(count,type,offset);},
  });
  function record(count,type,offset) {
    assert.equal(type,width===2?5123:5125);
    runs.push({count,offset});
  }
  for(const planes of [[],[[1,0,0,0],[0,0,-1,80]],[[1,0,0,-1e6]]]) {
    const visible=visibleStatic(entries,planes);
    runs.length=0;
    draw(visible,()=>{});
    let at=0,used=0;
    for (const [mesh] of visible) {
      if(runs[at].offset+used*width!==mesh.offset/4*width) fail(label,'multi-draw byte offset',at);
      used+=mesh.count;
      if(used===runs[at].count) { at++; used=0; }
    }
    assert.ok(used===0 && at===runs.length,label+' culling changed index coverage');
  }
}

function inspect({id,mapRevision}) {
  const stats={id,mapRevision,...metrics()};
  setActiveCampus(id);
  buildRidingScene(id,{upload:true});
  const active=new Set();
  const hash=createHash('sha256');
  class Mesh {
    constructor(shape,material=0) {
      this.material=material;
      this.geometry=checked(shape,material,stats,id+' mesh '+stats.owners+' material '+material);
      this.count=this.geometry.index.count;
      this.offset=0;
      stats.owners++;
      active.add(this);
      hash.update(bytes(this.geometry.index.array));
      if(shape.cellBuffer) hash.update(bytes(this.geometry.attributes.position.array));
    }
    dispose() {
      assert.ok(active.delete(this),id+' owner released twice');
      this.geometry.dispose();
      stats.released++;
    }
  }
  const gpu={
    Mesh,bake(){},
    instanceMeshes(entries) {
      const prototypes=new Map();
      const meshes=entries.map(({shape,instances})=>{
        if(!prototypes.has(shape)) prototypes.set(shape,new Mesh(shape));
        assert.ok(instances.length%8===0&&instances.every(Number.isFinite));
        stats.instances+=instances.length/8;
        return prototypes.get(shape);
      });
      stats.prototypeOwners=prototypes.size;
      return {meshes,dispose(){for(const prototype of prototypes.values())prototype.dispose();}};
    },
    checkUpload({world}) {
      for(const key of ['solid','foliage','ground','surfaces']) checkRanges(world[key],stats,id+' '+key);
      assert.ok(world.solid.length&&world.surfaces.length&&world.ground.length,id+' empty scene');
    },
  };
  const {world,cars}=uploadRidingScene(gpu,id);
  const rain=rainPuddleShape(id);
  stats.puddles=rainPuddleSites(id).length;
  assert.equal(rain.indices.length,stats.puddles*12*3*3);
  if(stats.puddles) {
    const water=new Mesh(rain);
    world.rainPuddles=[[water,IDENTITY]];
    const {normal,uv}=water.geometry.attributes;
    for(let i=0;i<normal.count;i++) {
      if(normal.getX(i)!==0 || normal.getY(i)!==1 || normal.getZ(i)!==0) fail(id,'puddle normal',i);
      const r=Math.hypot(uv.getX(i),uv.getY(i));
      if(!(r===0 || r>.6 && r<1.6)) fail(id,'puddle UV radius',i);
    }
    if(!report.rainProbe) {
      const copy=new Float32Array(rain.vertices);
      normal.setY(0,0);
      assert.throws(()=>checkFloat(water.geometry,copy,'puddle normal'),/puddle normal float attribute/);
      normal.setY(0,1);
      const before=uv.getX(1);
      uv.setX(1,before+1);
      assert.throws(()=>checkFloat(water.geometry,copy,'puddle UV'),/puddle UV float attribute/);
      uv.setX(1,before);
      checkFloat(water.geometry,copy,id+' restored puddle');
      report.rainProbe=id;
    }
  }
  disposeRidingScene(world,cars,new Map());
  assert.equal(stats.released,stats.owners,id+' unreleased owners');
  assert.equal(active.size,0);
  assert.ok(stats.cellOwners>0&&stats.cells>0&&stats.triangles>0);
  stats.indexAndCellPositionHash=hash.digest('hex');
  return stats;
}

function interruptedUpload(id) {
  // Fail during a later allocation after the first owner has consumed its
  // private staging arrays. The same scene must still rebuild successfully.
  setActiveCampus(id);
  buildRidingScene(id,{upload:true});
  let created=0,released=0;
  const gpu={
    Mesh:class {
      constructor(shape,material) {
        if(created===1) throw new Error('injected second mesh failure');
        this.geometry=convert(shape,material);
        created++;
      }
      dispose() { this.geometry.dispose(); released++; }
    },
    bake(){},
  };
  assert.throws(()=>uploadRidingScene(gpu,id),/injected second mesh failure/);
  assert.equal(created,1);
  assert.equal(released,created);
  return {id,created,released};
}

// Upload parity alone preserves an already inverted or collapsed panel.
// Check the single-sided parts at the precision used by the FZMS exporters.
function checkRigs(bike) {
  function facing(label,{vertices,indices}) {
    const v=Float32Array.from(vertices);
    const xyz=(i,k=0)=>v.subarray(i*11+k,i*11+k+3);
    assert.ok(indices.length,label+' empty mesh');
    for(let i=0;i<indices.length;i+=3) {
      const a=indices[i], b=indices[i+1], c=indices[i+2];
      const face=cross(subtract(xyz(b),xyz(a)),subtract(xyz(c),xyz(a)));
      const normal=add(add(xyz(a,3),xyz(b,3)),xyz(c,3));
      if(!(dot(face,normal)>=1e-10)) fail(label,'inverted or degenerate triangle',i/3);
    }
  }
  facing('bike frame',bike.frame);
  for(const type of ['aero','agile']) facing('bike '+type,makeRider('classic',undefined,'stock',type,false).frame);
  facing('bike rider',bike.body);
  const trail=makeTrailBike();
  facing('trail frame',trail.frame);
  facing('trail steering',trail.steering);

  // append_stock_body blends positions and normals by index, retaining the
  // lower pose's colours and UVs. Also check each transition halfway through.
  let previous;
  for(let step=0;step<=5;step++) {
    const {mesh,offset}=trailRiderBody(step/5);
    const label='trail rider '+step, indices=mesh.indices;
    const vertices=Float32Array.from(mesh.vertices,(x,i)=>i%11<3?x+offset[i%11]:x);
    facing(label,{vertices,indices});
    if(previous) {
      sameValues(indices,previous.indices,label+' pose indices');
      assert.equal(vertices.length,previous.vertices.length,label+' pose size');
      const mid=vertices.map((x,i)=>{
        const y=previous.vertices[i];
        if(i%11>=6 && x!==y) fail(label,'changed colour or UV',i);
        return (x+y)*.5;
      });
      facing(label+' midpoint',{vertices:mid,indices});
    }
    previous={vertices,indices};
  }
}

function fixtures() {
  const stats=metrics();
  const simple=new Shape();
  simple.triangle([0,0,0],[0,0,1],[1,0,0],'#3e5d6c',[0,1,0],[[0,-132],[1,-132],[1,-131]]);
  const vertices=Float64Array.from(simple.vertices),indices=Uint32Array.from(simple.indices);
  const borrowed=new PreparedShape();
  borrowed.appendPrepared({vertices,indices});
  checked(borrowed,0,stats,'prepared').dispose();
  assert.equal(readShapeGeometry(borrowed).vertices,vertices);
  const split=packChannels({vertices,indices});
  const copy=structuredClone(split);
  const channels=checked(split,0,stats,'channel mesh');
  checkFloat(channels,new Float32Array(vertices),'channel order');
  channels.dispose();
  assert.deepEqual(split,copy,'source channel dictionaries changed');
  assert.deepEqual(Array.from(vertices),simple.vertices);
  assert.deepEqual(Array.from(indices),simple.indices);
  const layer=new SceneShape();
  layer.beginUpload(32,true,24,true);
  layer.triangle([0,0,0],[0,0,1],[1,0,0],'#3e5d6c');
  checked(layer,0,stats,'scene live prefix').dispose();
  assert.equal(layer.vertices.length,33);
  layer.clearGeometry();
  const dynamic=convert(simple,0,true);
  const pose=Float32Array.from([0,1,0,0,1,0,0,1,1,0,1,0,1,1,0,0,1,0]);
  streamPose(dynamic,pose);
  assert.equal(dynamic.attributes.position.getY(0),1);
  assert.throws(()=>streamPose(dynamic,pose.subarray(0,12)),/topology/);
  dynamic.dispose();
  for(const bad of [NaN,Infinity,-Infinity]) {
    const invalid=vertices.slice();
    invalid[9]=bad;
    assert.throws(()=>convert({vertices:invalid,indices},0),/finite/i);
  }
  assert.throws(()=>convert({vertices,indices:[0,1,3]},0),/bounds/i);
  assert.throws(()=>convert({vertices,indices:[0,1]},0),/Incomplete/);
  class Mesh {
    constructor(shape) {
      this.geometry=checked(shape,0,stats,'bicycle');
      this.offset=0;
      this.count=this.geometry.index.count;
    }
  }
  const extended={cellBuffer:true,vertices:new Float32Array(vertices),indices:indices.slice()};
  extended.vertices[7]=1.5;
  const fallback=checked(extended,0,stats,'extended color fallback');
  assert.equal(fallback.attributes.color.getY(0),1.5);
  fallback.dispose();
  const mixed={cellBuffer:true,vertices:new Float32Array([...vertices,...vertices,...vertices]),indices:Uint32Array.from([0,1,2,3,4,5,6,7,8]),layers:[3,6]};
  const surface=checked(mixed,8,stats,'identical attributes across layers');
  assert.equal(surface.attributes.position.count,9,'coincident layer vertices must stay separate');
  surface.dispose();
  const bike=makeRider();
  checkRigs(bike);
  const count=bike.steering.indices.length, indexBase=bike.steering.vertices.length/11;
  bike.steering.vertices.push(...bike.forkLower.vertices);
  for(const index of bike.forkLower.indices) bike.steering.indices.push(indexBase+index);
  const fork=new Mesh(bike.steering);
  const forkUpper={offset:0,count};
  const forkLower={offset:count*4,count:fork.count-count};
  const upper=subGeometry(fork.geometry,forkUpper);
  const lower=subGeometry(fork.geometry,forkLower);
  assert.equal(upper.drawRange.start,0);
  assert.ok(upper.drawRange.count>0 && lower.drawRange.count>0);
  assert.equal(lower.drawRange.start,upper.drawRange.count);
  assert.equal(lower.drawRange.start*4,forkLower.offset);
  assert.equal(lower.drawRange.start+lower.drawRange.count,fork.count);
  assert.equal(lower.index,upper.index);
  assert.ok(lower.index.array instanceof Uint16Array);
  assert.throws(()=>subGeometry(fork.geometry,{offset:2,count:3}),/range/i);
  assert.throws(()=>subGeometry(fork.geometry,{offset:fork.count*4,count:3}),/range/);
  const result={forkUpper:upper.drawRange.count,forkLower:lower.drawRange.count,forkOffsetBytes:forkLower.offset};
  for(const g of [upper,lower,new Mesh(bike.frame).geometry,new Mesh(bike.wheels).geometry,new Mesh(bike.body).geometry,fork.geometry]) g.dispose();
  return result;
}

function invalidInputs() {
  const vertices=new Float32Array(33);
  for(const bad of [-1,.5,3,NaN,Infinity,2**32]) {
    assert.throws(()=>convert({vertices,indices:[0,1,bad]},0),/index|bounds/i,'invalid source index '+bad);
  }
  const g=convert({vertices,indices:[0,1,2,0,1,2]},0);
  for(const [offset,count] of [[2,3],[-4,3],[0,-1],[0,.5],[0,2],[4,3]]) {
    assert.throws(()=>subGeometry(g,{offset,count}),/range/i,'invalid draw range '+offset+'/'+count);
  }
  g.dispose();
}

await mkdir(out,{recursive:true});
try {
  report.fixtures=fixtures();
  const hk=JSON.parse(await readFile(join(import.meta.dirname,'../src/world/maps/packs/tai-tam-tuk.json'),'utf8'));
  registerBundledMapPackage(hk);
  const maps=mapDefinitions();
  assert.deepEqual(maps.map(m=>m.id).sort(),
    ['bloomsbury','gdut','shunde','shunde2','tai-tam-tuk','whut','yuehai','zzu'],'6.0 official map IDs');
  report.rollback=interruptedUpload(maps[0].id);
  for (const map of maps) {
    report.current=map.id;
    report.maps.push(inspect(map));
  }
  delete report.current;
  report.totals=Object.fromEntries(Object.keys(metrics()).map(key=>[key,report.maps.reduce((sum,m)=>sum+m[key],0)]));
  assert.ok(report.rainProbe && report.totals.facadeUV && report.totals.roadChainage,'special encoding coverage');
  report.current='invalidInputs';
  invalidInputs();
  delete report.current;
  report.status='passed';
  console.log('Native upload parity:',report.maps.length,'maps,',report.totals.triangles,'triangles,',report.totals.cells,'cells.',file);
} catch(error) {
  report.status='failed';
  report.error=error.stack;
  throw error;
} finally {
  await writeFile(file,JSON.stringify(report,null,2));
}
