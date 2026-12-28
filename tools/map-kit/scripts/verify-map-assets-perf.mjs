import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { readFileSync } from 'node:fs';
import * as game from '../src/world/geometry.js';
import { meshCells } from '../src/render/bounds.js';
import { getCampusProvider } from '../src/world/registry.js';
import { buildRidingScene } from '../src/world/scene-builder.js';
import { setActiveCampus, worldState } from '../src/core/state.js';
import { mapDetailPerformanceBudget } from '../src/data/map-assets.js';
import { mapDefinitions } from '../src/data/maps.js';
import { installHarbor } from './fixtures/harbor-map.mjs';
import { uploadRidingScene, disposeRidingScene } from '../src/render/scene-upload.js';
import { releaseStaging, uploadStaticInstances } from '../src/render/mesh-resources.js';
import { uploadGroundCover } from '../src/render/ground-cover.js';
import { compactStaticVertices, packStaticMesh, staticStride } from '../src/render/static-vertices.js';
import { buildRoadsideProps } from '../src/render/roadside-props.js';
import { SceneShape } from '../src/core/shape.js';

if (process.argv.includes('--harbor')) installHarbor();

const baseline = JSON.parse(readFileSync(new URL('./fixtures/map-assets-2.1.2.json', import.meta.url)));
const registered = JSON.parse(readFileSync(new URL('./fixtures/map-registration.json', import.meta.url)));
const { landscapes } = JSON.parse(readFileSync(new URL('./fixtures/campus-architecture-5.json', import.meta.url)));
const control = JSON.parse(readFileSync(new URL('./fixtures/next-generation-control.json', import.meta.url)));
const fakeGpu = { Mesh: class {} };
const shapeNames = baseline.shapeOrder;

// Shrinking slices must close gaps without changing order. A writer which
// outgrows its slot must not detach or overwrite either neighbour.
function checkSolidStorage(counts, capacity, expectReuse) {
  const buffer = new Float32Array(capacity*counts.length*11);
  const layers = counts.map((n,i) => {
    const shape = new SceneShape();
    shape.beginUpload(0,true,0,false,buffer.subarray(i*capacity*11,(i+1)*capacity*11));
    for (let k=0;k<n;k+=3) shape.triangle([i,k,0],[i,k+1,0],[i,k+2,0],'#123456');
    return shape;
  });
  const expected = layers.flatMap(layer=>[...layer.vertices]);
  const meshes = meshCells({ Mesh: class {
    constructor({vertices,indices}) {
      assert.equal(vertices.buffer===buffer.buffer,expectReuse);
      assert.deepEqual([...vertices],expected);
      assert.deepEqual([...indices],Array.from({length:counts.reduce((a,b)=>a+b)},(_,i)=>i));
    }
  }},layers,0,32,null,true);
  assert.equal(meshes.length,1);
  for (const layer of layers) {
    assert.equal(layer.vertices.length,0);
    assert.equal(layer.indices.length,0);
    assert.equal(layer.sharedUpload,undefined);
  }
}
checkSolidStorage([3,6,3],6,true);
checkSolidStorage([3,9,3],6,false);
checkSolidStorage([9,6,6],6,false);

// Record scene uploads in Node. Byte counts describe the GL payload and the
// input canvas area. Browser process memory and driver allocations are sampled separately.
function inspectUploads(campus) {
  const reference = createHash('sha256');
  const sources = new Set(game.signs.map(sign => sign.canvas));
  const labelSourcePixels = [...sources].reduce((sum, image) => sum + image.width * image.height, 0);
  let prototypeBytes = 0, instanceBytes = 0, allocated = 0, released = 0, prototypes = 0;
  let vertexBytes = 0, uploadedVertexBytes = 0, indexBytes = 0;
  let coverBytes = 0;
  const textures = new Set();
  const gl = {
    createTexture() { const handle = {}; textures.add(handle); return handle; },
    deleteTexture(handle) { assert.ok(textures.delete(handle)); },
    bindTexture() {}, texParameteri() {},
    texImage2D(...args) {
      const pixels = args.at(-1);
      coverBytes += pixels.byteLength;
      assert.ok(pixels.some(value => value < 128));
      assert.equal(pixels.some(value => value > 128), campus === 'shunde2');
      if (campus === 'shunde2') {
        const domain = getCampusProvider(campus).groundCover;
        for (const site of game.campusFixtures) {
          if (site.kind !== 'tree-trunk') continue;
          const x = Math.floor(site.x - domain.x), z = Math.floor(site.z - domain.z);
          assert.ok(pixels[z*args[3]+x] < 128, 'missing trunk shade at ' + [site.x, site.z]);
        }
      }
    },
    createBuffer() { allocated++; return {}; },
    deleteBuffer() { released++; },
    bufferData(_target, array) { instanceBytes += array.byteLength; },
    createVertexArray: () => ({}), deleteVertexArray() {}, bindVertexArray() {},
    bindBuffer() {}, enableVertexAttribArray() {}, vertexAttribPointer() {}, vertexAttribDivisor() {},
  };
  const gpu = {
    Mesh: class {
      constructor(shape, material) {
        if (!shape.cellBuffer) return;
        reference.update(shape.vertices).update(shape.indices);
        const indices = shape.indices.slice();
        const layers = shape.layers?.slice();
        const packed = packStaticMesh(shape.vertices.slice(), indices, material, layers);
        const bytes = compactStaticVertices(shape.vertices);
        assert.ok(bytes && bytes.byteLength === shape.vertices.length / 11 * staticStride, campus + ' compressed cell layout');
        assert.ok(packed && packed.data.byteLength <= bytes.byteLength);
        // Reconstruct every referenced attribute, including the far LOD,
        // against the original 28-byte layout. No index-order assumptions.
        const oldWords = new Uint32Array(bytes.buffer, bytes.byteOffset, bytes.byteLength/4);
        const words = new Uint32Array(packed.data.buffer, packed.data.byteOffset, packed.data.byteLength/4);
        const width = packed.stride/4;
        assert.ok(width === 7 || width === 5 && [1,4,6].includes(material));
        for (let i = 0; i < indices.length; i++) {
          const src = shape.indices[i]*7, dest = indices[i]*width;
          if (layers) {
            const oldLayer = Number(shape.indices[i]>=shape.layers[0])+Number(shape.indices[i]>=shape.layers[1]);
            const newLayer = Number(indices[i]>=layers[0])+Number(indices[i]>=layers[1]);
            if (oldLayer!==newLayer) assert.fail(campus+' changed surface material at index '+i);
          }
          for (let j = 0; j < width; j++) {
            if (words[dest+j] !== oldWords[src+j]) assert.fail(campus + ' changed packed vertex at index ' + i);
          }
        }
        uploadedVertexBytes += packed.data.byteLength;
        vertexBytes += bytes.byteLength;
        indexBytes += shape.indices.byteLength;
      }
      dispose() {}
    },
    bake() {},
    groundCover: (domain, trees, road) => uploadGroundCover(gl, domain, trees, road),
    instanceMeshes(entries) {
      return uploadStaticInstances(gl, entries, shape => {
        prototypes++;
        prototypeBytes += (shape.vertices.length + shape.indices.length) * 4;
        allocated += 2;
        return { count: shape.indices.length, dispose() { released += 2; } };
      });
    },
  };
  const { world, cars } = uploadRidingScene(gpu, campus);
  const previous = control.maps[campus];
  if (previous) assert.ok(vertexBytes > 0 && vertexBytes <= previous.vertexBytes * .70, campus + ' cell VBO budget');
  const batches = world.roadsideProps.batches.length;
  const instances = world.roadsideProps.batches.reduce((sum, batch) => sum + batch.count, 0);
  assert.equal(instances * 32, instanceBytes);
  assert.equal(allocated, prototypes * 2 + (batches ? 1 : 0));
  const covers = Number(['shunde2','yuehai'].includes(campus));
  assert.equal(textures.size, covers);
  assert.equal(coverBytes, covers * 1024**2);
  disposeRidingScene(world, cars, new Map());
  assert.equal(textures.size, 0);
  assert.equal(released, allocated);
  // Rebuild with the runtime writer. Check all attributes before packing
  // and the complete near/far topology, including unused vertices.
  buildRidingScene(campus, { upload: true });
  const layers = game.worldShapes.filter(shape => shape instanceof SceneShape);
  const storage = new Set(layers.flatMap(shape=>[shape.vertices.buffer,shape.sharedUpload]).filter(Boolean));
  const stagingBytes = [...storage].reduce((sum, buffer) => sum + buffer.byteLength, 0);
  const solid = game.masonry.sharedUpload;
  if (['yuehai','bloomsbury'].includes(campus)) assert.ok(solid);
  const actual = createHash('sha256');
  const repeated = uploadRidingScene({
    Mesh: class {
      constructor(shape, material) {
        if (!shape.cellBuffer) return;
        if (solid && material===0) assert.equal(shape.vertices.buffer,solid,campus+' must reuse the solid buffer');
        assert.ok(!shape.vertices.buffer.resizable);
        actual.update(shape.vertices).update(shape.indices);
        releaseStaging(shape.vertices);
        releaseStaging(shape.indices);
      }
      dispose() {}
    },
    bake() {},
    instanceMeshes: entries => ({ meshes: entries.map(() => ({})), dispose() {} }),
  }, campus);
  assert.equal(actual.digest('hex'), reference.digest('hex'), campus + ' runtime staging changed geometry');
  assert.ok(layers.every(shape => !shape.vertices.buffer.byteLength && !shape.indices.length));
  disposeRidingScene(repeated.world, repeated.cars, new Map());
  // Reopening a seeded revision must produce the same instances and independent GPU owners.
  const plans = [];
  const capture = { instanceMeshes(entries) {
    plans.push(entries);
    return { meshes: entries.map(() => ({})), dispose() {} };
  } };
  const key = worldState.seededLayout;
  const reopened = buildRoadsideProps(capture, campus, game.treeSites, key);
  const separateContext = buildRoadsideProps(capture, campus, game.treeSites, key);
  const fresh = buildRoadsideProps(capture, campus, game.treeSites);
  assert.equal(plans[0], plans[1]);
  assert.notEqual(plans[0], plans[2]);
  assert.deepEqual(plans[0], plans[2], campus + ' cached offsets, transforms, styles and culling bounds');
  assert.ok(reopened.batches.every((batch, i) => batch.mesh !== separateContext.batches[i].mesh));
  reopened.dispose();
  assert.equal(separateContext.batches.length, batches);
  separateContext.dispose();
  fresh.dispose();
  console.log(JSON.stringify({ campus, stagingBytes, coverBytes, vertexBytes, uploadedVertexBytes, indexBytes, labelSources: sources.size, labelSourcePixels, batches, instances, prototypes,
    prototypeBytes, instanceBytes, propBuffers: allocated, releasedPropBuffers: released }));
}

const expectations = mapDefinitions().map(({ id }) => {
  const expected = baseline.campuses[id] ?? registered[id];
  assert.ok(expected, 'Missing map asset performance baseline: ' + id);
  return [id, expected];
});
for (const [campus, expected] of expectations) {
  setActiveCampus(campus);
  buildRidingScene(campus);
  const triangles = game.worldShapes.map(shape => shape.indices.length / 3);
  const currentTotal = triangles.reduce((sum, count) => sum + count, 0);
  const baselineTotal = expected.shapeTriangles.reduce((sum, count) => sum + count, 0);
  const cells = meshCells(fakeGpu, [game.masonry, game.scenery, game.urban, game.foliage, game.road, game.pavement, game.water, game.terrain]).length;
  const previous = control.maps[campus];
  if (previous) {
    const fixtures = [game.treeSites, game.citySolid, game.campusFixtures, game.uclFixtures];
    // The two rebuilt campuses have new fixed obstacles. Keep the original
    // control for triangle and cell budgets on every map.
    const fixtureHash = landscapes[campus]?.fixtureHash ?? previous.fixtures;
    assert.equal(createHash('sha256').update(JSON.stringify(fixtures)).digest('hex'), fixtureHash,
      campus + ' tree sites and collision fixtures');
    assert.ok(currentTotal <= previous.triangles * 1.05, campus + ' exceeds 5% triangle growth');
    assert.ok(cells <= previous.cells * 1.05, campus + ' exceeds 5% cell growth');
  }
  assert.equal(triangles.length, shapeNames.length, campus + ' shape order');
  const triangleLimit = mapDetailPerformanceBudget.triangleLimits[campus] ??
    Math.floor(baselineTotal * mapDetailPerformanceBudget.maxTriangleMultiplier);
  assert.ok(currentTotal <= triangleLimit,
    campus + ' triangle budget exceeded: ' + currentTotal + ' > ' + triangleLimit);
  assert.ok(cells <= expected.meshCells * mapDetailPerformanceBudget.maxMeshCellMultiplier,
    campus + ' mesh-cell budget exceeded');
  console.log(campus + ': ' + currentTotal + ' triangles, ' + cells + ' mesh cells, baseline ' + baselineTotal + '/' + expected.meshCells);
  if (process.argv.includes('--uploads')) inspectUploads(campus);
}
console.log('Registered map asset performance budgets passed.');
