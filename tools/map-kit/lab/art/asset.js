// @ts-check
import { identity, multiply, transform, cross } from '../../src/core/math.js';
import { quaternionMatrix } from '../preview.js';
import { limits, preflight } from './contract.js';

/** @typedef {{vertices:Float32Array,indices:Uint32Array,material:number,uv:boolean,colored:boolean,image?:ImageBitmap,gpu?:{dispose:()=>void}}} Piece */
/** @param {Piece[]} root */
export function release(root) {
  for(const mesh of root){mesh.gpu?.dispose();mesh.image?.close();}
}

/** @param {Piece[]} root */
function bounds(root) {
  const min=[Infinity,Infinity,Infinity],max=[-Infinity,-Infinity,-Infinity];
  for(const {vertices:v} of root)for(let i=0;i<v.length;i+=11)for(let j=0;j<3;j++){
    min[j]=Math.min(min[j],v[i+j]);max[j]=Math.max(max[j],v[i+j]);
  }
  return {min,max,size:max.map((value,i)=>+(value-min[i]).toFixed(4))};
}

/** @param {Piece[]} root */
export function inspect(root) {
  let triangles=0,vertices=0,draws=0,colored=0,uv=0;
  const materials=new Set(),textures=new Set();
  for(const mesh of root){
    const {vertices:v,indices}=mesh, count=v.length/11;
    triangles+=indices.length/3;
    draws++;vertices+=count;
    if(!indices.length||indices.length%3||!Number.isInteger(count)||triangles>limits.triangles||
       vertices>limits.vertices||draws>limits.draws)throw Error('网格预算或法线异常');
    for(const x of v)if(!Number.isFinite(x))throw Error('顶点属性含非有限值');
    for(let i=0;i<v.length;i+=11)if(Math.abs(Math.hypot(v[i+3],v[i+4],v[i+5])-1)>.01)throw Error('法线没有归一化');
    for(const id of indices)if(!Number.isInteger(id)||id<0||id>=count)throw Error('三角索引越界');
    if(mesh.colored)colored++;
    if(mesh.uv)uv++;
    materials.add(mesh.material);
    if(mesh.image) {
      if(!mesh.uv||Math.max(mesh.image.width,mesh.image.height)>limits.textureEdge)throw Error('贴图缺少 UV 或超过 1024 像素');
      textures.add(mesh.image);
    }
  }
  if(!triangles)throw Error('空网格');
  const {min,size}=bounds(root);
  return {triangles,vertices,draws,materials:materials.size,textures:textures.size,colored,uv,size,ground:min[1]};
}

/** @typedef {{matrix?:number[],rotation?:number[],scale?:number[],translation?:number[]}} NodeTransform
 * @typedef {{buffers:{byteLength:number,uri?:string}[],bufferViews:{buffer:number,byteOffset?:number,byteLength:number,byteStride?:number}[],accessors:{count:number,type:'VEC3'|'VEC2'|'VEC4'|'SCALAR',componentType:number,bufferView:number,normalized?:boolean,byteOffset?:number}[],images:{bufferView:number,uri?:string,mimeType?:string}[],textures:{source:number}[]}} Storage */
/** @param {string} uri */
function decode(uri){return Uint8Array.from(atob(uri.slice(uri.indexOf(',')+1)),c=>c.charCodeAt(0));}
/** @type {Record<number,['getInt8'|'getUint8'|'getInt16'|'getUint16'|'getUint32'|'getFloat32',number,number]>} */
const types={5120:['getInt8',1,127],5121:['getUint8',1,255],5122:['getInt16',2,32767],
  5123:['getUint16',2,65535],5125:['getUint32',4,4294967295],5126:['getFloat32',4,1]};
/** @param {number} n */
const natural=n=>Number.isSafeInteger(n)&&n>=0;
/** @param {ArrayBuffer} bytes @param {Storage} doc */
function reader(bytes,doc) {
  const file=new DataView(bytes);
  const buffers=doc.buffers.map((b,i)=>{
    if(!natural(b.byteLength)||b.byteLength>limits.bytes)throw Error('缓冲区过大');
    if(b.uri){
      const buf=decode(b.uri);
      if(buf.length!==b.byteLength)throw Error('缓冲区长度错误');
      return buf;
    }
    const offset=20+file.getUint32(12,true);
    if(i||file.getUint32(offset+4,true)!==0x004e4942||file.getUint32(offset,true)<b.byteLength)throw Error('缺少 BIN');
    return new Uint8Array(bytes,offset+8,b.byteLength);
  });
  /** @param {number} id */
  function slice(id){
    const {buffer,byteOffset=0,byteLength}=doc.bufferViews[id],src=buffers[buffer];
    if(!natural(byteOffset)||!natural(byteLength)||byteOffset+byteLength>src.length)throw Error('缓冲区越界');
    return new DataView(src.buffer,src.byteOffset+byteOffset,byteLength);
  }
  /** @param {number} id @param {number[]} allowed @param {number} count @returns {(i:number,j?:number)=>number} */
  function read(id,allowed,count){
    const a=doc.accessors[id],view=slice(a.bufferView);
    const [method,step,denom]=types[a.componentType];
    const components={VEC3:3,VEC2:2,VEC4:4,SCALAR:1}[a.type];
    const stride=doc.bufferViews[a.bufferView].byteStride??components*step,start=a.byteOffset??0;
    if(!allowed.includes(components)||count!==a.count||!natural(stride)||stride<step*components||stride>252||
       !natural(start)||start+stride*(count-1)+step*components>view.byteLength)throw Error('顶点属性超出范围');
    return (i,j=0)=>{
      const v=view[method](start+i*stride+j*step,true);
      if(!Number.isFinite(v))throw Error('非有限属性');
      return a.normalized ? Math.max(-1,v/denom) : v;
    };
  }
  /** @param {number} id */
  async function image(id){
    const spec=doc.images[doc.textures[id].source];
    const raw=spec.uri?decode(spec.uri):slice(spec.bufferView);
    return createImageBitmap(new Blob([raw],{type:spec.mimeType??spec.uri?.split(/[;:]/)[1]}));
  }
  return {read,image};
}

/** @param {NodeTransform} node */
function localMatrix(node){
  if(node.matrix)return new Float32Array(node.matrix);
  const m=node.rotation?quaternionMatrix(node.rotation):identity();
  for(let i=0;i<3;i++){
    m[i+12]=node.translation?.[i]??0;
    for(let j=0;j<3;j++)m[i*4+j]*=node.scale?.[i]??1;
  }
  return m;
}

/** Decode in authored metres. The placement origin belongs to the model.
 * @param {ArrayBuffer} bytes @param {{opaque?:boolean}} [options] */
export async function importStaticModel(bytes,{opaque=false}={}){
  const spec=preflight(bytes), {read,image}=reader(bytes,spec);
  /** @type {Piece[]} */
  const root=[];
  const seen=new Set();
  let total=0,faces=0;
  /** @param {number} id @param {Float32Array} parent */
  async function visit(id,parent) {
    if(!natural(id)||seen.has(id))throw Error('节点环或重复引用');
    seen.add(id);
    const node=spec.nodes[id],matrix=multiply(parent,localMatrix(node));
    const [a,b,c]=[0,4,8].map(k=>matrix.slice(k,k+3));
    const basis=[cross(b,c),cross(c,a),cross(a,b)];
    const det=a.reduce((n,x,i)=>n+x*basis[0][i],0);
    if(!(det>0)||!matrix.every(Number.isFinite)) throw Error('不支持的变换');
    for(const p of node.mesh==null?[]:spec.meshes[node.mesh].primitives) {
      const attrs=p.attributes, count=spec.accessors[attrs.POSITION].count;
      const length=p.indices==null?count:spec.accessors[p.indices].count;
      total+=count;faces+=length/3;
      if(root.length>=limits.draws||total>limits.vertices||faces>limits.triangles||length%3)throw Error('网格预算超限');
      const pos=read(attrs.POSITION,[3],count),norm=read(attrs.NORMAL,[3],count);
      const color=attrs.COLOR_0==null?null:read(attrs.COLOR_0,[3,4],count);
      const checkAlpha=opaque&&color&&spec.accessors[attrs.COLOR_0].type==='VEC4';
      const uv=attrs.TEXCOORD_0==null?null:read(attrs.TEXCOORD_0,[2],count);
      const index=p.indices==null?/** @param {number} i */i=>i:read(p.indices,[1],length);
      const mat=spec.materials?.[p.material],pbr=mat?.pbrMetallicRoughness??{};
      if(mat?.extensions?.KHR_materials_unlit||node.skin!=null||node.extensions?.EXT_mesh_gpu_instancing) throw Error('不支持的材质或实例');
      /** @type {Piece} */
      const mesh={vertices:new Float32Array(count*11),indices:new Uint32Array(length),material:p.material,uv:!!uv,colored:!!color};
      root.push(mesh);
      for(let i=0;i<length;i++) {
        const ix=index(i);
        if(!natural(ix)||ix>=count)throw Error('三角索引越界');
        mesh.indices[i]=ix;
      }
      for(let i=0;i<count;i++){
        if(checkAlpha&&color(i,3)!==1)throw Error('入图的顶点色须完全不透明');
        const n=[norm(i),norm(i,1),norm(i,2)];
        if(Math.abs(Math.hypot(...n)-1)>.01)throw Error('法线没有归一化');
        const normal=[0,1,2].map(j=>n[0]*basis[0][j]+n[1]*basis[1][j]+n[2]*basis[2][j]);
        const len=Math.hypot(...normal),j=i*11;
        const point=transform(matrix,[pos(i),pos(i,1),pos(i,2)]);
        for(let k=0;k<3;k++){
          mesh.vertices[j+k]=point[k];mesh.vertices[j+3+k]=normal[k]/len;
          mesh.vertices[j+6+k]=(color?color(i,k):1)*(pbr.baseColorFactor?.[k]??1);
        }
        if(uv){mesh.vertices[j+9]=uv(i);mesh.vertices[j+10]=uv(i,1);}
      }
      if(pbr.baseColorTexture)mesh.image=await image(pbr.baseColorTexture.index);
    }
    for(const next of node.children??[])await visit(next,matrix);
  }
  try{
    for(const node of spec.scenes[spec.scene??0].nodes)await visit(node,identity());
    const first=inspect(root);
    if(spec.images?.length&&!first.textures)throw Error('无法解码嵌入纹理');
    return {root,budget:first};
  }catch(error){release(root);throw error;}
}

/** @param {ArrayBuffer} bytes @param {boolean} [reverse] */
export async function importBench(bytes,reverse=false){
  const {root,budget:first}=await importStaticModel(bytes);
  try{
    const scale=2.07/first.size[0],sign=reverse?-1:1;
    if(!Number.isFinite(scale)||scale<.01||scale>100)throw Error('模型单位异常');
    const {min,max}=bounds(root);
    for(const {vertices:v} of root)for(let i=0;i<v.length;i+=11)for(let k=0;k<3;k++){
      const axis=k===1?1:sign;
      v[i+k]=(v[i+k]-(k===1?min[k]:(min[k]+max[k])*.5))*scale*axis;
      v[i+3+k]*=axis;
    }
    const budget=inspect(root),[,height,depth]=budget.size;
    if(height<.4||height>1.4||depth<.32||depth>1.12||Math.abs(budget.ground)>1e-5)throw Error('检查座椅的比例、Y 向上与地面原点');
    return {root,budget,scale};
  }catch(error){release(root);throw error;}
}
