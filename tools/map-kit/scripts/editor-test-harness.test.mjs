// @ts-check
import assert from 'node:assert/strict';
import test from 'node:test';
import {
  dispatchMapFile,
  exportEditorMap,
  openEditorPage,
  openMapFile,
  setInspectorField,
} from './editor-test-harness.mjs';

test('openEditorPage handles isolate flag, evaluate errors, and wait timeout formatter', async () => {
  const calls = [];
  let evalCount = 0;
  const mockRpc = async (method, params = {}, sessionId) => {
    calls.push({ method, params, sessionId });
    if (method === 'Target.createBrowserContext') return { browserContextId: 'ctx-1' };
    if (method === 'Target.createTarget') return { targetId: 't-1' };
    if (method === 'Target.attachToTarget') return { sessionId: 's-1' };
    if (method === 'Runtime.evaluate') {
      evalCount++;
      if (params.expression === 'THROW_ME') {
        return { exceptionDetails: { exception: { description: 'Boom!' } } };
      }
      if (params.expression === 'POLL_THEN_TRUE') {
        return { result: { value: evalCount >= 3 } };
      }
      if (params.expression === 'ALWAYS_FALSE') {
        return { result: { value: false } };
      }
      return { result: { value: 'status-msg' } };
    }
    return {};
  };

  const tab = await openEditorPage(mockRpc, 'file:///test.html', {
    isolate: true,
    timeoutMs: 120,
    pollMs: 10,
    formatTimeoutError: async (label, evaluate) => `${label} timed out. status=${await evaluate('STATUS')}`,
  });
  assert.equal(tab.sessionId, 's-1');
  assert.ok(calls.some(c => c.method === 'Target.createBrowserContext' && c.params.disposeOnDetach === true));
  assert.ok(calls.some(c => c.method === 'Target.createTarget' && c.params.browserContextId === 'ctx-1'));

  await assert.rejects(() => tab.evaluate('THROW_ME'), /Boom!/);
  await tab.wait('POLL_THEN_TRUE', 'poll test');
  await assert.rejects(() => tab.wait('ALWAYS_FALSE', 'timeout test'), /timeout test timed out\. status=status-msg/);
});

test('dispatchMapFile, openMapFile, setInspectorField, and exportEditorMap generate expected expressions', async () => {
  const seen = [];
  const tab = {
    evaluate: async expr => {
      seen.push(expr);
      return expr.includes('export-map') ? { ok: true } : '42';
    },
  };
  await dispatchMapFile(tab, '{"a":1}', 'map.json', { mimeType: 'application/json' });
  await openMapFile(tab, '{"a":2}', 'map2.json', { settleMs: 1 });
  assert.equal(await setInspectorField(tab, '道路 ID', 'main'), '42');
  assert.deepEqual(await exportEditorMap(tab, { allowNull: true }), { ok: true });
  assert.deepEqual(await exportEditorMap(tab, { allowNull: false }), { ok: true });

  assert.ok(seen[0].includes('new File(["{\\"a\\":1}"], "map.json", { type: "application/json" })'));
  assert.ok(seen[1].includes('new File(["{\\"a\\":2}"], "map2.json", { type: "application/json" })'));
  assert.ok(seen[2].includes('"道路 ID"') && seen[2].includes('"main"'));
  assert.ok(seen[3].includes('download ? JSON.parse(await download.text()) : null'));
  assert.ok(seen[4].includes('return JSON.parse(await download.text());'));
});
