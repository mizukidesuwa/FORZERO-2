import {bakeContent} from '../bake-content.mjs';
// The live 6.x builder owns the geometry, colours and grip positions.
// Store one pack per finish. Duplicate submeshes share an index within a pack.
import {makeRider,bicycleBars} from '../../../FORZERO-6/src/ride/models.js';
import {bicyclePaints,bicycleStyle,bicycleStyles} from '../../../FORZERO-6/src/ride/vehicles.js';
import {readShapeGeometry} from '../../../FORZERO-6/src/core/shape.js';
import {join,resolve} from 'node:path';
import {mkdir,readFile,writeFile} from 'node:fs/promises';
import {crc32} from 'node:zlib';
import assert from 'node:assert/strict';
const dir=resolve(import.meta.dirname,'../../assets/garage');
await mkdir(dir,{recursive:true});
async function output(name,data) {
  const path=join(dir,name);
  if(process.argv.includes('--check')) assert((await readFile(path)).equals(Buffer.from(data)),name);
  else await writeFile(path,data);
}
const options=k=>Object.keys(bicycleStyles[k].choices);
for (const paint of Object.keys(bicyclePaints)) {
  const meshes=[],keys=new Map(), index={};
  function register(shape) {
    const {vertices,indices}=readShapeGeometry(shape);
    const vb=Buffer.from(Float32Array.from(vertices).buffer);
    const ib=Buffer.from(Uint32Array.from(indices).buffer);
    const key=crc32(ib,crc32(vb));
    if(!keys.has(key)) { keys.set(key,meshes.length); meshes.push({vb,ib}); }
    const n=keys.get(key);
    assert(meshes[n].vb.equals(vb)&&meshes[n].ib.equals(ib));
    return n;
  }
  for(const category of options('category')) {
    for(const accessory of options('accessory')) for(const trim of options('trim'))
    for(const frame of ['stock','aero','agile']) {
      const rig=makeRider(paint,bicycleStyle({category,trim,accessory}),'stock',frame,false);
      index[[category,accessory,trim,frame].join(':')]=[register(rig.frame),register(rig.steering),register(rig.forkLower)];
    }
    for(const rim of options('rim')) for(const sidewall of options('sidewall'))
    for(const tyre of ['stock','race','traction']) {
      const rig=makeRider(paint,bicycleStyle({category,rim,sidewall}),tyre,'stock',false);
      index[[category,rim,sidewall,tyre].join(':')]=register(rig.wheels);
    }
  }
  const header=Buffer.alloc(140+64*meshes.length);
  header.write('FZMS');
  header.writeUInt32LE(3,4);
  header.writeUInt32LE(meshes.length,8);
  header.write('garage',56);
  header.write(paint,88);
  let offset=header.length;
  meshes.forEach(({vb,ib},i)=>{
    const base=140+64*i;
    header.write('part_'+i,base);
    header.writeUInt32LE(5,base+32);
    header.writeUInt32LE(vb.length/44,base+36);
    header.writeUInt32LE(ib.length/4,base+40);
    header.writeBigUInt64LE(BigInt(offset),base+48);
    header.writeBigUInt64LE(BigInt(offset+vb.length),base+56);
    offset+=vb.length+ib.length;
  });
  const data=Buffer.concat([header,...meshes.flatMap(m=>[m.vb,m.ib])]);
  data.writeUInt32LE(crc32(data.subarray(140),crc32(data.subarray(0,136))),136);
  await output(paint+'.fzms',data);
  await output(paint+'.json',JSON.stringify({index,grip:bicycleBars,crc:data.readUInt32LE(136)}));
  console.log(paint,meshes.length,'meshes',data.length,'bytes');
}
bakeContent('bake_garage.py', process.argv.includes('--check'));
