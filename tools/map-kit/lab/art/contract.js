// @ts-check
/** This profile accepts local, self-contained, static props only. */
export const limits = Object.freeze({bytes:2*1024*1024, triangles:4000, vertices:12000, draws:6, textureEdge:1024});

/** Reject external buffers and excess allocations before handing data to the static mesh decoder.
 * @param {ArrayBuffer} bytes
 */
export function preflight(bytes) {
  if (!bytes.byteLength || bytes.byteLength > limits.bytes) throw Error('文件应小于 2 MiB');
  const view = new DataView(bytes);
  const isGlb = view.getUint32(0,true) === 0x46546c67;
  if (isGlb && (view.getUint32(4,true)!==2 || view.getUint32(8,true)!==bytes.byteLength ||
      view.getUint32(16,true)!==0x4e4f534a || view.getUint32(12,true)>bytes.byteLength-20)) {
    throw Error('GLB 容器版本或长度错误');
  }
  const payload = isGlb ? new Uint8Array(bytes,20,view.getUint32(12,true)) : new Uint8Array(bytes);
  const data = JSON.parse(new TextDecoder().decode(payload));
  if (data.asset?.version !== '2.0' || data.animations?.length || data.skins?.length ||
      !data.meshes?.length || !data.nodes?.length || data.nodes.length>64 || data.meshes.length>limits.draws ||
      data.images?.length>4 || data.cameras?.length) throw Error('仅接受静态 glTF 2.0 模型');
  for (const entry of [...data.buffers, ...(data.images??[])]) {
    if (entry.uri !== undefined && !/^data:(?:application\/(?:octet-stream|gltf-buffer)|image\/(?:png|jpeg));base64,/i.test(entry.uri)) {
      throw Error('只允许嵌入的二进制数据及 PNG、JPEG 纹理');
    }
  }
  for (const item of data.accessors) {
    if (!Number.isSafeInteger(item.count) || item.count<=0 || item.count>limits.vertices || item.sparse) {
      throw Error('访问器数量超限或使用了稀疏属性');
    }
  }
  for (const mesh of data.meshes) {
    if (!mesh.primitives.length || mesh.primitives.length>limits.draws) throw Error('材质批次超限');
    for (const p of mesh.primitives) {
      if (p.targets || p.attributes.NORMAL==null || p.attributes.POSITION==null || (p.mode??4)!==4) {
        throw Error('只接受带法线的三角网格');
      }
    }
  }
  return data;
}
