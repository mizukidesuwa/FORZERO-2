// Scripted contacts only. Run with Node 22 from FORZERO-2, with FORZERO-6 beside it.
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { mkdir, readFile, writeFile } from 'node:fs/promises';
import { resolve } from 'node:path';
import { STEP_MS } from '../../../FORZERO-6/src/core/clock.js';
import { RIDE_RULES_REVISION } from '../../../FORZERO-6/src/data/ride-controls.js';
import { createDriveInput } from '../../../FORZERO-6/src/ui/drive-input.js';

const root = resolve(import.meta.dirname, '../..');
assert.equal(RIDE_RULES_REVISION, 'ride-controls-v8');

// TouchLayout(1280, 720, false, false), hud_scale = 1. The geometry is fixed
// for this fixture. All hit testing, filtering and sampling run in drive-input.js.
class Button {
  classList = { toggle() {} };
  constructor(drive, left, top = 564, height = 124) {
    this.dataset = { drive };
    this.rect = { left, top, width: 132, height, right: left + 132, bottom: top + height };
  }
  getBoundingClientRect() { return this.rect; }
}
const buttons = [
  new Button('left', 30), new Button('right', 172),
  new Button('gas', 1118), new Button('brake', 976), new Button('sprint', 1118, 492, 62),
];

// [ms, action, finger, x, y]. Multiples of 5 and 45 give exact SDL float
// coordinates when normalized by 1280 and 720. Ties follow array order.
const events = [];
function scenario(name, rows) {
  for (const [time, type, id, x, y = 630] of rows) {
    assert.ok(time > 0 && time >= (events.at(-1)?.time ?? 0));
    events.push({ type, time, case: name, id, x, y });
  }
}
scenario('tap', [
  [25, 'down', 1, 95], [63, 'up', 1, 95],
]);
scenario('hold', [
  [200, 'down', 1, 95], [420, 'up', 1, 95],
]);
scenario('reverse', [
  // Re-press on the reverse window boundary, then just outside it.
  [520, 'down', 1, 240], [610, 'up', 1, 240],
  [711, 'down', 1, 95], [805, 'up', 1, 95],
]);
scenario('takeover', [
  [950, 'down', 1, 95], [1000, 'down', 2, 240],
  [1020, 'move', 1, 145], [1090, 'up', 2, 240], [1140, 'up', 1, 145],
]);
scenario('slide', [
  [1275, 'down', 1, 135], [1300, 'move', 1, 145], [1320, 'move', 1, 150],
  [1340, 'move', 1, 165], [1360, 'move', 1, 185], [1380, 'move', 1, 240],
  [1400, 'move', 1, 95, 450], [1420, 'move', 1, 135], [1450, 'up', 1, 135],
]);
scenario('pedals', [
  // Cross the gap, skim the adjacent pedal, switch, then leave and re-enter.
  [1550, 'down', 1, 1185], [1570, 'move', 1, 1115], [1590, 'move', 1, 1105],
  [1610, 'move', 1, 1100], [1630, 'move', 1, 1120], [1650, 'move', 1, 1125],
  [1670, 'move', 1, 1185, 540], [1690, 'move', 1, 900],
  [1710, 'move', 1, 1040], [1740, 'up', 1, 1040],
]);
scenario('sprint-brake', [
  [1800, 'down', 1, 1185, 540], [1830, 'down', 2, 1040], [1850, 'down', 3, 1185],
  [1880, 'cancel', 3, 1185], [1900, 'cancel', 2, 1040], [1930, 'up', 1, 1185, 540],
]);
scenario('cancel', [
  [2025, 'down', 1, 95], [2025, 'down', 2, 1040],
  [2080, 'cancel', 1, 95], [2110, 'down', 1, 240], [2140, 'cancel', 2, 1040],
  [2300, 'up', 1, 240],
]);
scenario('between-ticks', [
  // Two presses in one physics interval must survive in brakePress.
  [2451, 'down', 1, 1040], [2453, 'up', 1, 1040],
  [2455, 'down', 1, 1040], [2457, 'up', 1, 1040],
]);

// Supply only the DOM surface used by the two-button mode. A single late
// delivery time exercises the source's handling of original event timestamps.
function capture(native) {
  const handlers = new Map();
  const addEventListener = (type, listener) => {
    assert.ok(!handlers.has(type), type);
    handlers.set(type, listener);
  };
  const pad = {
    addEventListener,
    querySelectorAll: selector => selector === '[data-drive]' ? buttons : [],
    querySelector: () => null,
  };
  if (native) pad.ontouchstart = null;
  Object.assign(globalThis, {
    window: { addEventListener }, HTMLButtonElement: Button,
    performance: { now: () => events.at(-1).time + 100 },
  });
  const input = createDriveInput(pad, { enabled: () => true, touchSize: () => 100 });
  const names = { down: 'touchstart', up: 'touchend', move: 'touchmove', cancel: 'touchcancel' };
  const rows = [];
  let index = 0;
  for (let tick = 1; tick <= 300; ++tick) {
    const time = tick * STEP_MS;
    while (events[index]?.time <= time) {
      const event = events[index++];
      const point = { clientX: event.x, clientY: event.y, target: null };
      const type = native ? names[event.type] : 'pointer' + event.type;
      const payload = native ? { changedTouches: [{ ...point, identifier: event.id }] }
        : { ...point, pointerType: 'touch', pointerId: event.id };
      handlers.get(type)({ type, timeStamp: event.time, cancelable: true, preventDefault() {}, ...payload });
      rows.push(event);
    }
    const { steering, gas, gasPressure = 0, brake, brakePressure = 0, digitalBrake = false,
      brakePress = 0, sprint, left, right } = input.at(time);
    rows.push({ type: 'sample', time, case: events[index - 1]?.case ?? 'idle',
      steering, gas, gasPressure, brake, brakePressure, digitalBrake, brakePress, sprint, left, right });
  }
  assert.equal(index, events.length);
  assert.equal(input.touches.size, 0);
  assert.equal(rows.at(-1).brakePress, 6);
  return rows;
}

const rows = capture(true);
assert.deepEqual(capture(false), rows, 'Touch and pointer paths diverged');
const dir = resolve(root, 'build');
await mkdir(dir, { recursive: true });
await writeFile(resolve(dir, 'touch-reference.jsonl'), rows.map(row => JSON.stringify(row)).join('\n') + '\n');
console.log(`${RIDE_RULES_REVISION}, 1280x720, ${events.length} events, ${rows.length - events.length} samples, touch = pointer`);
for (const file of ['ui/drive-input.js', 'data/ride-controls.js', 'core/clock.js', 'ride/control-state.js', 'core/math.js']) {
  const source = await readFile(resolve(root, '../FORZERO-6/src', file));
  console.log(createHash('sha256').update(source).digest('hex'), file);
}
