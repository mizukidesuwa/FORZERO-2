// Run from the FORZERO-2 checkout with Node and a C++20 compiler.
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { existsSync, mkdirSync, readFileSync } from 'node:fs';
import { resolve } from 'node:path';
import { rideAudioTargets } from '../../../FORZERO-6/src/ride/ride-feedback.js';
import { rideFeedback } from '../../../FORZERO-6/src/data/ride-controls.js';
import { installAudioUnlock, updateRideAudio } from '../../../FORZERO-6/src/ui/audio.js';

const cwd = resolve(import.meta.dirname, '../..');
const baseline = JSON.parse(readFileSync(resolve(cwd, 'baselines/hk-dam-r5/params.json'), 'utf8'));
assert.deepEqual(rideFeedback, baseline.controls.rideFeedback, 'rideFeedback changed since HK dam r5');

// Record the first bandpass and its gain directly from updateRideAudio.
// No browser, device, or player storage is required.
const filters = [];
const param = () => ({ setTargetAtTime(value) { this.target = value; } });
const audioNode = () => ({
  gain: param(), frequency: param(), Q: {}, connect(dst) { this.output = dst; }, start() {},
});
globalThis.AudioContext = class {
  state = 'running';
  currentTime = 0;
  sampleRate = 48000;
  createBuffer(_, length) { return { getChannelData: () => new Float32Array(length) }; }
  createBufferSource = audioNode;
  createGain = audioNode;
  createOscillator = audioNode;
  createBiquadFilter() {
    const filter = audioNode();
    filters.push(filter);
    return filter;
  }
};
globalThis.window = { addEventListener(event, unlock) { if (event === 'keydown') unlock(); } };
installAudioUnlock();

const cases = [
  { speed: 0 }, { speed: 1.2 }, { speed: 2.8 }, { speed: 2.801 },
  { speed: -10, slip: .7 }, { speed: 24 }, { throttle: .08 }, { brake: .1 },
  { throttle: .079, brake: .099 }, { brake: 1 }, { dynamicLoad: .8 },
  { gripLoad: .96 }, { gripLoad: .75, dynamicLoad: 1.2, slip: .6 },
  { surfaceKind: 'gravel', roughness: .9 }, { surfaceKind: 'grass' },
  { terrainContact: { front: true, rear: true, frontSurface: 'grass', rearSurface: 'gravel' } },
  { terrainContact: { front: false, rear: true, rearSurface: 'gravel' } },
  { terrainContact: { front: true, rear: false }, surfaceKind: 'grass' },
  { terrainContact: { front: false, rear: false }, slip: .9 },
  { contactImpulse: .33 }, { landingImpulse: .75, contactImpulse: .9 },
  { landingImpulse: 1.1, contactImpulse: 1 }, { rpm: 0, slip: .2 },
  { rpm: 7000, skillForce: 1.5, throttle: .95, slip: .65 },
  { rpm: 3600, regenDrag: 1, skillForce: .4, slip: 1.1 },
];
const samples = ['bike', 'trail'].flatMap(vehicle =>
  cases.map(sample => ({ vehicle, speed: 10, rpm: 1300, ...sample })));
const names = ['windGain', 'windFrequency', 'surfaceGain', 'surfaceFrequency', 'grainRate',
  'grainDepth', 'slipGain', 'slipFrequency', 'thump', 'thumpFrequency', 'landingNoise',
  'motorGain', 'motorFrequency', 'freewheelRate'];

const output = resolve(cwd, 'build/audio-reference');
mkdirSync(output, { recursive: true });
const executable = resolve(output, process.platform === 'win32' ? 'probe.exe' : 'probe');
const gcc = resolve(cwd, 'build/local-gcc').replaceAll('\\', '/');
const prefix = existsSync(gcc + '/cc1plus.exe') ? ['-B' + gcc + '/'] : [];
if (process.platform === 'win32') prefix.push('-static');
execFileSync(process.env.CXX || 'g++', [...prefix, '-std=c++20', '-Wall', '-Wextra', '-Wpedantic',
  '-Isrc', 'tools/audio-reference/probe.cpp', 'src/core/json.cpp', '-o', executable], { cwd, stdio: 'inherit' });
const input = samples.map(s => JSON.stringify(s)).join('\n') + '\n';
const rows = execFileSync(executable, [], { cwd, input, encoding: 'utf8' }).trim().split(/\r?\n/);
assert.equal(rows.length, samples.length);
let maxError = 0;
let firstDifference = null;
for (const [i, sample] of samples.entries()) {
  const values = rows[i].split(' ').map(Number);
  assert.equal(values.length, names.length);
  updateRideAudio(sample, 0);
  const wind = filters[0];
  assert.equal(wind.type, 'bandpass');
  assert.equal(wind.Q.value, .9);
  const expected = rideAudioTargets(sample);
  expected.windGain = wind.output.gain.target;
  expected.windFrequency = wind.frequency.target;
  expected.motorGain = expected.motor?.gain ?? 0;
  expected.motorFrequency = expected.motor?.frequency ?? 0;
  for (const [j, field] of names.entries()) {
    const error = Math.abs(expected[field] - values[j]);
    if (error && !firstDifference) firstDifference = { i, sample, field, error };
    assert.ok(error < 1e-12, JSON.stringify({ i, sample, field, expected: expected[field], actual: values[j], error }));
    maxError = Math.max(maxError, error);
  }
}
console.log('Ride audio targets match FORZERO-6', {
  samples: samples.length, fields: names.length, maxError, firstDifference,
});
