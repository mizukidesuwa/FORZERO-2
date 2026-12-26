import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { mkdtemp, readFile, rm, writeFile } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { join, resolve } from 'node:path';
import { pathToFileURL } from 'node:url';
import { setTimeout as delay } from 'node:timers/promises';
import { initialPlacement, starter } from '../src/data/asset-examples.js';
import { mapAssetDefinitions, mapAuthoringLimits as limits } from '../src/data/map-authoring.js';
import { parseMapPackage } from '../src/world/map-package-format.js';
import { createMapPackageScene } from '../src/world/map-package-scene.js';
import {
  evaluateMapCandidate,
  findUnsupportedMapFieldDetails,
  inspectMap,
  parseEditorMapPackage,
} from '../src/ui/asset-inspection.js';
import { makeMapEditorPage } from './build-map-author-kit.mjs';
import { openTestBrowser } from './browser-runner.mjs';
import {
  dispatchMapFile,
  exportEditorMap,
  openEditorPage,
  openMapFile,
  setInspectorField,
} from './editor-test-harness.mjs';
import { deckFixture } from './fixtures/deck-contract.mjs';

const kitRoot = resolve(import.meta.dirname, '..');
const readJsonText = rel => readFile(join(kitRoot, rel), 'utf8');

const harborText = await readJsonText('scripts/fixtures/harbor-ugc.json');
const cycleText = await readJsonText('scripts/fixtures/cycle-crossing-ugc.json');
const riverworksText = await readJsonText('scripts/fixtures/riverworks-ugc.json');
const taiTamText = await readJsonText('src/world/maps/packs/tai-tam-tuk.json');
const contractedHarborText = await readJsonText('scripts/fixtures/harbor-env-contracted.json');
const proposalHarborText = await readJsonText('scripts/fixtures/harbor-env-uncontracted-proposal.json');

const expectedProposalDrops = [
  'traffic',
  'workEvents',
  'dynamicObjects',
  'roads[0].traffic',
  'assets[0].instanceId',
  'assets[0].workType',
];

function diffSummary(before, after) {
  const dropped = [];
  for (const key of Object.keys(before)) {
    if (!Object.hasOwn(after, key)) dropped.push(key);
  }
  for (const [i, road] of (before.roads ?? []).entries()) {
    for (const key of Object.keys(road)) {
      if (!Object.hasOwn(after.roads?.[i] ?? {}, key)) dropped.push(`roads[${i}].${key}`);
    }
  }
  for (const [i, asset] of (before.assets ?? []).entries()) {
    for (const key of Object.keys(asset)) {
      if (!Object.hasOwn(after.assets?.[i] ?? {}, key)) dropped.push(`assets[${i}].${key}`);
    }
  }
  const added = [];
  for (const key of Object.keys(after)) {
    if (!Object.hasOwn(before, key)) added.push(key);
  }
  for (const [i, asset] of (after.assets ?? []).entries()) {
    for (const key of Object.keys(asset)) {
      if (!Object.hasOwn(before.assets?.[i] ?? {}, key)) added.push(`assets[${i}].${key}`);
    }
  }
  return { dropped, added };
}

function runAssetsCheck(target, input) {
  const res = spawnSync(process.execPath, ['scripts/assets.mjs', 'check', target, '--json'], {
    cwd: kitRoot,
    encoding: 'utf8',
    input,
  });
  return { status: res.status, stderr: res.stderr, payload: JSON.parse(res.stdout) };
}

function collectCliIssues(payload) {
  return [...(payload.issues ?? []), ...(payload.results ?? []).flatMap(r => r.issues ?? [])];
}

console.log('=== 1. Before/After Harbor Field-Loss Reproduction & CLI/GUI Parity ===');
const harborRaw = JSON.parse(harborText);
const harborParsed = parseEditorMapPackage(harborText);
const harborDiff = diffSummary(harborRaw, harborParsed);
assert.deepEqual(harborDiff.dropped, []);
assert.deepEqual(harborDiff.added, ['rotation', 'assets[1].yaw']);
console.log('Harbor original canonicalization:', JSON.stringify(harborDiff));

const proposalRaw = JSON.parse(proposalHarborText);
const proposalBefore = parseMapPackage(proposalHarborText, { allowUnknownFields: true });
const proposalBeforeDiff = diffSummary(proposalRaw, proposalBefore);
assert.deepEqual(proposalBeforeDiff.dropped, expectedProposalDrops);
console.log('BEFORE (raw parseMapPackage) silently dropped:', JSON.stringify(proposalBeforeDiff.dropped));

const proposalGui = evaluateMapCandidate(proposalHarborText);
assert.equal(proposalGui.status, 'unsupported-fields');
assert.deepEqual(proposalGui.unsupportedFields, expectedProposalDrops);
console.log('AFTER (GUI evaluateMapCandidate) rejected:', JSON.stringify(proposalGui.unsupportedFields));

const proposalCli = runAssetsCheck('scripts/fixtures/harbor-env-uncontracted-proposal.json');
assert.equal(proposalCli.status, 1, proposalCli.stderr);
assert.equal(proposalCli.payload.ok, false);
const proposalCliIssues = collectCliIssues(proposalCli.payload);
const proposalCliPaths = proposalCliIssues.map(issue => issue.part);
assert.equal(new Set(proposalCliPaths).size, proposalCliPaths.length, 'CLI must not duplicate field paths');
assert.deepEqual(proposalCliPaths, proposalGui.unsupportedFields, 'CLI and GUI must report identical field paths');
for (const issue of proposalCliIssues) {
  assert.equal(issue.code, 'FIELD');
  for (const field of ['code', 'asset', 'part', 'input', 'actual', 'expected', 'hint']) {
    assert.ok(Object.hasOwn(issue, field), 'Missing issue key ' + field);
  }
}
console.log('AFTER (CLI assets.mjs check) exit=1 paths:', JSON.stringify(proposalCliPaths));

// Nested unknown fields parity (courses, sections, gates, roads)
const nestedBad = JSON.parse(contractedHarborText);
nestedBad.roads[0].oneWay = true;
nestedBad.courses[0].trafficMode = 'standard';
nestedBad.courses[0].sections[0].lane = 1;
nestedBad.courses[0].gates[0].trigger = 'works';
nestedBad.assets[0].typo = 42;
const nestedExpected = [
  'roads[0].oneWay',
  'courses[0].trafficMode',
  'courses[0].sections[0].lane',
  'courses[0].gates[0].trigger',
  'assets[0].typo',
];
const nestedGui = evaluateMapCandidate(JSON.stringify(nestedBad));
assert.equal(nestedGui.status, 'unsupported-fields');
assert.deepEqual(nestedGui.unsupportedFields, nestedExpected);
const nestedCli = runAssetsCheck('-', JSON.stringify(nestedBad));
assert.equal(nestedCli.status, 1);
assert.equal(nestedCli.payload.ok, false);
const nestedCliPaths = collectCliIssues(nestedCli.payload).map(issue => issue.part);
assert.equal(new Set(nestedCliPaths).size, nestedCliPaths.length);
assert.deepEqual(nestedCliPaths, nestedExpected);
console.log('PASS: Nested unknown fields CLI/GUI parity:', JSON.stringify(nestedCliPaths));

// Unknown field paired with invalid scene must NOT be masked by scene error
const unsupportedBadSpawn = JSON.parse(proposalHarborText);
unsupportedBadSpawn.spawn.point = [60, 14];
assert.equal(evaluateMapCandidate(JSON.stringify(unsupportedBadSpawn)).status, 'unsupported-fields');
const unsupportedBadSpawnCli = runAssetsCheck('-', JSON.stringify(unsupportedBadSpawn));
assert.equal(unsupportedBadSpawnCli.status, 1);
assert.deepEqual(collectCliIssues(unsupportedBadSpawnCli.payload).map(i => i.part), expectedProposalDrops);

// Single-asset check preserves existing CLI schema
const singleAssetBad = { id: 'masonry-arch', x: 10, z: 12, width: 6, height: 4, typo: 3 };
const singleCli = runAssetsCheck('-', JSON.stringify(singleAssetBad));
assert.equal(singleCli.status, 1);
assert.equal(singleCli.payload.issues, undefined);
assert.equal(singleCli.payload.results[0].issues[0].code, 'FIELD');
assert.equal(singleCli.payload.results[0].issues[0].part, 'assets[0].typo');

// Valid optional flyover: false must NOT be falsely rejected
const flyoverFalse = JSON.parse(contractedHarborText);
flyoverFalse.courses[0].flyover = false;
assert.equal(evaluateMapCandidate(JSON.stringify(flyoverFalse)).status, 'ok');
const flyoverFalseCli = runAssetsCheck('-', JSON.stringify(flyoverFalse));
assert.equal(flyoverFalseCli.status, 0);
assert.equal(flyoverFalseCli.payload.ok, true);

// CLI pass checks on original Harbor, contracted Harbor, and BOM Harbor
for (const [label, target, input] of [
  ['harbor-ugc.json', 'scripts/fixtures/harbor-ugc.json', undefined],
  ['harbor-env-contracted.json', 'scripts/fixtures/harbor-env-contracted.json', undefined],
  ['harbor-ugc-bom', '-', '\uFEFF' + harborText],
]) {
  const res = runAssetsCheck(target, input);
  assert.equal(res.status, 0, `${label}: ${res.stderr}`);
  assert.equal(res.payload.ok, true, label);
}
console.log('PASS: CLI valid checks (harbor, contracted, flyover:false, UTF-8 BOM) exit=0.');

console.log('=== 2. Old Maps, Contracted Fixtures & 35 Public Assets Round-Trip ===');
const regressionMaps = [
  ['harbor-ugc.json', harborText],
  ['cycle-crossing-ugc.json', cycleText],
  ['riverworks-ugc.json', riverworksText],
  ['starter()', JSON.stringify(starter())],
  ['deckFixture', deckFixture],
  ['tai-tam-tuk.json', taiTamText],
  ['harbor-env-contracted.json', contractedHarborText],
];
for (const [label, text] of regressionMaps) {
  const pack = parseEditorMapPackage(text);
  const scene = createMapPackageScene(pack);
  assert.ok(scene.events.length >= 1, label + ' must produce events');
  assert.deepEqual(parseEditorMapPackage(JSON.stringify(pack)), pack, label + ' round-trip mismatch');
}
assert.deepEqual(parseEditorMapPackage('\uFEFF' + harborText), harborParsed);

const assetEntries = Object.entries(mapAssetDefinitions);
for (const [id, def] of assetEntries) {
  const pack = starter();
  pack.assetVersion = def.since;
  pack.assets = [initialPlacement(id, def, [10, 12])];
  const json = JSON.stringify(pack);
  const old = parseMapPackage(json);
  const now = parseEditorMapPackage(json);
  assert.deepEqual(now, old, 'Asset changed on round-trip: ' + id);
  assert.deepEqual(findUnsupportedMapFieldDetails(pack, old), [], 'False positive unsupported field on asset: ' + id);
  for (const key of Object.keys(pack.assets[0])) {
    assert.ok(Object.hasOwn(now.assets[0], key), `Lost field ${id}.${key}`);
  }
  const [report] = inspectMap(JSON.stringify(now));
  assert.deepEqual(report.issues, [], 'Geometry issues on asset: ' + id);
}
console.log(`PASS: ${regressionMaps.length} maps + UTF-8 BOM + ${assetEntries.length}/${assetEntries.length} public assets at oldest allowed assetVersion.`);

console.log('=== 3. Unit Illegal Input Tests ===');
const baseV2 = JSON.parse(contractedHarborText);
const baseV1 = JSON.parse(harborText);
const uncontractedCases = [
  ['top.events', m => { m.events = []; }, ['events']],
  ['top.stations', m => { m.stations = []; }, ['stations']],
  ['top.workEvents', m => { m.workEvents = []; }, ['workEvents']],
  ['top.dynamicObjects', m => { m.dynamicObjects = []; }, ['dynamicObjects']],
  ['road.oneWay', m => { m.roads[0].oneWay = true; }, ['roads[0].oneWay']],
  ['road.traffic', m => { m.roads[0].traffic = { allow: ['ebike'] }; }, ['roads[0].traffic']],
  ['course.trafficMode', m => { m.courses[0].trafficMode = 'standard'; }, ['courses[0].trafficMode']],
  ['section.lane', m => { m.courses[0].sections[0].lane = 1; }, ['courses[0].sections[0].lane']],
  ['gate.trigger', m => { m.courses[0].gates[0].trigger = 'works'; }, ['courses[0].gates[0].trigger']],
  ['asset.instanceId', m => { m.assets[0].instanceId = 'b-1'; }, ['assets[0].instanceId']],
  ['asset.workType', m => { m.assets[0].workType = 'panel'; }, ['assets[0].workType']],
  ['asset.typo', m => { m.assets[0].typo = 1; }, ['assets[0].typo']],
  ['bounds.extra', m => { m.bounds.extra = 1; }, ['bounds.extra']],
  ['terrain.extra', m => { m.terrain.extra = 1; }, ['terrain.extra']],
  ['spawn.extra', m => { m.spawn.extra = 1; }, ['spawn.extra']],
  ['resetPoints.extra', m => { m.resetPoints[0].extra = 1; }, ['resetPoints[0].extra']],
  ['water.extra', m => { m.water[0].extra = 1; }, ['water[0].extra']],
  ['cliffs.extra', m => { m.cliffs[0].extra = 1; }, ['cliffs[0].extra']],
  ['courierSites.extra', m => { m.courierSites[0].extra = 1; }, ['courierSites[0].extra']],
];
for (const [label, mutate, expected] of uncontractedCases) {
  const copy = structuredClone(baseV2);
  mutate(copy);
  const res = evaluateMapCandidate(JSON.stringify(copy));
  assert.equal(res.status, 'unsupported-fields', label);
  assert.deepEqual(res.unsupportedFields, expected, label);
}

const schemaInvalidCases = [
  ['invalid json', '{', /invalid JSON/],
  ['oversize', ' '.repeat(limits.bytes + 1) + '{}', /exceeds/],
  ['wrong format', JSON.stringify({ ...baseV2, format: 'other' }), /requires forzero-map/],
  ['schemaVersion 4', JSON.stringify({ ...baseV2, schemaVersion: 4 }), /requires forzero-map version 1, 2 or 3/],
  ['v2 with traffic', JSON.stringify({ ...baseV2, traffic: { leftHand: false, routes: [], works: [] } }), /traffic requires version 3/],
  ['v3 invalid traffic type', JSON.stringify({ ...baseV2, schemaVersion: 3, traffic: [] }), /traffic: expected an object/],
  ['v3 bad vehicle kind', JSON.stringify({ ...baseV2, schemaVersion: 3, traffic: { leftHand: false, routes: [{ id: 'r1', road: 'pier-road', direction: 'both', vehicleKinds: ['cone'] }], works: [] } }), /unsupported vehicle kind/],
  ['v3 unknown traffic field', JSON.stringify({ ...baseV2, schemaVersion: 3, traffic: { leftHand: false, routes: [], works: [], extra: 1 } }), /traffic\.extra/],
  ['v1 with water', JSON.stringify({ ...baseV1, water: baseV2.water }), /require version 2/],
  ['v1 with courierSites', JSON.stringify({ ...baseV1, courierSites: baseV2.courierSites }), /require version 2/],
  ['unknown asset cone', JSON.stringify({ ...baseV2, assets: [{ id: 'cone', x: 10, z: 0 }] }), /unknown public asset/],
  ['unknown asset work-barrier', JSON.stringify({ ...baseV2, assets: [{ id: 'work-barrier', x: 10, z: 0 }] }), /unknown public asset/],
  ['internal asset', JSON.stringify({ ...baseV2, assets: [{ id: 'emitLeapingCarp', x: 10, z: 0 }] }), /unknown public asset/],
  ['low assetVersion', JSON.stringify({ ...baseV2, assetVersion: 1, assets: [{ id: 'park-pavilion', x: 10, z: 0 }] }), /catalogue version 6/],
  ['invalid barrier.kind', JSON.stringify({ ...baseV2, assets: [{ id: 'barrier', x: 10, z: 0, width: 3, kind: 'ballast', collides: true }] }), /works or clearance/],
  ['non-boolean collides', JSON.stringify({ ...baseV2, assets: [{ id: 'barrier', x: 10, z: 0, width: 3, kind: 'works', collides: 'yes' }] }), /expected a boolean/],
  ['halfWidth too small', JSON.stringify({ ...baseV2, roads: [{ ...baseV2.roads[0], halfWidth: 0.5 }, baseV2.roads[1]] }), /between 1.5 and 12/],
  ['halfWidth too large', JSON.stringify({ ...baseV2, roads: [{ ...baseV2.roads[0], halfWidth: 15 }, baseV2.roads[1]] }), /between 1.5 and 12/],
  ['duplicate road id', JSON.stringify({ ...baseV2, roads: [baseV2.roads[0], { ...baseV2.roads[1], id: baseV2.roads[0].id }] }), /duplicate road ID/],
  ['reserved id ucl', JSON.stringify({ ...baseV2, id: 'ucl' }), /reserved/],
  ['reserved id szu', JSON.stringify({ ...baseV2, id: 'szu' }), /reserved/],
  ['missing barrier.width', JSON.stringify({ ...baseV2, assets: [{ id: 'barrier', x: 10, z: 0, kind: 'works', collides: true }] }), /assets\[0\]\.width/],
];
for (const [label, text, pattern] of schemaInvalidCases) {
  assert.throws(() => parseEditorMapPackage(text), pattern, label);
}

const badSpawnObj = JSON.parse(contractedHarborText);
badSpawnObj.id = 'bad-spawn';
badSpawnObj.spawn.point = [60, 14];
const badSpawnText = JSON.stringify(badSpawnObj);
assert.equal(evaluateMapCandidate(badSpawnText).status, 'invalid-scene');
console.log(`PASS: ${uncontractedCases.length} uncontracted-field cases, ${schemaInvalidCases.length} schema-invalid cases, and bad-spawn scene check.`);

console.log('=== 4. Real Browser Editor E2E Tests ===');
const scratch = await mkdtemp(join(tmpdir(), 'forzero-env-editor-'));
const editorHtml = await makeMapEditorPage();
const editorPath = join(scratch, 'map-editor.html');
const blockedLocalPath = join(scratch, 'local-proposal.html');
const badSceneLocalPath = join(scratch, 'local-bad-spawn.html');
const validLocalPath = join(scratch, 'local-harbor.html');
const injectLocal = (html, jsonText) => html.replace(
  '<script>',
  () => `<script type="application/json" id="local-map">${jsonText.replaceAll('<', '\\u003c')}</script><script>`,
);
await writeFile(editorPath, editorHtml, 'utf8');
await writeFile(blockedLocalPath, injectLocal(editorHtml, proposalHarborText), 'utf8');
await writeFile(badSceneLocalPath, injectLocal(editorHtml, badSpawnText), 'utf8');
await writeFile(validLocalPath, injectLocal(editorHtml, harborText), 'utf8');

let browser;
try {
  browser = await openTestBrowser({ launchArgs: ['--window-size=1360,880'] });
  const { rpc } = browser;

  const openPage = (url, isolate = false) => openEditorPage(rpc, url, {
    isolate,
    timeoutMs: 30_000,
    pollMs: 80,
    formatTimeoutError: async (label, evaluate) => {
      const status = await evaluate("document.getElementById('validation')?.textContent ?? ''");
      return `${label} timed out. status=${status}`;
    },
  });

  const dispatchFile = (tab, text, name) => dispatchMapFile(tab, text, name, { mimeType: 'application/json' });

  const dropFile = (tab, text, name) => tab.evaluate(`(() => {
    const transfer = new DataTransfer();
    transfer.items.add(new File([${JSON.stringify(text)}], ${JSON.stringify(name)}, { type: 'application/json' }));
    document.getElementById('canvas').dispatchEvent(new DragEvent('drop', { dataTransfer: transfer }));
  })()`);

  const openFile = (tab, text, name) => openMapFile(tab, text, name);

  const getInfo = tab => tab.evaluate(`({
    disabled: document.getElementById('export-map').disabled,
    invalid: document.getElementById('validation').classList.contains('invalid'),
    status: document.getElementById('validation').textContent,
    repairHidden: document.getElementById('repair-prompt').hidden,
    repairVisible: document.getElementById('repair-accept').getClientRects().length > 0,
    dismissHidden: document.getElementById('repair-dismiss').hidden,
    undoDisabled: document.getElementById('undo').disabled,
    redoDisabled: document.getElementById('redo').disabled,
    id: [...document.querySelectorAll('#inspector label')].find(item => item.firstChild.textContent === '地图 ID')?.querySelector('input')?.value,
  })`);

  const exportMap = tab => exportEditorMap(tab, { allowNull: true });

  const setField = (tab, label, value) => setInspectorField(tab, label, value);

  const editor = await openPage(pathToFileURL(editorPath).href);
  await editor.wait("document.getElementById('validation')?.textContent.includes('校验通过')", 'Editor startup');

  // 4a. Old v1 maps regression via real open -> export -> reopen -> export
  for (const [name, text] of [
    ['harbor-ugc.json', harborText],
    ['cycle-crossing-ugc.json', cycleText],
    ['riverworks-ugc.json', riverworksText],
  ]) {
    const expected = parseEditorMapPackage(text);
    await openFile(editor, text, name);
    await editor.wait(`!document.getElementById('export-map').disabled && document.getElementById('validation').textContent.includes(${JSON.stringify(expected.name)})`, 'Open ' + name);
    const firstExport = await exportMap(editor);
    assert.deepEqual(firstExport, expected, name + ' first export');
    await openFile(editor, JSON.stringify(firstExport), 'reopen-' + name);
    await editor.wait("!document.getElementById('export-map').disabled && document.getElementById('validation').textContent.includes('校验通过')", 'Reopen ' + name);
    assert.deepEqual(await exportMap(editor), firstExport, name + ' reopen round-trip');
    console.log(`PASS [browser 4a]: ${name} (schemaVersion=${firstExport.schemaVersion}, assetVersion=${firstExport.assetVersion}) open -> export -> reopen -> export identical.`);
  }

  // 4b. Interactive editing on Harbor contracted copy
  await openFile(editor, contractedHarborText, 'harbor-env-contracted.json');
  await editor.wait("!document.getElementById('export-map').disabled && document.getElementById('validation').textContent.includes('Harbor Env Copy')", 'Open contracted harbor');

  await editor.evaluate(`[...document.querySelectorAll('#objects button')].find(b => b.textContent.includes('pier-road')).click()`);
  await setField(editor, '半宽 / m', '6');
  assert.equal(await setField(editor, '半宽 / m', ''), '6');
  await setField(editor, '道路 ID', 'pier-main');
  await editor.wait("!document.getElementById('export-map').disabled && document.getElementById('validation').textContent.includes('校验通过')", 'Road edit valid');

  await editor.evaluate(`[...document.querySelectorAll('#objects button')].filter(b => b.textContent === '资产 · barrier')[0].click()`);
  await setField(editor, 'width / m', '7');
  await setField(editor, 'kind', 'clearance');
  await setField(editor, 'kind', 'works');
  await editor.evaluate(`(() => {
    const wrap = [...document.querySelectorAll('#inspector label')].find(item => item.firstChild.textContent === 'collides');
    const cb = wrap.querySelector('input[type=checkbox]');
    cb.checked = false; cb.dispatchEvent(new Event('change'));
    cb.checked = true; cb.dispatchEvent(new Event('change'));
  })()`);
  await editor.wait("!document.getElementById('export-map').disabled && document.getElementById('validation').textContent.includes('校验通过')", 'Barrier edit valid');

  await editor.evaluate(`[...document.querySelectorAll('#objects button')].find(b => b.textContent.includes('harbor-straight')).click()`);
  await setField(editor, '说明', 'Edited Harbor Straight');
  await editor.evaluate(`[...document.querySelectorAll('#inspector button')].find(b => b.textContent === '在终点前加门').click()`);
  await editor.wait("!document.getElementById('export-map').disabled && document.getElementById('validation').textContent.includes('校验通过')", 'Add gate valid');
  const editedBeforeUndo = await exportMap(editor);
  assert.equal(editedBeforeUndo.courses[0].gates.length, 4);
  assert.equal(editedBeforeUndo.courierSites[0].gateIndex, 1);

  await editor.evaluate("document.getElementById('undo').click()");
  await editor.wait("!document.getElementById('export-map').disabled", 'Undo gate');
  assert.equal((await exportMap(editor)).courses[0].gates.length, 3);
  await editor.evaluate("document.getElementById('redo').click()");
  await editor.wait("!document.getElementById('export-map').disabled", 'Redo gate');
  const editedExport = await exportMap(editor);
  assert.deepEqual(editedExport, editedBeforeUndo);

  await openFile(editor, JSON.stringify(editedExport), 'reopen-edited-harbor.json');
  await editor.wait("!document.getElementById('export-map').disabled && document.getElementById('validation').textContent.includes('校验通过')", 'Reopen edited harbor');
  assert.deepEqual(await exportMap(editor), editedExport);
  console.log('PASS [browser 4b]: Interactive Harbor edit, invalid-number revert, gate add, undo/redo, and reopen identical.');

  // 4c. Review Bug #1: 80ms debounce race when opening unsupported proposal right after valid edit
  await openFile(editor, contractedHarborText, 'original.json');
  await editor.wait("!document.getElementById('export-map').disabled && document.getElementById('validation').textContent.includes('Harbor Env Copy')", 'Bug1 baseline');
  await setField(editor, '地图 ID', 'draft-edited-again');
  const undoBeforeBug1 = await getInfo(editor);
  // Immediately open unsupported proposal within the 80ms debounce window
  await dispatchFile(editor, proposalHarborText, 'unknown.json');
  await delay(260);
  const bug1Info = await getInfo(editor);
  assert.equal(bug1Info.invalid, true, 'Bug1: debounce must not overwrite rejection status');
  assert.equal(bug1Info.disabled, false, 'Bug1: intact valid draft must remain exportable');
  assert.equal(bug1Info.id, 'draft-edited-again');
  assert.equal(bug1Info.undoDisabled, undoBeforeBug1.undoDisabled);
  assert.equal(bug1Info.redoDisabled, undoBeforeBug1.redoDisabled);
  for (const field of expectedProposalDrops) {
    assert.ok(bug1Info.status.includes(field), `Bug1 status missing ${field}: ${bug1Info.status}`);
  }
  assert.equal((await exportMap(editor)).id, 'draft-edited-again');
  console.log('PASS [browser 4c - Bug #1]: Immediate unsupported open cancels 80ms debounce, preserves draft/undo/export.');

  // 4d. Review Bug #2: Invalid host forzero-edit-map event after valid draft
  const hostResult = await editor.evaluate(`(() => {
    let connection;
    document.dispatchEvent(new CustomEvent('forzero-edit-map', {
      detail: { text: ${JSON.stringify(proposalHarborText)}, connect: c => { connection = c; } }
    }));
    try {
      return { ok: true, value: connection.read() };
    } catch (error) {
      return { ok: false, changed: connection.changed(), msg: error.message };
    }
  })()`);
  assert.equal(hostResult.ok, false);
  assert.equal(hostResult.changed, false);
  for (const field of expectedProposalDrops) {
    assert.ok(hostResult.msg.includes(field), `Bug2 host error missing ${field}: ${hostResult.msg}`);
  }
  const bug2AfterReject = await getInfo(editor);
  assert.equal(bug2AfterReject.invalid, true);
  assert.equal(bug2AfterReject.disabled, false);
  assert.equal(bug2AfterReject.id, 'draft-edited-again');
  await setField(editor, '地图 ID', 'draft-third');
  await editor.wait("!document.getElementById('export-map').disabled && document.getElementById('validation').textContent.includes('校验通过')", 'Bug2 edit after bad host');
  assert.equal((await exportMap(editor)).id, 'draft-third');
  console.log('PASS [browser 4d - Bug #2]: Invalid host event cannot read old draft or lock export; draft stays editable.');

  // 4e. Review Bug #3: Format-valid but scene-invalid bad-spawn.json (file + drop + dismiss + repair + undo + fix)
  const beforeBug3 = await getInfo(editor);
  assert.equal(beforeBug3.repairVisible, false, 'Repair controls must not appear on a valid draft');
  await openFile(editor, badSpawnText, 'bad-spawn.json');
  let bug3Info = await getInfo(editor);
  assert.equal(bug3Info.invalid, true);
  assert.equal(bug3Info.disabled, false);
  assert.equal(bug3Info.id, 'draft-third', 'Bug3: invalid scene must not overwrite active draft');
  assert.equal(bug3Info.repairHidden, false, 'Bug3: repair prompt must appear');
  assert.equal(bug3Info.repairVisible, true);
  assert.ok(await editor.evaluate("document.getElementById('repair-prompt').getBoundingClientRect().bottom <= innerHeight + 1"),
    'Both repair choices should fit in the desktop viewport without scrolling');
  assert.equal(bug3Info.dismissHidden, false);
  assert.equal(bug3Info.undoDisabled, beforeBug3.undoDisabled);
  assert.equal(bug3Info.redoDisabled, beforeBug3.redoDisabled);
  assert.ok(bug3Info.status.includes('spawn: place this point on an open road surface'));
  assert.equal((await exportMap(editor)).id, 'draft-third');

  // Dismiss keeps current draft untouched
  await editor.evaluate("document.getElementById('repair-dismiss').click()");
  await editor.wait("document.getElementById('repair-prompt').hidden && document.getElementById('validation').textContent.includes('校验通过')", 'Bug3 dismiss');
  assert.equal((await getInfo(editor)).repairVisible, false, 'Dismiss must hide the rendered repair controls');
  assert.equal((await exportMap(editor)).id, 'draft-third');

  // Test drop path triggers the same protection & repair prompt
  await dropFile(editor, badSpawnText, 'bad-spawn-drop.json');
  await delay(180);
  bug3Info = await getInfo(editor);
  assert.equal(bug3Info.id, 'draft-third');
  assert.equal(bug3Info.repairHidden, false);

  // Accept enters repair mode; undo restores draft-third
  await editor.evaluate("document.getElementById('repair-accept').click()");
  await delay(100);
  let repairInfo = await getInfo(editor);
  assert.equal(repairInfo.id, 'bad-spawn');
  assert.equal(repairInfo.disabled, true);
  assert.equal(repairInfo.repairHidden, true);
  assert.ok(repairInfo.status.includes('spawn: place this point on an open road surface'));

  await editor.evaluate("document.getElementById('undo').click()");
  await editor.wait("!document.getElementById('export-map').disabled && document.getElementById('validation').textContent.includes('校验通过')", 'Bug3 undo');
  assert.equal((await getInfo(editor)).id, 'draft-third');

  // Re-enter repair and actually fix spawn.point [60,14] -> [3,0]
  await editor.evaluate("document.getElementById('redo').click()");
  await delay(100);
  await editor.evaluate(`[...document.querySelectorAll('#objects button')].find(b => b.textContent === '出生点').click()`);
  await setField(editor, 'X / m', '3');
  await setField(editor, 'Z / m', '0');
  await editor.wait("!document.getElementById('export-map').disabled && document.getElementById('validation').textContent.includes('校验通过')", 'Bug3 repaired');
  const repairedExport = await exportMap(editor);
  assert.equal(repairedExport.id, 'bad-spawn');
  assert.deepEqual(repairedExport.spawn.point, [3, 0]);
  await openFile(editor, JSON.stringify(repairedExport), 'reopen-repaired.json');
  await editor.wait("!document.getElementById('export-map').disabled && document.getElementById('validation').textContent.includes('校验通过')", 'Bug3 reopen repaired');
  assert.deepEqual(await exportMap(editor), repairedExport);
  console.log('PASS [browser 4e - Bug #3]: Invalid scene guarded on open/drop, dismiss/accept/undo/redo/fix/export/reopen verified.');

  // 4f. Fast consecutive async file opens completing out-of-order
  await editor.evaluate(`(() => {
    window.__origFileText = File.prototype.text;
    File.prototype.text = function () {
      const wait = this.name.startsWith('slow-') ? 220 : this.name.startsWith('fast-') ? 10 : 0;
      const promise = window.__origFileText.call(this);
      if (!wait) return promise;
      return promise.then(text => new Promise(resolve => setTimeout(() => resolve(text), wait)));
    };
  })()`);
  try {
    // Case A: valid slow Harbor + valid fast Cycle Crossing -> Cycle Crossing must win
    await dispatchFile(editor, harborText, 'slow-harbor.json');
    await dispatchFile(editor, cycleText, 'fast-cycle.json');
    await delay(360);
    let raceA = await getInfo(editor);
    assert.equal(raceA.id, 'cycle-crossing', 'Out-of-order valid open: fast-cycle must win');
    assert.equal(raceA.invalid, false);

    // Case B: invalid slow Proposal + valid fast Harbor -> Harbor must win (no stale error!)
    await dispatchFile(editor, proposalHarborText, 'slow-proposal.json');
    await dispatchFile(editor, harborText, 'fast-harbor.json');
    await delay(360);
    let raceB = await getInfo(editor);
    assert.equal(raceB.id, 'harbor', 'Out-of-order slow-bad/fast-good: harbor must win');
    assert.equal(raceB.invalid, false);
    assert.equal(raceB.disabled, false);

    // Case C: valid slow Cycle Crossing + invalid fast Proposal -> Harbor stays with Proposal error
    await dispatchFile(editor, cycleText, 'slow-cycle.json');
    await dispatchFile(editor, proposalHarborText, 'fast-proposal.json');
    await delay(360);
    let raceC = await getInfo(editor);
    assert.equal(raceC.id, 'harbor', 'Out-of-order slow-good/fast-bad: stale slow-cycle must be ignored');
    assert.equal(raceC.invalid, true);
    assert.equal(raceC.disabled, false);
    console.log('PASS [browser 4f]: Out-of-order async file opens (A/B/C) always respect latest request.');
  } finally {
    await editor.evaluate('if (window.__origFileText) { File.prototype.text = window.__origFileText; delete window.__origFileText; }');
  }

  // 4g. Embedded <script id="local-map"> startup protection (unsupported / bad-scene / valid)
  const blockedTab = await openPage(pathToFileURL(blockedLocalPath).href, true);
  await blockedTab.wait("document.getElementById('validation').classList.contains('invalid')", 'Blocked local-map startup');
  const blockedInfo = await getInfo(blockedTab);
  assert.equal(blockedInfo.disabled, true);
  assert.equal(blockedInfo.repairHidden, true);
  assert.equal(blockedInfo.repairVisible, false);
  for (const field of expectedProposalDrops) {
    assert.ok(blockedInfo.status.includes(field), `Embedded local-map missing ${field}: ${blockedInfo.status}`);
  }
  await setField(blockedTab, '地图 ID', 'try-unlock');
  await delay(150);
  assert.equal((await getInfo(blockedTab)).disabled, true, 'Blocked initial local-map must not unlock export via edits');
  console.log('PASS [browser 4g-blocked]: Embedded unsupported local-map blocks export and edits.');

  const badSceneTab = await openPage(pathToFileURL(badSceneLocalPath).href, true);
  await badSceneTab.wait("document.getElementById('validation').classList.contains('invalid')", 'Bad-scene local-map startup');
  const badSceneInfo = await getInfo(badSceneTab);
  assert.equal(badSceneInfo.disabled, true);
  assert.equal(badSceneInfo.repairHidden, false);
  assert.equal(badSceneInfo.repairVisible, true);
  assert.equal(badSceneInfo.dismissHidden, true, 'Initial bad-scene local-map must not let user export starter template');
  await badSceneTab.evaluate("document.getElementById('repair-accept').click()");
  await delay(100);
  assert.equal((await getInfo(badSceneTab)).id, 'bad-spawn');
  assert.equal((await getInfo(badSceneTab)).disabled, true);
  await badSceneTab.evaluate(`[...document.querySelectorAll('#objects button')].find(b => b.textContent === '出生点').click()`);
  await setField(badSceneTab, 'X / m', '3');
  await setField(badSceneTab, 'Z / m', '0');
  await badSceneTab.wait("!document.getElementById('export-map').disabled && document.getElementById('validation').textContent.includes('校验通过')", 'Local-map bad-spawn repaired');
  assert.equal((await exportMap(badSceneTab)).id, 'bad-spawn');
  console.log('PASS [browser 4g-repair]: Embedded invalid-scene local-map blocks starter export and allows repair.');

  const validTab = await openPage(pathToFileURL(validLocalPath).href, true);
  await validTab.wait("!document.getElementById('export-map').disabled && document.getElementById('validation').textContent.includes('Harbor')", 'Valid local-map startup');
  assert.deepEqual(await exportMap(validTab), harborParsed);
  console.log('PASS [browser 4g-valid]: Embedded valid harbor-ugc.json loaded and exported identically.');

  // 4h. Live editor illegal inputs & file rejections
  await openFile(editor, contractedHarborText, 'harbor-env-contracted.json');
  await editor.wait("!document.getElementById('export-map').disabled && document.getElementById('validation').textContent.includes('Harbor Env Copy')", 'Reload contracted harbor');
  const cleanSnapshot = await exportMap(editor);

  await setField(editor, '地图 ID', 'szu');
  await editor.wait("document.getElementById('export-map').disabled && document.getElementById('validation').classList.contains('invalid')", 'Reserved ID invalid');
  await editor.evaluate("document.getElementById('undo').click()");
  await editor.wait("!document.getElementById('export-map').disabled", 'Undo reserved ID');

  await editor.evaluate(`[...document.querySelectorAll('#objects button')].find(b => b.textContent.includes('pier-road')).click()`);
  await setField(editor, '半宽 / m', '0.5');
  await editor.wait("document.getElementById('export-map').disabled && document.getElementById('validation').classList.contains('invalid')", 'Narrow road invalid');
  await editor.evaluate("document.getElementById('undo').click()");
  await editor.wait("!document.getElementById('export-map').disabled", 'Undo narrow road');

  for (const [name, content] of [
    ['broken.json', '{'],
    ['oversize.json', ' '.repeat(limits.bytes + 4) + '{}'],
    ['unknown-asset.json', JSON.stringify({ ...baseV2, assets: [{ id: 'cone', x: 10, z: 0 }] })],
    ['v1-water.json', JSON.stringify({ ...baseV1, water: baseV2.water })],
  ]) {
    await openFile(editor, content, name);
    await editor.wait("document.getElementById('validation').classList.contains('invalid')", 'Reject ' + name);
    assert.deepEqual(await exportMap(editor), cleanSnapshot, 'Draft unchanged after rejecting ' + name);
  }
  console.log('PASS [browser 4h]: Live reserved ID, narrow road, malformed JSON, oversize, unknown asset, and v1 water all rejected cleanly.');
} finally {
  await browser?.close();
  await rm(scratch, { recursive: true, force: true });
}
console.log('ALL editor environment round-trip checks passed.');
