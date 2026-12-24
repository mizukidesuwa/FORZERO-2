import assert from 'node:assert/strict';

const MIB = 1024 ** 2;

export const SOFTWARE_RENDERER_PATTERN = /swiftshader|software|llvmpipe|basic render/i;

export function isSoftwareRenderer(renderer) {
  return SOFTWARE_RENDERER_PATTERN.test(String(renderer ?? ''));
}

export const PERFORMANCE_BUDGET = Object.freeze({
  hardwareP95Ms: 120,
  softwareP95Ms: 250,
  steadyJsHeapBytes: 640 * MIB,
  switchJsHeapBytes: 768 * MIB,
  processBytes: 3072 * MIB,
  samplingWindows: Object.freeze({
    switchTransient: 'map-switch travel click until ready',
    steadyState: '300 rAF frames after 30-frame warmup',
  }),
});

export function assertPerformanceReport(output, {
  currentVersion,
  measureMemory = false,
  budget = PERFORMANCE_BUDGET,
} = {}) {
  assert.ok(Array.isArray(output) && output.length > 0, 'Performance report must contain at least one edition');
  for (const result of output) {
    assert.equal(result.renderer, output[0].renderer, 'Versions must run on the same GPU renderer');
    assert.ok(result.scenes.every(scene => scene.glError === 0), result.version + ' WebGL errors');
    if (result.version !== currentVersion) continue;
    const p95Limit = isSoftwareRenderer(result.renderer) ? budget.softwareP95Ms : budget.hardwareP95Ms;
    const warmed = new Map();
    for (const scene of result.scenes) {
      const label = `${scene.campus} map cycle ${scene.cycle}`;
      // The first circuit lazily compiles and uploads shared resources. Subsequent
      // visits to the same map must not accumulate new GL owners.
      if (scene.cycle === 2) warmed.set(scene.campus, scene);
      if (scene.cycle > 2 && warmed.has(scene.campus)) {
        for (const key of ['buffersLive', 'texturesLive', 'vertexArraysLive']) {
          const limit = warmed.get(scene.campus)[key];
          assert.ok(Number.isSafeInteger(scene[key]) && scene[key] >= 0 && scene[key] <= limit,
            `${label}: ${key} grew from ${limit} to ${scene[key]}`);
        }
      }
      assert.ok(Number.isFinite(scene.p95) && scene.p95 <= p95Limit, `${label}: p95 ${scene.p95}ms exceeds ${p95Limit}ms`);
      assert.ok(Number.isFinite(scene.sampledJsHeapPeak) && scene.sampledJsHeapPeak <= budget.steadyJsHeapBytes,
        `${label}: steady-state JS heap peak ${scene.sampledJsHeapPeak} bytes exceeds ${budget.steadyJsHeapBytes}`);
      if (scene.switchHeap != null) {
        assert.ok(Number.isFinite(scene.switchHeap.peak) && scene.switchHeap.peak <= budget.switchJsHeapBytes,
          `${label}: transient JS heap peak ${scene.switchHeap.peak} bytes exceeds ${budget.switchJsHeapBytes}`);
      }
    }
    if (measureMemory) {
      assert.ok(result.sampledProcessPeak <= budget.processBytes,
        `Browser memory peak ${result.sampledProcessPeak} bytes exceeds ${budget.processBytes}`);
    }
  }
}
