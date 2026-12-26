// @ts-check
import { clamp, lerpPoint, mix, ROAD_Y } from '../../core/math.js';
import { survey } from '../../data/yuehai.js';
import { mapColliderMargin } from '../../data/map-authoring.js';
import { flyoverClearance } from '../../data/traffic.js';
import { faceNormal } from '../assets/index.js';
import { campusFootprint, closeToBlock, courseFrame, indexFootprint, indexStreets,
  offsetVertex, scenery, street, streetCell, streetGapSquared } from '../geometry.js';

/** @typedef {{from:readonly number[], via?:readonly (readonly number[])[], to:readonly number[],
 * width:number, clearance:number, piers?:readonly number[], riseEnd?:number}} Crossing */
/** @typedef {(x:number, z:number)=>number} Elevation */
/** @typedef {(x:number, z:number, padding:number)=>boolean} Occupied */
/** @typedef {ReturnType<typeof courseFrame> & {leftSlope:number, rightSlope:number}} Section */
/** @typedef {{lot:ReturnType<typeof campusFootprint>, low:number}} Block */

/** @typedef {{open:(x:number,z:number)=>boolean, openings?:Block['lot'][],
 * ramp?:{level:number, flat:number, drop:number, path:ReturnType<typeof street>}}} Fork */

const concrete = '#d9ded9', teal = '#42858a', soffit = '#92aaa9';
const slab = .32, kerb = .20, railHeight = 1.18;

/** @param {Section} frame @param {number} v @param {number} y */
const point = (frame, v, y) => offsetVertex(frame, v, frame.p[1] + y +
  (v < 0 ? frame.leftSlope : frame.rightSlope) * v);

/** @param {Crossing} spec @param {Elevation} elevation @param {Occupied} occupied @param {Block[]} blocks
 * @param {Fork} [fork] */
function crossing({ from, via = [], to, width, clearance, piers, riseEnd=.25 }, elevation, occupied, blocks, fork) {
  const half = width / 2, edge = half - kerb / 2;
  const ramp=fork?.ramp;
  const path = ramp?.path ?? street([from, ...via, to], half);
  const start = elevation(from[0], from[1]) + ROAD_Y, end = elevation(to[0], to[1]) + ROAD_Y;
  let high = -Infinity;
  for (const { p, distance } of path.rows) {
    if (distance >= path.length * .25 && distance <= path.length * .8) high = Math.max(high, elevation(p[0], p[2]));
  }
  const top = high + ROAD_Y + clearance + slab;
  // Short transition panels ease both ends of each ramp. Distances are
  // fractions of the curved centreline, including its two approaches.
  const flat=(ramp?.flat??0)/path.length;
  // The high end of a slip road shares the host deck's level until the
  // carriageways separate. Leave clearance over the footpaths below.
  const profile = !ramp ? [[0, start], [.02, mix(start, top, .04)],
    [riseEnd-.02, mix(start, top, .96)], [riseEnd, top],
    [.8, top], [.816, mix(end, top, .96)], [.984, mix(end, top, .04)], [1, end]] : [
      [0,ramp.level],[flat,ramp.level],
      [flat+.52*(1-flat),mix(ramp.level,end,ramp.drop)],
      [.976,mix(ramp.level,end,.976)],[1,end],
    ];
  /** @param {number} t */
  function section(t) {
    const frame = courseFrame(path, t * path.length);
    for (let i = 1; i < profile.length; i++) {
      const [b, h1] = profile[i];
      if (t > b) continue;
      const [a, h0] = profile[i - 1];
      frame.p[1] = mix(h0, h1, (t - a) / (b - a));
      break;
    }
    // The two edges of each landing meet different ground heights. Ease
    // that cross slope out over the first few metres of the approach.
    const blend = 1 - Math.min(ramp?1:t, 1 - t) * path.length / 7;
    /** @param {number} offset */
    function slope(offset) {
      if (blend <= 0) return 0;
      const [x, , z] = offsetVertex(frame, offset, 0);
      return (elevation(x, z) - elevation(frame.p[0], frame.p[2])) * blend / offset;
    }
    // Fit to the centre of the outer tyre line. The final half metre is
    // occupied by the rail, and can straddle an adjacent terrain triangle.
    const tyre=half-.55;
    return { ...frame, leftSlope: slope(-tyre), rightSlope: slope(tyre) };
  }
  const rows = [section(0)];
  for (let i = 1; i < profile.length; i++) {
    const a = profile[i - 1][0], b = profile[i][0];
    const count = Math.ceil((b - a) * path.length / 2.8);
    for (let j = 1; j <= count; j++) rows.push(section(mix(a, b, j / count)));
  }

  // Split a rail at the actual join, rather than rounding a narrow fork
  // to the nearest whole 2.8 m panel. The same new section cuts the kerb.
  if(fork) {
    const trimmed=[rows[0]];
    for(let i=1;i<rows.length;i++) {
      const left=rows[i-1],right=rows[i];
      const splits=[];
      for(const side of [-edge,edge]) {
        const [a,,b]=point(left,side,0),[c,,d]=point(right,side,0);
        const startOpen=fork.open(a,b);
        if(startOpen===fork.open(c,d)) continue;
        let lo=0,hi=1;
        for(let k=0;k<10;k++) {
          const mid=(lo+hi)*.5;
          if(fork.open(mix(a,c,mid),mix(b,d,mid))===startOpen) lo=mid;
          else hi=mid;
        }
        const f=(lo+hi)*.5;
        if(f<.015||f>.985) continue;
        splits.push(f);
      }
      for(const f of [...new Set(splits)].sort((a,b)=>a-b)) {
        trimmed.push({p:lerpPoint(left.p,right.p,f),f:lerpPoint(left.f,right.f,f),
          side:lerpPoint(left.side,right.side,f),leftSlope:mix(left.leftSlope,right.leftSlope,f),
          rightSlope:mix(left.rightSlope,right.rightSlope,f)});
      }
      trimmed.push(right);
    }
    rows.splice(0,rows.length,...trimmed);
  }

  // A single set of footprints drives geometry and collision. The rail's
  // lower bound keeps it out of ground queries below the open span.
  /** @type {{lot:Block['lot'], mid:number, span:number, angle:number}[]} */
  const rails = [];
  // One mask drives the physical barriers, raised kerbs and posts. A
  // negative-side opening is bit 1, a positive-side opening is bit 2.
  const cuts=new Uint8Array(rows.length+1);
  for (let i = 1; i < rows.length; i++) {
    for (const side of [-edge, edge]) {
      const [x, y, z] = point(rows[i - 1], side, 0), [u, h, v] = point(rows[i], side, 0);
      const length = Math.hypot(u - x, v - z), yaw = -Math.atan2(v - z, u - x);
      const lot = campusFootprint((u + x) / 2, (v + z) / 2, length, kerb, yaw, Math.max(y, h) + railHeight);
      if(fork?.open(lot.x,lot.z)) {
        cuts[i]|=side<0?1:2;
        fork.openings?.push(lot);
        continue;
      }
      rails.push({ lot, mid: (y + h) / 2, span: Math.hypot(length, h - y), angle: Math.atan2(h - y, length) });
      blocks.push({ lot, low: Math.min(y, h) - flyoverClearance.obstructionHeight });
    }
  }
  /** @type {{lot:Block['lot'], base:number, cap:number, beam:number[]}[]} */
  const supports = [];
  for (const t of piers ?? [.125, .25, .375, .625, .75, .9]) {
    const { p: [x, y, z], f } = section(t), base = elevation(x, z) - .12, cap = y - slab;
    if (cap - base < 1 || occupied(x, z, Math.hypot(.43, width * .18))) continue;
    const lot = campusFootprint(x, z, .86, width * .36, -Math.atan2(f[2], f[0]), cap);
    supports.push({ lot, base, cap, beam:[x,cap-.14,z] });
    blocks.push({ lot, low: -Infinity });
  }
  // Place the slip-road piers outside the surveyed lower lane. Offset
  // hammerheads reach back under the slab without closing the footpath.
  if(ramp) for(const metre of [ramp.flat+14,ramp.flat+35]) {
    const frame=section(metre/path.length),cap=frame.p[1]-slab;
    if(cap-elevation(frame.p[0],frame.p[2])<3.88) continue;
    for(const side of [-1,1]) {
      const [x,,z]=offsetVertex(frame,side*(half+2.7),0),base=elevation(x,z)-.12;
      if(occupied(x,z,.84)||fork?.open(x,z)||cap-base<3.88) continue;
      const lot=campusFootprint(x,z,1.16,1.12,-Math.atan2(frame.f[2],frame.f[0]),cap);
      supports.push({lot,base,cap,beam:offsetVertex(frame,side*half,cap-.14)});
      blocks.push({lot,low:-Infinity});
      break;
    }
  }

  function emit() {
    // Shared edges avoid gaps on the inside and outside of a bend.
    const outline = [[-half, -slab], [-half, .12], [kerb - half, .12], [kerb - half, 0], [0, 0],
      [half - kerb, 0], [half - kerb, .12], [half, .12], [half, -slab], [-half, -slab]];
    const surface=width>=11.2||ramp?'#526168':'#b0c4c3';
    const colors = [concrete, concrete, soffit, surface, surface, soffit, concrete, concrete, soffit];
    for (let i = 1; i < rows.length; i++) {
      for (let j = 0; j < colors.length; j++) {
        const left=cuts[i]&1, right=cuts[i]&2;
        if((left&&j<3)||(right&&j>=5&&j<8)) continue;
        const [u, y] = left&&j===3?[-half,0]:outline[j];
        const [v, h] = right&&j===4?[half,0]:outline[j + 1];
        const a = point(rows[i - 1], u, y), b = point(rows[i - 1], v, h);
        const c = point(rows[i], v, h), d = point(rows[i], u, y);
        scenery.quad(a, b, c, d, colors[j], faceNormal(a, b, c));
      }
    }
    for (const { lot: { x, z, yaw }, mid, span, angle } of rails) {
      scenery.box([x, mid + .54, z], [span, .065, .08], soffit, yaw, angle);
      scenery.box([x, mid + railHeight, z], [span, .11, .14], teal, yaw, angle);
    }
    for (const [i,row] of rows.entries()) {
      const yaw = -Math.atan2(row.f[2], row.f[0]);
      for (const v of [-edge, edge]) {
        const bit=v<0?1:2;
        if((i===0||cuts[i]&bit) && cuts[i+1]&bit) continue;
        scenery.box(point(row, v, railHeight / 2), [.105, railHeight, .105], concrete, yaw);
      }
    }
    for (const { lot: { x, z, yaw, w, depth }, base, cap, beam } of supports) {
      // Keep the plinth inside the measured footprint and the warning
      // bands on the shaft. The slip-road hammerheads have their own form.
      if (!ramp && cap-base>2) {
        const foot=base+.61;
        scenery.box([x,(base+foot)/2,z],[w,foot-base,depth],'#727f80',yaw);
        scenery.box([x,(foot+cap)/2,z],[w-.045,cap-foot,depth-.045],concrete,yaw);
        for(let i=0;i<4;i++)
          scenery.box([x,foot+.075+.15*i,z],[w,.15,depth],i%2?'#ffca51':'#38454c',yaw);
      } else scenery.box([x, (base + cap) / 2, z], [w, cap - base, depth], concrete, yaw);
      scenery.box(beam, [1.04, .36, width - .3], soffit, yaw);
    }
  }
  return { path, emit, top, deck: { rows, forkStart:Boolean(ramp), width: half - kerb - mapColliderMargin } };
}

/** @param {ReturnType<typeof street>[]} paths */
function inside(paths) {
  const grid=indexStreets(paths);
  /** @param {number} x @param {number} z */
  return (x,z)=>grid.get(streetCell(x,z))?.some(s=>streetGapSquared(s,x,z)<(s.path.width-kerb/2)**2)??false;
}

/** Only the two west-side slips join the southbound deck without crossing
 * another elevated surface. Keep the other two spurs on the lower level.
 * Both centre lines are stored outwards, starting on the main deck.
 * Flat is the length of the shared level in metres. Drop is the fraction
 * of descent completed at the intermediate control point.
 * @param {number} id @param {boolean} reverse @param {number} flat @param {number} drop */
function slip(id,reverse,flat,drop) {
  const way=survey.lines.find(line=>line[0]===id);
  if(!way) throw Error('Missing ramp '+id);
  const nodes=reverse?[...way[3]].reverse():way[3];
  const spec={from:nodes[0],via:nodes.slice(1,-1),to:nodes[nodes.length-1],width:2*way[2],clearance:0,piers:[]};
  return {id,flat,drop,spec,path:street(nodes,way[2])};
}

/**
 * Width is the full slab width. Clearance is measured under the flat span.
 * Elevation excludes ROAD_Y. Optional pier stations are fractions of the path.
 * Occupied sites omit both the column and its collider. Emit after terrain lifts.
 * @param {readonly Crossing[]} specs @param {Elevation} elevation @param {Occupied} [occupied]
 */
export function createCrossings(specs, elevation, occupied = () => false) {
  /** @type {Block[]} */
  const blocks = [];
  const links=[slip(182832990,false,37,.51),slip(374801333,true,54,.38)];
  // The surveyed slip endpoints must be actual control points of one
  // host road. Never open a neighbouring deck merely because it is close.
  const west=specs.find(spec=>links.every(({spec:{from}})=>
    spec.via?.some(([x,z])=>x===from[0]&&z===from[1])));
  /** @type {Block['lot'][]} */
  const openings=[];
  const fork={open:inside(links.map(s=>s.path)),openings};
  const bridges=specs.map(spec=>crossing(spec,elevation,occupied,blocks,spec===west?fork:undefined));
  const host=west && bridges[specs.indexOf(west)];
  const onMain=host&&inside([host.path]);
  const ramps=host&&onMain ? links.map(({spec,id,flat,drop,path})=>({id,...crossing(spec,elevation,occupied,blocks,
    {ramp:{level:host.top,flat,drop,path},open:onMain})})) : [];
  const all=[...bridges,...ramps];
  const decks = indexStreets(all.map(bridge => bridge.deck));
  /** @type {Map<number, Block[]>} */
  const solids = new Map();
  for (const block of blocks) indexFootprint(solids, block, block.lot, 2);

  /** Project onto the nearest deck segment. Do not round the two open ends.
   * @param {number} x @param {number} z @param {readonly number[]} [forward] @returns {number|null} */
  function sample(x, z, forward) {
    const segments = decks.get(streetCell(x, z));
    if (!segments) return null;
    let best = Infinity, height = null;
    for (const { path, row, x: px, z: pz, dx, dz, ratio } of segments) {
      const u = x - px, v = z - pz, raw = (u * dx + v * dz) * ratio;
      const t = clamp(raw, 0, 1);
      const distance = (u - t * dx) ** 2 + (v - t * dz) ** 2;
      if (distance >= best || distance > path.width ** 2) continue;
      const a = path.rows[row - 1], b = path.rows[row];
      const beyond = (row === 1 && u * a.f[0] + v * a.f[2] < -1e-8) ||
        (row === path.rows.length - 1 && (u - dx) * b.f[0] + (v - dz) * b.f[2] > 1e-8);
      // The branch begins inside the host. A projection just before its
      // start must not shadow an otherwise valid host-deck sample.
      if (beyond && row===1 && path.forkStart) continue;
      best=distance;
      const across = forward && (forward[0] * dx + forward[2] * dz) ** 2 * ratio < .5;
      const lateral = (v * dx - u * dz) * Math.sqrt(ratio);
      const slope = lateral < 0 ? mix(a.leftSlope, b.leftSlope, t) : mix(a.rightSlope, b.rightSlope, t);
      height = beyond || across ? null : mix(a.p[1], b.p[1], t) + lateral * slope;
    }
    return height;
  }
  /** @param {number} x @param {number} z */
  const flyoverAt = (x, z) => sample(x, z);
  /** @param {number} x @param {number} z @param {number} y */
  function onDeck(x, z, y) {
    const deck = flyoverAt(x, z);
    return deck !== null && Math.abs(y - deck) <= flyoverClearance.deckTolerance;
  }
  return {
    emit() { for (const bridge of all) bridge.emit(); },
    ramps:ramps.map(({id,path})=>({id,path})),
    /** Identifies open main-deck barrier panels. The usual tyre margin
     * still applies when approaching either tip of the opening.
     * @param {number} x @param {number} z */
    mergeAt:(x,z)=>openings.some(lot=>closeToBlock(x,z,lot,.08)),
    paths: bridges.map(bridge => bridge.path), flyoverAt, onDeck,
    /** @param {number} x @param {number} z */
    buildingAt(x, z, margin = .38, y = elevation(x, z)) {
      const candidates = margin > 2 ? blocks : solids.get(streetCell(x, z));
      if (!candidates) return null;
      for (const { lot, low } of candidates) {
        if (y >= low && y <= (lot.height ?? Infinity) && closeToBlock(x, z, lot, margin)) return lot;
      }
      return null;
    },
    /** @param {readonly number[]} forward @param {number} x @param {number} z */
    deckAligned(forward, x, z) { return sample(x, z, forward) !== null; },
    /** @param {readonly number[]} position @param {number} heading */
    riderGrade([x, y, z], heading) {
      const a = Math.cos(heading) / 2, b = Math.sin(heading) / 2;
      if (onDeck(x, z, y)) return (flyoverAt(x + a, z + b) ?? y) - (flyoverAt(x - a, z - b) ?? y);
      return elevation(x + a, z + b) - elevation(x - a, z - b);
    },
  };
}
