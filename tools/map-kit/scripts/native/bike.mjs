// @ts-check
// The desktop source build already has a stock bicycle in each v4 mesh.
// Read just its rig and buffers. Map JSON never supplies a model path.
import {openSync,readSync,closeSync} from 'node:fs';
import assert from 'node:assert/strict';

export function stockBike(file) {
  const fd=openSync(file,'r');
  try {
    const read=(offset,size)=>{
      const bytes=Buffer.alloc(size);
      assert.equal(readSync(fd,bytes,0,size,offset),size,'Truncated stock bicycle');
      return bytes;
    };
    const header=read(0,156);
    assert.equal(header.toString('ascii',0,4),'FZMS');
    assert.equal(header.readUInt32LE(4),4);
    const mounts=Array.from({length:10},(_,i)=>header.readFloatLE(12+i*4));
    const entries=[];
    for(let i=0;i<header.readUInt32LE(8);i++) {
      const row=read(156+i*64,64);
      const name=row.toString('ascii',0,32).split('\0')[0];
      if(!name.startsWith('bike_')) continue;
      const v=read(Number(row.readBigUInt64LE(48)),row.readUInt32LE(36)*44);
      const t=read(Number(row.readBigUInt64LE(56)),row.readUInt32LE(40)*4);
      entries.push({name,materialId:row.readUInt32LE(32),
        shape:{vertices:new Float32Array(v.buffer,v.byteOffset,v.length/4),
               indices:new Uint32Array(t.buffer,t.byteOffset,t.length/4)}});
    }
    assert.ok(entries.some(e=>e.name==='bike_frame'),'Missing stock bicycle');
    return {mounts,entries};
  } finally {closeSync(fd);}
}
