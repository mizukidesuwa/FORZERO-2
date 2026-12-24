// @ts-check
import { add, clamp, cross, dot, length, lerpPoint, normalize, rgb, scale, subtract, transform } from '../core/math.js';
import { firstPersonGrip } from '../data/ride-presentation.js';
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
 * Fit a single skin's distal arm to the local handlebar grip. The wrist is
 * the pivot for the throttle. The forearm follows the elbow down out of view.
 * @param {import('../core/shape.js').Shape} hand
 * @param {import('../core/shape.js').Shape} arm
 * @param {ScaledSkinPart[]} parts Already assigned to this side by analyzeSkinLimbs.
 * @param {number} side
 * @param {SkinTube} [drawTube]
 */
export function emitGripSkin(hand, arm, parts, side, drawTube) {
  const { palm, elbow, wristRange } = firstPersonGrip;
  // A hand anchor may also contain shoulder pads, an upper arm and straps.
  // Pick the distal joint by geometry when the author used custom part IDs.
  const distal = parts.filter(p => !/shoulder|upper|elbow|armband/i.test(p.id));
  const isPalm = (/** @type {ScaledSkinPart} */ p) => /hand|glove|gripper|paw|palm/i.test(p.id);
  const links = distal.filter(p => p.from && p.to);
  const reach = (/** @type {ScaledSkinPart} */ p) => Math.max(p.from?.[0] ?? -Infinity, p.to?.[0] ?? -Infinity);
  const forearm = links.find(p => /forearm|lower/i.test(p.id)) ??
    links.filter(p => !/cuff|watch|finger|thumb/i.test(p.id)).sort((a,b) => reach(b)-reach(a))[0];
  const [a,b] = [forearm?.from,forearm?.to];
  const start = a && b && a[0]>b[0] ? b : a;
  const end = a && b && a[0]>b[0] ? a : b;
  const solids = distal.filter(p => p.center).sort((a,b) => (b.center?.[0] ?? 0)-(a.center?.[0] ?? 0));
  const palmPart = solids.find(isPalm) ?? solids.find(p => p.center && (!end || length(subtract(p.center,end))<wristRange));
  const joint = palmPart?.center ?? end;
  if (!joint) return;

  const axis = start && end ? subtract(start,end) : [0,0,0];
  const extent = Math.max(1e-8,dot(axis,axis));
  const toward = subtract([elbow[0],elbow[1],side*elbow[2]],palm);
  /** @param {number[]} p @returns {[number,number,number]} */
  const onHand = p => [p[0]-joint[0]+palm[0],p[1]-joint[1]+palm[1],p[2]-joint[2]+palm[2]];
  /** @param {number[]} p @returns {[number,number,number]} */
  const onArm = p => {
    if (!end) return onHand(p);
    const offset = subtract(p,end);
    const along = clamp(dot(offset,axis)/extent,0,1);
    const fitted = add(palm,add(offset,scale(subtract(toward,axis),along)));
    return [fitted[0],fitted[1],fitted[2]];
  };
  for (const part of distal) {
    const near = [part.center,part.from,part.to].some(p => p && length(subtract(p,joint))<=wristRange);
    if (!near && part!==forearm) continue;
    const sleeve = part===forearm || /forearm|wrist|cuff|watch|sleeve/i.test(part.id);
    const point = sleeve ? onArm : onHand;
    emitPartGeometry(sleeve ? arm : hand,part,part.center && point(part.center),
      part.from && point(part.from),part.to && point(part.to),part.yaw,part.roll,drawTube);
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

/**
 * Emit dynamically deformed arms (handlebar steering) and legs (crank pedaling)
 * for an imported declarative `SkinSpec`, leaving limbless models safely untouched.
 * @param {any} mesh
 * @param {Readonly<SkinSpec> | null | undefined} spec
 * @param {{
 *   bodyPose: Float32Array | number[] | null,
 *   steerTransform: Float32Array | number[] | null,
 *   grip: readonly number[] | null,
 *   spin: number,
 *   mode?: 'bike' | 'powered',
 *   crankRadius?: number,
 *   skinTransform?: Float32Array | number[] | null,
 *   drawTube?: SkinTube | null,
 *   fitArm?: ((parts: ScaledSkinPart[], side: number, grip: number[], bodyPose: Float32Array | number[] | null) => ((point: readonly number[]) => number[]) | null) | null,
 *   fitLeg?: ((parts: ScaledSkinPart[], side: number, angle: number, bodyPose: Float32Array | number[] | null) => BicycleLegFit | null) | null,
 * }} options
 */
export function emitAnimatedSkinLimbs(mesh, spec, {
  bodyPose,
  steerTransform,
  grip,
  spin,
  mode = 'bike',
  crankRadius = .158,
  skinTransform = null,
  drawTube = null,
  fitArm = null,
  fitLeg = null,
}) {
  if (!spec?.model?.parts?.length) return;
  const info = analyzeSkinLimbs(spec);

  if(info.moving?.length)for(const part of info.moving) {
    /** @param {number[]} p @returns {[number,number,number]} */
    const point=p=>{
      const out=p.slice();
      for(const joint of part.chain??[]){
        const i=(1+'xyz'.indexOf(joint.axis))%3,j=(i+1)%3;
        const theta=Math.sin(spin+joint.phase)*joint.amount;
        const a=out[i]-joint.pivot[i],b=out[j]-joint.pivot[j];
        out[i]=joint.pivot[i]+a*Math.cos(theta)-b*Math.sin(theta);
        out[j]=joint.pivot[j]+a*Math.sin(theta)+b*Math.cos(theta);
      }
      return /** @type {[number,number,number]} */ (bodyPose?transform(bodyPose,out).slice(0,3):out);
    };
    if(part.geometry)emitPartGeometry(mesh,{...part,geometry:{...part.geometry,vertices:part.geometry.vertices.map(point)}});
    else emitPartGeometry(mesh,part,part.center&&point(part.center),part.from&&point(part.from),part.to&&point(part.to));
  }
  const skinScale = skinTransform ? Math.max(1e-4, skinTransform[0]) : 1;
  for (let side=-1;side<=1;side+=2) {
    const sideKey=side<0?'left':'right';
    const arms = info.armParts[sideKey];
    if (arms.length && steerTransform && grip) {
      const gripPoint = [grip[0], grip[1] + (mode === 'bike' ? .016 : 0), side * grip[2]];
      const steered = transform(steerTransform, gripPoint);
      const rawDelta = subtract(steered, gripPoint);
      const deltaGrip = skinTransform
        ? [rawDelta[0] / skinScale, rawDelta[1] / skinScale, rawDelta[2] / skinScale]
        : rawDelta;
      const gripYaw = Math.atan2(-deltaGrip[2], Math.max(.08, gripPoint[0] - RIDER_HIP[0]));
      const { minX, spanX } = info.armSpan[sideKey];

      /** @type {(p: readonly number[]) => number[]} */
      const deformArmPoint = fitArm?.(arms, side, skinTransform
        ? steered.slice(0,3).map((v,i) => (v - skinTransform[12+i]) / skinScale)
        : steered.slice(0,3), bodyPose) ?? (p => {
        const w = clamp((p[0] - minX) / spanX, 0, 1);
        const anchor = bodyPose ? transform(bodyPose, p).slice(0, 3) : p;
        const target = add(p, deltaGrip);
        return lerpPoint(anchor, target, w);
      });

      for (const part of arms) {
        if (part.primitive === 'tube' && part.from && part.to) {
          emitPartGeometry(mesh, part, undefined,
            /** @type {[number, number, number]} */ (deformArmPoint(part.from)),
            /** @type {[number, number, number]} */ (deformArmPoint(part.to)), part.yaw, part.roll, drawTube);
        } else if (part.center) {
          const w = clamp((part.center[0] - minX) / spanX, 0, 1);
          const center = /** @type {[number, number, number]} */ (deformArmPoint(part.center));
          const yaw = part.yaw + (w > .65 ? gripYaw : 0);
          emitPartGeometry(mesh, part, center, undefined, undefined, yaw, part.roll);
        }
      }
    }

    if (mode !== 'bike') continue;
    const legs = info.legParts[sideKey];
    if (!legs.length) continue;

    const a = spin + (side < 0 ? Math.PI : 0);
    const fit = fitLeg?.(legs, side, a, bodyPose);
    const { hipY, spanY } = info.legSpan[sideKey];
    const orbit = fit ? 0 : clamp(spanY * .24, .045, crankRadius * .88);
    const dxFoot = fit ? 0 : orbit * Math.cos(a);
    const dyFoot = fit ? 0 : orbit * Math.sin(a);
    const kneeBend = fit ? 0 : Math.max(0, Math.sin(a)) * orbit * .55;

    /** @param {readonly number[]} p */
    const deformLegPoint = p => {
      if (fit) return /** @type {[number, number, number]} */ (fit.point(p));
      const w = clamp((hipY - p[1]) / spanY, 0, 1);
      const hipPos = bodyPose ? transform(bodyPose, p).slice(0, 3) : p;
      const footPos = [p[0] + dxFoot, p[1] + dyFoot, p[2]];
      const base = lerpPoint(hipPos, footPos, w);
      const kneeWeight = 4 * w * (1 - w);
      return /** @type {[number, number, number]} */ ([
        base[0] + kneeBend * kneeWeight,
        base[1] + kneeBend * .25 * kneeWeight,
        base[2],
      ]);
    };

    for (const part of legs) {
      if (part.primitive === 'tube' && part.from && part.to) {
        emitPartGeometry(mesh, part, undefined,
          /** @type {[number, number, number]} */ (deformLegPoint(part.from)),
          /** @type {[number, number, number]} */ (deformLegPoint(part.to)), part.yaw, part.roll, drawTube);
      } else if (part.center) {
        const w = clamp((hipY - part.center[1]) / spanY, 0, 1);
        const center = /** @type {[number, number, number]} */ (deformLegPoint(part.center));
        const footRoll = fit?.shoe === part ? fit.roll : part.roll + (w > .72 ? (.12 * Math.sin(a) - .07) : 0);
        emitPartGeometry(mesh, part, center, undefined, undefined, part.yaw, footRoll);
      }
    }
  }
}
