// @ts-check
import assert from 'node:assert/strict';
import test from 'node:test';
import { SceneShape, Shape } from '../map-kit/src/core/shape.js';
import { buildShoreBank, buildShoreWater } from './shore.mjs';

function fixture() {
  const source = new Shape(), level = .25;
  const box = { minX: 3.2, maxX: 4.8, minZ: -6.2, maxZ: -3.8, level };
  const waterBoxes = [{ ...box, maxX: 4.16 }, { ...box, minX: 4.16 }];
  const offshore = { minX: 5, maxX: 9, minZ: -7, maxZ: -3, level: .247 };
  for (const { minX, maxX, minZ, maxZ, level: y } of [...waterBoxes, offshore]) {
    const a = [minX,y,minZ], c = [maxX,y,maxZ];
    source.triangle(a, [minX,y,maxZ], c, '#559caa');
    source.triangle(a, c, [maxX,y,minZ], '#559caa');
  }
  // The two opposite corners form a submerged diagonal, with dry land
  // on either side. Bilinear interpolation would yield different banks.
  const world = { terrainInterp: 0, terrainWest: 3, terrainNorth: -7, terrainDx: 2, terrainDz: 4,
    terrainCols: 2, terrainRows: 2, heights: [level-1,level+1,level+1,level-1], waterBoxes };
  return { source, world, level };
}

test('adjacent rectangles form one continuous gradient across the terrain diagonal', () => {
  const { source, world, level } = fixture();
  const original = source.vertices.slice();
  const { vertices: v, indices: ix } = buildShoreWater(source, world);
  assert.deepEqual(source.vertices, original);
  assert.deepEqual(v.slice(-66), original.slice(-66)); // offshore strip
  const edges = new Map();
  let area = 0;
  for (let i = 0; i < ix.length; i += 3) {
    const [a,b,c] = ix.slice(i,i+3).map(id => id * 11);
    if (v[a+1] !== level) continue;
    const size = ((v[b+2]-v[a+2])*(v[c]-v[a]) - (v[b]-v[a])*(v[c+2]-v[a+2])) / 2;
    assert.ok(size > 0);
    area += size;
    const x = ((v[a]+v[b]+v[c])/3 - 3)/2, z = ((v[a+2]+v[b+2]+v[c+2])/3 + 7)/4;
    const depth = 1 - 2 * Math.abs(x-z);
    assert.ok(x >= .1 && x <= .9 && z >= .2 && z <= .8 && depth >= 0);
    const u = (v[a+9]+v[b+9]+v[c+9])/3;
    assert.ok(Math.abs(u - (.39 + .39 * Math.max(0, 1-depth/.7))) < 1e-6);
    for (const [p,q] of [[a,b],[b,c],[c,a]]) {
      const key = [Math.min(p,q),Math.max(p,q)].join(',');
      edges.set(key, (edges.get(key) ?? 0) + (p < q ? 1 : -1));
    }
  }
  // The clipped rectangle loses two right triangles with legs .2.
  assert.ok(Math.abs(area - 8 * (.8 * .6 - .2 ** 2)) < 1e-6);
  for (const [key,count] of edges) if (count) {
    const [p,q] = key.split(',').map(Number);
    const xEdge = v[p] === v[q] && [3.2,4.8].map(Math.fround).includes(v[p]);
    const zEdge = v[p+2] === v[q+2] && [-6.2,-3.8].map(Math.fround).includes(v[p+2]);
    assert.ok(xEdge || zEdge || (v[p+9] === .78 && v[q+9] === .78), 'open edge inside water');
  }
});

test('other terrain, absent boxes and authored UVs stay untouched', () => {
  const { source, world } = fixture();
  assert.equal(buildShoreWater(source, { ...world, terrainInterp: 1 }), source);
  assert.equal(buildShoreWater(source, { ...world, waterBoxes: [] }), source);
  source.vertices[9] = .6;
  assert.equal(buildShoreWater(source, world), source);
});

test('incomplete terrain and duplicate coplanar faces fail before export', () => {
  const { source, world } = fixture();
  assert.throws(() => buildShoreWater(source, { ...world, heights: [] }), /Incomplete terrain/);
  source.indices.push(...source.indices.slice(0,6));
  assert.throws(() => buildShoreWater(source, world), /Overlapping coplanar/);
});

test('bank cuts preserve terrain, normals, UVs and closed edges across the shared diagonal', () => {
  const { world, level } = fixture(), source = new Shape();
  // The waterline intersects the shared diagonal and passes through SW.
  const elevation = (u,v) => level - .25 + u + .25*v;
  for (const [u,v] of [[0,0],[0,1],[1,1],[1,0]]) {
    source.vertex([3+2*u, elevation(u,v), -7+4*v], [.1*u,1,-.1*v], [.35,.65,.25], u,v);
  }
  source.indices.push(0,1,2,0,2,3);
  const original = source.vertices.slice(), scenery = new SceneShape();
  scenery.triangle([0,0,0], [0,0,1], [1,0,1], '#333333');
  const existing = scenery.vertices.slice();
  const land = buildShoreBank(source, world, scenery);
  assert.deepEqual(source.vertices, original);
  assert.deepEqual(source.indices, [0,1,2,0,2,3]);
  assert.deepEqual(scenery.vertices.slice(0,33), existing);
  assert.deepEqual(scenery.indices.slice(0,3), [0,1,2]);
  assert.ok(scenery.indices.slice(3).every(id => id >= 3 && id < scenery.vertices.length/11));

  const v = Float32Array.from([...land.vertices, ...scenery.vertices.slice(33)]), edges = new Map();
  const indices = land.indices.concat(scenery.indices.slice(3).map(id => id-3+land.vertices.length/11));
  let area = 0, wet = 0, dry = 0, verge = false;
  for (let i = 0; i < v.length; i += 11) {
    const [x,y,z,nx,ny,nz,r,g,b,u,w] = v.slice(i,i+11);
    assert.ok(Math.abs(x-3-2*u) < 1e-6 && Math.abs(z+7-4*w) < 1e-6);
    assert.ok(Math.abs(y-elevation(u,w)) < 1e-6);
    assert.ok(Math.abs(nx-.1*u) < 1e-6 && ny === 1 && Math.abs(nz+.1*w) < 1e-6);
    if (i < land.vertices.length) {
      assert.deepEqual([r,g,b], [.35,.65,.25].map(Math.fround));
    } else {
      assert.ok(y >= level);
      if (y === level && r > g) wet = r+g+b;
      if (y > level && r > g) dry = Math.max(dry,r+g+b);
      if (y > level && r < g) verge = true;
    }
  }
  assert.ok(wet > 0 && dry > wet && verge, 'wet soil should lighten before reaching the grassy verge');
  for (let k = 0; k < indices.length; k += 3) {
    const [a,b,c] = indices.slice(k,k+3).map(id => id*11);
    const size = ((v[b+2]-v[a+2])*(v[c]-v[a]) - (v[b]-v[a])*(v[c+2]-v[a+2])) / 2;
    assert.ok(size > 0);
    area += size;
    for (const [p,q] of [[a,b],[b,c],[c,a]]) {
      if (v[p] === v[q] && [3,5].includes(v[p])) continue;
      if (v[p+2] === v[q+2] && [-7,-3].includes(v[p+2])) continue;
      const x = v.slice(p,p+3).join(','), y = v.slice(q,q+3).join(',');
      const key = [x,y].sort().join('/');
      edges.set(key, (edges.get(key) ?? 0) + (x < y ? 1 : -1));
    }
  }
  assert.ok(Math.abs(area-8) < 1e-6);
  for (const n of edges.values()) assert.equal(n, 0, 'open edge inside bank');
});

test('bank colouring skips unsupported terrain, distant water and low dry ground', () => {
  const { world, level } = fixture(), source = new Shape(), scenery = new SceneShape();
  source.triangle([3,0,-7],[3,1,-3],[5,0,-3], '#609955');
  assert.equal(buildShoreBank(source, { ...world, terrainInterp: 1 }, scenery), source);
  assert.equal(buildShoreBank(source, { ...world, waterBoxes: [] }, scenery), source);
  const far = world.waterBoxes.map(b => ({ ...b, minX: 6, maxX: 7 }));
  assert.equal(buildShoreBank(source, { ...world, waterBoxes: far }, scenery), source);
  const dry = [{ minX: 3.1, maxX: 3.3, minZ: -4, maxZ: -3.2, level }];
  assert.equal(buildShoreBank(source, { ...world, waterBoxes: dry }, scenery), source);
  for (let i = 1; i < source.vertices.length; i += 11) source.vertices[i] = level + .05;
  assert.equal(buildShoreBank(source, world, scenery), source);
  assert.equal(scenery.vertices.length, 0);
  assert.equal(scenery.indices.length, 0);
});
