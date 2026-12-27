import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import '../map-kit/src/world/bundled-maps.js';
import { Shape } from '../map-kit/src/core/shape.js';
import { cross, dot, subtract, withRandom } from '../map-kit/src/core/math.js';
import { createMapPackageScene } from '../map-kit/src/world/map-package-scene.js';
import { validateMapPackage } from '../map-kit/src/world/map-package-format.js';
import { intakeGallery, outerBay } from './tai-tam-bay.mjs';
import { waterworksGarden } from './waterworks.mjs';
import { egretModels } from '../traffic/egret.mjs';

const url=new URL('../map-kit/src/world/maps/packs/tai-tam-tuk.json',import.meta.url);
const pack=validateMapPackage(JSON.parse(readFileSync(url,'utf8')));
const scene=createMapPackageScene(pack);
const {provider,authoring}=scene;

function check(mesh, visit) {
  const {vertices:v,indices}=mesh;
  assert.ok(v.length && v.length%11===0 && v.every(Number.isFinite));
  assert.ok(indices.length && indices.length%3===0);
  const point=i=>{
    const k=indices[i];
    assert.ok(Number.isInteger(k) && k>=0 && k*11<v.length);
    return v.slice(k*11,k*11+6);
  };
  for(let i=0;i<indices.length;i+=3) {
    const [a,b,c]=[point(i),point(i+1),point(i+2)];
    const n=cross(subtract(b,a),subtract(c,a));
    assert.ok(Math.hypot(...n)>1e-7,'collapsed triangle');
    assert.ok([a,b,c].reduce((sum,p)=>sum+dot(n,p.slice(3)),0)>0,'reversed lighting normal');
    const mid=a.map((x,j)=>(x+b[j]+c[j])/3);
    for(const [x,y,z] of [a,b,c,mid]) visit(x,y,z);
  }
}

test('the arcade stands on the existing apron or over water',()=>{
  const gallery=new Shape();
  intakeGallery(gallery);
  check(gallery,(x,y,z)=>{
    assert.ok(provider.waterHazardAt(x,z) || provider.buildingAt(x,z,0));
  });
});

test('the boats and beacon stay entirely offshore',()=>{
  const sea=new Shape();
  outerBay(sea);
  check(sea,(_x,_y,z)=>assert.ok(z>pack.bounds.maxZ));
  let lens=false, cabin=false;
  for(let i=0;i<sea.indices.length;i+=3) {
    const uv=[0,1,2].map(j=>sea.vertices.slice(sea.indices[i+j]*11+9,sea.indices[i+j]*11+11));
    if(!uv.some(([u])=>u===-24)) continue;
    assert.ok(uv.every(([u,v])=>u===-24 && v===uv[0][1] && v>0));
    if(uv[0][1]>4.5) lens=true;
    else cabin=true;
  }
  assert.ok(lens && cabin,'missing marine light or lit cabin');
});

test('the glide contains exactly the same surfaces as the articulated bird',()=>{
  const parts=[];
  const rig=egretModels(mesh=>parts.push(mesh)-1);
  const linked=[rig.body,...rig.arms,...rig.hands];
  const glide=parts[rig.glide];
  assert.equal(glide.indices.length,linked.reduce((n,id)=>n+parts[id].indices.length,0));
  for(const mesh of parts) check(mesh,()=>{});
  for(const side of [...rig.arms,...rig.hands]) {
    const mesh=parts[side];
    for(let i=0;i<mesh.indices.length;i+=6)
      assert.ok(mesh.vertices[mesh.indices[i]*11+4]>0,'upper feathers lit from below');
  }
});

test('the garden leaves the bridge, road and riding clearance open',()=>{
  const sinks={masonry:new Shape(),scenery:new Shape(),foliage:new Shape()};
  const solids=structuredClone(authoring.footprints);
  withRandom(()=>assert.fail('consumed placement stream'),()=>waterworksGarden(scene,pack.assets,sinks));
  assert.deepEqual(authoring.footprints,solids);
  for(const mesh of Object.values(sinks)) check(mesh,(x,y,z)=>{
    assert.equal(provider.flyoverAt(x,z),null);
    assert.notEqual(provider.surfaceKindAt(x,z),'paved');
    if(provider.buildingAt(x,z,.38)) return;
    const dy=y-provider.rideElevation(x,z);
    // Low plantings and flush path stones can be crossed. Anything solid
    // and tall must already be inside the footprint or overhead.
    assert.ok(dy<(mesh===sinks.foliage ? .86 : .07) || dy>2.34);
  });
});
