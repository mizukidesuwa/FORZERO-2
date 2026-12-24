// @ts-check

/** @typedef {{vertices:ArrayLike<number>,indices:ArrayLike<number>}} Geometry
 * @typedef {{vao:WebGLVertexArrayObject,texture:WebGLTexture,material:number,dispose:()=>void}} Owner
 * @typedef {{vao:WebGLVertexArrayObject,texture:WebGLTexture,material:number,count:number,offset:number,rigOwner?:Owner}} Part
 * @typedef {[Part,Float32Array]} Entry
 * @typedef {(mesh:Part,model:Float32Array,previous?:Part,previousModel?:Float32Array)=>void} Bind
 */

// A rig is evicted as a unit. Each wheel mount references the same range.
// The independently animated limb stream and interchangeable skin keep their
// own lifetimes and remain in the original draw order, including ghosts.
/** @param {new(geometry:Geometry)=>Owner} Mesh @param {(Geometry|null)[]} shapes */
function upload(Mesh,shapes) {
  let floats=0, elements=0;
  for (const shape of shapes) if (shape) {
    floats+=shape.vertices.length;
    elements+=shape.indices.length;
  }
  const vertices=new Float32Array(floats), indices=new Uint32Array(elements);
  let cursor=0, first=0;
  for (const shape of shapes) if (shape) {
    vertices.set(shape.vertices,cursor);
    const base=cursor/11;
    for (let i=0;i<shape.indices.length;i++) indices[first++]=base+shape.indices[i];
    cursor+=shape.vertices.length;
  }
  const owner=new Mesh({vertices,indices});
  let disposed=false;
  function dispose() {
    if (disposed) return;
    disposed=true;
    owner.dispose();
  }
  let offset=0;
  return shapes.map(shape=>{
    if (!shape) return null;
    const part={rigOwner:owner, vao:owner.vao, material:owner.material, texture:owner.texture,
      count:shape.indices.length, offset, dispose};
    offset+=part.count*Uint32Array.BYTES_PER_ELEMENT;
    return part;
  });
}

/** Batch consecutive parts with the same storage, even when their transforms
 * differ. Without multi-draw, ordinary indexed draws use the same ranges.
 * @param {WebGL2RenderingContext} gl @param {(entries:Entry[],bind:Bind)=>void} ordinary */
export function createRigBatches(gl,ordinary) {
  const multi=gl.getExtension('WEBGL_multi_draw');
  const limit=8, matrices=new Float32Array(16*limit);
  const palettes=Array.from({length:limit+1},(_,n)=>matrices.subarray(0,n*16));
  const counts=new Int32Array(limit), offsets=new Int32Array(limit);
  /** @type {Entry[]} */
  const pending=[];
  /** @param {Entry[]} entries @param {number} start @param {number} end @param {Bind} bind */
  function flush(entries,start,end,bind) {
    if (start>=end) return;
    if (start===0 && end===entries.length) return ordinary(entries,bind);
    for (let i=start;i<end;i++) pending[i-start]=entries[i];
    ordinary(pending,bind);
    pending.length=0;
  }
  return {
    upload,
    /** @param {string} source */
    vertex(source) {
      if (!multi) return source;
      // World and course ranges also use multi-draw, always with one model.
      // Only a bounded rig submission may index the palette with gl_DrawID.
      return source.replace('precision highp float;', '#extension GL_ANGLE_multi_draw : require\nprecision highp float;')
        .replace('uniform mat4 uVp, uModel', 'uniform mat4 uVp')
        .replaceAll('uModel','rigModel')
        .replace('void main() {', `uniform mat4 uModel[${limit}];
uniform bool uRig;
void main() {
  mat4 rigModel = uModel[uRig ? gl_DrawID : 0];`);
    },
    /** @param {Entry[]} entries @param {Bind} bind @param {WebGLUniformLocation|null} mode */
    draw(entries,bind,mode) {
      if (!multi || !mode) return ordinary(entries,bind);
      let start=0;
      for (let i=0;i<entries.length;) {
        const mesh=entries[i][0], owner=mesh.rigOwner;
        if (!owner || entries[i+1]?.[0].rigOwner!==owner) { i++; continue; }
        flush(entries,start,i,bind);
        let n=0;
        do {
          const entry=entries[i++];
          counts[n]=entry[0].count;
          offsets[n]=entry[0].offset;
          matrices.set(entry[1],16*n++);
        } while (n<limit && entries[i]?.[0].rigOwner===owner);
        gl.bindVertexArray(owner.vao);
        bind(mesh,palettes[n]);
        gl.uniform1i(mode,1);
        multi.multiDrawElementsWEBGL(gl.TRIANGLES,counts,0,gl.UNSIGNED_INT,offsets,0,n);
        gl.uniform1i(mode,0);
        start=i;
      }
      flush(entries,start,entries.length,bind);
    },
  };
}
