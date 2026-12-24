// @ts-check
import { TAU, cross, lerpPoint, normalize, randomSource, scale, subtract } from '../core/math.js';
import { SceneShape } from '../core/shape.js';
import { ROAD_CELL, streetCell } from '../world/spatial-grid.js';
import { releaseStaging } from './mesh-resources.js';

const CANOPY_TIERS = [
  [0.44, 0.56, 0.27], // Warm sunlit olive
  [0.32, 0.50, 0.28], // Fresh jade green
  [0.24, 0.41, 0.25], // Deep emerald-pine
  [0.50, 0.58, 0.30], // Warm sage-lime
  [0.58, 0.54, 0.26], // Golden-ochre accent
];

/**
 * Pick a deterministic harmonious broadleaf color tier from a tree position seed.
 * @param {number} seed
 * @returns {number[]}
 */
function pickCanopyTier(seed) {
  const roll = (seed % 100) / 100;
  if (roll < 0.26) return CANOPY_TIERS[0];
  if (roll < 0.52) return CANOPY_TIERS[1];
  if (roll < 0.74) return CANOPY_TIERS[2];
  if (roll < 0.89) return CANOPY_TIERS[3];
  return CANOPY_TIERS[4];
}

/**
 * Emit a soft rounded cloud-puff ellipsoid with sculptural normals and top-warm / bottom-cool gradient.
 * @param {SceneShape} out
 * @param {number[]} center
 * @param {number[]} radii
 * @param {number[]} treeCenter
 * @param {number} crownCy
 * @param {number} crownRy
 * @param {number[]} color
 * @param {number} lon
 * @param {number} lat
 * @param {number} roll
 * @param {number} yaw
 */
function emitSoftPuff(out, center, radii, treeCenter, crownCy, crownRy, color, lon, lat, roll, yaw) {
  const startVert = out.vertices.length / 11;
  out.ellipsoid(center, radii, color, lon, lat, roll, yaw);
  const verts = out.vertices;
  const endVert = verts.length / 11;
  const minY = crownCy - crownRy;
  const spanY = Math.max(0.2, crownRy * 2);

  for (let v = startVert; v < endVert; v++) {
    const base = v * 11;
    const vx = verts[base], vy = verts[base + 1], vz = verts[base + 2];
    const dx = vx - treeCenter[0], dy = vy - treeCenter[1], dz = vz - treeCenter[2];
    const radialScale = 1 / Math.max(Math.hypot(dx, dy, dz), 1e-8);
    const nx = verts[base + 3] * 0.62 + dx * radialScale * 0.38;
    const ny = verts[base + 4] * 0.62 + dy * radialScale * 0.38;
    const nz = verts[base + 5] * 0.62 + dz * radialScale * 0.38;
    const normalScale = 1 / Math.max(Math.hypot(nx, ny, nz), 1e-8);
    verts[base + 3] = nx * normalScale;
    verts[base + 4] = ny * normalScale;
    verts[base + 5] = nz * normalScale;

    const t = Math.max(0, Math.min(1, (vy - minY) / spanY));
    const shadeR = 0.64 + 0.52 * t;
    const shadeG = 0.74 + 0.38 * t;
    const shadeB = 0.84 + 0.04 * t;
    verts[base + 6] = Math.min(1, verts[base + 6] * shadeR);
    verts[base + 7] = Math.min(1, verts[base + 7] * shadeG);
    verts[base + 8] = Math.min(1, verts[base + 8] * shadeB);
  }
}

/**
 * Measure AABB center and half-extents for an ellipsoid vertex range.
 * @param {ArrayLike<number>} verts @param {number} start @param {number} end
 */
function measureRange(verts, start, end) {
  let minX = Infinity, maxX = -Infinity;
  let minY = Infinity, maxY = -Infinity;
  let minZ = Infinity, maxZ = -Infinity;
  for (let v = start; v < end; v++) {
    const base = v * 11;
    const x = verts[base], y = verts[base + 1], z = verts[base + 2];
    if (x < minX) minX = x; if (x > maxX) maxX = x;
    if (y < minY) minY = y; if (y > maxY) maxY = y;
    if (z < minZ) minZ = z; if (z > maxZ) maxZ = z;
  }
  return {
    cx: (minX + maxX) * 0.5,
    cy: (minY + maxY) * 0.5,
    cz: (minZ + maxZ) * 0.5,
    rx: (maxX - minX) * 0.5,
    ry: (maxY - minY) * 0.5,
    rz: (maxZ - minZ) * 0.5,
  };
}

/**
 * Read a vec3 attribute slice from Shape vertices.
 * @param {ArrayLike<number>} verts
 * @param {number} vertIdx
 * @param {number} offset
 * @returns {[number, number, number]}
 */
function readVec3(verts, vertIdx, offset) {
  const b = vertIdx * 11 + offset;
  return [verts[b], verts[b + 1], verts[b + 2]];
}

/**
 * Squared distance between two 3D points.
 * @param {number[]} a @param {number[]} b
 */
function distSq3(a, b) {
  const dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
  return dx * dx + dy * dy + dz * dz;
}

/**
 * Compute an upward-biased outward normal for crisp LMD palm frond facets.
 * @param {number[]} a @param {number[]} b @param {number[]} c
 */
function upwardFacetNormal(a, b, c) {
  const raw = cross(subtract(b, a), subtract(c, a));
  const lenSq = raw[0] * raw[0] + raw[1] * raw[1] + raw[2] * raw[2];
  if (lenSq < 1e-10) return [0, 1, 0];
  let n = normalize(raw);
  if (n[1] < 0) n = scale(n, -1);
  if (n[1] < 0.22) n = normalize([n[0], 0.28, n[2]]);
  return n;
}

/**
 * Emit a solid continuous V-folded palm frond mesh from paired stem segments, eliminating floating gaps.
 * @param {SceneShape} out
 * @param {Array<{ a: number[], b: number[], wR: number[], wL: number[] }>} segs
 * @param {number} frondIdx
 */
function emitSolidPalmFrond(out, segs, frondIdx) {
  const n = segs.length;
  if (!n) return;
  /** @type {number[][]} */
  const spine = [segs[0].a];
  for (let k = 0; k < n; k++) spine.push(segs[k].b);

  /** @type {number[][]} */
  const rEdge = [segs[0].a];
  /** @type {number[][]} */
  const lEdge = [segs[0].a];

  for (let k = 0; k < n - 1; k++) {
    const sPt = spine[k + 1];
    const rMix = lerpPoint(segs[k].wR, segs[k + 1].wR, 0.30);
    const lMix = lerpPoint(segs[k].wL, segs[k + 1].wL, 0.30);
    // Slightly fuller continuous feather width with subtle natural downward curve.
    rEdge.push([sPt[0] + (rMix[0] - sPt[0]) * 1.16, rMix[1] - 0.015, sPt[2] + (rMix[2] - sPt[2]) * 1.16]);
    lEdge.push([sPt[0] + (lMix[0] - sPt[0]) * 1.16, lMix[1] - 0.015, sPt[2] + (lMix[2] - sPt[2]) * 1.16]);
  }
  rEdge.push(segs[n - 1].wR);
  lEdge.push(segs[n - 1].wL);

  const palSun = frondIdx % 2 === 0 ? '#789c49' : '#6b8f42';
  const palShade = frondIdx % 2 === 0 ? '#557937' : '#4d6f32';

  /** @param {number[]} p0 @param {number[]} p1 @param {number[]} p2 @param {string} hex */
  const pushTri = (p0, p1, p2, hex) => {
    out.triangle(p0, p1, p2, hex, upwardFacetNormal(p0, p1, p2));
  };

  for (let k = 0; k < n; k++) {
    const s0 = spine[k], s1 = spine[k + 1];
    const cR = k === 0 ? palShade : palSun;
    const cL = k >= n - 2 ? palSun : palShade;
    if (k === 0) {
      pushTri(s0, s1, rEdge[1], cR);
      pushTri(s1, s0, lEdge[1], cL);
    } else if (k < n - 1) {
      pushTri(s0, s1, rEdge[k + 1], cR);
      pushTri(s0, rEdge[k + 1], rEdge[k], cR);
      pushTri(s1, s0, lEdge[k], cL);
      pushTri(s1, lEdge[k], lEdge[k + 1], cL);
    } else {
      // Smooth curved pointed frond tip
      const rOuter = segs[k].wR;
      const lOuter = segs[k].wL;
      pushTri(s0, s1, rOuter, palSun);
      pushTri(s0, rOuter, rEdge[k], palSun);
      pushTri(s1, s0, lOuter, palShade);
      pushTri(s0, lEdge[k], lOuter, palShade);
    }
  }
}

/** Each retained vertex has one destination. Swap it into place and
 * continue with the displaced vertex until the cycle closes or hits
 * a discarded slot. No second canopy or inverse permutation is needed.
 * @param {Float64Array | Float32Array} prefix @param {Uint32Array} remap
 */
function permuteFoliage(prefix,remap) {
  for (let i = 0; i < remap.length; i++) {
    while (remap[i] && remap[i] !== i + 1) {
      const target = remap[i] - 1;
      for (let a = i*11, b = target*11, end = a+11; a < end; a++, b++) {
        const value = prefix[a];
        prefix[a] = prefix[b];
        prefix[b] = value;
      }
      remap[i] = remap[target];
      remap[target] = 0;
    }
  }
}

/** Stagger the shoulders of broadleaf crowns. Low resolution ellipsoids
 * have two identical rings, so the original side walls are vertical. Keep
 * the same ring addresses for distant indices and the same branch centre.
 * @param {Float32Array | Float64Array} vertices
 * @param {number} first First component of the top pole
 * @param {number} lon
 */
function shapeBranchCrown(vertices, first, lon) {
  const stride = (lon+1)*11, bottom = first+3*stride;
  const x = (vertices[first]+vertices[bottom])*.5;
  const y = (vertices[first+1]+vertices[bottom+1])*.5;
  const z = (vertices[first+2]+vertices[bottom+2])*.5;
  const ry = vertices[first+1]-y;
  if (ry < .38 || ry > 8) return;
  const phase = x*2.73-z*1.26+y*1.43;
  const heading = Math.sin(phase)*Math.PI, c=Math.cos(heading), s=Math.sin(heading);
  const warm = .5+.5*Math.sin(x*.285+z*.197);
  const radius = Math.hypot(vertices[first+stride]-x, vertices[first+stride+2]-z);
  const tall = Math.min(1,ry/Math.max(radius,.01));
  const lean = radius*(.12+.14*Math.sin(phase*1.4));
  for (let j=0;j<4;j++) {
    const pole = j===0 || j===3;
    const upper = j<2;
    const twist = (upper ? .24 : -.19)*TAU/lon;
    const ca = Math.cos(twist), sa = Math.sin(twist);
    const offset = lean*[1,.67,-.12,-.28][j];
    for (let i=0;i<=lon;i++) {
      const at=first+j*stride+i*11;
      const u=vertices[at]-x, v=vertices[at+2]-z;
      const angle = (i%lon)*TAU/lon+twist;
      const tilt = .16*Math.sin(angle+phase)+.073*Math.cos(angle*2-phase);
      const spread = 1+.094*Math.cos(2*angle+phase)+.055*Math.cos(3*angle-2*phase);
      const f = (upper ? .82+.13*(1-tall) : 1.11)*spread;
      const t = pole ? (upper ? .95 : -.88) : (upper ? .55 : -.26)+tilt;
      vertices[at]   = x+offset*c+(u*ca-v*sa)*f;
      vertices[at+1] = y+ry*t;
      vertices[at+2] = z+offset*s+(v*ca+u*sa)*f;
      const nx = vertices[at+3], ny = vertices[at+4]+(pole ? 0 : .13+tilt*.63), nz=vertices[at+5];
      const inv = 1/Math.max(1e-6,Math.hypot(nx,ny,nz));
      vertices[at+3] = (nx*ca-nz*sa)*inv;
      vertices[at+4] = ny*inv;
      vertices[at+5] = (nz*ca+nx*sa)*inv;
      // Adjacent trees share a continuous band of warm or shaded foliage.
      vertices[at+6] = Math.min(1,vertices[at+6]*(.93+.23*warm+.062*t));
      vertices[at+7] = Math.min(1,vertices[at+7]*(.99+.084*warm-.015*t));
      vertices[at+8] = Math.min(1,vertices[at+8]*(1.02-.17*warm-.064*t));
    }
  }
}

/** Reuse the open side of a fork for a small overlapping crown on tall trees.
 * Work on the final vertex stream so deferred and immediate emitters agree.
 * @param {SceneShape} out
 * @param {{start:number,lon:number,lat:number}[]} rings
 */
function fillTallForks(out,rings) {
  const count = rings.length;
  for (let i=0;i<count-2;i++) {
    const tree = rings[i], left = rings[i+1], right = rings[i+2];
    if (tree.lon!==7 || tree.lat!==3 || left.lon!==5 || left.lat!==3 || right.lon!==5 || right.lat!==3 ||
        left.start!==tree.start+32 || right.start!==left.start+24) continue;
    const v=out.vertices, at=tree.start*11, edge=at+8*11, base=at+24*11;
    const x=(v[at]+v[base])*.5,y=(v[at+1]+v[base+1])*.5,z=(v[at+2]+v[base+2])*.5;
    const h=v[at+1]-y, r=Math.hypot(v[edge]-x,v[edge+2]-z);
    if (h<1.1 || h<r*.91 || r<.65 || v[at+7]<v[at+6]) continue;
    const l=left.start*11,b=right.start*11;
    const angle=Math.atan2(2*z-v[l+2]-v[b+2],2*x-v[l]-v[b])+.45*Math.cos(x+z);
    const c=Math.cos(angle),s=Math.sin(angle);
    const color=[v[at+6]*.96,v[at+7]*.96,v[at+8]*1.01];
    emitSoftPuff(out,[x+c*r*.91,y+h*.22,z+s*r*.91],[r*.84,h*.52,r*.72],
      [x,y,z],y,h,color,5,4,.19*c,angle);
    i+=2;
  }
}

/**
 * Replace lone spherical mountain/lollipop crowns with multi-hue sculpted cloud clusters
 * and reconstruct floating palm triangles into solid arched fronds.
 * @param {(SceneShape | import('../core/shape.js').Shape) & { lodEllipsoids?: Array<{ start: number, lon: number, lat: number }> }} source
 * @param {boolean} [consume] Exclusive scene upload may overwrite its input.
 * @param {boolean} [branchCrowns] Sculpt low-poly tree masses during native scene upload.
 */
export function sculptFoliageShape(source, consume = false, branchCrowns = false) {
  /** @type {Array<{ start: number, lon: number, lat: number }>} */
  const keptLods = [];
  const verts = source.vertices;
  const indices = source.indices;
  const rings = source.lodEllipsoids ?? [];

  // Only centres in this cell or one of its eight neighbours can be
  // within the original 3.8 m exclusion radius. Keep the exact final test.
  /** @type {Map<number, number[]>} */
  const deciduousCores = new Map();
  for (const ring of rings) {
    if ((ring.lon === 8 && ring.lat === 5) || (ring.lon === 11 && ring.lat === 7)) {
      const count = (ring.lon + 1) * (ring.lat + 1);
      const { cx, cz } = measureRange(verts, ring.start, ring.start + count);
      const key = streetCell(cx,cz);
      const bucket = deciduousCores.get(key);
      if (bucket) bucket.push(cx,cz);
      else deciduousCores.set(key,[cx,cz]);
    }
  }
  /** @param {number} cx @param {number} cz */
  function nearDeciduous(cx,cz) {
    const left = Math.floor((cx-3.8)/ROAD_CELL), right = Math.floor((cx+3.8)/ROAD_CELL);
    const top = Math.floor((cz-3.8)/ROAD_CELL), bottom = Math.floor((cz+3.8)/ROAD_CELL);
    for (let x=left;x<=right;x++) for (let z=top;z<=bottom;z++) {
      const points = deciduousCores.get(streetCell(x*ROAD_CELL,z*ROAD_CELL));
      if (!points) continue;
      for (let i=0;i<points.length;i+=2) {
        const ox = cx-points[i], oz = cz-points[i+1];
        if (ox*ox + oz*oz < 14.44) return true;
      }
    }
    return false;
  }

  /** @type {Map<number, { start: number, end: number, lon: number, lat: number, cx: number, cy: number, cz: number, rx: number, ry: number, rz: number, color: number[] }>} */
  const targetsByStart = new Map();
  const vertexCount = verts.length / 11;
  const replacedVertex = new Uint8Array(vertexCount);
  /** @type {Array<{start: number, lon: number, lat: number, minY: number, spanY: number}>} */
  const kept = [];

  for (const ring of rings) {
    const count = (ring.lon + 1) * (ring.lat + 1);
    const end = ring.start + count;
    const p0 = ring.start * 11;
    const rCol = verts[p0 + 6], gCol = verts[p0 + 7], bCol = verts[p0 + 8];
    const isStandaloneShape = (ring.lon === 7 && ring.lat === 4) || (ring.lon === 6 && ring.lat === 3);

    let minY = 0, spanY = 0;
    if (gCol > rCol + 0.025) {
      const { cx, cy, cz, rx, ry, rz } = measureRange(verts, ring.start, end);
      const minExt = Math.max(0.001, Math.min(rx, ry, rz));
      const maxExt = Math.max(rx, ry, rz);
      if (isStandaloneShape && rx >= 0.42 && maxExt / minExt < 1.48 && !nearDeciduous(cx,cz)) {
        const info = {
          start: ring.start, end, lon: ring.lon, lat: ring.lat,
          cx, cy, cz, rx, ry, rz, color: [rCol, gCol, bCol],
        };
        targetsByStart.set(ring.start, info);
        replacedVertex.fill(1, ring.start, end);
        continue;
      }
      if (ry >= 0.38 && ry < 8.0) {
        minY = cy - ry;
        spanY = Math.max(0.25, ry * 2);
      }
    }
    kept.push({ start:ring.start, lon:ring.lon, lat:ring.lat, minY, spanY });
  }

  // Detect and extract palm frond segment pairs for solid arched reconstruction.
  const skipTriangle = new Uint8Array(indices.length / 3);
  /** @type {Array<{ a: number[], b: number[], wR: number[], wL: number[] }>} */
  const palmSegs = [];

  for (let i = 0; i + 5 < indices.length; i += 3) {
    const i0 = indices[i], i1 = indices[i + 1], i2 = indices[i + 2];
    const j0 = indices[i + 3], j1 = indices[i + 4], j2 = indices[i + 5];
    if (replacedVertex[i0] || replacedVertex[j0]) continue;
    const firstNormal = i0 * 11 + 3;
    if (Math.abs(verts[firstNormal] - 0.07) > 0.02 || verts[firstNormal + 1] < 0.90) continue;
    const nextNormalX = verts[j0 * 11 + 3];

    const a0 = readVec3(verts, i0, 0), b0 = readVec3(verts, i1, 0), w0 = readVec3(verts, i2, 0);
    const a1 = readVec3(verts, j0, 0), b1 = readVec3(verts, j1, 0), w1 = readVec3(verts, j2, 0);

    const isEmitPalmPair = Math.abs(nextNormalX + 0.13) < 0.02 && distSq3(a0, b1) < 1e-8 && distSq3(b0, a1) < 1e-8;
    const isGatePalmPair = Math.abs(nextNormalX - 0.07) < 0.02 && distSq3(a0, a1) < 1e-8 && distSq3(b0, b1) < 1e-8;
    if (isEmitPalmPair || isGatePalmPair) {
      palmSegs.push({
        a: a0,
        b: b0,
        wR: isEmitPalmPair ? w0 : w1,
        wL: isEmitPalmPair ? w1 : w0,
      });
      skipTriangle[i/3] = skipTriangle[i/3 + 1] = 1;
      i += 3;
    }
  }

  const out = Object.assign(consume && source instanceof SceneShape ? source : new SceneShape(), { lodEllipsoids: keptLods });
  const remap = new Uint32Array(vertexCount);
  // No more than four triangles per palm segment and three ellipsoids per
  // replacement crown. Keep binary64 until the existing cell packing pass.
  const extra = palmSegs.length * 4 * 3 + targetsByStart.size * (8 * 5 + 7 * 4 + 6 * 4);
  const prefix = out === source ? out.vertices : out.resizeVertices(vertexCount, vertexCount + extra);
  let copiedVertices = 0;
  const copyVertex = (/** @type {number} */ oldIdx) => {
    const mapped = remap[oldIdx];
    if (mapped) return mapped - 1;
    const next = copiedVertices++;
    const base = oldIdx * 11;
    const dest = out === source ? base : next * 11;
    if (out !== source) for (let k = 0; k < 11; k++) prefix[dest + k] = verts[base + k];
    remap[oldIdx] = next + 1;
    return next;
  };

  for (const ring of kept) {
    const newStart = copiedVertices;
    const count = (ring.lon + 1) * (ring.lat + 1);
    // A ring occupies a contiguous vertex range. Map and shade it as a
    // run, without allocating a reference to its gradient at every vertex.
    if (out !== source) {
      for (let v = 0; v < count; v++) copyVertex(ring.start + v);
    } else {
      for (let v = 0; v < count; v++) remap[ring.start+v] = ++copiedVertices;
    }
    if (ring.spanY) {
      const first = (out === source ? ring.start : newStart) * 11;
      if (branchCrowns && ring.lat === 3 && (ring.lon === 7 || ring.lon === 5)) {
        shapeBranchCrown(prefix, first, ring.lon);
      }
      for (let p=first,end=first+count*11; p<end; p+=11) {
        const t = Math.max(0, Math.min(1, (prefix[p+1] - ring.minY) / ring.spanY));
        prefix[p+6] = Math.min(1, prefix[p+6] * (0.76 + 0.34 * t));
        prefix[p+7] = Math.min(1, prefix[p+7] * (0.82 + 0.26 * t));
        prefix[p+8] = Math.min(1, prefix[p+8] * (0.88 + 0.06 * t));
      }
    }
    keptLods.push({ start: newStart, lon: ring.lon, lat: ring.lat });
  }

  const written = out.indices;
  let cursor = 0;
  for (let i = 0; i < indices.length; i += 3) {
    if (skipTriangle[i/3]) continue;
    const i0 = indices[i], i1 = indices[i + 1], i2 = indices[i + 2];
    if (replacedVertex[i0] && replacedVertex[i1] && replacedVertex[i2]) continue;
    // The prefix never overtakes the triangle being read.
    written[cursor++] = copyVertex(i0);
    written[cursor++] = copyVertex(i1);
    written[cursor++] = copyVertex(i2);
  }
  out.truncateIndices(cursor);
  releaseStaging(skipTriangle);
  releaseStaging(replacedVertex);
  if (out === source) permuteFoliage(prefix,remap);
  releaseStaging(remap);
  const growable = 'resizable' in prefix.buffer && prefix.buffer.resizable;
  out.resizeVertices(copiedVertices, growable ? copiedVertices : copiedVertices + extra);

  // Emit continuous arched fronds grouped by connected stem spine.
  if (palmSegs.length) {
    /** @type {typeof palmSegs} */
    let currentFrond = [palmSegs[0]];
    let frondIdx = 0;
    for (let k = 1; k < palmSegs.length; k++) {
      if (distSq3(palmSegs[k - 1].b, palmSegs[k].a) < 1e-6) {
        currentFrond.push(palmSegs[k]);
      } else {
        emitSolidPalmFrond(out, currentFrond, frondIdx++);
        currentFrond = [palmSegs[k]];
      }
    }
    emitSolidPalmFrond(out, currentFrond, frondIdx);
  }

  if (branchCrowns) fillTallForks(out,keptLods);
  for (const crown of targetsByStart.values()) {
    const seed = (((Math.round(crown.cx * 10) * 73856093) ^ (Math.round(crown.cz * 10) * 19349663)) >>> 0) || 1;
    const rand = randomSource(seed);
    const { cx, cy, cz, rx, ry, rz, color } = crown;
    const rX = rx * 0.92, rY = ry * 0.96, rZ = rz * 0.92;
    const treeCenter = [cx, cy - rY * 0.14, cz];
    const baseYaw = rand() * TAU;

    if (rX < 0.95) {
      const shrubTier = CANOPY_TIERS[seed % 3];
      const shrubCol = [
        color[0] * 0.45 + shrubTier[0] * 0.55,
        color[1] * 0.45 + shrubTier[1] * 0.55,
        color[2] * 0.45 + shrubTier[2] * 0.55,
      ];
      for (let k = 0; k < 3; k++) {
        const a = baseYaw + (k / 3) * TAU + (rand() - 0.5) * 0.45;
        const dist = k === 0 ? 0 : rX * 0.34;
        const s = k === 0 ? 0.68 : 0.54;
        const shade = k === 0 ? 1.03 : 0.94;
        emitSoftPuff(
          out,
          [cx + Math.cos(a) * dist, cy + (k === 0 ? rY * 0.12 : -rY * 0.08), cz + Math.sin(a) * dist],
          [rX * s, rY * s * 0.86, rZ * s],
          treeCenter,
          cy,
          rY,
          [Math.min(1, shrubCol[0] * shade), Math.min(1, shrubCol[1] * shade), Math.min(1, shrubCol[2] * shade)],
          5,
          3,
          (rand() - 0.5) * 0.16,
          a,
        );
      }
      continue;
    }

    const tier = pickCanopyTier(seed);
    const leaf = color.map((v,i) => v * .42 + tier[i] * .58);
    const wide = seed % 5 < 3;
    const span = wide ? 1.22 : .81, rise = wide ? .80 : 1.18;
    const dx = Math.cos(baseYaw) * rX, dz = Math.sin(baseYaw) * rZ;
    const top = [cx + dx * .22, cy + rY * .26, cz + dz * .22];
    const low = [cx - dx * .48, cy - rY * .14, cz - dz * .48];
    /** @param {number[]} p @param {number[]} radii @param {number[]} value
     * @param {number} lon @param {number} lat @param {number} yaw */
    const leafMass = (p, radii, value, lon, lat, yaw) =>
      emitSoftPuff(out,p,radii,treeCenter,cy,rY,leaf.map((v,i)=>v*value[i]),lon,lat,.08*Math.sin(yaw),yaw);
    leafMass(top, [rX * .88 * span, rY * .70 * rise, rZ * .77 * span], [1.05,1.03,.98], 7,4,baseYaw);
    leafMass(low, [rX * .66 * span, rY * .53 * rise, rZ * .60 * span], [.84,.92,.97], 6,3,baseYaw+.43);
    if (wide) {
      const branchAngle = baseYaw + 1.65;
      leafMass([cx + Math.cos(branchAngle) * rX * .63,cy - rY * .20,cz + Math.sin(branchAngle) * rZ * .63],
        [rX*.56,rY*.39,rZ*.63],[.93,.98,1.0],5,3,branchAngle);
    }
  }

  return out;
}
