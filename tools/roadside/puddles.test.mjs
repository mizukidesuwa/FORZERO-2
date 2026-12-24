// @ts-check
import assert from 'node:assert/strict';
import test from 'node:test';
import { ROAD_Y, TAU, UP } from '../map-kit/src/core/math.js';
import { Shape } from '../map-kit/src/core/shape.js';
import { expandPuddleOuterRing } from './puddles.mjs';

const STRIDE = 11;
const SEGMENTS = 12;
const VERTS_PER_SECTOR = 9;
const VERTS_PER_PUDDLE = SEGMENTS * VERTS_PER_SECTOR;

function buildSyntheticPuddles(sites, sampleElevation, roadY = ROAD_Y, outerOverrides = null) {
  const shape = new Shape();
  for (let p = 0; p < sites.length; p++) {
    const { x, z, r } = sites[p];
    const vertex = (dx, dz, offset = 0) => [x + dx, sampleElevation(x + dx, z + dz, 'test') + roadY + 0.007 + offset, z + dz];
    const center = vertex(0, 0, 0.001);
    const tone = '#4c5960';
    const inner = [];
    const outer = [];
    for (let i = 0; i < SEGMENTS; i++) {
      const a = (i * TAU) / SEGMENTS;
      const ca = Math.cos(a);
      const sa = Math.sin(a);
      const organic = 0.86 + 0.12 * Math.sin(i * 2.1 + x * 0.45) + 0.06 * Math.cos(i * 3.4 - z * 0.35);
      const ir = r * organic;
      const or = outerOverrides?.[p]?.[i] ?? (ir + 0.26);
      const ou = or / r;
      inner.push({ p: vertex(ca * ir, sa * ir, 0.001), uv: [ca * organic, sa * organic] });
      outer.push({ p: vertex(ca * or, sa * or, 0), uv: [ca * ou, sa * ou] });
    }
    const pushTri = (a, b, c, uvA, uvB, uvC) => {
      shape.triangle(a, b, c, tone, UP, [uvA, uvB, uvC]);
    };
    for (let i = 0; i < SEGMENTS; i++) {
      const next = (i + 1) % SEGMENTS;
      const i0 = inner[i];
      const i1 = inner[next];
      const o0 = outer[i];
      const o1 = outer[next];
      pushTri(center, i1.p, i0.p, [0, 0], i1.uv, i0.uv);
      pushTri(i0.p, i1.p, o1.p, i0.uv, i1.uv, o1.uv);
      pushTri(i0.p, o1.p, o0.p, i0.uv, o1.uv, o0.uv);
    }
  }
  return shape;
}

function pointToSegmentDist2D(px, pz, ax, az, bx, bz) {
  const abx = bx - ax;
  const abz = bz - az;
  const len2 = abx * abx + abz * abz;
  const t = len2 > 0 ? Math.max(0, Math.min(1, ((px - ax) * abx + (pz - az) * abz) / len2)) : 0;
  return Math.hypot(px - (ax + abx * t), pz - (az + abz * t));
}

function outerSlots(p, i) {
  const base = p * VERTS_PER_PUDDLE;
  const prev = (i + SEGMENTS - 1) % SEGMENTS;
  return [
    base + i * VERTS_PER_SECTOR + 8,
    base + prev * VERTS_PER_SECTOR + 5,
    base + prev * VERTS_PER_SECTOR + 7,
  ];
}

test('expandPuddleOuterRing preserves counts, topology, inner/center verts, and expands clipped rim', () => {
  // Choose radii large enough (like real maps) so ir + 0.26 falls below 1.08 * r on organic troughs.
  const sites = [
    { x: 12.5, z: -34.2, r: 2.8, r2: 2.8 * 2.8 },
    { x: -45.0, z: 18.7, r2: 3.4 * 3.4 }, // exercise r2-only site
  ];
  const elev = (x, z) => 0.15 * Math.sin(x * 0.11) + 0.08 * Math.cos(z * 0.17);
  const overrides = [
    null,
    Array.from({ length: SEGMENTS }, (_, i) => (i === 2 ? 3.4 * 1.18 : (i === 5 ? 3.4 * 1.12 : 3.4 * 0.92))),
  ];
  const normalizedSites = sites.map(s => ({ ...s, r: s.r ?? Math.sqrt(s.r2) }));
  const puddles = buildSyntheticPuddles(normalizedSites, elev, ROAD_Y, overrides);

  const origV = puddles.vertices.slice();
  const origI = puddles.indices.slice();

  const stats = expandPuddleOuterRing(puddles, sites, 'test', 1.12, elev, ROAD_Y);
  assert.ok(stats.expandedVertices > 0, 'Expected at least one expanded outer vertex');
  assert.ok(stats.unchangedVertices >= 2, 'Expected wide vertices (1.18*r and 1.12*r) to stay untouched');

  // Counts and indices unchanged.
  assert.equal(puddles.vertices.length, origV.length);
  assert.deepEqual(puddles.indices, origI);

  // No NaN anywhere.
  for (let k = 0; k < puddles.vertices.length; k++) {
    assert.ok(Number.isFinite(puddles.vertices[k]), `Non-finite float at index ${k}`);
  }

  for (let p = 0; p < sites.length; p++) {
    const site = sites[p];
    const r = site.r ?? Math.sqrt(site.r2);
    const base = p * VERTS_PER_PUDDLE;

    // Center & inner ring vertices must be bit-for-bit unchanged.
    for (let i = 0; i < SEGMENTS; i++) {
      const sBase = base + i * VERTS_PER_SECTOR;
      const untouchedSlots = [0, 1, 2, 3, 4, 6];
      for (const local of untouchedSlots) {
        const o = (sBase + local) * STRIDE;
        for (let f = 0; f < STRIDE; f++) {
          assert.ok(
            Object.is(puddles.vertices[o + f], origV[o + f]),
            `Center/inner float changed at puddle ${p} sector ${i} vert ${local} field ${f}`,
          );
        }
      }
    }

    // Check shared outer vertex consistency, normals/RGB untouched, and wide vertices untouched.
    const outerXZ = [];
    const outerUV = [];
    for (let i = 0; i < SEGMENTS; i++) {
      const slots = outerSlots(p, i);
      const o0 = slots[0] * STRIDE;
      for (const slot of slots) {
        const ok = slot * STRIDE;
        for (let f = 0; f < STRIDE; f++) {
          assert.equal(puddles.vertices[ok + f], puddles.vertices[o0 + f], `Shared outer[${i}] mismatch on field ${f}`);
        }
        // Normal (3..5) and RGB (6..8) must remain bit-for-bit unchanged.
        for (let f = 3; f <= 8; f++) {
          assert.ok(Object.is(puddles.vertices[ok + f], origV[ok + f]), `Normal/RGB altered at outer[${i}]`);
        }
      }

      const origOr = Math.hypot(origV[o0] - site.x, origV[o0 + 2] - site.z);
      if (origOr >= 1.12 * r) {
        for (let f = 0; f < STRIDE; f++) {
          assert.ok(Object.is(puddles.vertices[o0 + f], origV[o0 + f]), `Wide outer[${i}] should stay untouched`);
        }
      } else {
        const newOr = Math.hypot(puddles.vertices[o0] - site.x, puddles.vertices[o0 + 2] - site.z);
        assert.ok(Math.abs(newOr - 1.12 * r) < 1e-12, `Expected expanded radius ${1.12 * r}, got ${newOr}`);
        const expectedY = elev(puddles.vertices[o0], puddles.vertices[o0 + 2], 'test') + ROAD_Y + 0.007;
        assert.ok(Math.abs(puddles.vertices[o0 + 1] - expectedY) < 1e-12, 'Unexpected outer Y elevation');
      }

      outerXZ.push([puddles.vertices[o0], puddles.vertices[o0 + 2]]);
      outerUV.push([puddles.vertices[o0 + 9], puddles.vertices[o0 + 10]]);
    }

    // Every outer boundary segment must clear 1.08 * r in XZ and 1.08 in UV.
    for (let i = 0; i < SEGMENTS; i++) {
      const next = (i + 1) % SEGMENTS;
      const dXZ = pointToSegmentDist2D(site.x, site.z, outerXZ[i][0], outerXZ[i][1], outerXZ[next][0], outerXZ[next][1]);
      const dUV = pointToSegmentDist2D(0, 0, outerUV[i][0], outerUV[i][1], outerUV[next][0], outerUV[next][1]);
      assert.ok(dXZ >= 1.08 * r, `XZ segment ${i} too close: ${dXZ} < ${1.08 * r}`);
      assert.ok(dUV >= 1.08, `UV segment ${i} too close: ${dUV} < 1.08`);
    }

    // Verify no flipped winding and no degenerate triangles.
    const triCount = VERTS_PER_PUDDLE / 3;
    for (let t = 0; t < triCount; t++) {
      const i0 = puddles.indices[base + t * 3] * STRIDE;
      const i1 = puddles.indices[base + t * 3 + 1] * STRIDE;
      const i2 = puddles.indices[base + t * 3 + 2] * STRIDE;
      const ax = puddles.vertices[i1] - puddles.vertices[i0];
      const ay = puddles.vertices[i1 + 1] - puddles.vertices[i0 + 1];
      const az = puddles.vertices[i1 + 2] - puddles.vertices[i0 + 2];
      const bx = puddles.vertices[i2] - puddles.vertices[i0];
      const by = puddles.vertices[i2 + 1] - puddles.vertices[i0 + 1];
      const bz = puddles.vertices[i2 + 2] - puddles.vertices[i0 + 2];
      const cy = az * bx - ax * bz;
      assert.ok(cy > 1e-6, `Triangle ${t} flipped or degenerate in puddle ${p}: cy=${cy}`);
    }
  }
});

test('tai-tam-tuk lift applies once at expanded XZ coordinates', () => {
  const sites = [{ x: 0, z: 0, r: 3.0, r2: 9.0 }];
  const elev = (x, z) => 0.05 * x + 0.02 * z;
  const puddles = buildSyntheticPuddles(sites, elev, ROAD_Y);
  const surfaceKindAt = (x, z) => (Math.hypot(x, z) > 3.25 ? 'paved' : 'grass');

  expandPuddleOuterRing(puddles, sites, 'tai-tam-tuk', 1.12, elev, ROAD_Y);
  const v = puddles.vertices;
  for (let i = 0; i < v.length; i += STRIDE) {
    v[i + 1] += surfaceKindAt(v[i], v[i + 2]) === 'paved' ? 0.012 : 0.005;
  }

  for (let i = 0; i < SEGMENTS; i++) {
    const o0 = outerSlots(0, i)[0] * STRIDE;
    const x = v[o0];
    const z = v[o0 + 2];
    const expectedLift = surfaceKindAt(x, z) === 'paved' ? 0.012 : 0.005;
    const expectedY = elev(x, z) + ROAD_Y + 0.007 + expectedLift;
    assert.ok(Math.abs(v[o0 + 1] - expectedY) < 1e-12, `outer[${i}] lift mismatch: got ${v[o0 + 1]}, expected ${expectedY}`);
  }
});

test('expandPuddleOuterRing throws on mismatched shared outer vertices or bad float count', () => {
  const sites = [{ x: 0, z: 0, r: 2.0, r2: 4.0 }];
  const elev = () => 0;
  const puddles = buildSyntheticPuddles(sites, elev, ROAD_Y);

  const badLen = { vertices: puddles.vertices.slice(0, puddles.vertices.length - 11) };
  assert.throws(() => expandPuddleOuterRing(badLen, sites, 'test', 1.12, elev, ROAD_Y));

  const slots = outerSlots(0, 0);
  puddles.vertices[slots[1] * STRIDE] += 0.01;
  assert.throws(() => expandPuddleOuterRing(puddles, sites, 'test', 1.12, elev, ROAD_Y));
});
