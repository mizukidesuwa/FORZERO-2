// @ts-check
import { ROAD_Y, cross, lerpPoint, mix, normalize, subtract } from '../../../core/math.js';
import { ROAD_CELL, courseFrame, putObstacle, streetCell } from '../../geometry.js';

/** @typedef {[number, number]} Point */
/** @typedef {[number, number]} UV */
/** @typedef {[number, number, number]} Point3 */
/** @typedef {Point[]} Polygon */
/** @typedef {{ minX: number, maxX: number, minZ: number, maxZ: number }} Bounds */
/** @typedef {{ kind: 'paved' | 'gravel', color: string, shoulder?: string }} Material */
/** @typedef {ReturnType<typeof import('../../geometry.js').travelTable>} RoadPath */
/** @typedef {{ path: RoadPath, halfWidthAt: (distance: number) => number, materialAt: (distance: number) => Material, breaks?: number[], step?: number, markings?: boolean }} RoadStrip */
/** @typedef {{ polygon: Polygon, uvs: UV[], bounds: Bounds, material: Material, color: string, heights?: number[], visit: number }} RoadFace */
/** @typedef {{ poly: Polygon, uvs: UV[], bounds: Bounds }} Fragment */
/** @typedef {Pick<import('../../../core/shape.js').Shape, 'triangle'>} MeshSink */
/** @typedef {[Point3, Point3]} RoadEdge */
/** @typedef {Pick<import('../../../core/shape.js').Shape, 'triangle' | 'quad'>} VergeSink */

const epsilon = 1e-7;
/** @type {UV[]} */
const noUvs = [];

// The riding query needs the original clipped triangles in insertion order.
// The render mesh cannot substitute for them: stitched edges and extra centre
// fans would change the epsilon test at a material boundary.
/** @param {RoadFace[]} faces @returns {Float64Array} */
function materialTriangles(faces) {
  const data = new Float64Array(faces.length * 7);
  let i = 0;
  for (const {polygon, material} of faces) {
    for (const [x, z] of polygon) { data[i++] = x; data[i++] = z; }
    data[i++] = material.kind === 'paved' ? 1 : 0;
  }
  return data;
}

/** @param {Float64Array} data */
export function materialLookup(data) {
  /** @type {Map<number, number[]>} */
  const cells = new Map();
  for (let i = 0; i < data.length; i += 7) {
    const left = Math.min(data[i],data[i+2],data[i+4]), right = Math.max(data[i],data[i+2],data[i+4]);
    const top = Math.min(data[i+1],data[i+3],data[i+5]), bottom = Math.max(data[i+1],data[i+3],data[i+5]);
    putObstacle(cells, i, (left+right)/2, (top+bottom)/2, (right-left)/2, (bottom-top)/2);
  }
  /** @param {number} x @param {number} z @returns {'paved'|'gravel'|'grass'} */
  return function materialAt(x, z) {
    const offsets = cells.get(streetCell(x,z));
    if (offsets) for (const i of offsets) {
      const ax = data[i], az = data[i+1], bx = data[i+2], bz = data[i+3], cx = data[i+4], cz = data[i+5];
      if (x < Math.min(ax,bx,cx)-epsilon || x > Math.max(ax,bx,cx)+epsilon ||
          z < Math.min(az,bz,cz)-epsilon || z > Math.max(az,bz,cz)+epsilon) continue;
      if ((bx-ax)*(z-az)-(bz-az)*(x-ax) >= -epsilon &&
          (cx-bx)*(z-bz)-(cz-bz)*(x-bx) >= -epsilon &&
          (ax-cx)*(z-cz)-(az-cz)*(x-cx) >= -epsilon) return data[i+6] ? 'paved' : 'gravel';
    }
    return 'grass';
  };
}

/** @param {Point} a @param {Point} b @param {Point} p */
const turn = (a, b, p) => (b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0]);

/** @param {Polygon} polygon @returns {Bounds} */
function boundsOf(polygon) {
  let minX=Infinity, maxX=-Infinity, minZ=Infinity, maxZ=-Infinity;
  for (let i=0; i<polygon.length; i++) {
    const p=polygon[i];
    minX=Math.min(minX,p[0]); maxX=Math.max(maxX,p[0]);
    minZ=Math.min(minZ,p[1]); maxZ=Math.max(maxZ,p[1]);
  }
  return {minX,maxX,minZ,maxZ};
}

/** @param {Bounds} a @param {Bounds} b */
const overlaps = (a, b) => a.minX < b.maxX && b.minX < a.maxX && a.minZ < b.maxZ && b.minZ < a.maxZ;

/** @param {Polygon} polygon */
function area2(polygon) {
  let sum = 0;
  for (let i = 2; i < polygon.length; i++) sum += turn(polygon[0], polygon[i - 1], polygon[i]);
  return sum;
}

/** @param {Polygon} polygon @param {Point} a @param {Point} b @param {UV[]} uvs */
function splitAtEdge(polygon, a, b, uvs) {
  /** @type {Polygon} */
  const inside = [], outside = [];
  /** @type {UV[]} */
  const insideUvs = uvs.length ? [] : noUvs, outsideUvs = uvs.length ? [] : noUvs;
  let previous = polygon[polygon.length - 1], previousSide = turn(a, b, previous);
  for (let idx = 0; idx < polygon.length; idx++) {
    const p = polygon[idx];
    const side = turn(a, b, p);
    if ((side > epsilon && previousSide < -epsilon) || (side < -epsilon && previousSide > epsilon)) {
      const t = previousSide / (previousSide - side);
      /** @type {Point} */
      const intersection = [mix(previous[0], p[0], t), mix(previous[1], p[1], t)];
      inside.push(intersection);
      outside.push(intersection);
      if (uvs.length) {
        const previousUv=uvs[(idx || uvs.length)-1], uv=uvs[idx];
        /** @type {UV} */
        const interUv = [mix(previousUv[0], uv[0], t), mix(previousUv[1], uv[1], t)];
        insideUvs.push(interUv);
        outsideUvs.push(interUv);
      }
    }
    if (side >= -epsilon) {
      inside.push(p);
      if (uvs.length) insideUvs.push(uvs[idx]);
    }
    if (side <= epsilon) {
      outside.push(p);
      if (uvs.length) outsideUvs.push(uvs[idx]);
    }
    previous = p;
    previousSide = side;
  }
  return { inside, insideUvs, outside, outsideUvs };
}

// Clip convex fragments against previously emitted faces. Preserve the original
// polygon if the triangles only touch, so adjacent road strips stay cheap.
/** @param {Fragment} piece @param {Polygon} triangle @param {Fragment[]} pieces */
function subtractFace(piece, triangle, pieces) {
  const start=pieces.length;
  let inside = piece.poly, curUvs = piece.uvs;
  for (let i = 0; i < 3; i++) {
    const a=triangle[i], b=triangle[(i+1)%3];
    let low=Infinity, high=-Infinity;
    for (let j=0; j<inside.length; j++) {
      const d=turn(a,b,inside[j]);
      low=Math.min(low,d); high=Math.max(high,d);
    }
    if (low>epsilon && area2(inside)>epsilon) continue;
    if (high < -epsilon) {
      pieces.length=start;
      pieces.push(piece);
      return;
    }
    const split = splitAtEdge(inside,a,b,curUvs);
    if (area2(split.inside) <= epsilon) {
      pieces.length=start;
      pieces.push(piece);
      return;
    }
    if (area2(split.outside) > epsilon) {
      pieces.push({poly:split.outside,uvs:split.outsideUvs,bounds:boundsOf(split.outside)});
    }
    inside = split.inside;
    curUvs = split.insideUvs;
  }
}

/** @param {RoadPath} path @param {number} distance @param {number} half @param {number[]} lanes @param {number} vTag @returns {{ points: Polygon, uvs: UV[] }} */
function section(path, distance, half, lanes, vTag) {
  const { p, side } = courseFrame(path, distance);
  return {
    points: lanes.map(lane => [p[0] + side[0] * half * lane, p[2] + side[2] * half * lane]),
    uvs: lanes.map(lane => [lane, vTag]),
  };
}

/** @param {RoadStrip[]} strips @param {{ heightAt: (x: number, z: number) => number, step: number }} options */
export function buildRoadCoverage(strips, { heightAt, step }) {
  /** @type {Map<number, RoadFace[]>} */
  const cells = new Map();
  /** @type {RoadFace[]} */
  const faces = [];
  let query = 0;

  /** @param {Polygon} polygon @param {UV[]} uvs @param {boolean} [firstCut] */
  function uncoveredWithUvs(polygon, uvs, firstCut=false) {
    const bounds = boundsOf(polygon);
    const flip = area2(polygon) < 0;
    let pieces = [{
      poly: flip ? polygon.slice().reverse() : polygon,
      uvs: flip ? uvs.slice().reverse() : uvs, bounds,
    }];
    // Visit a candidate in its first cell only. Preserve insertion order
    // and cache the fragment's bounds until a real split changes them.
    const visit = ++query;
    for (let x = Math.floor(bounds.minX / ROAD_CELL); x <= Math.floor(bounds.maxX / ROAD_CELL); x++) {
      for (let z = Math.floor(bounds.minZ / ROAD_CELL); z <= Math.floor(bounds.maxZ / ROAD_CELL); z++) {
        const cell = cells.get(x * 4096 + z);
        if (!cell) continue;
        for (let i=0; i<cell.length; i++) {
          const face=cell[i];
          if (face.visit===visit || !overlaps(bounds,face.bounds)) continue;
          face.visit=visit;
          /** @type {Fragment[]} */
          const next=[];
          for (const piece of pieces) {
            if (overlaps(piece.bounds,face.bounds)) subtractFace(piece,face.polygon,next);
            else next.push(piece);
          }
          if (!next.length || (firstCut && next[0]!==pieces[0])) return next;
          pieces=next;
        }
      }
    }
    return pieces;
  }

  /** @param {Polygon} polygon @returns {Polygon[]} */
  function uncovered(polygon) {
    return uncoveredWithUvs(polygon,noUvs).map(piece => piece.poly);
  }

  /** The quad only decides whether to split into two facets. Once any
   * clipped edge replaces the original, later cuts cannot restore it.
   * @param {Polygon} polygon */
  function cutsTile(polygon) {
    const pieces=uncoveredWithUvs(polygon,noUvs,true);
    return pieces.length!==1 || pieces[0].poly!==polygon;
  }

  /** Most terrain quads have no roads in their cells. Avoid building an
   * outline or splitting either facet unless one could overlap.
   * @param {number} x0 @param {number} z0 @param {number} x1 @param {number} z1 */
  function nearRoad(x0,z0,x1,z1) {
    for (let x=Math.floor(x0/ROAD_CELL); x<=Math.floor(x1/ROAD_CELL); x++) {
      for (let z=Math.floor(z0/ROAD_CELL); z<=Math.floor(z1/ROAD_CELL); z++) {
        if (cells.has(x*4096+z)) return true;
      }
    }
    return false;
  }

  /** @param {Polygon} polygon @param {Material} material @param {string} color @param {UV[]} uvs */
  function cover(polygon, material, color, uvs) {
    if (Math.abs(area2(polygon)) <= epsilon) return;
    for (const { poly: piece, uvs: pieceUvs } of uncoveredWithUvs(polygon, uvs)) {
      for (let i = 2; i < piece.length; i++) {
        const triangle = [piece[0], piece[i - 1], piece[i]];
        if (area2(triangle) <= epsilon) continue;
        /** @type {UV[]} */
        const triUvs = [pieceUvs[0], pieceUvs[i - 1], pieceUvs[i]];
        const bounds = boundsOf(triangle);
        const face = { polygon: triangle, uvs: triUvs, bounds, material, color, visit:0 };
        faces.push(face);
        const { minX, maxX, minZ, maxZ } = bounds;
        putObstacle(cells, face, (minX + maxX) / 2, (minZ + maxZ) / 2, (maxX - minX) / 2, (maxZ - minZ) / 2);
      }
    }
  }

  for (const { path, halfWidthAt, materialAt, breaks = [], step: sampleStep = step, markings = true } of strips) {
    const endpoints = [0, ...breaks, path.length];
    for (let i = 1; i < endpoints.length; i++) {
      const from = endpoints[i - 1], to = endpoints[i];
      const material = materialAt((from + to) / 2);
      const vTagAt = (/** @type {number} */ d) => (material.kind !== 'paved' ? -1.0 : markings === false ? -2.0 : d + 1.0);
      const lanes = material.shoulder ? [-1, -.81, 0, .81, 1] : [-1, 0, 1];
      const count = Math.ceil((to - from) / sampleStep);
      let a = section(path, from, halfWidthAt(from), lanes, vTagAt(from));
      for (let j = 1; j <= count; j++) {
        const d = mix(from, to, j / count);
        const b = section(path, d, halfWidthAt(d), lanes, vTagAt(d));
        for (let lane = 1; lane < lanes.length; lane++) {
          const color = (lane === 1 || lane === lanes.length - 1) && material.shoulder || material.color;
          cover(
            [a.points[lane - 1], b.points[lane - 1], b.points[lane]],
            material,
            color,
            [a.uvs[lane - 1], b.uvs[lane - 1], b.uvs[lane]],
          );
          cover(
            [a.points[lane - 1], b.points[lane], a.points[lane]],
            material,
            color,
            [a.uvs[lane - 1], b.uvs[lane], a.uvs[lane]],
          );
        }
        a = b;
      }
    }
  }

  /** @param {number} x @param {number} z */
  function faceAt(x, z) {
    /** @type {Point} */
    const p = [x, z];
    return cells.get(streetCell(x, z))?.find(({ polygon: [a, b, c], bounds }) =>
      x >= bounds.minX - epsilon && x <= bounds.maxX + epsilon &&
      z >= bounds.minZ - epsilon && z <= bounds.maxZ + epsilon &&
      turn(a, b, p) >= -epsilon && turn(b, c, p) >= -epsilon && turn(c, a, p) >= -epsilon) ?? null;
  }

  /** @param {Polygon} polygon @param {number[]} heights @param {Point} p */
  function faceHeight([a, b, c], [y0, y1, y2], p) {
    return (y0 * turn(b, c, p) + y1 * turn(c, a, p) + y2 * turn(a, b, p)) / turn(a, b, c);
  }

  /** @param {number} x @param {number} z */
  function deckAt(x, z) {
    const face = faceAt(x, z);
    return face?.heights ? faceHeight(face.polygon, face.heights, [x, z]) : null;
  }

  /** @param {Point} p */
  const pointKey = ([x, z]) => `${x.toFixed(7)}:${z.toFixed(7)}`;

  /** @param {MeshSink} mesh @param {MeshSink} bed @param {number} bedDepth */
  function emit(mesh, bed, bedDepth) {
    // The seven-decimal key still decides seam identity. Assign it one
    // integer ID and pair edge endpoints numerically throughout stitching.
    /** @type {Map<string, number>} */
    const ids = new Map();
    /** @type {Map<Point, number>} */
    const pointIds = new Map();
    /** @param {Point} point */
    function pointId(point) {
      const id=pointIds.get(point);
      if (id===undefined) throw new Error('Unregistered road vertex');
      return id;
    }
    /** @type {number[]} */
    const pointHeights = [];
    /** @type {Map<number, Point[]>} */
    const pointsByCell = new Map();
    /** @type {Map<number, RoadEdge>} */
    const perimeter = new Map();
    for (const face of faces) {
      face.heights = face.polygon.map((p, i) => {
        const known=pointIds.get(p);
        if (known!==undefined) return pointHeights[known];
        const [x, z] = p, key = pointKey(p), id = ids.get(key);
        if (id!==undefined) {
          pointIds.set(p,id);
          return pointHeights[id];
        }
        // A clipped edge can land halfway along another face. Use that face's
        // plane to meet it at the same height, even on an inclined junction.
        const height = face.heights?.[i] ?? deckAt(x, z) ?? heightAt(x, z) + ROAD_Y;
        ids.set(key,pointHeights.length);
        pointIds.set(p,pointHeights.length);
        pointHeights.push(height);
        putObstacle(pointsByCell, p, x, z, epsilon, epsilon);
        return height;
      });
    }
    const radix = pointHeights.length;
    if (!Number.isSafeInteger(radix*radix)) throw new RangeError('Too many road vertices to pair edges');
    /** @type {number[]} */
    const outlineIds = [];
    /** @type {{t:number,point:Point}[]} */
    const inserts=[];
    for (const { polygon, uvs, color, heights } of faces) {
      if (!heights) throw new Error('Missing projected road triangle');
      const [a, b, c] = polygon.map(([x, z], i) => /** @type {Point3} */ ([x, heights[i], z]));
      const normal = normalize(cross(subtract(c, a), subtract(b, a)));
      // A shallow base under the deck seals sub-pixel joints on sloped crossings.
      bed.triangle([a[0], a[1] - bedDepth, a[2]], [c[0], c[1] - bedDepth, c[2]], [b[0], b[1] - bedDepth, b[2]], color, normal);
      /** @type {Point3[]} */
      const outline = [];
      /** @type {UV[]} */
      const outlineUvs = [];
      outlineIds.length=0;
      for (let i = 0; i < polygon.length; i++) {
        const nextIdx = (i + 1) % polygon.length;
        const p = polygon[i], q = polygon[nextIdx];
        const uvP = uvs[i], uvQ = uvs[nextIdx];
        outline.push([p[0], heights[i], p[1]]);
        outlineUvs.push(uvP);
        outlineIds.push(pointId(p));
        const dx = q[0] - p[0], dz = q[1] - p[1], span = dx * dx + dz * dz;
        const left=Math.floor(Math.min(p[0],q[0])/ROAD_CELL), right=Math.floor(Math.max(p[0],q[0])/ROAD_CELL);
        const top=Math.floor(Math.min(p[1],q[1])/ROAD_CELL), bottom=Math.floor(Math.max(p[1],q[1])/ROAD_CELL);
        // T junctions are rare. Deduplicate only the exact matches, not
        // all vertices in each grid cell for every triangle edge.
        inserts.length=0;
        for (let x = left; x <= right; x++) {
          for (let z = top; z <= bottom; z++) {
            const bucket = pointsByCell.get(x * 4096 + z);
            if (!bucket) continue;
            for (let k=0; k<bucket.length; k++) {
              const point=bucket[k];
              const t=((point[0]-p[0])*dx+(point[1]-p[1])*dz)/span;
              if (!(t>epsilon && t<1-epsilon && Math.abs(turn(p,q,point))<epsilon)) continue;
              let duplicate=false;
              for (let j=0; j<inserts.length; j++) if (inserts[j].point===point) { duplicate=true; break; }
              if (!duplicate) inserts.push({t,point});
            }
          }
        }
        if (inserts.length>1) inserts.sort((left, right) => left.t - right.t);
        for (const { point, t } of inserts) {
          outline.push([point[0], mix(heights[i], heights[nextIdx], t), point[1]]);
          outlineUvs.push([mix(uvP[0], uvQ[0], t), mix(uvP[1], uvQ[1], t)]);
          outlineIds.push(pointId(point));
        }
      }

      // Paired edges are interior. Keep the split outline of the actual deck so
      // every surviving span has one road plane and its exact rendered heights.
      for (let i=0; i<outline.length; i++) {
        const next=(i+1)%outline.length;
        const from=outlineIds[i], to=outlineIds[next];
        if (from === to) continue;
        const key = from < to ? from*radix+to : to*radix+from;
        if (!perimeter.delete(key)) perimeter.set(key, [outline[i],outline[next]]);
      }
      if (outline.length === 3) {
        mesh.triangle(a, c, b, color, normal, [uvs[0], uvs[2], uvs[1]]);
        continue;
      }
      // Keep both sides of an edge split at matching stations. This removes
      // raster gaps when a clipped road segment meets an existing face.
      /** @type {Point3} */
      const center = [(a[0] + b[0] + c[0]) / 3, (a[1] + b[1] + c[1]) / 3, (a[2] + b[2] + c[2]) / 3];
      /** @type {UV} */
      const centerUv = [(uvs[0][0] + uvs[1][0] + uvs[2][0]) / 3, (uvs[0][1] + uvs[1][1] + uvs[2][1]) / 3];
      for (let i = 0; i < outline.length; i++) {
        const nextIdx = (i + 1) % outline.length;
        mesh.triangle(center, outline[nextIdx], outline[i], color, normal, [centerUv, outlineUvs[nextIdx], outlineUvs[i]]);
      }
    }
    return [...perimeter.values()];
  }

  /** @param {number} x @param {number} z */
  const materialAt = (x, z) => faceAt(x, z)?.material.kind ?? 'grass';

  return { deckAt, emit, nearRoad, cutsTile, uncovered, materialAt, materials: () => materialTriangles(faces) };
}

/**
 * Cut a verge where it meets the canal so the bank stays joined and the bridge spans open water.
 * @param {RoadEdge} edge @param {Polygon} water
 * @param {(x: number, z: number, polygon: Polygon) => boolean} inWater @returns {RoadEdge[]}
 */
export function dryVergeEdges(edge, water, inWater) {
  const [start, end] = edge, bounds = boundsOf([[start[0], start[2]], [end[0], end[2]]]);
  const cuts = [0, 1];
  for (const [i, a] of water.entries()) {
    const b = water[(i + 1) % water.length];
    if (Math.max(a[0], b[0]) < bounds.minX || Math.min(a[0], b[0]) > bounds.maxX ||
        Math.max(a[1], b[1]) < bounds.minZ || Math.min(a[1], b[1]) > bounds.maxZ) continue;
    const from = turn(a, b, [start[0], start[2]]), to = turn(a, b, [end[0], end[2]]);
    if (from * to >= 0) continue;
    const t = from / (from - to), x = mix(start[0], end[0], t), z = mix(start[2], end[2], t);
    if (x >= Math.min(a[0], b[0]) - epsilon && x <= Math.max(a[0], b[0]) + epsilon &&
        z >= Math.min(a[1], b[1]) - epsilon && z <= Math.max(a[1], b[1]) + epsilon) cuts.push(t);
  }
  cuts.sort((a, b) => a - b);
  /** @type {RoadEdge[]} */
  const spans = [];
  for (let i = 1; i < cuts.length; i++) {
    const from = cuts[i - 1], to = cuts[i], mid = (from + to) * .5;
    if (to - from <= epsilon || inWater(mix(start[0], end[0], mid), mix(start[2], end[2], mid), water)) continue;
    if (from === 0 && to === 1) return [edge];
    spans.push([/** @type {Point3} */ (lerpPoint(start, end, from)), /** @type {Point3} */ (lerpPoint(start, end, to))]);
  }
  return spans;
}

/** @param {RoadEdge} edge @param {Polygon} facet */
function clipVergeEdge([[px, , pz], [qx, , qz]], facet) {
  let first = 0, last = 1, grassSide = false;
  for (let i=0; i<facet.length; i++) {
    const a = facet[i], b = facet[(i + 1) % facet.length];
    // A segment on a tile or diagonal boundary belongs to the grass-side facet.
    if ((qx-px)*(a[1]-pz)-(qz-pz)*(a[0]-px) < -epsilon) grassSide=true;
    const dx=b[0]-a[0], dz=b[1]-a[1];
    const start=dx*(pz-a[1])-dz*(px-a[0]), end=dx*(qz-a[1])-dz*(qx-a[0]);
    if (start < -epsilon && end < -epsilon) return null;
    if (start < -epsilon) first = Math.max(first, start / (start - end));
    if (end < -epsilon) last = Math.min(last, start / (start - end));
    if (last - first <= epsilon) return null;
  }
  return grassSide ? [first, last] : null;
}

/**
 * Connect a deck edge to each grass facet it crosses. The vertical faces have
 * zero area in plan view, so the game's height queries ignore the seam itself.
 * @param {VergeSink} mesh @param {RoadEdge} edge @param {Polygon} facet
 * @param {(x: number, z: number) => number} groundAt @param {number[]} color
 * @param {{ minLift: number, up: number }} style
 */
export function emitRoadVerge(mesh, edge, facet, groundAt, color, { minLift, up }) {
  const range = clipVergeEdge(edge, facet);
  if (!range) return;
  const [start, end] = edge;
  const length = Math.hypot(end[0] - start[0], end[2] - start[2]);
  if (length <= epsilon) return;
  const [p, q] = range.map(t => start.map((value, i) => mix(value, end[i], t)));
  const floorP = [p[0], groundAt(p[0], p[2]), p[2]], floorQ = [q[0], groundAt(q[0], q[2]), q[2]];
  const liftP = p[1] - floorP[1], liftQ = q[1] - floorQ[1];
  if (Math.max(Math.abs(liftP), Math.abs(liftQ)) < minLift) return;
  const nx = (end[2] - start[2]) / length, nz = (start[0] - end[0]) / length;
  const normal = (/** @type {number} */ lift) => {
    const sign = Math.sign(lift);
    return normalize([nx * sign, up, nz * sign]);
  };
  if (liftP * liftQ < 0) {
    const crossing = p.map((value, i) => mix(value, q[i], liftP / (liftP - liftQ)));
    mesh.triangle(crossing, floorP, p, color, normal(liftP));
    mesh.triangle(floorQ, crossing, q, color, normal(liftQ));
  } else {
    mesh.quad(floorQ, floorP, p, q, color, normal(liftP + liftQ));
  }
}
