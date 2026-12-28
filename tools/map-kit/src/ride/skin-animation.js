// @ts-check
import { add, clamp, cross, dot, length, lerpPoint, normalize, rgb, scale, subtract, transform } from '../core/math.js';
import { skinBoxBevelFraction } from '../data/rider-skins.js';
import { RIDER_SKIN_HIP as RIDER_HIP } from '../data/vehicles.js';

/**
 * @typedef {'leftHand' | 'rightHand' | 'leftFoot' | 'rightFoot'} SkinLimbRole
 * @typedef {'none' | 'all' | 'arms'} SkinLimbExclusion
 * @typedef {(mesh: any, a: number[], b: number[], r1: number, r2: number, color: string, part: ScaledSkinPart) => void} SkinTube
 * @typedef {import('./rider-skin.js').SkinSpec} SkinSpec
 * @typedef {import('./rider-skin.js').SkinModelPrimitive} SkinModelPrimitive
 * @typedef {{ point: (p: readonly number[]) => number[], shoe: ScaledSkinPart, roll: number }} BicycleLegFit
 * @typedef {{
 *   id: string,
 *   primitive: 'ellipsoid' | 'tube' | 'box' | 'bevel-box',
 *   material: string, sides?: number, bind?:string, finish?:string, intensity?:number, geometry?:any, chain?:any[], palette?:Readonly<Record<string,string>>,
 *   color: string,
 *   anchor: string | null,
 *   role: SkinLimbRole | null,
 *   yaw: number,
 *   roll: number,
 *   center?: [number, number, number],
 *   size?: [number, number, number],
 *   from?: [number, number, number],
 *   to?: [number, number, number],
 *   radius?: number,
 *   radius2?: number,
 * }} ScaledSkinPart
 * @typedef {{
 *   staticParts: ScaledSkinPart[], moving?: ScaledSkinPart[],
 *   armParts: { left: ScaledSkinPart[], right: ScaledSkinPart[] },
 *   legParts: { left: ScaledSkinPart[], right: ScaledSkinPart[] },
 *   armSpan: { left: { minX: number, maxX: number, spanX: number }, right: { minX: number, maxX: number, spanX: number } },
 *   legSpan: { left: { hipY: number, footY: number, spanY: number }, right: { hipY: number, footY: number, spanY: number } },
 *   hasArms: boolean,
 *   hasLegs: boolean,
 * }} SkinLimbAnalysis
 */

const DEFAULT_SHIRT = '#e87542';
const LEG_ID_PATTERN = /(?:leg|foot|feet|thigh|calf|shin|knee|ankle|shoe|boot|sock|hind[_-]?paw)/i;
const ARM_ID_PATTERN = /(?:arm|hand|wrist|sleeve|forearm|shoulder|elbow|front[_-]?paw)/i;
const LEFT_ID_PATTERN = /(?:^|[_-])(?:left|l)(?:$|[_-])|^left/i;
const RIGHT_ID_PATTERN = /(?:^|[_-])(?:right|r)(?:$|[_-])|^right/i;

/**
 * Resolve which animated limb chain (if any) a declarative SkinModelPart belongs to.
 * Explicit `leftHand` / `rightHand` / `leftFoot` / `rightFoot` anchors win first;
 * unanchored parts fall back to unambiguous limb + side IDs so non-limb appendages stay static.
 * @param {Pick<SkinModelPrimitive, 'id' | 'anchor'>} part
 * @returns {SkinLimbRole | null}
 */
export function skinPartLimbRole(part) {
  if (!part?.id || part.id === 'body' || part.id === 'head' || part.id === 'neck') return null;
  if (part.anchor === 'leftHand' || part.anchor === 'rightHand' || part.anchor === 'leftFoot' || part.anchor === 'rightFoot') {
    return part.anchor;
  }
  if (part.anchor && part.anchor !== 'body') return null;
  const isLeft = LEFT_ID_PATTERN.test(part.id);
  const isRight = RIGHT_ID_PATTERN.test(part.id);
  if (isLeft === isRight) return null;
  if (ARM_ID_PATTERN.test(part.id)) return isLeft ? 'leftHand' : 'rightHand';
  if (LEG_ID_PATTERN.test(part.id)) return isLeft ? 'leftFoot' : 'rightFoot';
  return null;
}

/**
 * Resolve hex color and hip-scaled coordinates for a single declarative SkinModelPart.
 * @param {SkinModelPrimitive} part
 * @param {Readonly<Record<string, number>>} proportions
 * @param {Readonly<Record<string, string>>} palette
 * @returns {ScaledSkinPart}
 */
export function scaleSkinPart(part, proportions, palette) {
  const height = proportions.heightScale ?? 1;
  const width = proportions.bodyWidthScale ?? 1;
  const depth = proportions.bodyDepthScale ?? 1;
  const headScale = /head|eye/i.test(part.id)
    ? { height: proportions.headHeightScale ?? 1, width: proportions.headWidthScale ?? 1 }
    : { height: 1, width: 1 };
  const limbRadius = proportions.limbRadiusScale ?? 1;
  /**
   * @param {readonly number[]} value
   * @returns {[number, number, number]}
   */
  const point = value => [
    RIDER_HIP[0] + (value[0] - RIDER_HIP[0]) * depth,
    RIDER_HIP[1] + (value[1] - RIDER_HIP[1]) * height,
    value[2] * width,
  ];
  const color = palette[part.material] ?? (part.material.startsWith('#') ? part.material : palette.body ?? DEFAULT_SHIRT);
  const role = part.v2 && !['leftHand','rightHand','leftFoot','rightFoot'].includes(part.anchor??'') ? null : skinPartLimbRole(part);
  /** @type {ScaledSkinPart} */
  const scaled = {
    id: part.id,
    primitive: part.primitive,
    material: part.material,
    color,
    anchor: part.anchor ?? null,
    role,
    ...(part.v2 ? {sides:part.sides,geometry:part.geometry,chain:part.chain,finish:part.finish,intensity:part.intensity,bind:part.bind,palette}:{}),
    yaw: part.yaw ?? 0,
    roll: part.roll ?? 0,
  };
  if (part.geometry) {
    const points=/** @type {number[][]} */ (part.geometry.vertices);
    const rows=[0,1,2].map(i=>points.map(p=>p[i]));
    scaled.center=/** @type {[number,number,number]} */ (rows.map(r=>(Math.max(...r)+Math.min(...r))*.5));
    scaled.size=/** @type {[number,number,number]} */ (rows.map(r=>Math.max(...r)-Math.min(...r)));
  } else if (part.primitive === 'tube') {
    const baseRadius = part.radius ?? 0;
    scaled.from = point(part.from ?? [0, 0, 0]);
    scaled.to = point(part.to ?? [0, 0, 0]);
    scaled.radius = baseRadius * limbRadius;
    scaled.radius2 = (part.radius2 ?? baseRadius) * limbRadius;
  } else {
    const rawSize = part.size ?? [0, 0, 0];
    scaled.center = point(part.center ?? [0, 0, 0]);
    scaled.size = [rawSize[0] * depth, rawSize[1] * height * headScale.height, rawSize[2] * width * headScale.width];
  }
  return scaled;
}

/**
 * Compute `[min, max]` along a coordinate axis across scaled limb parts.
 * @param {readonly ScaledSkinPart[]} parts
 * @param {0 | 1 | 2} axis
 * @returns {[number, number]}
 */
function axisBounds(parts, axis) {
  let lo = Infinity;
  let hi = -Infinity;
  for (const part of parts) {
    if (part.primitive === 'tube' && part.from && part.to) {
      lo = Math.min(lo, part.from[axis], part.to[axis]);
      hi = Math.max(hi, part.from[axis], part.to[axis]);
    } else if (part.center && part.size) {
      const half = part.primitive === 'ellipsoid' ? part.size[axis] : part.size[axis] * .5;
      lo = Math.min(lo, part.center[axis] - half);
      hi = Math.max(hi, part.center[axis] + half);
    }
  }
  return [lo, hi];
}

/** @type {WeakMap<object, SkinLimbAnalysis>} */
const analysisCache = new WeakMap();

/**
 * Partition declarative `SkinSpec.model.parts` into static body parts and animated limb groups.
 * @param {Readonly<SkinSpec> | null | undefined} spec
 * @returns {SkinLimbAnalysis}
 */
export function analyzeSkinLimbs(spec) {
  if (spec && typeof spec === 'object') {
    const cached = analysisCache.get(spec);
    if (cached) return cached;
  }
  const palette = spec?.palette ?? {};
  const proportions = spec?.proportions ?? {};
  /** @type {ScaledSkinPart[]} */
  const staticParts = [];
  /** @type {{ left: ScaledSkinPart[], right: ScaledSkinPart[] }} */
  const armParts = { left: [], right: [] };
  /** @type {{ left: ScaledSkinPart[], right: ScaledSkinPart[] }} */
  const legParts = { left: [], right: [] };

  for (const rawPart of spec?.model?.parts ?? []) {
    const scaled = scaleSkinPart(rawPart, proportions, palette);
    if (scaled.role === 'leftHand') armParts.left.push(scaled);
    else if (scaled.role === 'rightHand') armParts.right.push(scaled);
    else if (scaled.role === 'leftFoot') legParts.left.push(scaled);
    else if (scaled.role === 'rightFoot') legParts.right.push(scaled);
    else staticParts.push(scaled);
  }

  const armSpanFor = (/** @type {ScaledSkinPart[]} */ list) => {
    if (!list.length) return { minX: 0, maxX: .12, spanX: .12 };
    const [minX, maxX] = axisBounds(list, 0);
    return { minX, maxX, spanX: Math.max(.12, maxX - minX) };
  };
  const legSpanFor = (/** @type {ScaledSkinPart[]} */ list) => {
    if (!list.length) return { hipY: .99, footY: .59, spanY: .40 };
    const [footY, hipY] = axisBounds(list, 1);
    return { hipY, footY, spanY: Math.max(.10, hipY - footY) };
  };

  /** @type {SkinLimbAnalysis} */
  const result = {
    staticParts, moving:staticParts.filter(p=>p.chain?.length),
    armParts,
    legParts,
    armSpan: { left: armSpanFor(armParts.left), right: armSpanFor(armParts.right) },
    legSpan: { left: legSpanFor(legParts.left), right: legSpanFor(legParts.right) },
    hasArms: armParts.left.length > 0 || armParts.right.length > 0,
    hasLegs: legParts.left.length > 0 || legParts.right.length > 0,
  };
  if (spec && typeof spec === 'object') analysisCache.set(spec, result);
  return result;
}

/**
 * @param {any} mesh
 * @param {ScaledSkinPart} part
 * @param {[number, number, number]} [center]
 * @param {[number, number, number]} [from]
 * @param {[number, number, number]} [to]
 * @param {number} [yaw]
 * @param {number} [roll]
 * @param {SkinTube | null} [drawTube]
 */
function emitPartGeometry(mesh, part, center, from, to, yaw = part.yaw, roll = part.roll, drawTube = null) {
  const start=mesh.vertices.length;
  if (part.geometry) {
    const source=part.geometry, palette=part.palette??{};
    const shift=center&&part.center?subtract(center,part.center):null;
    const points=shift?source.vertices.map(/** @param {number[]} p */ p=>add(p,shift)):source.vertices;
    for(let i=0;i<source.faces.length;i++){
      const face=source.faces[i],a=points[face[0]],b=points[face[1]],c=points[face[2]];
      const normal=normalize(cross(subtract(b,a),subtract(c,a)));
      mesh.triangle(a,b,c,palette[source.colors[i]],normal);
      if(source.tint.length&&mesh.vertices.length){
        for(let j=0;j<3;j++){
          const color=rgb(palette[source.tint[face[j]]]), offset=mesh.vertices.length-33+j*11+6;
          for(let k=0;k<3;k++)mesh.vertices[offset+k]=color[k];
        }
      }
    }
  } else if (part.primitive === 'ellipsoid') {
    mesh.ellipsoid(center ?? part.center, part.size, part.color, part.sides??16, part.sides?Math.ceil(part.sides*.6):10, roll, yaw);
  } else if (part.primitive === 'box') {
    mesh.box(center ?? part.center, part.size, part.color, yaw, roll);
  } else if (part.primitive === 'bevel-box') {
    mesh.beveledBox(center ?? part.center, part.size, part.color, skinBoxBevelFraction, yaw, roll);
  } else if (part.primitive === 'tube' && part.from && part.to) {
    const a = from ?? part.from, b = to ?? part.to;
    if (drawTube) drawTube(mesh, a, b, part.radius ?? 0, part.radius2 ?? 0, part.color, part);
    else mesh.tube(a, b, part.radius, part.radius2, part.color, part.sides??10);
  }
  if(part.finish&&part.finish!=='matte'){
    const tag=part.finish==='glow'?-17:part.finish==='glass'?-18:-19;
    for(let i=start;i<mesh.vertices.length;i+=11){mesh.vertices[i+9]=tag;mesh.vertices[i+10]=part.intensity??.375;}
  }
}

/**
 * Emit the static subset of a declared `SkinSpec` mesh onto a `Shape`.
 * Passing `excludeLimbs = 'none'` matches legacy full static geometry verbatim.
 * @param {any} mesh
 * @param {Readonly<SkinSpec> | null | undefined} spec
 * @param {SkinLimbExclusion} [excludeLimbs]
 * @param {((mesh: any, part: ScaledSkinPart, spec: Readonly<SkinSpec>) => boolean) | null} [partEmitter]
 * @param {SkinTube | null} [drawTube]
 * @param {Partial<Record<SkinLimbRole, { point:(p:number[])=>number[], shoe?:ScaledSkinPart }>>} [fits]
 */
export function emitStaticSkinParts(mesh, spec, excludeLimbs = 'none', partEmitter = null, drawTube = null, fits) {
  if (!spec?.model?.parts?.length) return;
  const analysis = analyzeSkinLimbs(spec);
  /** @param {ScaledSkinPart} part */
  const emit = part => {
    if(part.chain?.length&&(fits||excludeLimbs!=='none'))return;
    const fit = part.role && fits?.[part.role];
    if (fit) {
      /** @param {number[] | undefined} p */
      const point = p => p && /** @type {[number, number, number]} */ (fit.point(p));
      emitPartGeometry(mesh,part,point(part.center),point(part.from),point(part.to),part.yaw,fit.shoe?.id === part.id ? 0 : part.roll);
    } else if (!partEmitter?.(mesh, part, spec)) {
      emitPartGeometry(mesh, part, undefined, undefined, undefined, part.yaw, part.roll, drawTube);
    }
  };
  if (excludeLimbs === 'none') {
    const proportions = spec.proportions ?? {};
    const palette = spec.palette ?? {};
    for (const part of spec.model.parts) {
      emit(scaleSkinPart(part, proportions, palette));
    }
    return;
  }
  for (const part of analysis.staticParts) emit(part);
  if (excludeLimbs === 'arms') {
    for (const part of analysis.legParts.left) emit(part);
    for (const part of analysis.legParts.right) emit(part);
  }
}
