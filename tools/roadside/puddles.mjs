// @ts-check
import assert from 'node:assert/strict';
import { ROAD_Y, TAU } from '../map-kit/src/core/math.js';
import { rideElevation } from '../map-kit/src/world/query.js';

const STRIDE = 11;
const SEGMENTS = 12;
const VERTS_PER_SECTOR = 9; // 3 unshared triangles per sector
const VERTS_PER_PUDDLE = SEGMENTS * VERTS_PER_SECTOR; // 108
const PUDDLE_Y_OFFSET = 0.007;
const SHARED_EPS = 1e-5;

/**
 * Expand any rain_puddles outer-ring vertices that fall short of `minOuterRatio * r`
 * so the support ring always clears the puddle shader fade radius (`1.08`).
 *
 * Mutates `puddles.vertices` in place without changing vertex count, index count,
 * topology, normals, colors, or inner/center vertices. Does NOT apply map-specific
 * surface lifts (e.g. tai-tam-tuk), which must run afterward at the final XZ.
 *
 * @param {{ vertices: number[] | Float32Array }} puddles
 * @param {readonly { x: number, z: number, r?: number, r2?: number }[]} sites
 * @param {string} mapId
 * @param {number} [minOuterRatio=1.12]
 * @param {(x: number, z: number, campus: string) => number} [sampleElevation=rideElevation]
 * @param {number} [roadY=ROAD_Y]
 * @returns {{ puddleCount: number, expandedVertices: number, unchangedVertices: number, maxExpansion: number }}
 */
export function expandPuddleOuterRing(
  puddles,
  sites,
  mapId,
  minOuterRatio = 1.12,
  sampleElevation = rideElevation,
  roadY = ROAD_Y,
) {
  assert.ok(puddles && puddles.vertices, 'expandPuddleOuterRing: missing puddles.vertices');
  assert.ok(Array.isArray(sites), 'expandPuddleOuterRing: sites must be an array');
  assert.ok(Number.isFinite(minOuterRatio) && minOuterRatio > 0, `Invalid minOuterRatio: ${minOuterRatio}`);

  const v = puddles.vertices;
  const expectedLength = sites.length * VERTS_PER_PUDDLE * STRIDE;
  assert.equal(
    v.length,
    expectedLength,
    `Unexpected rain_puddles vertex float length for ${mapId}: got ${v.length}, expected ${expectedLength}`,
  );

  let expandedVertices = 0;
  let unchangedVertices = 0;
  let maxExpansion = 0;

  for (let p = 0; p < sites.length; p++) {
    const site = sites[p];
    const r = site.r ?? Math.sqrt(site.r2 ?? NaN);
    assert.ok(Number.isFinite(site.x) && Number.isFinite(site.z), `Invalid puddle center at index ${p}`);
    assert.ok(Number.isFinite(r) && r > 0, `Invalid puddle radius at index ${p}: ${r}`);

    const base = p * VERTS_PER_PUDDLE;
    const minOr = r * minOuterRatio;

    for (let i = 0; i < SEGMENTS; i++) {
      const prev = (i + SEGMENTS - 1) % SEGMENTS;
      const slots = [
        base + i * VERTS_PER_SECTOR + 8,    // sector i, tri 2, vert 2 (outer[i])
        base + prev * VERTS_PER_SECTOR + 5, // sector prev, tri 1, vert 2 (outer[next])
        base + prev * VERTS_PER_SECTOR + 7, // sector prev, tri 2, vert 1 (outer[next])
      ];

      const o0 = slots[0] * STRIDE;
      const vx = v[o0];
      const vz = v[o0 + 2];
      const vu = v[o0 + 9];
      const vv = v[o0 + 10];

      for (let k = 1; k < slots.length; k++) {
        const ok = slots[k] * STRIDE;
        assert.ok(
          Math.abs(v[ok] - vx) <= SHARED_EPS
            && Math.abs(v[ok + 2] - vz) <= SHARED_EPS
            && Math.abs(v[ok + 9] - vu) <= SHARED_EPS
            && Math.abs(v[ok + 10] - vv) <= SHARED_EPS,
          `Mismatched shared outer[${i}] vertex for puddle ${p} in ${mapId}`,
        );
      }

      const curOr = Math.hypot(vx - site.x, vz - site.z);
      if (curOr >= minOr) {
        unchangedVertices++;
        continue;
      }

      const a = (i * TAU) / SEGMENTS;
      const ca = Math.cos(a);
      const sa = Math.sin(a);
      const nx = site.x + ca * minOr;
      const nz = site.z + sa * minOr;
      const ny = sampleElevation(nx, nz, mapId) + roadY + PUDDLE_Y_OFFSET;
      assert.ok(Number.isFinite(ny), `Non-finite puddle elevation for ${mapId} puddle ${p} outer[${i}]`);

      const ou = minOr / r;
      const nu = ca * ou;
      const nv = sa * ou;

      for (const slot of slots) {
        const o = slot * STRIDE;
        v[o] = nx;
        v[o + 1] = ny;
        v[o + 2] = nz;
        v[o + 9] = nu;
        v[o + 10] = nv;
      }

      expandedVertices++;
      const delta = minOr - curOr;
      if (delta > maxExpansion) maxExpansion = delta;
    }
  }

  return { puddleCount: sites.length, expandedVertices, unchangedVertices, maxExpansion };
}
