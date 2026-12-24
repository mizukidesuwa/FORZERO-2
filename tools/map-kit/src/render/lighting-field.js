// @ts-check
import { lightingField as settings } from '../data/lighting-field.js';
import { createRangeDrawer } from './range-drawer.js';
import { visibleStatic } from './static-visibility.js';

/** @param {number[]} eye @returns {number[]} */
export function lightingOrigin(eye) {
  return eye.map((v,i)=> Math.round(v / settings.snap)*settings.snap + (i===1 ? settings.lift : 0));
}

/** @param {ArrayLike<number>} centre @param {number[]} point */
export function needsLightingUpdate(centre,point) {
  return Math.abs(centre[0]-point[0])>settings.refresh || Math.abs(centre[2]-point[2])>settings.refresh ||
    Math.abs(centre[1]-settings.lift-point[1])>settings.heightMargin+8;
}

// Topmost opaque surface in a camera-independent window. RGB stores the display
// colour, alpha stores height. Zero is reserved for sky. Mip filtering premultiplies
// height and colour by footprint coverage, so use broad samples only for diffuse.
const vertex = `#version 300 es
layout(location=0) in vec3 position;
layout(location=2) in vec3 color;
uniform vec4 domain;
out vec4 value;
void main() {
  vec3 p=position-domain.xyz;
  float height=clamp(p.y / ${settings.verticalRange}.0 + .5,.008,.998);
  gl_Position=vec4(p.xz*domain.w*2.,1.-height*2.,1.);
  value=vec4(color,height);
}`;
const fragment = `#version 300 es
precision highp float;
in vec4 value;
out vec4 outColor;
void main(){ outColor=value; }`;

// Ground irradiance cache in world space. March each azimuth from near to
// far, adding only the newly visible solid angle above the previous horizon.
const quad=`#version 300 es
out vec2 uv;
void main(){
  uv=vec2((gl_VertexID<<1)&2,gl_VertexID&2);
  gl_Position=vec4(uv*2.-1.,0.,1.);
}`;
const integrate=`#version 300 es
precision highp float;
uniform highp sampler2D roof, floorMap;
uniform vec3 sun, key, sky;
in vec2 uv;
out vec4 result;
const vec2 axes[8]=vec2[8](vec2(1,0),vec2(.707,.707),vec2(0,1),vec2(-.707,.707),
  vec2(-1,0),vec2(-.707,-.707),vec2(0,-1),vec2(.707,-.707));
void main(){
  vec4 ground=textureLod(floorMap,uv,0.);
  float base=ground.a>0.?ground.a:.375;
  vec3 bounce=vec3(0.);
  float blocked=0.;
  for(int i=0;i<8;i++){
    vec2 dir=axes[i];
    float horizon=0.;
    float incidence=max(dot(-dir,sun.xz),0.);
    for(int j=0;j<3;j++){
      float r=j==0?1.5:(j==1?4.:10.);
      vec4 hit=textureLod(roof,uv+dir*(r/${settings.span}.),0.);
      float height=max(0.,(hit.a-base)*${settings.verticalRange}.-.48);
      float slope=height*inversesqrt(r*r+height*height);
      float cover=slope*slope;
      float visible=max(0.,cover-horizon);
      vec3 incident=sky*.66+key*(.12+.72*incidence);
      bounce+=hit.rgb*hit.rgb*incident*(visible/(1.+r*.08));
      horizon=max(horizon,cover);
    }
    blocked+=horizon;
  }
  // Store square-root encoded linear radiance and the occluded sky fraction.
  float shade=blocked*.125;
  vec3 soil=ground.rgb*ground.rgb*(sky+key*sun.y)*(1.-shade);
  result=vec4(sqrt(max(vec3(0.),bounce*.125+.12*soil)),shade);
}`;

/** @typedef {Parameters<ReturnType<typeof createRangeDrawer>>[0][number][0] & {bounds:{low:number[],high:number[]}}} Cell */
/** @typedef {{shadowCasters:[Cell,Float32Array][], ground:[Cell,Float32Array][], surfaces:[Cell,Float32Array][]}} World */
/** @typedef {{sun:number[],sunColor:number[],fillHigh:number[]}} Weather */
/** @param {WebGL2RenderingContext} gl
 * @param {(vs:string,fs:string,uniforms:string[])=>{p:WebGLProgram,u:Record<string,WebGLUniformLocation|null>}} program */
export function createLightingField(gl, program) {
  const domain=new Float32Array(4);
  const pass=program(vertex,fragment,['domain']);
  const gather=program(quad,integrate,['roof','floorMap','sun','key','sky']);
  /** @type {ReturnType<typeof auxiliary>} */
  let floor=null;
  /** @type {ReturnType<typeof auxiliary>} */
  let light=null;
  /** @type {Weather|null} */
  let environment=null;
  let integrations=0;
  const submit=createRangeDrawer(gl);
  /** @type {World|null} */
  let owner=null;
  /** @type {{frame:WebGLFramebuffer,texture:WebGLTexture,depth:WebGLRenderbuffer,edge:number}|null} */
  let target=null;
  let disabled=false;
  let revision=0;
  function release() {
    if(target) {
      gl.deleteTexture(target.texture);
      gl.deleteFramebuffer(target.frame);
      gl.deleteRenderbuffer(target.depth);
    }
    for(const t of [floor,light])if(t){
      gl.deleteTexture(t.texture);gl.deleteFramebuffer(t.frame);gl.deleteRenderbuffer(t.depth);
    }
    floor=light=environment=null;
    revision++;
    target=null;
    owner=null;
    domain[3]=0;
  }
  /** @param {number} edge */
  function allocate(edge) {
    const texture=gl.createTexture(), frame=gl.createFramebuffer(), depth=gl.createRenderbuffer();
    if (!texture || !frame || !depth) {
      gl.deleteTexture(texture);gl.deleteFramebuffer(frame);gl.deleteRenderbuffer(depth);
      return null;
    }
    gl.bindTexture(gl.TEXTURE_2D,texture);
    gl.texStorage2D(gl.TEXTURE_2D,1+Math.log2(edge),gl.RGBA8,edge,edge);
    gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,gl.LINEAR_MIPMAP_LINEAR);
    gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MAG_FILTER,gl.LINEAR);
    for(const wrap of [gl.TEXTURE_WRAP_S,gl.TEXTURE_WRAP_T]) gl.texParameteri(gl.TEXTURE_2D,wrap,gl.CLAMP_TO_EDGE);
    gl.bindRenderbuffer(gl.RENDERBUFFER,depth);
    gl.renderbufferStorage(gl.RENDERBUFFER,gl.DEPTH_COMPONENT16,edge,edge);
    gl.bindFramebuffer(gl.FRAMEBUFFER,frame);
    gl.framebufferTexture2D(gl.FRAMEBUFFER,gl.COLOR_ATTACHMENT0,gl.TEXTURE_2D,texture,0);
    gl.framebufferRenderbuffer(gl.FRAMEBUFFER,gl.DEPTH_ATTACHMENT,gl.RENDERBUFFER,depth);
    gl.bindRenderbuffer(gl.RENDERBUFFER,null);
    return {texture,frame,depth,edge};
  }
  /** @param {number} edge @param {boolean} withDepth */
  function auxiliary(edge,withDepth){
    const frame=gl.createFramebuffer(),texture=gl.createTexture();
    const depth=withDepth?gl.createRenderbuffer():null;
    if(frame&&texture&&(!withDepth||depth)){
      gl.bindTexture(gl.TEXTURE_2D,texture);
      gl.texStorage2D(gl.TEXTURE_2D,1,gl.RGBA8,edge,edge);
      for(const t of [gl.TEXTURE_MIN_FILTER,gl.TEXTURE_MAG_FILTER])gl.texParameteri(gl.TEXTURE_2D,t,gl.LINEAR);
      for(const t of [gl.TEXTURE_WRAP_S,gl.TEXTURE_WRAP_T])gl.texParameteri(gl.TEXTURE_2D,t,gl.CLAMP_TO_EDGE);
      gl.bindFramebuffer(gl.FRAMEBUFFER,frame);
      gl.framebufferTexture2D(gl.FRAMEBUFFER,gl.COLOR_ATTACHMENT0,gl.TEXTURE_2D,texture,0);
      if(depth){
        gl.bindRenderbuffer(gl.RENDERBUFFER,depth);
        gl.renderbufferStorage(gl.RENDERBUFFER,gl.DEPTH_COMPONENT16,edge,edge);
        gl.framebufferRenderbuffer(gl.FRAMEBUFFER,gl.DEPTH_ATTACHMENT,gl.RENDERBUFFER,depth);
        gl.bindRenderbuffer(gl.RENDERBUFFER,null);
      }
      if(gl.checkFramebufferStatus(gl.FRAMEBUFFER)===gl.FRAMEBUFFER_COMPLETE)return {frame,texture,depth,edge};
    }
    gl.deleteFramebuffer(frame);gl.deleteTexture(texture);gl.deleteRenderbuffer(depth);
    return null;
  }
  /** @param {Weather} weather */
  function bounce(weather){
    if(!target||!floor||!light)return;
    gl.bindFramebuffer(gl.FRAMEBUFFER,light.frame);
    gl.viewport(0,0,light.edge,light.edge);
    gl.disable(gl.DEPTH_TEST);
    gl.useProgram(gather.p);
    gl.activeTexture(gl.TEXTURE0);
    gl.bindTexture(gl.TEXTURE_2D,target.texture);
    gl.uniform1i(gather.u.roof,0);
    gl.activeTexture(gl.TEXTURE1);
    gl.bindTexture(gl.TEXTURE_2D,floor.texture);
    gl.uniform1i(gather.u.floorMap,1);
    gl.uniform3fv(gather.u.sun,weather.sun);
    gl.uniform3fv(gather.u.key,weather.sunColor);
    gl.uniform3fv(gather.u.sky,weather.fillHigh);
    gl.drawArrays(gl.TRIANGLES,0,3);
    gl.enable(gl.DEPTH_TEST);
    gl.bindFramebuffer(gl.FRAMEBUFFER,null);
    environment=weather;
    integrations++;
  }
  /** @param {World} world @param {number[]} eye @param {keyof typeof settings.edge} quality @param {Weather} weather */
  function update(world,eye,quality,weather) {
    if(disabled || !world.shadowCasters) return;
    const edge=settings.edge[quality] ?? settings.edge.auto;
    if(owner===world && target?.edge===edge && !needsLightingUpdate(domain,eye)){
      if(weather!==environment)bounce(weather);
      return;
    }
    const [x,y,z]=lightingOrigin(eye), h=settings.span/2;
    const planes=[[1,0,0,h-x],[-1,0,0,h+x],[0,0,1,h-z],[0,0,-1,h+z],
      [0,1,0,settings.verticalRange/2-y]];
    const entries=visibleStatic(world.shadowCasters,planes);
    if(target?.edge!==edge) {
      release();
      target=allocate(edge);
      const size=Math.min(edge,settings.probeEdge);
      floor=auxiliary(size,true);
      light=auxiliary(size,false);
      if(!floor||!light||!target){
        gl.bindFramebuffer(gl.FRAMEBUFFER,null);
        release();disabled=true;return;
      }
    }
    if(!target) { disabled=true;return; }
    gl.bindFramebuffer(gl.FRAMEBUFFER,target.frame);
    if(gl.checkFramebufferStatus(gl.FRAMEBUFFER)!==gl.FRAMEBUFFER_COMPLETE) {
      gl.bindFramebuffer(gl.FRAMEBUFFER,null);
      release(); disabled=true;return;
    }
    gl.viewport(0,0,edge,edge);
    gl.enable(gl.DEPTH_TEST);
    gl.clearBufferfv(gl.COLOR,0,new Float32Array(4));
    gl.clear(gl.DEPTH_BUFFER_BIT);
    gl.useProgram(pass.p);
    domain.set([x,y,z,1/settings.span]);
    gl.uniform4fv(pass.u.domain,domain);
    submit(/** @type {[Cell,Float32Array][]} */(entries),()=>{});
    if(floor){
      gl.bindFramebuffer(gl.FRAMEBUFFER,floor.frame);
      gl.viewport(0,0,floor.edge,floor.edge);
      gl.clearBufferfv(gl.COLOR,0,new Float32Array(4));
      gl.clear(gl.DEPTH_BUFFER_BIT);
      for(const layer of [world.ground,world.surfaces]){
        submit(/** @type {[Cell,Float32Array][]} */(visibleStatic(layer,planes)),()=>{});
      }
      gl.invalidateFramebuffer(gl.FRAMEBUFFER,[gl.DEPTH_ATTACHMENT]);
    }
    gl.bindVertexArray(null);
    gl.bindFramebuffer(gl.FRAMEBUFFER,null);
    gl.bindTexture(gl.TEXTURE_2D,target.texture);
    gl.generateMipmap(gl.TEXTURE_2D);
    bounce(weather);
    owner=world;
    revision++;
  }
  return {update, release, domain, get indirect(){return light?.texture;}, get floor(){return floor?.texture;},
    get integrations(){return integrations;},get available(){return !disabled;}, get revision(){return revision;}, get texture(){return target?.texture;}};
}

export const fieldSampling = `
uniform highp sampler2D uCanopy, uIrradiance, uFloor;
uniform vec4 uCanopyDomain;
vec4 indirectAt(vec3 p){
  vec3 rel=p-uCanopyDomain.xyz;
  vec2 offset=rel.xz*uCanopyDomain.w;
  if(max(abs(offset.x),abs(offset.y))>=.29)return vec4(0.);
  vec2 uv=offset+.5;
  float ground=textureLod(uFloor,uv,0.).a;
  float h=rel.y-((ground>0.?ground:.375)-.5)*${settings.verticalRange}.;
  float falloff=(1.-smoothstep(.18,.29,max(abs(offset.x),abs(offset.y))))*
    (1.-smoothstep(1.6,8.,abs(h)))*step(.0001,uCanopyDomain.w);
  vec4 e=textureLod(uIrradiance,uv,0.);
  return vec4(e.rgb*e.rgb,e.a)*falloff;
}
vec4 localSky(vec3 pos, float blur) {
  vec3 rel=pos-uCanopyDomain.xyz;
  vec2 uv=rel.xz*uCanopyDomain.w;
  if(max(abs(uv.x),abs(uv.y))>=.29)return vec4(0.);
  float influence=1.-smoothstep(.19,.29,max(abs(uv.x),abs(uv.y)));
  vec4 sampleField=textureLod(uCanopy,.5+uv,blur+log2(float(textureSize(uCanopy,0).x)/512.));
  float ceiling=(sampleField.a-.5)*${settings.verticalRange}.0-rel.y;
  return vec4(sampleField.rgb,influence*smoothstep(.35,3.5,ceiling)*step(.0001,uCanopyDomain.w));
}
`;
