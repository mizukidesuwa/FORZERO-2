// @ts-check
import {radianceGrid as spec,lightingField} from '../data/lighting-field.js';
const {width:N,cell,slices:H,columns:C,heightSnap}=spec;
const edge=N*C;

const vertex=`#version 300 es
void main(){
  vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);
  gl_Position=vec4(p*2.-1.,0.,1.);
}`;

const atlas=`
const int N=${N}, H=${H}, C=${C};
const float pitch=${cell}.0;
ivec2 atlasPixel(ivec3 p){return p.xz+ivec2(p.y%C,p.y/C)*N;}
ivec3 probe(){
  ivec2 xy=ivec2(gl_FragCoord.xy);
  return ivec3(xy.x%N,xy.x/N+xy.y/N*C,xy.y%N);
}
vec4 readCell(highp sampler2D tex,ivec3 p){
  if(any(lessThan(p,ivec3(0)))||any(greaterThanEqual(p,ivec3(N,H,N))))return vec4(0.);
  return texelFetch(tex,atlasPixel(p),0);
}
`;

// Albedo and outgoing direct illumination occupy separate attachments.
// Empty air has zero alpha. Codes in the input atlas distinguish leaves,
// walls, glazed buildings, residences and lamps without material textures.
const inject=`#version 300 es
precision highp float;
uniform highp sampler2D grid,ground;
uniform vec3 sun,key,sky;
uniform float floorOffset,windows,lamps,blackout;
layout(location=0) out vec4 direct;
layout(location=1) out vec4 diffuse;
${atlas}
void main(){
  ivec3 p=probe();
  vec4 surface=readCell(grid,p);
  vec4 soil=textureLod(ground,(vec2(p.xz)+.5)/float(N),0.);
  float height=(soil.a-.5)*${lightingField.verticalRange}.+floorOffset;
  bool road=soil.a>0.&&int(floor(height/pitch))==p.y;
  if(surface.a==0.&&!road){direct=vec4(0.);diffuse=vec4(0.);return;}
  bool lamp=surface.a>.95;
  float alpha=surface.a==0.?1.:lamp?.12:surface.a<.42?.42:.91;
  vec3 color=surface.a==0.?soil.rgb:surface.rgb;
  vec3 albedo=color*color;
  float shade=1.;
  for(int i=1;i<=5;i++){
    ivec3 q=p+ivec3(round(sun*float(i)*1.4));
    float k=readCell(grid,q).a;
    shade*=k>.42?.19:k>0.?.74:1.;
  }
  float open=1.-.76*step(.42,readCell(grid,p+ivec3(0,1,0)).a);
  float facing=road?sun.y:.19+.45*length(sun.xz);
  vec3 reflected=albedo*(sky*(.22+.59*open)+key*shade*facing);
  float room=surface.a>.72?windows*(surface.a>.85?1.-blackout:1.):0.;
  vec3 emission=lamp?vec3(1.,.52,.18)*lamps:vec3(.48,.23,.08)*room;
  direct=vec4(sqrt(clamp((reflected+emission)*.5,0.,1.)),alpha);
  diffuse=vec4(color,alpha);
}`;

// Integrate the first visible surfaces along the six axes of each probe.
// A second traversal uses the irradiance incident on those surfaces and
// their diffuse reflectance. Separate textures prevent feedback.
const transfer=`#version 300 es
precision highp float;
uniform highp sampler2D incoming,material;
uniform bool second;
out vec4 result;
${atlas}
const ivec3 steps[6]=ivec3[6](ivec3(1,0,0),ivec3(-1,0,0),ivec3(0,0,1),
  ivec3(0,0,-1),ivec3(0,1,0),ivec3(0,-1,0));
void main(){
  ivec3 p=probe();
  vec3 energy=vec3(0.);
  float shelter=0.;
  for(int i=0;i<6;i++){
    float visibility=1.;
    for(int j=1;j<=4;j++){
      ivec3 q=p+steps[i]*j;
      vec4 source=readCell(incoming,q);
      vec4 surface=second?readCell(material,q):source;
      float cover=surface.a*visibility;
      vec3 outgoing=source.rgb*source.rgb*2.;
      if(second)outgoing*=surface.rgb*surface.rgb;
      energy+=outgoing*(cover/(.76+.24*float(j*j)));
      visibility*=1.-surface.a;
    }
    if(i<5)shelter+=(1.-visibility)*(i==4?.48:.13);
  }
  energy*=1./6.;
  if(second){
    vec4 previous=readCell(incoming,p);
    energy+=previous.rgb*previous.rgb*2.;
    shelter=previous.a;
  }
  result=vec4(sqrt(max(vec3(0.),energy*.5)),shelter);
}`;

export const volumeSampling=`
uniform highp sampler2D uVolume;
uniform vec4 uGrid;
out vec4 vIndirect;
vec4 volumeLight(vec3 p){
  vec3 q=(p-uGrid.xyz)/${cell}.0;
  vec3 d=min(q,vec3(${N}.,${H}.,${N}.)-q);
  float fade=smoothstep(.6,3.,min(min(d.x,d.z),d.y))*uGrid.w;
  if(fade<=0.)return vec4(0.);
  float y=floor(q.y-.5);
  vec2 a=vec2(mod(y,${C}.),floor(y/${C}.));
  vec2 b=vec2(mod(y+1.,${C}.),floor((y+1.)/${C}.));
  vec4 lo=textureLod(uVolume,(a+q.xz/${N}.)/${C}.,0.);
  vec4 hi=textureLod(uVolume,(b+q.xz/${N}.)/${C}.,0.);
  vec4 e=mix(lo,hi,fract(q.y-.5));
  return vec4(2.*e.rgb*e.rgb,e.a)*fade;
}`;

/** @typedef {ReturnType<typeof import('./radiance-grid.js').createRadianceGrid>} Source */
/** @typedef {{sun:number[],sunColor:number[],fillHigh:number[],headlight:number,wetness:number}} Weather */
/** @typedef {{p:WebGLProgram,u:Record<string,WebGLUniformLocation|null>}} Pass */
/** @param {WebGL2RenderingContext} gl @param {(v:string,f:string,names:string[])=>Pass} program */
export function createRadianceVolume(gl,program){
  const origin=new Float32Array(4);
  /** @type {WebGLTexture[]} */
  const tex=[];
  /** @type {WebGLFramebuffer[]} */
  const targets=[];
  /** @type {Pass|undefined} */
  let seed;
  /** @type {Pass|undefined} */
  let spread;
  /** @type {Source|null} */
  let owner=null;
  /** @type {Weather|null} */
  let sky=null;
  /** @type {Uint8Array|null} */
  let data=null;
  let disabled=false,solves=0,revision=0,lastField=-1,dark=false;

  function release(){
    for(const f of targets)gl.deleteFramebuffer(f);
    for(const t of tex)gl.deleteTexture(t);
    targets.length=tex.length=0;
    origin[3]=0;
    owner=data=sky=null;
    revision++;
  }
  function allocate(){
    seed??=program(vertex,inject,['grid','ground','sun','key','sky','floorOffset','windows','lamps','blackout']);
    spread??=program(vertex,transfer,['incoming','material','second']);
    data=new Uint8Array(edge*edge*4);
    for(let i=0;i<5;i++){
      const t=gl.createTexture();
      if(!t)return false;
      tex.push(t);
      gl.bindTexture(gl.TEXTURE_2D,t);
      gl.texStorage2D(gl.TEXTURE_2D,1,gl.RGBA8,edge,edge);
      for(const axis of [gl.TEXTURE_WRAP_S,gl.TEXTURE_WRAP_T])gl.texParameteri(gl.TEXTURE_2D,axis,gl.CLAMP_TO_EDGE);
      for(const filter of [gl.TEXTURE_MIN_FILTER,gl.TEXTURE_MAG_FILTER])gl.texParameteri(gl.TEXTURE_2D,filter,gl.LINEAR);
    }
    for(const i of [1,3,4]){
      const f=gl.createFramebuffer();
      if(!f)return false;
      targets.push(f);
      gl.bindFramebuffer(gl.FRAMEBUFFER,f);
      gl.framebufferTexture2D(gl.FRAMEBUFFER,gl.COLOR_ATTACHMENT0,gl.TEXTURE_2D,tex[i],0);
      if(i===1){
        gl.framebufferTexture2D(gl.FRAMEBUFFER,gl.COLOR_ATTACHMENT1,gl.TEXTURE_2D,tex[2],0);
        gl.drawBuffers([gl.COLOR_ATTACHMENT0,gl.COLOR_ATTACHMENT1]);
      }
      if(gl.checkFramebufferStatus(gl.FRAMEBUFFER)!==gl.FRAMEBUFFER_COMPLETE)return false;
    }
    return true;
  }
  /** @param {number} slot @param {WebGLTexture} texture */
  function bind(slot,texture){
    gl.activeTexture(gl.TEXTURE0+slot);
    gl.bindTexture(gl.TEXTURE_2D,texture);
  }
  /** @param {Source|null} source @param {number[]} eye @param {Weather} weather @param {boolean} blackout
   * @param {{floor?:WebGLTexture,domain:Float32Array,revision:number}} field */
  function update(source,eye,weather,blackout,field){
    if(disabled||!source?.valid||!field.floor){
      if(tex.length)release();
      return;
    }
    const x=field.domain[0]-N*cell/2,z=field.domain[2]-N*cell/2;
    const y=Math.round(eye[1]/heightSnap)*heightSnap-H*cell/2;
    const moved=owner!==source||origin[0]!==x||origin[1]!==y||origin[2]!==z;
    if(!moved&&sky===weather&&dark===blackout&&lastField===field.revision)return;
    if(!tex.length&&!allocate()){
      gl.bindFramebuffer(gl.FRAMEBUFFER,null);
      release();disabled=true;return;
    }
    if(!seed||!spread||!data)return;
    origin.set([x,y,z,1]);
    gl.bindVertexArray(null);
    gl.disable(gl.DEPTH_TEST);
    gl.viewport(0,0,edge,edge);
    gl.bindFramebuffer(gl.FRAMEBUFFER,targets[0]);
    bind(0,tex[0]);
    if(moved){
      source.extract(origin,data);
      gl.texSubImage2D(gl.TEXTURE_2D,0,0,0,edge,edge,gl.RGBA,gl.UNSIGNED_BYTE,data);
    }
    bind(1,field.floor);
    gl.useProgram(seed.p);
    const u=seed.u;
    gl.uniform1i(u.grid,0);gl.uniform1i(u.ground,1);
    gl.uniform3fv(u.sun,weather.sun);gl.uniform3fv(u.key,weather.sunColor);gl.uniform3fv(u.sky,weather.fillHigh);
    gl.uniform1f(u.floorOffset,field.domain[1]-y);
    gl.uniform1f(u.blackout,blackout?1:0);
    gl.uniform1f(u.windows,Math.max(weather.headlight,.34*weather.wetness));
    gl.uniform1f(u.lamps,Math.max(weather.headlight,lightingField.rainLight*weather.wetness));
    gl.drawArrays(gl.TRIANGLES,0,3);
    gl.useProgram(spread.p);
    gl.uniform1i(spread.u.incoming,0);
    gl.uniform1i(spread.u.material,1);
    bind(1,tex[2]);
    for(let i=1;i<=2;i++){
      gl.bindFramebuffer(gl.FRAMEBUFFER,targets[i]);
      bind(0,tex[i===1?1:3]);
      gl.uniform1i(spread.u.second,i-1);
      gl.drawArrays(gl.TRIANGLES,0,3);
    }
    gl.enable(gl.DEPTH_TEST);
    gl.bindFramebuffer(gl.FRAMEBUFFER,null);
    owner=source;
    dark=blackout;
    sky=weather;
    lastField=field.revision;
    solves++;
    revision++;
  }
  return {origin,release,update,get revision(){return revision;},get solves(){return solves;},
    get texture(){return tex[4];},get bytes(){return tex.length*edge*edge*4;}};
}
