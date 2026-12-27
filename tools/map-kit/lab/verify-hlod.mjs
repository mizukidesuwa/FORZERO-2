// Map-level proof for the native renderer. The ordinary geometry test still
// verifies the complete, unmodified near stream independently.
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {mkdir,readFile,writeFile} from 'node:fs/promises';
import { buildRidingScene } from '../src/world/scene-builder.js';
import { setActiveCampus } from '../src/core/state.js';
import {mapDefinitions} from '../src/data/maps.js';
import {registerBundledMapPackage} from '../src/world/map-packages.js';
import {readShapeGeometry} from '../src/core/shape.js';
import {shapeBounds} from '../src/render/bounds.js';
import {createMapHierarchy} from '../src/render/hlod.js';
import {uploadRidingScene,disposeRidingScene} from '../src/render/scene-upload.js';

const dir=new URL('../dist-v2/geometry/',import.meta.url);
await mkdir(dir,{recursive:true});
registerBundledMapPackage(JSON.parse(await readFile(new URL('../src/world/maps/packs/tai-tam-tuk.json',import.meta.url),'utf8')));
const names=['solid','ground','foliage'];
const count=list=>list.reduce((n,[m])=>n+m.count,0);
function inspect(id,hlod){
  setActiveCampus(id);
  buildRidingScene(id,{upload:true});
  const hash=createHash('sha256'),owned=new Set();
  class Mesh{
    constructor(shape,material){
      const {vertices,indices}=readShapeGeometry(shape);
      this.material=material;
      this.vao=this;
      this.count=indices.length;
      this.offset=0;
      if(shape.cellBuffer){
        this.indices=indices;
        this.length=vertices.length/11;
        hash.update(vertices);
      }else if(material===1)this.bounds=shapeBounds(vertices);
      owned.add(this);
    }
    dispose(){assert.ok(owned.delete(this));}
  }
  const gpu={hlod,voxelLight:hlod,Mesh,bake(){},instanceMeshes(entries){return {meshes:entries.map(r=>r.shape),dispose(){}};}};
  const {world,cars}=uploadRidingScene(gpu,id);
  const hierarchy=createMapHierarchy(),out={solid:[],ground:[],foliage:[]};
  const summary={id,proxies:0,bytes:0,triangles:0,voxelBytes:world.radiance?.bytes??0,samples:world.radiance?.samples??0};
  if(hlod)assert.ok(world.radiance.valid,id+' missing sparse light data '+summary.voxelBytes+' bytes, '+summary.samples+' samples');
  try {
    for(const layer of [...names,'surfaces']){
      const entries=world[layer],fine=count(entries);
      const owner=entries[0]?.[0].owner;
      if(!owner)continue;
      hash.update(owner.indices.subarray(0,fine));
      let tail=fine;
      for(const [mesh,model] of entries){
        assert.ok(mesh.offset/4+mesh.count<=fine);
        if(!mesh.distantEntry)continue;
        assert.ok(hlod&&layer!=='surfaces');
        const [proxy,pose]=mesh.distantEntry;
        assert.equal(pose,model);
        assert.equal(proxy.owner,owner);
        assert.equal(proxy.offset,tail*4);
        assert.ok(proxy.count>0&&proxy.count<mesh.count&&proxy.count%3===0);
        const original=new Set(owner.indices.subarray(mesh.offset/4,mesh.offset/4+mesh.count));
        for(let i=tail;i<tail+proxy.count;i++){
          assert.ok(owner.indices[i]<owner.length&&original.has(owner.indices[i]),id+' escaped source cell');
        }
        tail+=proxy.count;
        summary.proxies++;
      }
      assert.equal(tail,owner.count,id+' unexpected index suffix');
      summary.bytes+=(tail-fine)*4;
    }
    hierarchy.query(world,out,[],[1e6,1e6,1e6],900);
    for(const key of names){
      const n=count(world[key]);
      summary.triangles+=n/3;
      assert.equal(n-count(out[key]),hierarchy.stats[key].saved*3);
      summary[key]=hierarchy.stats[key].saved;
    }
    summary.groups=hierarchy.stats.parents;
    hierarchy.query(world,out,[],[0,0,0],1e10);
    for(const key of names)assert.deepEqual(out[key],world[key],id+' near '+key);
    return {hash:hash.digest('hex'),summary};
  }finally{
    disposeRidingScene(world,cars,new Map());
    assert.equal(owned.size,0,id+' leaked owner');
  }
}
const results=[];
for(const {id} of mapDefinitions()){
  const control=inspect(id,false),candidate=inspect(id,true);
  assert.equal(candidate.hash,control.hash,id+' near topology changed');
  results.push(candidate.summary);
}
assert.equal(results.length,mapDefinitions().length);
for(const key of ['solid','foliage','ground','groups'])assert.ok(results.some(r=>r[key]>0),'No '+key+' coverage');
await writeFile(new URL('hlod.json',dir),JSON.stringify(results,null,2));
console.log(results.length+' maps, identical near geometry. Forced distant range totals',
  Object.fromEntries(['triangles','solid','ground','foliage','bytes','groups','voxelBytes'].map(k=>[k,results.reduce((n,r)=>n+r[k],0)])));
