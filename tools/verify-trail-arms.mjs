// Compares native meshes from --verify-p5-trail with the active FORZERO-6 rider.
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { join } from 'node:path';
import { movingPoweredSkinArms, riderSkinBodyCache, uploadPoweredRig } from '../../FORZERO-6/src/ride/models.js';
import { skinForProfile } from '../../FORZERO-6/src/ride/rider-skin.js';

const cpu = { Mesh: class { constructor(shape) { this.shape = shape; } } };
const entry = riderSkinBodyCache(cpu).prepare(skinForProfile(null));
const rig = uploadPoweredRig(cpu, 'trail');
const buffer = await readFile(join(process.argv[2] ?? 'build/trail-check', 'trail-arms.bin'));
let offset = 0, first = null, maxPosition = 0, maxNormal = 0;
for (const turn of [0, -1, 1, -.34, .5]) {
  for (const pitch of [0, .165, -.155, .016, -.02]) {
    const mesh = movingPoweredSkinArms(entry.skin, rig, turn, undefined, pitch);
    for (const [i, x] of mesh.vertices.entries()) {
      const field = i % 11;
      const expected = Math.fround(x + (field < 3 ? rig.skinTransform[12 + field] : 0));
      const actual = buffer.readFloatLE(offset);
      offset += 4;
      const error = Math.abs(actual - expected);
      if (error && !first) first = { turn, pitch, vertex: Math.floor(i / 11), field, error };
      if (field < 3) maxPosition = Math.max(maxPosition, error);
      else if (field < 6) maxNormal = Math.max(maxNormal, error);
      assert.ok(error <= (field < 6 ? 1e-6 : 0), JSON.stringify({ turn, pitch, i, expected, actual }));
    }
    for (const index of mesh.indices) {
      assert.equal(buffer.readUInt32LE(offset), index);
      offset += 4;
    }
  }
}
assert.equal(offset, buffer.length);
console.log({ poses: 25, first, maxPosition, maxNormal });
