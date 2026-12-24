import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { mkdir, readFile, writeFile, copyFile } from 'node:fs/promises';
import { join } from 'node:path';
import esbuild from 'esbuild';
import { save } from './export.mjs';
import { original, courtyard } from './bench.js';
import { preflight, limits } from './contract.js';
import { inspect, importBench, release } from './asset.js';

const dir = import.meta.dirname, out = join(dir,'dist');
const hash = data=>createHash('sha256').update(data).digest('hex');
const external=await readFile(join(dir,'quaternius-bench.glb'));
assert.equal(hash(external),'9e923fef29388cca35f8eb473e95bc5ef32fea733682e9e54b6b944e3c055204');

const a=original(),b=courtyard(),far=courtyard(false);
const baseline=inspect(a),near=inspect(b),distant=inspect(far);
assert.equal(baseline.triangles,144);
assert.ok(near.triangles<1600 && distant.triangles<near.triangles*.30);
assert.ok(near.colored && near.uv && near.draws===1);
for (const model of [baseline,near,distant]) {
  assert.ok(Math.abs(model.ground)<.0001);
  assert.equal(model.size[0],2.07);
}
const [embedded,glb,low]=await Promise.all([save(b,false),save(b,true),save(far,true)]);
const exported = {
  'courtyard.gltf':Buffer.from(JSON.stringify(embedded)),
  'courtyard.glb':Buffer.from(glb),
  'courtyard-far.glb':Buffer.from(low),
  'quaternius-bench.glb':external,
};
const models={};
const binary=bytes=>bytes.buffer.slice(bytes.byteOffset,bytes.byteOffset+bytes.byteLength);
for (const [name,bytes] of Object.entries(exported)) {
  const reverse=name.startsWith('quaternius');
  const {root,scale,budget}=await importBench(binary(bytes),reverse);
  assert.equal(budget.triangles,reverse?376:name.includes('-far')?distant.triangles:near.triangles);
  assert.ok(Math.abs(budget.size[0]-2.07)<.001);
  if (!reverse) assert.ok(budget.colored&&budget.uv);
  models[name]={sha256:hash(bytes),bytes:bytes.length,scale,reverse,budget};
  release(root);
}
assert.deepEqual(models['courtyard.gltf'].budget,models['courtyard.glb'].budget);
for (const uri of ['https://example.org/remote.bin','../other.bin','file:///unsafe']) {
  const invalid={...embedded,buffers:[{uri,byteLength:1}]};
  assert.throws(()=>preflight(binary(Buffer.from(JSON.stringify(invalid)))),/嵌入/);
}
assert.throws(()=>preflight(new ArrayBuffer(limits.bytes+1)),/2 MiB/);
const invalid=courtyard();
invalid[0].indices[0]=60000;
assert.throws(()=>inspect(invalid),/越界/);
for (const model of [a,b,far,invalid]) release(model);

await mkdir(out,{recursive:true});
await Promise.all([
  ...Object.entries(exported).map(([name,data])=>writeFile(join(out,name),data)),
  writeFile(join(out,'budget.json'),JSON.stringify({baseline,limits,models},null,2)),
  copyFile(join(dir,'../../../../LICENSE'),join(out,'LICENSE.txt')),
  ...['index.html','art.css','README.md'].map(file=>copyFile(join(dir,file),join(out,file))),
]);
const result=await esbuild.build({
  absWorkingDir:dir,entryPoints:['viewer.js'],outfile:'dist/viewer.js',bundle:true,minify:true,
  metafile:true,format:'iife',target:'es2022',loader:{'.gltf':'binary','.glb':'binary'},
});
for(const name of Object.keys(result.metafile.inputs)) {
  assert.ok(!name.includes('node_modules/'),'Undeclared editor dependency '+name);
}
console.log(JSON.stringify({art:out,triangles:[baseline.triangles,near.triangles,models['quaternius-bench.glb'].budget.triangles],far:distant.triangles}));
