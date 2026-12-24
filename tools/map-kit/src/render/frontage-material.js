// @ts-check
import { frontageMaterial as material } from '../data/map-assets.js';

// Bay and storey coordinates travel in the existing opaque vertex buffer.
// Evaluate derivatives before branching and fade subpixel glazing into the wall.
export const frontageShader = `
float insetRect(vec2 p, vec2 halfSize, vec2 aa) {
  vec2 inside = 1.0 - smoothstep(halfSize-aa, halfSize+aa, abs(p));
  return inside.x * inside.y;
}
vec3 frontageColor(vec3 wall) {
  float family = floor((vUv.x+.0001) / ${material.familyStride}.0);
  vec2 uv = vec2(vUv.x - family * ${material.familyStride}.0, -vUv.y - ${material.origin}.0);
  vec2 footprint = fwidth(uv);
  vec2 aa = clamp(footprint*.55,vec2(.0006),vec2(.22));
  float pitch = max(footprint.x,footprint.y);
#ifdef LOCAL_SKY
  // Resolve small, distant window bays to the average facade colour
  // before they can compete with road markings or shimmer while riding.
  if(uDaylight) pitch=max(pitch,.27*smoothstep(108.,370.,length(uEye-vWorld)));
#endif
  vec2 p = fract(uv)-.5;
  bool curtain = family == ${material.curtainWall}.0;
  bool metal = curtain || family == ${material.steel}.0 || family == ${material.louvre}.0;
  bool shop = family == ${material.shop}.0;
  bool base = family == ${material.rusticated}.0;
  bool residence = family == ${material.residence}.0;
  bool classroom = residence || family == ${material.classroom}.0;
  bool arcade = family == ${material.arcade}.0;
  bool arch = arcade || family == ${material.roundHead}.0;
  bool stone = base || arcade || family == ${material.stone}.0;
  bool brickwork = family == ${material.brickwork}.0;
  vec3 distant = wall * (metal ? vec3(.74,.83,.87) : vec3(.89,.90,.90));
  if (pitch >= .72) return brickwork ? wall : distant;
  float close = 1.0-smoothstep(.16,.70,pitch*(stone?6.0:24.0));
  if (!metal && !shop && !classroom && close>0.0) {
    vec2 brickUV = uv * (stone ? vec2(3.0,6.0) : vec2(10.0,24.0));
    brickUV.x += .5 * mod(floor(brickUV.y),2.0);
    vec2 mortar = abs(fract(brickUV)-.5);
    float joint = smoothstep(.43,.49,max(mortar.x,mortar.y));
    wall *= 1.0 + close*(.096*joint + .09*(hash(floor(brickUV))-.5));
  }
  if (brickwork) return wall;

  vec2 size = curtain ? vec2(.478,.406) : metal ? vec2(.435,.345) : shop ? vec2(.433,.361) :
    classroom ? vec2(.354,.312) : arch ? vec2(.30,.353) : base ? vec2(.248,.32) :
    stone ? vec2(.275,.328) : vec2(.265,.34);
  if (family == ${material.gallery}.0) size=vec2(.31,.29);
  vec3 trim = curtain ? wall*.81 : metal ? vec3(.51,.55,.54) : shop ? wall*.72 :
    mix(wall,vec3(.90,.85,.74),.69);
  if (family == ${material.gallery}.0) trim=wall*.76;
  vec3 viewDir = normalize(uEye-vWorld);
  float facing = abs(dot(viewDir,vNormal));
  vec2 tangent = vec2(dot(viewDir.xz,vec2(vNormal.z,-vNormal.x)),viewDir.y);
  vec2 recess = tangent * ((curtain?.010:.038)/max(.32,facing));
  vec2 gap = abs(p)-size;
  if (arch) {
    // The arch radius in metres depends on the storey's aspect ratio.
    float scale = arcade ? .78 : .50;
    vec2 crown = vec2(p.x*scale,max(0.,p.y-size.y+size.x*scale));
    gap.y = max(-p.y-size.y,length(crown)-size.x*scale);
  }
  float outside = max(gap.x,gap.y);
  float edge = max(aa.x,aa.y);
  if (!curtain) {
    float sill = insetRect(p+vec2(0.,size.y+.045),vec2(size.x+.052,.027),aa);
    wall = mix(wall,trim*.78,sill);
    float moulding = arch ? .045 : .029;
    wall = mix(wall,trim,1.-smoothstep(moulding-edge,moulding+edge,outside));
  }
  float pane = 1.-smoothstep(-edge,edge,outside);
  // Project the back plane of the opening through the front aperture. Looking
  // along the street exposes the side jamb, while the glass stays set back.
  vec2 q = p-recess;
  float interior = insetRect(q,size-vec2(.009),aa);
  // Use the unmodified, byte-aligned vertex colour. Brick joints and the
  // camera angle must never change the room lighting or blind position.
  float seed = hash(floor(uv)+vec2(vWallSeed,floor(vColor.r*255.+.5)));
  float sky = smoothstep(-.16,.32,-viewDir.y);
  vec3 glass = mix(vec3(.135,.209,.22),vec3(.39,.51,.55),seed*.53+sky*.32+.12);
  if (curtain) glass=mix(glass,wall,.40);
  float blind = smoothstep(.56,.78,seed) * smoothstep(.18-aa.y,.20+aa.y,q.y+(seed-.74)*.8);
  glass = mix(glass,vec3(.61,.57,.49),blind*.72);
  glass += vec3(.10,.13,.16)*(1.-facing)*(1.-facing);
  // Warm interiors come in small groups, without point lights or time noise.
  float occupied = smoothstep(.58,.82,seed)*uAtmosphere.y;
  if (residence) {
    occupied = smoothstep(.27,.61,seed)*uAtmosphere.y*(1.-uDormBlackout);
    glass *= 1.-.74*uDormBlackout;
  }
#ifdef LOCAL_SKY
  float office = smoothstep(.69,.86,seed)*smoothstep(.32,.63,hash(floor(uv*vec2(.25,1.))+vWallSeed));
  occupied = max(occupied,office*(.58+.42*hash(floor(uv)+2.))*uAtmosphere.z*(residence?1.-uDormBlackout:1.));
  if (curtain) glass += vec3(.03,.095,.14)*smoothstep(-.08,.24,-viewDir.y);
#endif
  glass = mix(glass,vec3(1.89,1.26,.62)*(1.+q.y*.34),occupied);
  glass *= 1.-.24*smoothstep(size.y-.10-aa.y,size.y+aa.y,p.y);
  vec2 bars = abs(q-vec2(0.,shop?.19:arch?size.y-(arcade?.78:.50)*size.x:.034));
  if (family == ${material.sash}.0 || arch) {
    bars.x = abs(bars.x-size.x/3.);
    if (!arch) bars.y = min(abs(q.y),abs(abs(q.y)-size.y*.50));
  }
  vec2 rails = 1.-smoothstep(vec2(.007,.010)-aa,vec2(.007,.010)+aa,bars);
  glass = mix(glass,trim*.90,max(rails.x,rails.y)*(1.-smoothstep(.02,.105,pitch)));
  vec3 jamb = trim * (.53+.25*step(0.,p.x*recess.x));
  wall = mix(wall,mix(jamb,glass,interior),pane);
  if (family == ${material.louvre}.0) {
    float fin = 1.0-smoothstep(.026-aa.x*3.,.026+aa.x*3.,abs(fract(uv.x*3.0)-.5));
    wall = mix(wall,vec3(.62,.36,.24),fin*(1.-smoothstep(.04,.17,pitch)));
  }
  return mix(wall,distant,smoothstep(.15,.72,pitch));
}`;
