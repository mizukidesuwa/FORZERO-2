import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { mkdir, mkdtemp, readFile, rm, writeFile } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { dirname, join, resolve } from 'node:path';
import { pathToFileURL } from 'node:url';
import esbuild from 'esbuild';
import { starter } from '../src/data/asset-examples.js';
import { mapAuthoringLimits as limits } from '../src/data/map-authoring.js';
import { parseMapPackage, validateMapPackage } from '../src/world/map-package-format.js';
import { buildTrafficDetails, createMapPackageScene } from '../src/world/map-package-scene.js';
import { evaluateMapCandidate } from '../src/ui/asset-inspection.js';
import { mapContentHashOnHttp } from './native/map-content-hash.js';
import { makeMapAuthorKit, makeMapEditorPage } from './build-map-author-kit.mjs';
import { openTestBrowser } from './browser-runner.mjs';
import {
  exportEditorMap,
  openEditorPage,
  openMapFile,
  setInspectorField,
} from './editor-test-harness.mjs';
import { readDeterministicZipEntries } from './zip-test-reader.mjs';
import { deckFixture } from './fixtures/deck-contract.mjs';

const kitRoot = resolve(import.meta.dirname, '..');
const readText = rel => readFile(join(kitRoot, rel), 'utf8');
const sha256 = text => mapContentHashOnHttp(Buffer.from(text, 'utf8'));

const harborText = await readText('scripts/fixtures/harbor-ugc.json');
const riverworksText = await readText('scripts/fixtures/riverworks-ugc.json');
const cycleText = await readText('scripts/fixtures/cycle-crossing-ugc.json');
const taiTamText = await readText('src/world/maps/packs/tai-tam-tuk.json');
const proposalText = await readText('scripts/fixtures/harbor-env-uncontracted-proposal.json');

// Build a clean Harbor v3 sample & Riverworks v3 left-hand/reverse sample
const harborV3 = JSON.parse(harborText);
harborV3.schemaVersion = 3;
harborV3.id = 'harbor-traffic-copy';
harborV3.mapRevision = '3';
harborV3.name = 'Harbor Traffic Copy';
harborV3.roads[0].halfWidth = 5.5;
harborV3.traffic = {
  leftHand: false,
  routes: [
    { id: 'pier-flow', road: 'pier-road', direction: 'both', vehicleKinds: ['bike', 'ebike', 'shuttle', 'service'] },
  ],
  works: [
    { id: 'pier-work-1', route: 'pier-flow', fraction: 0.5, initialBarrierType: 'panel' },
  ],
};

const riverV3 = JSON.parse(riverworksText);
riverV3.schemaVersion = 3;
riverV3.id = 'riverworks-traffic-copy';
riverV3.mapRevision = '2';
riverV3.name = 'Riverworks Traffic Copy';
riverV3.roads[0].halfWidth = 5.2;
riverV3.roads[0].points = [[-56, -16], [12, -16], [100, -16]];
riverV3.roads[1].points = [[100, -16], [126, 4], [152, 38]];
riverV3.courses[0].sections[0] = { road: 'sluice-road', start: 0.1, end: 1 };
riverV3.courses[0].sections[1] = { road: 'tailrace-road', start: 0, end: 0.75 };
riverV3.traffic = {
  leftHand: true,
  routes: [
    { id: 'sluice-flow', road: 'sluice-road', direction: 'both', vehicleKinds: ['shared', 'ebike', 'shuttle'] },
    { id: 'tailrace-rev', road: 'tailrace-road', direction: 'reverse', vehicleKinds: ['bike', 'car'] },
  ],
  works: [
    { id: 'sluice-ballast', route: 'sluice-flow', fraction: 0.5, initialBarrierType: 'ballast' },
  ],
};

console.log('=== 1. v1/v2 Baseline Compatibility & v3 Contract Matrix ===');
// SHA-256 of canonical v1/v2 output from the pre-traffic parser (48d6205).
// Run on every checkout without importing another parser or network module.
for (const [label, text, expected] of [
  ['harbor-ugc', harborText, '7f0f5f97d99e2e6216494a1c9a17cb97afe971f62096c84dd9df0dfc1c19832f'],
  ['riverworks-ugc', riverworksText, '71baf348f309cb53289d3a18061878b078f37d2eeba2a0fe8b460f52c64b05a3'],
  ['cycle-crossing-ugc', cycleText, 'd5a4507ad3996de7b69ad9634f2997d8ea95672322872e64000bb4ea98325bc0'],
  ['deckFixture', deckFixture, '03c701db6c488232c934ceaa748593132080eed6550e1dc4eb0ece27bc4c9dce'],
  ['tai-tam-tuk', taiTamText, 'd4c19306b7ee964cffc103c797d55b67b63b3999cafd7a13e03396e45e407952'],
  ['starter', JSON.stringify(starter()), '11236b5f3580b095c6b6e726cf133ebc8eb7822c84ad5f2242994a3febf92228'],
]) {
  const canonical = JSON.stringify(parseMapPackage(text));
  assert.equal(sha256(canonical), expected, 'v1/v2 canonical changed for '+label);
  assert.equal(JSON.stringify(parseMapPackage(canonical)), canonical, 'Round trip changed '+label);
}
console.log('PASS: 6 v1/v2 maps canonical hashes and round trips.');

// Explicitly disabled v3 (omitted traffic) & empty traffic
const harborV3Omitted = JSON.parse(harborText);
harborV3Omitted.schemaVersion = 3;
const parsedOmitted = parseMapPackage(JSON.stringify(harborV3Omitted));
assert.equal(Object.hasOwn(parsedOmitted, 'traffic'), false);
assert.equal(buildTrafficDetails(parsedOmitted, createMapPackageScene(parsedOmitted)), null);

const harborV3Empty = { ...harborV3Omitted, traffic: { leftHand: false, routes: [], works: [] } };
const parsedEmpty = parseMapPackage(JSON.stringify(harborV3Empty));
assert.deepEqual(parsedEmpty.traffic, { leftHand: false, routes: [], works: [] });
const emptyDetails = buildTrafficDetails(parsedEmpty, createMapPackageScene(parsedEmpty));
assert.deepEqual(emptyDetails, { schema: 1, leftHand: false, paths: [], routes: [], works: [] });

// Hash changes when traffic changes
const harborV3Ballast = structuredClone(harborV3);
harborV3Ballast.traffic.works[0].initialBarrierType = 'ballast';
assert.notEqual(
  sha256(JSON.stringify(parseMapPackage(JSON.stringify(harborV3)))),
  sha256(JSON.stringify(parseMapPackage(JSON.stringify(harborV3Ballast)))),
);
assert.deepEqual(parseMapPackage(JSON.stringify(parseMapPackage(JSON.stringify(harborV3)))), parseMapPackage(JSON.stringify(harborV3)));

// Contract negative matrix
const badFormatCases = [
  ['schemaVersion 4', { ...harborV3, schemaVersion: 4 }, /version 1, 2 or 3/],
  ['v2 with traffic', { ...harborV3, schemaVersion: 2 }, /traffic requires version 3/],
  ['missing leftHand', { ...harborV3, traffic: { routes: [], works: [] } }, /traffic\.leftHand/],
  ['missing routes', { ...harborV3, traffic: { leftHand: false, works: [] } }, /traffic\.routes/],
  ['missing works', { ...harborV3, traffic: { leftHand: false, routes: [] } }, /traffic\.works/],
  ['duplicate route id', { ...harborV3, traffic: { leftHand: false, routes: [harborV3.traffic.routes[0], { ...harborV3.traffic.routes[0], road: 'service-track' }], works: [] } }, /duplicate route ID/],
  ['duplicate road binding', { ...harborV3, traffic: { leftHand: false, routes: [harborV3.traffic.routes[0], { ...harborV3.traffic.routes[0], id: 'r2' }], works: [] } }, /duplicate road binding/],
  ['dangling road ref', { ...harborV3, traffic: { leftHand: false, routes: [{ id: 'r1', road: 'nope', direction: 'both', vehicleKinds: ['bike'] }], works: [] } }, /unknown road/],
  ['dangling work route', { ...harborV3, traffic: { leftHand: false, routes: [], works: [{ id: 'w1', route: 'nope', fraction: 0.5, initialBarrierType: 'panel' }] } }, /unknown traffic route/],
  ['one-way work site', { ...harborV3, traffic: { leftHand: false, routes: [{ ...harborV3.traffic.routes[0], direction: 'forward' }], works: [{ id: 'w1', route: 'pier-flow', fraction: 0.5, initialBarrierType: 'panel' }] } }, /two-way/],
  ['illegal vehicle kind cone', { ...harborV3, traffic: { leftHand: false, routes: [{ ...harborV3.traffic.routes[0], vehicleKinds: ['cone'] }], works: [] } }, /unsupported vehicle kind/],
  ['duplicate vehicle kind', { ...harborV3, traffic: { leftHand: false, routes: [{ ...harborV3.traffic.routes[0], vehicleKinds: ['bike', 'bike'] }], works: [] } }, /duplicate vehicle kind/],
  ['empty vehicle kinds', { ...harborV3, traffic: { leftHand: false, routes: [{ ...harborV3.traffic.routes[0], vehicleKinds: [] }], works: [] } }, /expected 1–8/],
  ['bad direction', { ...harborV3, traffic: { leftHand: false, routes: [{ ...harborV3.traffic.routes[0], direction: 'sideways' }], works: [] } }, /forward, reverse or both/],
  ['bad barrierType', { ...harborV3, traffic: { leftHand: false, routes: harborV3.traffic.routes, works: [{ ...harborV3.traffic.works[0], initialBarrierType: 'concrete' }] } }, /panel or ballast/],
  ['fraction 0', { ...harborV3, traffic: { leftHand: false, routes: harborV3.traffic.routes, works: [{ ...harborV3.traffic.works[0], fraction: 0 }] } }, /strictly between 0 and 1/],
  ['fraction 1', { ...harborV3, traffic: { leftHand: false, routes: harborV3.traffic.routes, works: [{ ...harborV3.traffic.works[0], fraction: 1 }] } }, /strictly between 0 and 1/],
  ['over route limit', { ...harborV3, traffic: { leftHand: false, routes: Array.from({ length: limits.trafficRoutes + 1 }, (_, i) => ({ id: 'r-' + i, road: 'pier-road', direction: 'both', vehicleKinds: ['bike'] })), works: [] } }, new RegExp('expected 0–'+limits.trafficRoutes)],
  ['over work limit', { ...harborV3, traffic: { leftHand: false, routes: harborV3.traffic.routes, works: Array.from({ length: limits.trafficWorks + 1 }, (_, i) => ({ id: 'w-' + i, route: 'pier-flow', fraction: 0.5, initialBarrierType: 'panel' })) } }, new RegExp('expected 0–'+limits.trafficWorks)],
  ['unknown physics field in work', { ...harborV3, traffic: { leftHand: false, routes: harborV3.traffic.routes, works: [{ ...harborV3.traffic.works[0], mass: 12 }] } }, /mass/],
  ['unknown field in traffic', { ...harborV3, traffic: { ...harborV3.traffic, seed: 42 } }, /traffic\.seed/],
  ['unknown field in route', { ...harborV3, traffic: { leftHand: false, routes: [{ ...harborV3.traffic.routes[0], speed: 9 }], works: [] } }, /speed/],
];
for (const [label, obj, pattern] of badFormatCases) {
  assert.throws(() => parseMapPackage(JSON.stringify(obj)), pattern, label);
}

// Scene pre-check negative matrix
function blockWorkLane(map) {
  Object.assign(map.assets[0], { x: 120, z: 4.38, collides: true });
}
const badSceneCases = [
  ['narrow road work', m => { m.roads[0].halfWidth = 4.0; }, /halfWidth >= 4\.72/],
  ['short road route', m => { m.roads[1].points = [[212, 0], [220, 0]]; m.traffic = { leftHand: false, routes: [{ id: 'tiny', road: 'service-track', direction: 'forward', vehicleKinds: ['bike'] }], works: [] }; }, /at least 25 m/],
  ['end margin < 59 m', m => { m.traffic.works[0].fraction = 0.1; }, /at least 59 m/],
  ['sharp bend work', m => { m.roads[0].points = [[0, 0], [80, 0], [115, 0], [122, 12], [160, 12], [238, 12]]; m.traffic.works[0].fraction = 0.48; }, /straight approach/],
  ['two works too close', m => { m.traffic.works.push({ id: 'w2', route: 'pier-flow', fraction: 0.55, initialBarrierType: 'ballast' }); }, /145 m apart/],
  ['work blocked by barrier', blockWorkLane, /blocked by an obstacle/],
  ['route intersects water', m => { m.water = [{ minX: 100, maxX: 140, minZ: 2.5, maxZ: 6, level: 2 }]; }, /water hazard/],
];
for (const [label, mutate, pattern] of badSceneCases) {
  const copy = structuredClone(harborV3);
  mutate(copy);
  const res = evaluateMapCandidate(JSON.stringify(copy));
  assert.equal(res.status, 'invalid-scene', label);
  assert.match(res.error.message, pattern, label);
}

// Deck bridge & underpass ambiguity rejection
const deckFlyover = JSON.parse(deckFixture);
deckFlyover.schemaVersion = 3;
deckFlyover.traffic = { leftHand: false, routes: [{ id: 'on-bridge', road: 'deck-approach', direction: 'both', vehicleKinds: ['bike'] }], works: [] };
assert.match(evaluateMapCandidate(JSON.stringify(deckFlyover)).error.message, /flyover deck road/);

const deckUnderpass = JSON.parse(deckFixture);
deckUnderpass.schemaVersion = 3;
deckUnderpass.traffic = { leftHand: false, routes: [{ id: 'under-bridge', road: 'lock-road', direction: 'both', vehicleKinds: ['bike'] }], works: [] };
assert.match(evaluateMapCandidate(JSON.stringify(deckUnderpass)).error.message, /bridge\/underpass zone/);

// Legacy proposal MUST still be rejected with exact 6 paths
const propRes = evaluateMapCandidate(proposalText);
assert.equal(propRes.status, 'unsupported-fields');
assert.deepEqual(propRes.unsupportedFields, ['traffic', 'workEvents', 'dynamicObjects', 'roads[0].traffic', 'assets[0].instanceId', 'assets[0].workType']);
console.log(`PASS: ${badFormatCases.length} format negatives, ${badSceneCases.length} scene negatives, 2 bridge-layer rejections, and legacy proposal rejected.`);

// Verify CLI assets.mjs check agrees on v3 positive & negatives
const runCli = (args, input) => {
  const r = spawnSync(process.execPath, ['scripts/assets.mjs', 'check', ...args, '--json'], { cwd: kitRoot, encoding: 'utf8', input });
  return { status: r.status, payload: JSON.parse(r.stdout) };
};
assert.equal(runCli(['-'], JSON.stringify(harborV3)).status, 0);
assert.equal(runCli(['-'], JSON.stringify(riverV3)).status, 0);
assert.equal(runCli(['scripts/fixtures/harbor-env-uncontracted-proposal.json']).status, 1);
const cliBadWork = structuredClone(harborV3);
cliBadWork.traffic.works[0].mass = 10;
const cliBadRes = runCli(['-'], JSON.stringify(cliBadWork));
assert.equal(cliBadRes.status, 1);
assert.equal(cliBadRes.payload.issues[0].code, 'FIELD');
assert.equal(cliBadRes.payload.issues[0].part, 'traffic.works[0].mass');
const blocked = structuredClone(harborV3);
blockWorkLane(blocked);
const blockedResult = runCli(['-'], JSON.stringify(blocked));
assert.equal(blockedResult.status, 1);
const siteIssue = blockedResult.payload.issues[0];
assert.equal(siteIssue.asset, blocked.id);
assert.equal(siteIssue.part, 'traffic.works[0].fraction');
assert.match(siteIssue.hint, /blocked by an obstacle/);
assert.doesNotMatch(siteIssue.hint, /assets\.mjs describe/);
blocked.assets[0].width = -1;
const assetIssue = runCli(['-'], JSON.stringify(blocked)).payload.issues[0];
assert.equal(assetIssue.asset, blocked.assets[0].id);
assert.equal(assetIssue.part, 'assets[0].width');
console.log('PASS: CLI assets.mjs check parity on v3 positive & negative cases.');

console.log('=== 2. Embedded JS convertMap Bundle Verification ===');
const bundled = await esbuild.build({
  entryPoints: [join(kitRoot, 'scripts/native/embedded.mjs')],
  bundle: true,
  write: false,
  format: 'iife',
  minify: true,
  drop: ['console'],
  target: 'es2022',
  legalComments: 'none',
  plugins: [{
    name: 'assert',
    setup(build) {
      build.onResolve({ filter: /^node:assert\/strict$/ }, () => ({ path: 'assert', namespace: 'builtin' }));
      build.onLoad({ filter: /.*/, namespace: 'builtin' }, () => ({
        contents: 'function ok(v,m){if(!v)throw Error(m||"Invalid map geometry")}export default {ok,equal:(a,b,m)=>ok(a===b,m)}',
      }));
    },
  }],
});
const origTextEncoder = new TextEncoder();
const origBuffer = globalThis.Buffer;
const origTextEncoderClass = globalThis.TextEncoder;
const utf8Fn = s => new Uint8Array(origTextEncoder.encode(s));
let convertedV1, convertedV3, convertedRiverV3;
try {
  globalThis.utf8 = utf8Fn;
  new Function(bundled.outputFiles[0].text)();
  convertedV1 = globalThis.convertMap(harborText, null, null);
  convertedV3 = globalThis.convertMap(JSON.stringify(harborV3), null, null);
  convertedRiverV3 = globalThis.convertMap(JSON.stringify(riverV3), null, null);
} finally {
  globalThis.Buffer = origBuffer;
  globalThis.TextEncoder = origTextEncoderClass;
  delete globalThis.utf8;
  delete globalThis.convertMap;
}
const detailsV1 = JSON.parse(convertedV1.details);
assert.equal(Object.hasOwn(detailsV1, 'traffic'), false, 'v1 convertMap details must stay traffic-free');

const detailsV3 = JSON.parse(convertedV3.details);
assert.equal(detailsV3.traffic.schema, 1);
assert.equal(detailsV3.traffic.leftHand, false);
assert.equal(detailsV3.traffic.paths.length, 1);
assert.equal(detailsV3.traffic.paths[0].road, 'pier-road');
assert.equal(detailsV3.traffic.paths[0].rows.length % 4, 0);
assert.equal(detailsV3.traffic.routes.length, 1);
assert.equal(detailsV3.traffic.works.length, 1);
assert.equal(detailsV3.traffic.works[0].path, 0);
assert.equal(detailsV3.traffic.works[0].initialBarrierTypeId, 1);
assert.ok(Math.abs(detailsV3.traffic.works[0].at - detailsV3.traffic.paths[0].length * 0.5) < 1e-9);
// Compare with Node buildTrafficDetails directly
const directScene = createMapPackageScene(parseMapPackage(JSON.stringify(harborV3)));
assert.deepEqual(detailsV3.traffic, buildTrafficDetails(parseMapPackage(JSON.stringify(harborV3)), directScene));

const detailsRiverV3 = JSON.parse(convertedRiverV3.details);
assert.equal(detailsRiverV3.traffic.leftHand, true);
assert.equal(detailsRiverV3.traffic.paths.length, 2);
assert.equal(detailsRiverV3.traffic.works[0].initialBarrierTypeId, 2);
// Original JSON must remain untouched without generated rows
assert.equal(harborV3.traffic.routes[0].path, undefined);
console.log(`PASS: Embedded convertMap IIFE (${bundled.outputFiles[0].contents.length} bytes) matches Node buildTrafficDetails; v1 untouched.`);

console.log('=== 3. Large Map Performance & Offline ZIP Check ===');
const t0 = performance.now();
const taiTamPack = parseMapPackage(taiTamText);
createMapPackageScene(taiTamPack);
const taiTamMs = performance.now() - t0;
assert.ok(taiTamMs < 5000, `Large map validation too slow: ${taiTamMs} ms`);
const editorHtml = await makeMapEditorPage();
const { archive } = await makeMapAuthorKit();
console.log(`METRICS: taiTamCheckMs=${taiTamMs.toFixed(1)} editorHtmlBytes=${Buffer.byteLength(editorHtml, 'utf8')} kitZipBytes=${archive.length} embeddedBytes=${bundled.outputFiles[0].contents.length}`);

const scratch = await mkdtemp(join(tmpdir(), 'forzero-ugc-browser-'));
const zipDir = join(scratch, 'zip');
await mkdir(zipDir, { recursive: true });
for (const [name, content] of readDeterministicZipEntries(archive)) {
  const dest = join(zipDir, name);
  await mkdir(dirname(dest), { recursive: true });
  await writeFile(dest, content);
}
const zipCliOk = spawnSync(process.execPath, ['scripts/assets.mjs', 'check', 'examples/harbor.json', '--json'], { cwd: zipDir, encoding: 'utf8' });
assert.equal(zipCliOk.status, 0, zipCliOk.stderr + zipCliOk.stdout);
const zipV3Path = join(zipDir, 'harbor-v3.json');
await writeFile(zipV3Path, JSON.stringify(harborV3, null, 2));
const zipCliV3 = spawnSync(process.execPath, ['scripts/assets.mjs', 'check', 'harbor-v3.json', '--json'], { cwd: zipDir, encoding: 'utf8' });
assert.equal(zipCliV3.status, 0, zipCliV3.stderr + zipCliV3.stdout);
console.log('PASS: Offline ZIP extracted and checked both v1 harbor.json and v3 harbor-v3.json.');

console.log('=== 4. Real Browser Interactive E2E (Harbor v3, Riverworks v3, Deck) ===');
let browser;
try {
  browser = await openTestBrowser({ launchArgs: ['--window-size=1360,880'] });
  const { rpc } = browser;
  const openPage = (url, isolate = false) => openEditorPage(rpc, url, {
    isolate,
    timeoutMs: 30_000,
    pollMs: 80,
    formatTimeoutError: async (label, evaluate) => `${label}: ${await evaluate("document.getElementById('validation').textContent")}`,
  });
  const openFile = (tab, text, name) => openMapFile(tab, text, name);
  const setField = (tab, label, value) => setInspectorField(tab, label, value);
  const exportMap = tab => exportEditorMap(tab, { allowNull: true });

  const editorUrl = pathToFileURL(join(zipDir, 'map-editor.html')).href;
  const tab = await openPage(editorUrl);
  await tab.wait("document.getElementById('validation').textContent.includes('校验通过')", 'startup');

  // Harbor v1 -> widen road -> enable v3 -> add route & work -> switch panel/ballast -> rename road -> undo/redo -> export -> reopen
  await openFile(tab, harborText, 'harbor-copy.json');
  await tab.wait("!document.getElementById('export-map').disabled && document.getElementById('validation').textContent.includes('Harbor')", 'open harbor');
  await setField(tab, '地图 ID', 'harbor-ui-v3');
  await tab.evaluate("[...document.querySelectorAll('#objects button')].find(b => b.textContent.includes('pier-road')).click()");
  await setField(tab, '半宽 / m', '5.5');
  await tab.evaluate("[...document.querySelectorAll('#objects button')].find(b => b.textContent === '地图属性').click()");
  await tab.evaluate("document.getElementById('enable-traffic').click()");
  await tab.evaluate("document.getElementById('add-traffic-route').click()");
  await tab.evaluate("[...document.querySelectorAll('#objects button')].find(b => b.textContent === '地图属性').click()");
  await tab.evaluate("document.getElementById('add-traffic-work').click()");
  await tab.wait("!document.getElementById('export-map').disabled && document.getElementById('validation').textContent.includes('校验通过')", 'harbor v3 valid');
  await setField(tab, '沿路比例', '0.52');
  await setField(tab, '首轮围挡预设', 'ballast');
  await tab.wait("!document.getElementById('export-map').disabled", 'ballast valid');
  assert.equal((await exportMap(tab)).traffic.works[0].initialBarrierType, 'ballast');
  await setField(tab, '首轮围挡预设', 'panel');
  await tab.wait("!document.getElementById('export-map').disabled", 'panel valid');

  // Rename road pier-road -> pier-main and confirm route + course update without dangling refs
  await tab.evaluate("[...document.querySelectorAll('#objects button')].find(b => b.textContent.includes('pier-road')).click()");
  await setField(tab, '道路 ID', 'pier-main');
  await tab.wait("!document.getElementById('export-map').disabled && document.getElementById('validation').textContent.includes('校验通过')", 'road rename valid');

  // Undo & redo road rename
  await tab.evaluate("document.getElementById('undo').click()");
  await tab.wait("!document.getElementById('export-map').disabled", 'undo rename');
  assert.equal((await exportMap(tab)).traffic.routes[0].road, 'pier-road');
  await tab.evaluate("document.getElementById('redo').click()");
  await tab.wait("!document.getElementById('export-map').disabled", 'redo rename');
  const uiExport = await exportMap(tab);
  assert.equal(uiExport.schemaVersion, 3);
  assert.equal(uiExport.traffic.routes[0].road, 'pier-main');
  assert.equal(uiExport.courses[0].sections[0].road, 'pier-main');
  assert.equal(uiExport.traffic.works[0].fraction, 0.52);
  assert.equal(uiExport.traffic.works[0].initialBarrierType, 'panel');

  // Reopen in fresh isolated browser tab and verify identical re-export
  const tab2 = await openPage(editorUrl, true);
  await tab2.wait("document.getElementById('validation').textContent.includes('校验通过')", 'tab2 startup');
  await openFile(tab2, JSON.stringify(uiExport), 'reopen-harbor-v3.json');
  await tab2.wait("!document.getElementById('export-map').disabled && document.getElementById('validation').textContent.includes('校验通过')", 'tab2 reopen');
  assert.deepEqual(await exportMap(tab2), uiExport);
  console.log('PASS [browser]: Harbor v1 -> v3 UI create/edit/switch-panel/ballast/rename/undo/redo/export/reopen identical.');

  // Second structurally different map: Riverworks v3 (left-hand + reverse + ballast)
  await openFile(tab, JSON.stringify(riverV3), 'riverworks-v3.json');
  await tab.wait("!document.getElementById('export-map').disabled && document.getElementById('validation').textContent.includes('Riverworks Traffic Copy')", 'open riverworks v3');
  const riverOut = await exportMap(tab);
  assert.equal(riverOut.traffic.leftHand, true);
  assert.equal(riverOut.traffic.routes[1].direction, 'reverse');
  assert.equal(riverOut.traffic.works[0].initialBarrierType, 'ballast');
  // Opening invalid bridge v3 must NOT overwrite Riverworks draft
  await openFile(tab, JSON.stringify(deckFlyover), 'deck-bad-v3.json');
  await tab.wait("document.getElementById('validation').classList.contains('invalid')", 'reject bridge v3');
  assert.equal((await exportMap(tab)).id, 'riverworks-traffic-copy');
  console.log('PASS [browser]: Riverworks v3 (leftHand, reverse, ballast) & bridge rejection preserve active draft.');
} finally {
  await browser?.close();
  await rm(scratch, { recursive: true, force: true });
}

if (process.env.FORZERO_EXPORT_SAMPLES) {
  const dir = process.env.FORZERO_EXPORT_SAMPLES;
  await mkdir(join(dir, 'samples'), { recursive: true });
  await mkdir(join(dir, 'convert-io'), { recursive: true });
  await writeFile(join(dir, 'samples/harbor-v3-traffic-works.json'), JSON.stringify(harborV3, null, 2) + '\n');
  await writeFile(join(dir, 'samples/riverworks-v3-lefthand-reverse.json'), JSON.stringify(riverV3, null, 2) + '\n');
  await writeFile(join(dir, 'convert-io/input-harbor-v3.json'), JSON.stringify(harborV3, null, 2) + '\n');
  await writeFile(join(dir, 'convert-io/output-harbor-v3-details.json'), JSON.stringify(JSON.parse(convertedV3.details), null, 2) + '\n');
  await writeFile(join(dir, 'map-editor.html'), editorHtml, 'utf8');
}
console.log('ALL UGC traffic & works verification checks passed.');
