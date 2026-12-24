// @ts-check
import { IDENTITY } from '../core/math.js';
import { shapeBounds } from './bounds.js';

/** @typedef {HTMLCanvasElement | import('../core/sign-source.js').SignSource} Source
 * @typedef {{canvas:Source, shape:import('../core/shape.js').Shape}} Label
 * @typedef {(s:Source,mask:boolean)=>HTMLCanvasElement} Rasterize
 * @typedef {{images:Map<Source,number>,labels:Label[]}} Group */

// Uploading a GPU-backed canvas straight into an array can force a synchronous
// readback per layer. Keep the canvas on the browser's 2D upload path, then
// copy the exact R8/RGBA8 texels on the GPU. One mipless scratch image suffices.
/** @param {WebGL2RenderingContext} gl @param {Map<Source,number>} images
 * @param {Rasterize} rasterize */
function uploadImages(gl, images, rasterize) {
  const target=gl.TEXTURE_2D_ARRAY;
  const scratch=images.size>1 ? gl.createTexture() : null;
  const read=scratch && gl.createFramebuffer();
  const previousTexture=read && gl.getParameter(gl.TEXTURE_BINDING_2D);
  const previousRead=read && gl.getParameter(gl.READ_FRAMEBUFFER_BINDING);
  let copy=false;
  try {
    for(const [source,layer] of images) {
      const mask='palette' in source && !!source.palette;
      const canvas=rasterize(source,mask), {width,height}=canvas;
      const format=mask ? gl.RED : gl.RGBA;
      if (!layer) {
        const levels=1+Math.floor(Math.log2(Math.max(width,height)));
        const storage=mask ? gl.R8 : gl.RGBA8;
        gl.texStorage3D(target,levels,storage,width,height,images.size);
        if (read) {
          gl.bindTexture(gl.TEXTURE_2D,scratch);
          gl.texStorage2D(gl.TEXTURE_2D,1,storage,width,height);
          gl.bindFramebuffer(gl.READ_FRAMEBUFFER,read);
          gl.framebufferTexture2D(gl.READ_FRAMEBUFFER,gl.COLOR_ATTACHMENT0,gl.TEXTURE_2D,scratch,0);
          copy=gl.checkFramebufferStatus(gl.READ_FRAMEBUFFER)===gl.FRAMEBUFFER_COMPLETE;
        }
      }
      if (copy) {
        gl.texSubImage2D(gl.TEXTURE_2D,0,0,0,format,gl.UNSIGNED_BYTE,canvas);
        gl.copyTexSubImage3D(target,0,0,0,layer,0,0,width,height);
      } else {
        gl.texSubImage3D(target,0,0,0,layer,width,height,1,format,gl.UNSIGNED_BYTE,canvas);
      }
    }
  } finally {
    if (read) {
      gl.bindFramebuffer(gl.READ_FRAMEBUFFER,previousRead);
      gl.bindTexture(gl.TEXTURE_2D,previousTexture);
      gl.deleteFramebuffer(read);
    }
    if (scratch) gl.deleteTexture(scratch);
  }
  gl.generateMipmap(target);
}

/** Full-resolution layers isolate mip chains, even for an oblique view of
 * adjacent signs. Every original face retains its own bounds and index range.
 * @param {WebGL2RenderingContext} gl @param {Label[]} signs
 * @param {(resource:{dispose():void})=>void} retain
 * @param {Rasterize} rasterize
 * @param {EXT_texture_filter_anisotropic|null} aniso @param {number} taps */
export function uploadLabelLayers(gl, signs, retain, rasterize, aniso, taps) {
  if (!signs.length) return [];
  const target=gl.TEXTURE_2D_ARRAY, limit=gl.getParameter(gl.MAX_ARRAY_TEXTURE_LAYERS);
  /** @type {Map<string,Group>} */
  const open = new Map();
  /** @type {Group[]} */
  const groups=[];
  for (const label of signs) {
    const s=label.canvas, key=s.width+'/'+s.height+'/'+('palette' in s && !!s.palette);
    let group=open.get(key);
    if (!group || (group.images.size===limit && !group.images.has(s))) {
      open.set(key,group={images:new Map(),labels:[]});
      groups.push(group);
    }
    if (!group.images.has(s)) group.images.set(s,group.images.size);
    group.labels.push(label);
  }
  const result=[];
  for (const {images,labels} of groups) {
    const texture=gl.createTexture(), vao=gl.createVertexArray(), vbo=gl.createBuffer(), index=gl.createBuffer();
    const owner={dispose(){
      gl.deleteTexture(texture);
      gl.deleteVertexArray(vao);
      gl.deleteBuffer(vbo);
      gl.deleteBuffer(index);
    }};
    retain(owner);
    if (!texture || !vao || !vbo || !index) throw Error('Cannot allocate map labels');
    gl.bindTexture(target,texture);
    uploadImages(gl,images,rasterize);
    gl.texParameteri(target,gl.TEXTURE_MIN_FILTER,gl.LINEAR_MIPMAP_LINEAR);
    gl.texParameteri(target,gl.TEXTURE_MAG_FILTER,gl.LINEAR);
    gl.texParameteri(target,gl.TEXTURE_WRAP_S,gl.CLAMP_TO_EDGE);
    gl.texParameteri(target,gl.TEXTURE_WRAP_T,gl.CLAMP_TO_EDGE);
    if (aniso && taps>1) gl.texParameterf(target,aniso.TEXTURE_MAX_ANISOTROPY_EXT,taps);
    const vertices=new Float32Array(labels.reduce((n,l)=>n+l.shape.vertices.length/11,0)*15);
    const indices=new Uint32Array(labels.reduce((n,l)=>n+l.shape.indices.length,0));
    let p=0,i=0;
    for(const {shape,canvas} of labels) {
      const v=shape.vertices, base=p/15, layer=images.get(canvas);
      if (layer===undefined) throw Error('Missing sign layer');
      const palette='palette' in canvas && canvas.palette;
      const range={vao,owner,texture,material:7,count:shape.indices.length,offset:i*4,bounds:shapeBounds(v)};
      for(let k=0;k<v.length;k+=11) {
        for(let c=0;c<6;c++) vertices[p++]=v[k+c];
        for(let c=0;c<3;c++) vertices[p++]=palette ? palette[c+3] : v[k+c+6];
        vertices[p++]=v[k+9];
        vertices[p++]=1-v[k+10]; // array uploads keep the canvas top row first
        for(let c=0;c<3;c++) vertices[p++]=palette ? palette[c] : -1;
        vertices[p++]=layer;
      }
      for(const n of shape.indices) indices[i++]=n+base;
      result.push([range,IDENTITY]);
    }
    gl.bindVertexArray(vao);
    gl.bindBuffer(gl.ARRAY_BUFFER,vbo);
    gl.bufferData(gl.ARRAY_BUFFER,vertices,gl.STATIC_DRAW);
    gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER,index);
    gl.bufferData(gl.ELEMENT_ARRAY_BUFFER,indices,gl.STATIC_DRAW);
    for(const [a,size,offset] of [[0,3,0],[1,3,12],[2,3,24],[3,2,36],[4,4,44]]) {
      gl.enableVertexAttribArray(a);
      gl.vertexAttribPointer(a,size,gl.FLOAT,false,60,offset);
    }
    gl.bindVertexArray(null);
  }
  return result;
}
