// @ts-check
import { UP, mix, rgb } from '../map-kit/src/core/math.js';
import { Shape } from '../map-kit/src/core/shape.js';

// world.frag.glsl: even the wind-driven broad wave stays below the start
// of the colour ramp at depth, and the brightest edge never reaches foam.
const DEEP = .39, BANK = .78, DEPTH = .70;

// Clip a convex polygon in terrain XYZ. Interpolate each shared edge from
// its lower endpoint, so opposite windings give identical intersections.
function clip(points, axis, plane, above) {
  const out = [];
  for (let i = 0; i < points.length; ++i) {
    const a = points[i], b = points[(i + 1) % points.length];
    const da = a[axis] - plane, db = b[axis] - plane;
    if (above ? da >= 0 : da <= 0) out.push(a);
    if (da * db < 0) {
      const [lo, hi] = da < db ? [a, b] : [b, a];
      const t = (plane - lo[axis]) / (hi[axis] - lo[axis]);
      const p = lo.map((v, j) => v + t * (hi[j] - v));
      p[axis] = plane;
      out.push(p);
    }
  }
  return out;
}

// Colour only the exposed margin of the package terrain. Keep the waterline
// at the true elevation. The upper limit varies over the original grid, so a
// gentle bank has a broader, less regular strip than a steep rock face.
export function buildShoreBank(source, world, scenery) {
  const { terrainInterp, waterBoxes } = world;
  if (terrainInterp !== 0 || !waterBoxes?.length) return source;
  const { vertices: v, indices: ix } = source;
  const wet = rgb('#52473e'), dry = rgb('#998260'), verge = rgb('#748353');
  const mesh = new Shape(), bank = new Map();
  const key = i => Math.fround(v[i]) + ',' + Math.fround(v[i+2]);
  // Restrict the blend to triangles touching a real shoreline and their
  // shared corners. A low but entirely dry inland flat keeps its own colour.
  for (let k = 0; k < ix.length; k += 3) {
    const a = ix[k]*11, b = ix[k+1]*11, c = ix[k+2]*11;
    const low = Math.min(v[a+1],v[b+1],v[c+1]), high = Math.max(v[a+1],v[b+1],v[c+1]);
    for (const { minX, maxX, minZ, maxZ, level } of waterBoxes) {
      if (low >= level || high < level) continue;
      if (Math.max(v[a],v[b],v[c]) <= minX || Math.min(v[a],v[b],v[c]) >= maxX ||
          Math.max(v[a+2],v[b+2],v[c+2]) <= minZ || Math.min(v[a+2],v[b+2],v[c+2]) >= maxZ) continue;
      // A box can overlap the triangle bounds but cover only its dry side.
      let inside = [a,b,c].map(i => Array.from(v.slice(i,i+3)));
      inside = clip(clip(inside,0,minX,true),0,maxX,false);
      inside = clip(clip(inside,2,minZ,true),2,maxZ,false);
      if (!inside.some(p => p[1] < level) || !inside.some(p => p[1] >= level)) continue;
      for (const i of [a,b,c]) bank.set(key(i), level);
    }
  }
  if (!bank.size) return source;

  const original = new Map();
  for (let k = 0; k < ix.length; k += 3) {
    const ids = [ix[k]*11, ix[k+1]*11, ix[k+2]*11];
    const levels = ids.map(i => bank.get(key(i)));
    const level = levels.find(h => h !== undefined);
    if (level === undefined || ids.every(i => v[i+1] < level) ||
        ids.every((i,j) => levels[j] === undefined || v[i+1] >= level + .50)) {
      for (const i of ids) {
        if (!original.has(i)) {
          original.set(i, mesh.vertices.length / 11);
          mesh.vertices.push(...v.slice(i,i+11));
        }
        mesh.indices.push(original.get(i));
      }
      continue;
    }
    // Interpolate the complete vertex, including the source normals and UV.
    // The last two channels are signed distances to the dry and turf cuts.
    let points = ids.map(i => {
      const p = Array.from(v.slice(i,i+11));
      const width = .38 + .07*Math.sin(.41*p[0]+.26*p[2]) + .05*Math.sin(.63*p[2]-.15*p[0]);
      return [...p, p[1]-level-width*.36, p[1]-level-width];
    });
    const corners = new Map();
    function emit(poly, sink) {
      if (poly.length < 3) return;
      const face = poly.map(p => {
        const [x,y,z] = p, id = (sink === mesh ? 'g' : 's') + x + ',' + y + ',' + z;
        if (!corners.has(id)) {
          const h = (y-level) / ((y-level) - p[12]);
          const color = sink === mesh ? p.slice(6,9) : dry.map((d,i) => h < .36
            ? mix(wet[i],d,h/.36) : mix(d,verge[i],(h-.36)/.64));
          corners.set(id, sink.vertex([x,y,z],p.slice(3,6),color,p[9],p[10]));
        }
        return corners.get(id);
      });
      for (let i = 2; i < face.length; ++i) sink.indices.push(face[0],face[i-1],face[i]);
    }
    for (const [axis,plane] of [[1,level],[11,0],[12,0]]) {
      // Move the two exposed strips to solid scenery. The terrain shader
      // restores grass colour even when the shore vertices are bare soil.
      if (points.some(p => p[axis] < plane)) emit(clip(points,axis,plane,false),axis === 1 ? mesh : scenery);
      points = clip(points, axis, plane, true);
    }
    emit(points, mesh);
  }
  return mesh;
}

/**
 * Replace unpainted package water rectangles in the official scene export.
 * Read the same NW-SE terrain triangles as map-package-scene.js. Leave
 * authored UVs, other terrain formats and the offshore strips alone.
 */
export function buildShoreWater(source, world) {
  const { terrainInterp, waterBoxes, terrainWest, terrainNorth, terrainDx, terrainDz,
    terrainCols, terrainRows, heights } = world;
  if (terrainInterp !== 0 || !waterBoxes?.length) return source;
  const { vertices: v, indices: ix } = source;
  if (ix.length % 6) return source;
  for (let i = 0; i < v.length; i += 11) if (v[i+9] || v[i+10]) return source;
  if (terrainCols < 2 || terrainRows < 2 || heights?.length !== terrainCols * terrainRows)
    throw new Error('Incomplete terrain for water rectangles');

  const mesh = new Shape(), shared = new Map();
  const grid = (i, j) => [terrainWest + i * terrainDx, heights[j * terrainCols + i], terrainNorth + j * terrainDz];
  function emit(poly, level, tint) {
    if (poly.length < 3) return;
    const ids = poly.map(([x, h, z]) => {
      x = Math.fround(x);
      z = Math.fround(z);
      const key = `${x},${level},${z}`;
      if (!shared.has(key)) {
        const u = DEEP + (BANK - DEEP) * Math.max(0, 1 - (level - h) / DEPTH);
        shared.set(key, mesh.vertex([x, level, z], UP, tint, u, 0));
      }
      return shared.get(key);
    });
    for (let i = 2; i < ids.length; ++i) {
      const [a, b, c] = [ids[0], ids[i-1], ids[i]].map(id => id * 11);
      const p = mesh.vertices;
      const twiceArea = (p[b+2]-p[a+2])*(p[c]-p[a]) - (p[b]-p[a])*(p[c+2]-p[a+2]);
      if (twiceArea > 0) mesh.indices.push(ids[0], ids[i-1], ids[i]);
    }
  }

  const replaced = [];
  for (let k = 0; k < ix.length; k += 6) {
    // Each package rectangle is two triangles (NW,SW,SE), (NW,SE,NE).
    const a = ix[k] * 11, c = ix[k+2] * 11;
    const matches = (i, x, z) => {
      const p = ix[k+i] * 11;
      return v[p] === x && v[p+1] === v[a+1] && v[p+2] === z;
    };
    if (!matches(1, v[a], v[c+2]) || !matches(2, v[c], v[c+2]) ||
        !matches(3, v[a], v[a+2]) || !matches(4, v[c], v[c+2]) || !matches(5, v[c], v[a+2])) return source;
    const box = waterBoxes.find(b => b.minX === v[a] && b.minZ === v[a+2] &&
      b.maxX === v[c] && b.maxZ === v[c+2] && b.level === v[a+1]);
    if (!box) {
      for (const id of ix.slice(k, k + 6)) {
        mesh.indices.push(mesh.vertices.length / 11);
        mesh.vertices.push(...v.slice(id * 11, id * 11 + 11));
      }
      continue;
    }
    const { minX, minZ, maxX, maxZ, level } = box;
    if (replaced.some(b => b.level === level && b.minX < maxX && b.maxX > minX && b.minZ < maxZ && b.maxZ > minZ))
      throw new Error('Overlapping coplanar water rectangles');
    replaced.push(box);
    const tint = v.slice(a+6, a+9), bed = level - DEPTH;
    function cut(triangle) {
      if (triangle.every(p => p[1] >= level)) return;
      let wet = clip(triangle, 1, level, false);
      wet = clip(clip(wet, 0, minX, true), 0, maxX, false);
      wet = clip(clip(wet, 2, minZ, true), 2, maxZ, false);
      // Split exactly at the bottom of the gradient. UV is affine within
      // each piece, independent of the diagonals chosen to triangulate it.
      if (wet.some(p => p[1] > bed)) emit(clip(wet, 1, bed, true), level, tint);
      emit(clip(wet, 1, bed, false), level, tint);
    }
    for (let j = 0; j < terrainRows - 1; ++j) {
      const z = terrainNorth + j * terrainDz;
      if (z >= maxZ || z + terrainDz <= minZ) continue;
      for (let i = 0; i < terrainCols - 1; ++i) {
        const x = terrainWest + i * terrainDx;
        if (x >= maxX || x + terrainDx <= minX) continue;
        const nw = grid(i,j), se = grid(i+1,j+1);
        cut([nw, grid(i,j+1), se]);
        cut([nw, se, grid(i+1,j)]);
      }
    }
  }
  return replaced.length && mesh.indices.length ? mesh : source;
}
