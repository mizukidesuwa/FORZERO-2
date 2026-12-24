// @ts-check
import { multiply, placement, viewAt, identity, ortho, perspective } from '../src/core/math.js';

/** @typedef {{generation:number,vao:WebGLVertexArrayObject,index:WebGLBuffer,vbo:WebGLBuffer,tex?:WebGLTexture,wire?:WebGLBuffer,dispose:()=>void}} Handles
 * @typedef {{vertices:Float32Array,indices:Uint32Array,dirty?:boolean,dynamic?:boolean,image?:ImageBitmap,gpu?:Handles|null}} Geometry
 * @typedef {{vertices:ArrayLike<number>,indices:ArrayLike<number>}} Source
 */
// Both inspectors use the native 11-float shape layout. Keep CPU sources alive
// across context loss, and lazily repopulate only the meshes still being used.
/** @param {ArrayLike<number> & Iterable<number>} q */
export function quaternionMatrix([x,y,z,w]) {
  const k=2/(x*x+y*y+z*z+w*w);
  return new Float32Array([
    1-k*(y*y+z*z),k*(x*y+w*z),k*(x*z-w*y),0,
    k*(x*y-w*z),1-k*(x*x+z*z),k*(y*z+w*x),0,
    k*(x*z+w*y),k*(y*z-w*x),1-k*(x*x+y*y),0,0,0,0,1,
  ]);
}
/** @param {HTMLCanvasElement} canvas @param {boolean} [alpha] */
export function createStudio(canvas,alpha=false) {
  const context=canvas.getContext('webgl2',{antialias:true,alpha,powerPreference:'high-performance'});
  if(!context)throw Error('WebGL 2 unavailable');
  const gl=context;
  /** @type {WebGLProgram} */
  let program;
  /** @type {Record<string,WebGLUniformLocation|null>} */
  let uniform;
  let generation=0;
  function init() {
    generation++;
    const handle=gl.createProgram();
    if(!handle)throw Error('Cannot allocate preview program');
    program=handle;
    /** @param {number} type @param {string} source */
    function link(type,source) {
      const shader=gl.createShader(type);
      if(!shader)throw Error('Cannot create shader');
      gl.shaderSource(shader,'#version 300 es\nprecision highp float;\n'+source);
      gl.compileShader(shader);
      if(!gl.getShaderParameter(shader,gl.COMPILE_STATUS))throw Error(gl.getShaderInfoLog(shader)??'Shader compilation failed');
      gl.attachShader(program,shader);
      gl.deleteShader(shader);
    }
    link(gl.VERTEX_SHADER,`
      layout(location=0) in vec3 pos;
      layout(location=1) in vec3 normal;
      layout(location=2) in vec3 color;
      layout(location=3) in vec2 texcoord;
      uniform mat4 vp,model;
      uniform float shadow,spacing,evening;
      out vec3 n,c,p;
      out vec2 uv;
      void main(){
        p=(model*vec4(pos,1.)).xyz;
        p.x+=spacing*float(gl_InstanceID-1);
        if(shadow>0.){
          p.xz+=p.y*mix(vec2(.36,-.25),vec2(.95,-.55),evening);
          p.y=0.;
        }
        n=mat3(model)*normal;
        c=color; uv=texcoord;
        gl_Position=vp*vec4(p,1.);
      }`);
    link(gl.FRAGMENT_SHADER,`
      uniform vec3 eye,haze;
      uniform float shadow,evening,wet,fog,useMap;
      uniform sampler2D base;
      in vec3 n,c,p;
      in vec2 uv;
      out vec4 pixel;
      void main() {
        if(shadow>0.) {pixel=vec4(.04,.09,.08,.24);return;}
        vec4 tex=useMap>0.?texture(base,uv):vec4(1.);
        if(tex.a<.3) discard;
        vec3 N=normalize(n);
        vec3 sun=normalize(vec3(-.6,1.65-evening,.73));
        float lambert=max(0.,dot(N,sun));
        vec3 diffuse=mix(vec3(.28,.27,.28),vec3(.68,.78,.9),.5+.5*N.y);
        diffuse+=lambert*mix(vec3(1.15,1.05,.85),vec3(1.65,.78,.29),evening)*(1.-wet*.5);
        vec3 light=c*pow(tex.rgb,vec3(2.2))*diffuse;
        vec3 v=normalize(eye-p);
        light+=.085*pow(max(dot(normalize(v+sun),N),0.),28.);
        light+=wet*.12*pow(1.-abs(dot(N,v)),4.);
        float a=length(eye-p)*fog;
        pixel=vec4(mix(pow(light,vec3(.4545)),haze,1.-exp(-a*a)),1.);
      }`);
    gl.linkProgram(program);
    if(!gl.getProgramParameter(program,gl.LINK_STATUS))throw Error(gl.getProgramInfoLog(program)??'Program link failed');
    uniform=Object.fromEntries('vp model eye haze fog wet shadow spacing evening useMap'.split(' ').map(key=>[key,gl.getUniformLocation(program,key)]));
    gl.enable(gl.DEPTH_TEST);
    gl.blendFunc(gl.SRC_ALPHA,gl.ONE_MINUS_SRC_ALPHA);
  }
  init();
  canvas.addEventListener('webglcontextlost',e=>e.preventDefault());
  canvas.addEventListener('webglcontextrestored',init);
  /** @param {Geometry} g @returns {Handles} */
  function upload(g) {
    if(g.gpu?.generation===generation) return g.gpu;
    const vao=gl.createVertexArray(), vbo=gl.createBuffer(), index=gl.createBuffer();
    if(!vao||!vbo||!index)throw Error('Preview buffer allocation failed');
    gl.bindVertexArray(vao);
    gl.bindBuffer(gl.ARRAY_BUFFER,vbo);
    gl.bufferData(gl.ARRAY_BUFFER,g.vertices,g.dynamic?gl.DYNAMIC_DRAW:gl.STATIC_DRAW);
    for(let i=0;i<4;i++){
      gl.enableVertexAttribArray(i);
      gl.vertexAttribPointer(i,i===3?2:3,gl.FLOAT,false,44,i*12);
    }
    gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER,index);
    gl.bufferData(gl.ELEMENT_ARRAY_BUFFER,g.indices,gl.STATIC_DRAW);
    /** @type {WebGLTexture|undefined} */
    let tex;
    if(g.image) {
      tex=gl.createTexture()??undefined;
      if(!tex)throw Error('Preview texture failed');
      gl.bindTexture(gl.TEXTURE_2D,tex);
      gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA,gl.RGBA,gl.UNSIGNED_BYTE,g.image);
      gl.generateMipmap(gl.TEXTURE_2D);
    }
    /** @type {Handles} */
    const resources={generation,vao,index,vbo,tex,dispose(){
      gl.deleteVertexArray(vao);gl.deleteBuffer(vbo);gl.deleteBuffer(index);
      if(this.wire)gl.deleteBuffer(this.wire);
      if(tex)gl.deleteTexture(tex);
    }};
    g.gpu=resources;
    return resources;
  }
  function resize(w=canvas.clientWidth,h=canvas.clientHeight) {
    const ratio=Math.min(1.75,devicePixelRatio);
    if(!w||!h)return;
    const x=Math.round(w*ratio),y=Math.round(h*ratio);
    if(canvas.width!==x||canvas.height!==y){canvas.width=x;canvas.height=y;}
  }
  /** @param {[Geometry,Float32Array?,number?][]} items @param {number[]} eye @param {number[]} target */
  function paint(items,eye,target,{index=0,columns=1,radius=0,evening=false,rain=false,wire=false}={}) {
    if(gl.isContextLost())return;
    gl.useProgram(program);
    const w=canvas.width,h=canvas.height,left=Math.round(index*w/columns),width=Math.round((index+1)*w/columns)-left;
    gl.viewport(left,0,width,h);
    const aspect=width/h;
    const proj=radius?ortho(radius,.05,55):perspective(.908,aspect,.07,540);
    if(radius)proj[5]*=aspect;
    const haze=rain?[.68,.77,.8]:[.68,.85,.945];
    if(!index){
      if(alpha)gl.clearColor(0,0,0,0);else gl.clearColor(haze[0],haze[1],haze[2],1);
      gl.clear(gl.COLOR_BUFFER_BIT|gl.DEPTH_BUFFER_BIT);
    }
    gl.enable(gl.SCISSOR_TEST);gl.scissor(left,0,width,h);
    gl.uniform3fv(uniform.haze,haze);
    gl.uniform3fv(uniform.eye,eye);
    gl.uniform1f(uniform.evening,+evening);gl.uniform1f(uniform.wet,+rain);
    gl.uniform1f(uniform.fog,radius?0:rain?.006:.0038);
    gl.uniformMatrix4fv(uniform.vp,false,multiply(proj,viewAt(eye,target).matrix));
    for(const shade of alpha&&!wire?[1,0]:[0]) {
      gl.uniform1f(uniform.shadow,shade);
      if(shade)gl.enable(gl.BLEND);else gl.disable(gl.BLEND);
      for(const [g,model=identity(),copies=1] of items) {
        const gpu=upload(g);
        gl.bindVertexArray(gpu.vao);
        if(g.dirty){
          gl.bindBuffer(gl.ARRAY_BUFFER,gpu.vbo);
          gl.bufferSubData(gl.ARRAY_BUFFER,0,g.vertices);
          g.dirty=false;
        }
        if(wire&&!gpu.wire) {
          gpu.wire=gl.createBuffer()??undefined;
          if(!gpu.wire)throw Error('Wireframe buffer failed');
          const lines=new Uint32Array(g.indices.length*2);
          for(let k=0;k<g.indices.length;k+=3){
            const a=g.indices[k],b=g.indices[k+1],c=g.indices[k+2];
            lines.set([a,b,b,c,c,a],k*2);
          }
          gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER,gpu.wire);
          gl.bufferData(gl.ELEMENT_ARRAY_BUFFER,lines,gl.STATIC_DRAW);
        }
        gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER,wire?gpu.wire??null:gpu.index);
        gl.uniformMatrix4fv(uniform.model,false,model);
        gl.uniform1f(uniform.spacing,copies===3?2.8:0);
        gl.uniform1f(uniform.useMap,gpu.tex?1:0);
        if(gpu.tex)gl.bindTexture(gl.TEXTURE_2D,gpu.tex);
        gl.drawElementsInstanced(wire?gl.LINES:gl.TRIANGLES,g.indices.length*(wire?2:1),gl.UNSIGNED_INT,0,copies);
      }
    }
    gl.disable(gl.SCISSOR_TEST);gl.bindVertexArray(null);
  }
  return {paint,setSize:resize};
}

export class StudioMesh {
  /** @type {Handles|null} */
  gpu=null;
  vertices=new Float32Array(0);
  indices=new Uint32Array(0);
  /** @param {Source} [shape] */
  constructor(shape) {if(shape)this.update(shape);}
  /** @param {Source} shape */
  update(shape) {
    this.dispose();
    this.vertices=new Float32Array(shape.vertices);
    this.indices=new Uint32Array(shape.indices);
    for(let k=0;k<this.vertices.length;k+=11) for(let j=k+6;j<k+9;j++) {
      const c=this.vertices[j];
      this.vertices[j]=c<.04045?c/12.92:Math.pow((c+.055)/1.055,2.4);
    }
  }
  /** @param {Float32Array} data */
  updatePositions(data) {
    if(data.length*11!==this.vertices.length*6) throw Error('Pose topology mismatch');
    for(let i=0,j=0;i<data.length;i+=6,j+=11)for(let k=0;k<6;k++)this.vertices[j+k]=data[i+k];
    this.dirty=true;
  }
  dispose(){this.gpu?.dispose();this.gpu=null;}
}
/** @param {Geometry} g @param {number} z @returns {[Geometry,Float32Array,number]} */
export const translated=(g,z)=>[g,placement([0,0,z]),3];
