import {bakeContent} from '../bake-content.mjs';
// npm install --prefix build/roadside --no-audit --no-fund --no-save @napi-rs/canvas@1.2.1
// node tools/roadside/export.mjs [--check]
import assert from 'node:assert/strict';
import { mkdir, readFile, writeFile } from 'node:fs/promises';
import { createRequire } from 'node:module';
import { dirname, join, resolve } from 'node:path';
import { crc32 } from 'node:zlib';
import '../map-kit/src/world/bundled-maps.js';
import { createSignRasterizer } from '../map-kit/src/core/sign-source.js';
import { setActiveCampus } from '../map-kit/src/core/state.js';
import { mapDefinitions } from '../map-kit/src/data/maps.js';
import { courierLandmarks } from '../map-kit/src/race/courier.js';
import { uploadLabelLayers } from '../map-kit/src/render/label-layers.js';
import { signs } from '../map-kit/src/world/geometry.js';
import { buildRidingScene, coursesByCampus } from '../map-kit/src/world/scene-builder.js';

const root = resolve(import.meta.dirname, '../..');
const check = process.argv[2] === '--check';
const defer = process.argv[2] === '--defer-bake';
assert.equal(process.argv.length, check || defer ? 3 : 2, 'Usage: node tools/roadside/export.mjs [--check|--defer-bake]');
const require = createRequire(join(root, 'build/roadside/package.json'));
const { createCanvas, GlobalFonts } = require('@napi-rs/canvas');
assert.ok(GlobalFonts.has('Microsoft YaHei') || GlobalFonts.has('PingFang SC'),
  'Install a matching Chinese font before painting the labels.');
const canvas = () => createCanvas(1, 1);
// shunde's arch inscription uses signCanvas immediately during buildRidingScene.
globalThis.document = { createElement(tag) { assert.equal(tag, 'canvas'); return canvas(); } };
const rasterize = createSignRasterizer(Infinity, canvas);

async function save(file, data) {
  if (check) {
    const actual = await readFile(file);
    const matches = typeof data === 'string'
      ? actual.toString('utf8').replaceAll('\r\n', '\n') === data : actual.equals(data);
    assert.ok(matches, 'Out of date: ' + file);
    return;
  }
  await mkdir(dirname(file), { recursive: true });
  await writeFile(file, data);
}

// Capture the original uploads before any GPU work. Use the direct upload path
// in label-layers.js so no scratch framebuffer or browser is needed.
function captureGroups() {
  const groups = [];
  const noop = () => {};
  const gl = {
    MAX_ARRAY_TEXTURE_LAYERS: 0x88ff, R8: 0x8229, RGBA8: 0x8058,
    ARRAY_BUFFER: 0x8892, ELEMENT_ARRAY_BUFFER: 0x8893,
    getParameter(key) { assert.equal(key, this.MAX_ARRAY_TEXTURE_LAYERS); return 256; },
    createTexture: () => ({}), createBuffer: () => ({}), createVertexArray: () => ({}),
    createFramebuffer: () => null,
    bindTexture: noop, texParameteri: noop, generateMipmap: noop, deleteTexture: noop,
    bindVertexArray: noop, bindBuffer: noop, enableVertexAttribArray: noop, vertexAttribPointer: noop,
    texStorage3D(target, levels, format, width, height, layers) {
      assert.ok(format === this.R8 || format === this.RGBA8);
      groups.push({ width, height, layers, mask: format === this.R8, images: [] });
    },
    texSubImage3D(target, level, x, y, layer, width, height, depth, format, type, image) {
      const group = groups.at(-1);
      assert.equal(layer, group.images.length);
      assert.equal(width, group.width);
      assert.equal(height, group.height);
      const pixels = image.getContext('2d').getImageData(0, 0, width, height).data;
      if (group.mask) {
        const red = Buffer.alloc(width * height);
        for (let i = 0; i < red.length; ++i) red[i] = pixels[4 * i];
        group.images.push(red);
      } else {
        group.images.push(Buffer.from(pixels));
      }
    },
    bufferData(target, values) {
      const group = groups.at(-1);
      assert.ok(target === this.ARRAY_BUFFER || target === this.ELEMENT_ARRAY_BUFFER);
      group[target === this.ARRAY_BUFFER ? 'vertices' : 'indices'] =
        Buffer.from(values.buffer, values.byteOffset, values.byteLength);
    },
  };
  const faces = uploadLabelLayers(gl, signs, noop, rasterize, null, 1);
  assert.equal(faces.length, signs.length);
  return groups;
}

// FZSG v1, consumed by load_sign_pack in src/render/map_extras.cpp.
function encode(groups) {
  const table = Buffer.alloc(16 + 48 * groups.length);
  table.write('FZSG');
  table.writeUInt32LE(1, 4);
  table.writeUInt32LE(groups.length, 12);
  const chunks = [table];
  let offset = table.length;
  for (const [i, group] of groups.entries()) {
    const { width, height, layers, mask, images, vertices, indices } = group;
    assert.equal(images.length, layers);
    const fields = [width, height, layers, Number(mask), vertices.length / 60, indices.length / 4];
    const entry = 16 + i * 48;
    fields.forEach((v, j) => table.writeUInt32LE(v, entry + 4 * j));
    for (const [j, parts] of [images, [vertices], [indices]].entries()) {
      table.writeBigUInt64LE(BigInt(offset), entry + 24 + 8 * j);
      for (const part of parts) {
        chunks.push(part);
        offset += part.length;
      }
    }
  }
  const bytes = Buffer.concat(chunks);
  bytes.writeUInt32LE(crc32(bytes.subarray(12)), 8);
  return bytes;
}

const source = ['// Generated by tools/roadside/export.mjs from FORZERO 6 courierLandmarks.', ''];
const maps = [];
for (const { id, mapRevision } of mapDefinitions()) {
  setActiveCampus(id);
  buildRidingScene(id);
  const sites = courierLandmarks(id, coursesByCampus, mapRevision);
  assert.ok(sites.length && new Set(sites.map(s => s.id)).size === sites.length);
  const symbol = 'sites_' + id.replaceAll('-', '_');
  source.push('constexpr RoadsideLandmark ' + symbol + '[] = {');
  for (const site of sites) {
    assert.ok(site.p.length === 3 && site.p.every(Number.isFinite));
    const fields = [site.id, site.name, site.district, ...site.p].map(v => JSON.stringify(v));
    source.push('    {' + fields.join(', ') + '},');
  }
  source.push('};', '');
  maps.push('    {' + JSON.stringify(id) + ', ' + JSON.stringify(mapRevision) + ', ' + symbol + '},');
  const groups = captureGroups();
  const bytes = encode(groups);
  await save(join(root, 'assets/maps', id, 'signs.fzsg'), bytes);
  const layers = groups.reduce((n, group) => n + group.layers, 0);
  console.log(id, mapRevision, { sites: sites.length, faces: signs.length, layers, bytes: bytes.length });
}
source.push('constexpr LandmarkMap landmark_maps[] = {', ...maps, '};', '');
await save(join(root, 'src/world/roadside_landmarks.inc'), source.join('\n'));
if (!defer) bakeContent('bake_content.py', check);
