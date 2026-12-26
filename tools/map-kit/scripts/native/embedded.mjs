// Only called by the native import worker. No filesystem, modules or user code.
import {parseMapPackage} from '../../src/world/map-package-format.js';
import {mapContentHashOnHttp} from './map-content-hash.js';
import {compileScene} from './compile.mjs';
import {buildTrafficDetails} from '../../src/world/map-package-scene.js';

// Adapter for the subset used by the shared binary writers.
class Bytes extends Uint8Array {
  static alloc(n) { return new Bytes(n); }
  static from(v,o,n) { return typeof v==='string'?new Bytes(utf8(v)):new Bytes(v,o,n); }
  static concat(parts,n) {
    const out=new Bytes(n);
    let offset=0;
    for(const part of parts) {out.set(part,offset);offset+=part.length;}
    return out;
  }
  copy(dest,offset) { dest.set(this,offset); }
  get view() {return new DataView(this.buffer,this.byteOffset,this.length);}
  write(value,offset) {this.set(new Uint8Array(utf8(value)),offset);}
  writeUInt8(v,i) {this[i]=v;}
  writeUInt16LE(v,i) {this.view.setUint16(i,v,true);}
  writeUInt32LE(v,i) {this.view.setUint32(i,v,true);}
  writeInt32LE(v,i) {this.view.setInt32(i,v,true);}
  writeFloatLE(v,i) {this.view.setFloat32(i,v,true);}
  writeDoubleLE(v,i) {this.view.setFloat64(i,v,true);}
  writeBigUInt64LE(v,i) {this.view.setBigUint64(i,v,true);}
}
globalThis.Buffer=Bytes;
globalThis.TextEncoder=class {encode(text){return Bytes.from(text);}};
globalThis.convertMap=(text,rig,vertices)=>{
  const pack=parseMapPackage(text);
  const bike=rig?JSON.parse(rig):null;
  for(const e of bike?.entries??[]) {
    e.shape={vertices:new Float32Array(vertices,e.v,e.n),indices:new Uint32Array(vertices,e.i,e.m)};
  }
  const {world,mesh,scene}=compileScene(pack,bike);
  const courses=scene.events.map(c=>({
    id:c.id,name:c.name,length:c.length,reverse:c.supportsReverse,deck:c.flyover,
    path:c.path.rows.map(({p,distance})=>[p[0],p[2],distance]),
    gates:c.gates.map(({p,f,half,rise,distance,name})=>({x:p[0],z:p[2],fx:f[0],fz:f[2],half,rise,distance,name}))
  }));
  const traffic=buildTrafficDetails(pack,scene);
  const canonical=JSON.stringify(pack);
  return {hash:mapContentHashOnHttp(Bytes.from(canonical)),world:world.buf.buffer,mesh:mesh?.buf.buffer,
    details:JSON.stringify({courses,sites:pack.courierSites??[],...(traffic && {traffic})}),canonical};
};
