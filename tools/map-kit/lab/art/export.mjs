// @ts-check
/** Encode one indexed, linear-colour FORZERO shape as a self-contained glTF 2 asset.
 * @param {{name:string,vertices:Float32Array,indices:Uint32Array}[]} root @param {boolean} binary */
export function save([mesh],binary) {
  const {vertices,indices}=mesh;
  const vertex=Buffer.from(vertices.buffer,vertices.byteOffset,vertices.byteLength);
  const data=Buffer.concat([vertex,Buffer.from(indices.buffer,indices.byteOffset,indices.byteLength)]);
  const min=[Infinity,Infinity,Infinity],max=[-Infinity,-Infinity,-Infinity];
  for(let i=0;i<vertices.length;i+=11)for(let j=0;j<3;j++){
    min[j]=Math.min(min[j],vertices[i+j]);max[j]=Math.max(max[j],vertices[i+j]);
  }
  const doc={
    asset:{version:'2.0',generator:'FORZERO',copyright:'FORZERO / PolyForm Noncommercial 1.0.0'},
    scene:0,scenes:[{nodes:[0]}],nodes:[{name:mesh.name,mesh:0}],
    meshes:[{primitives:[{attributes:{POSITION:0,NORMAL:1,COLOR_0:2,TEXCOORD_0:3},indices:4,material:0}]}],
    materials:[{doubleSided:true,pbrMetallicRoughness:{metallicFactor:0,roughnessFactor:.76}}],
    buffers:[{byteLength:data.length,uri:binary?undefined:'data:application/octet-stream;base64,'+data.toString('base64')}],
    bufferViews:[{buffer:0,byteLength:vertex.length,byteStride:44,target:34962},
      {buffer:0,byteOffset:vertex.length,byteLength:indices.byteLength,target:34963}],
    accessors:[...[0,12,24,36].map((byteOffset,i)=>({bufferView:0,componentType:5126,count:vertices.length/11,
      type:i===3?'VEC2':'VEC3',byteOffset,...(!i?{min,max}:{})})),
      {bufferView:1,componentType:5125,count:indices.length,type:'SCALAR'}],
  };
  if(!binary)return doc;
  const json=Buffer.from(JSON.stringify(doc));
  const size=(json.length+3)&~3;
  const header=Buffer.alloc(28+size,32);
  for(const [i,value] of [0x46546c67,2,header.length+data.length,size,0x4e4f534a].entries())header.writeUInt32LE(value,i*4);
  json.copy(header,20);
  header.writeUInt32LE(data.length,20+size);
  header.writeUInt32LE(0x004e4942,24+size);
  return Buffer.concat([header,data]);
}
