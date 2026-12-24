// @ts-check
import { add, lerpPoint, mix } from '../../core/math.js';

/**
 * @typedef {{ box: Function, tube: Function }} FenceShapeSink
 * @typedef {(x: number, z: number, w: number, depth: number, yaw: number, height: number) => void} FenceFootprintSink
 */

/**
 * Emit a steel post-and-rail perimeter fence (with optional center pedestrian gap).
 * Endpoint interpolation preserves the same coordinates for posts and collision segments.
 * @param {{ from: readonly [number, number], to: readonly [number, number], gap?: number }} spec
 * @param {{ scenery: FenceShapeSink, footprint?: FenceFootprintSink | null }} sinks
 */
export function emitRailFence({ from: [x, z], to: [xx, zz], gap = 0 }, { scenery, footprint = null }) {
  const length = Math.hypot(xx - x, zz - z), yaw = -Math.atan2(zz - z, xx - x);
  /**
   * @param {number} t
   * @param {number} y
   */
  const point = (t, y) => [mix(x, xx, t), y, mix(z, zz, t)];
  const rail = '#343d3d';
  /**
   * @param {number} from
   * @param {number} to
   */
  const segment = (from, to) => {
    const center = (from + to) / 2;
    const [cx, , cz] = point(center, 0);
    const span = (to - from) * length;
    footprint?.(cx, cz, span, .12, yaw, 1.13);
    for (const y of [.28, 1.01]) scenery.box([cx, y, cz], [span, .071, .077], rail, yaw);
    const count = Math.ceil(span / 1.35);
    for (let i = 0; i <= count; i++) {
      const t = mix(from, to, i / count);
      scenery.tube(point(t, 0), point(t, 1.18), .038, .038, rail, 4, false);
    }
  };
  if (gap > 0 && gap < length) {
    const split = gap / (2 * length);
    segment(0, .5 - split);
    segment(.5 + split, 1);
  } else segment(0, 1);
}

/**
 * Emit a stone balustrade with regularly spaced vertical posts and top coping rail.
 * @param {{ from: readonly [number, number], to: readonly [number, number], height: number, rail: string }} spec
 * @param {{ scenery: Pick<FenceShapeSink, 'box'> }} sinks
 */
export function emitStoneRail({ from, to, height, rail }, { scenery }) {
  const [x, z] = from, [xx, zz] = to;
  const length = Math.hypot(xx - x, zz - z), yaw = -Math.atan2(zz - z, xx - x);
  const count = Math.max(2, Math.ceil(length / 2.2));
  for (let i = 0; i <= count; i++) {
    const t = i / count;
    const [px, , pz] = lerpPoint([x, 0, z], [xx, 0, zz], t);
    scenery.box([px, height * .5, pz], [.22, height, .22], rail, yaw);
  }
  scenery.box([(x + xx) / 2, height * .82, (z + zz) / 2], [length, .16, .16], rail, yaw);
}

/**
 * Emit a wrought-iron campus gate railing with pointed pickets and collision footprint.
 * @param {{ from: readonly [number, number], to: readonly [number, number], height?: number, color?: string }} spec
 * @param {{ masonry: FenceShapeSink, footprint?: FenceFootprintSink | null }} sinks
 */
export function emitIronGateRail({ from, to, height = 1.68, color = '#202729' }, { masonry, footprint = null }) {
  const [x, z] = from, [xx, zz] = to, span = Math.hypot(xx - x, zz - z);
  const yaw = -Math.atan2(zz - z, xx - x), iron = color;
  const [cx, cz] = [mix(x, xx, .5), mix(z, zz, .5)];
  for (const y of [.23, height - .21]) masonry.box([cx, y, cz], [span, .056, .063], iron, yaw);
  const bars = Math.ceil(span / .177);
  for (let i = 0; i <= bars; i++) {
    const t = i / bars, bx = mix(x, xx, t), bz = mix(z, zz, t);
    masonry.box([bx, height / 2, bz], [.034, height - .07, .034], iron);
    masonry.tube([bx, height - .045, bz], [bx, height + .047, bz], .033, .002, iron, 5);
  }
  footprint?.(cx, cz, span, .085, yaw, height);
}

/**
 * Emit a low roadside stone curb topped with trimmed hedge border.
 * @param {{ x: number, z: number, length: number, yaw?: number }} spec
 * @param {{ scenery: Pick<FenceShapeSink, 'box'> }} sinks
 */
export function emitLowHedgeBorder({ x, z, length, yaw = 0 }, { scenery }) {
  scenery.box([x, .14, z], [length, .28, .34], '#b4ac95', yaw);
  scenery.box([x, .31, z], [length, .06, .40], '#c8c0a9', yaw);
  scenery.box([x, .53, z], [length, .38, .28], '#63804c', yaw);
}

/**
 * Emit a sloped stepped-court handrail along local `(u, y, v)` lot projection.
 * @param {{ point: (u: number, y: number, v: number) => number[], z: number }} spec
 * @param {{ scenery: Pick<FenceShapeSink, 'tube'> }} sinks
 */
export function emitSlopedCourtRail({ point, z }, { scenery }) {
  const base = point(-7.2, 1.19, z), top = point(6.72, 6.09, z);
  scenery.tube(base, top, .065, .065, '#817867', 6);
  for (let i = 0; i <= 10; i++) {
    const p = point(-7.2 + i * 1.392, 1.19 + i * .49, z);
    scenery.tube(add(p, [0, -.94, 0]), p, .038, .038, '#817867', 5);
  }
}

/** A continuous stone kerb with dark metal rails and square posts. The rider
 * bounds can supply collision for the perimeter without per-post fixtures.
 * @param {{from:number[],to:number[],endPost?:boolean,style:{pitch:number,height:number,curb:number,stone:string,cap:string,rail:string}}} spec
 * @param {{scenery:Pick<FenceShapeSink,'box'>}} sinks */
export function emitBoundaryRail({from,to,style,endPost=false},{scenery}) {
  const dx=to[0]-from[0],dz=to[1]-from[1],length=Math.hypot(dx,dz);
  if (!length) return;
  const count=Math.ceil(length/style.pitch),yaw=-Math.atan2(dz,dx);
  for(let start=0;start<count;start+=6) {
    const end=Math.min(count,start+6),mid=(start+end)/(2*count),span=(end-start)*length/count;
    const x=from[0]+mid*dx,z=from[1]+mid*dz;
    scenery.box([x,style.curb/2,z],[span,style.curb,.34],style.stone,yaw);
    scenery.box([x,style.curb+.035,z],[span,.07,.39],style.cap,yaw);
    for(const y of [.49,style.height-.10]) scenery.box([x,y,z],[span,.082,.10],style.rail,yaw);
  }
  // Each run owns its first corner; the following run owns the final corner.
  for(let i=0;i<(endPost?count+1:count);i++) {
    const t=i/count,x=from[0]+dx*t,z=from[1]+dz*t;
    scenery.box([x,style.height/2,z],[.13,style.height,.13],style.rail,yaw);
  }
}

/**
 * Planted separator with a continuous kerb. Sections run in increasing z.
 * @param {{sections:number[][],stone:string,coping:string,leaf:string,shade:string}} spec
 * @param {{scenery:Pick<import('../../core/shape.js').Shape,'quad'>,
 *   foliage:Pick<import('../../core/shape.js').Shape,'quad'|'ellipsoid'>,
 *   footprint:FenceFootprintSink}} sinks
 */
export function emitPlantedMedian({ sections, stone, coping, leaf, shade }, { scenery, foliage, footprint }) {
  const last=sections.length-1;
  // The exposed end faces belong to the first and last section only.
  for (const i of [0,last]) {
    const [z,l,r]=sections[i];
    scenery.quad([l,0,z],[r,0,z],[r,.27,z],[l,.27,z],stone,[0,0,i===0?-1:1]);
  }
  for (let i=1;i<=last;i++) {
    const [z,l,r]=sections[i-1], [end,a,b]=sections[i];
    const dx=(a+b-l-r)/2, dz=end-z, len=Math.hypot(dx,dz);
    const nose=i===1||i===last;
    const low=i===1?.27:.74, high=i===last?.27:.74;
    for(const side of [-1,1]) {
      const x=side<0?l:r, u=side<0?a:b;
      const nx=side*dz/len, nz=-side*dx/len;
      scenery.quad([x,0,z],[u,0,end],[u,.27,end],[x,.27,z],stone,[nx,0,nz]);
      scenery.quad([x,.27,z],[u,.27,end],[u-side*.12,.27,end],[x-side*.12,.27,z],coping);
      foliage.quad([x-side*.12,.27,z],[u-side*.12,.27,end],[u-side*.16,high,end],
        [x-side*.16,low,z],shade,[nx,.13,nz]);
    }
    foliage.quad([l+.16,low,z],[r-.16,low,z],[b-.16,high,end],[a+.16,high,end],leaf);
    if(!nose) {
      const count=Math.ceil(len/1.45);
      for(let j=0;j<count;j++) {
        const t=(j+.5)/count;
        foliage.ellipsoid([mix(l+r,a+b,t)/2,.73,mix(z,end,t)],
          [mix(r-l,b-a,t)*.38,.14+.05*((i+j)%3),.82], j%2?'#819d50':'#779648',6,2);
      }
    }
    footprint((l+r+a+b)/4,(z+end)/2,len,((r-l)+(b-a))/2*dz/len,-Math.atan2(dz,dx),.74);
  }
}
