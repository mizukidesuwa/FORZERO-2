// @ts-check

/** Only consume private staging arrays after their last synchronous read.
 * Older engines reclaim them by garbage collection as before.
 * @param {{buffer: {byteLength: number, transfer?: (size: number) => ArrayBuffer,
 * transferToFixedLength?: (size: number) => ArrayBuffer}}} view */
export function releaseStaging(view) {
  if (!view.buffer.byteLength) return;
  if (view.buffer.transferToFixedLength) view.buffer.transferToFixedLength(0);
  else view.buffer.transfer?.(0);
}

/** @typedef {HTMLCanvasElement | import('../core/sign-source.js').SignSource} LabelSource */
/** @typedef {{ texture: WebGLTexture | null, users: number }} LabelTexture */

/**
 * Meshes own the uploaded texture. Only the weak key refers to the label source.
 * @param {(source: LabelSource) => WebGLTexture} upload
 * @param {(texture: WebGLTexture | null) => void} remove
 */
export function createLabelTextures(upload, remove) {
  /** @type {WeakMap<LabelSource, LabelTexture>} */
  const sources = new WeakMap();
  return {
    /** @param {LabelSource} source */
    acquire(source) {
      let label = sources.get(source);
      if (!label?.texture) {
        label = { texture: upload(source), users: 0 };
        sources.set(source, label);
      }
      label.users++;
      return label;
    },
    /** @param {LabelTexture} label */
    release(label) {
      if (--label.users === 0) {
        remove(label.texture);
        label.texture = null;
      }
    },
  };
}

/** Bind the 11-float Shape layout to the current VAO and array buffer.
 * @param {WebGL2RenderingContext} gl */
export function enableShapeAttributes(gl) {
  for (const [index, size, offset] of [[0, 3, 0], [1, 3, 12], [2, 3, 24], [3, 2, 36]]) {
    gl.enableVertexAttribArray(index);
    gl.vertexAttribPointer(index, size, gl.FLOAT, false, 44, offset);
  }
}

/** @typedef {import('../core/shape.js').Shape} Shape
 * @typedef {{ vbo: WebGLBuffer, index: WebGLBuffer, count: number, offset: number,
 *   material: number, texture: WebGLTexture, dispose(): void }} PrototypeMesh
 * @typedef {Pick<PrototypeMesh, 'count'|'offset'|'material'|'texture'> & {vao: WebGLVertexArrayObject | null, instanceOffset:number}} InstanceMesh */

/**
 * Cells retain separate VAOs and draw order. Their vertex/index buffers are shared by
 * Shape identity, and their instance attributes point into one scene-owned buffer.
 * @param {WebGL2RenderingContext} gl
 * @param {{shape: Shape, instances: ArrayLike<number>}[]} entries
 * @param {(shape: Shape) => PrototypeMesh} makeMesh
 */
export function uploadStaticInstances(gl, entries, makeMesh) {
  /** @type {Map<Shape, PrototypeMesh>} */
  const prototypes = new Map();
  /** @type {InstanceMesh[]} */
  const meshes = [];
  /** @type {WebGLBuffer | null} */
  let buffer = null;
  // Keep just the GPU owners in the returned lifetime, releasing CPU shapes after upload.
  /** @type {PrototypeMesh[]} */
  const owners = [];
  function dispose() {
    for (const mesh of meshes) gl.deleteVertexArray(mesh.vao);
    meshes.length = 0;
    if (buffer) gl.deleteBuffer(buffer);
    buffer = null;
    for (const owner of owners) owner.dispose();
    owners.length = 0;
  }
  try {
    if (entries.length) {
      const data = new Float32Array(entries.reduce((sum, entry) => sum + entry.instances.length, 0));
      let cursor = 0;
      for (const entry of entries) {
        data.set(entry.instances, cursor);
        cursor += entry.instances.length;
      }
      buffer = gl.createBuffer();
      if (!buffer) throw new Error('Unable to allocate the instance buffer');
      gl.bindBuffer(gl.ARRAY_BUFFER, buffer);
      gl.bufferData(gl.ARRAY_BUFFER, data, gl.STATIC_DRAW);
    }
    let offset = 0;
    for (const { shape, instances } of entries) {
      let owner = prototypes.get(shape);
      if (!owner) {
        owner = makeMesh(shape);
        prototypes.set(shape, owner);
        owners.push(owner);
      }
      const vao = gl.createVertexArray();
      if (!vao) throw new Error('Unable to allocate the instance vertex array');
      const mesh = { vao, count: owner.count, offset: owner.offset, material: owner.material, texture: owner.texture,
        instanceOffset: offset };
      meshes.push(mesh);
      gl.bindVertexArray(vao);
      gl.bindBuffer(gl.ARRAY_BUFFER, owner.vbo);
      enableShapeAttributes(gl);
      gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, owner.index);
      gl.bindBuffer(gl.ARRAY_BUFFER, buffer);
      for (const [attribute, delta] of [[4, 0], [5, 16]]) {
        gl.enableVertexAttribArray(attribute);
        gl.vertexAttribPointer(attribute, 4, gl.FLOAT, false, 32, offset + delta);
        gl.vertexAttribDivisor(attribute, 1);
      }
      offset += instances.length * Float32Array.BYTES_PER_ELEMENT;
    }
  } catch (error) {
    dispose();
    throw error;
  } finally {
    gl.bindVertexArray(null);
  }
  /** Replace only the visible prefix. Every VAO keeps its original base.
   * @param {InstanceMesh} mesh @param {Float32Array} values @param {number} count */
  function updateInstances(mesh, values, count) {
    gl.bindBuffer(gl.ARRAY_BUFFER, buffer);
    gl.bufferSubData(gl.ARRAY_BUFFER, mesh.instanceOffset, values, 0, count * 8);
  }
  return { meshes, dispose, updateInstances };
}
