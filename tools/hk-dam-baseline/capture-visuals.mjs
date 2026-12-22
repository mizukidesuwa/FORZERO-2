// @ts-check
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { createReadStream } from 'node:fs';
import { mkdir, readFile, writeFile } from 'node:fs/promises';
import { join, resolve } from 'node:path';
import { setTimeout as delay } from 'node:timers/promises';
import { pathToFileURL } from 'node:url';

import { isSoftwareRenderer, openTestBrowser } from '../../../FORZERO-6/scripts/browser-runner.mjs';
import { weatherChoices } from '../../../FORZERO-6/src/render/atmosphere.js';

const REPO_ROOT = resolve(import.meta.dirname, '../..');
const FORZERO6_ROOT = resolve(REPO_ROOT, '../FORZERO-6');
const DESKTOP_DIR = resolve(FORZERO6_ROOT, 'dist-v2/desktop');
const BASELINE_DIR = resolve(REPO_ROOT, 'baselines/hk-dam-r5');
const VISUALS_DIR = resolve(BASELINE_DIR, 'visuals');
const STILLS_DIR = resolve(VISUALS_DIR, 'stills');
const MOTION_DIR = resolve(VISUALS_DIR, 'motion');

const CAPTURE_ORIGIN_MS = 120000;
const STILL_SETTLE_FRAMES = 45;

async function sha256File(filePath) {
  const hash = createHash('sha256');
  for await (const chunk of createReadStream(filePath)) hash.update(chunk);
  return hash.digest('hex');
}

async function readJsonl(filePath) {
  const raw = await readFile(filePath, 'utf8');
  return raw.trim().split(/\r?\n/).filter(Boolean).map(line => JSON.parse(line));
}

// Injected into the isolated page before navigation so rAF timestamps, uTime,
// and WebGL2 scene uniform / pixel readback stay deterministic.
function instrumentPage(campus, preludeEpoch) {
  const clock = performance.now.bind(performance);
  const raf = requestAnimationFrame.bind(window);
  const lab = window.baselineVisuals = {
    active: false,
    realNow: clock,
    callbackStart: 0,
    frame: null,
    readyAt: null,
    arrivedAt: null,
    lastTimestamp: preludeEpoch - 0.002,
    gl: null,
    sequence: 0,
    origin: preludeEpoch,
    inspect: false,
    observed: null,
    scene: null,
    sun: null,
    onFrame: null,
  };
  performance.now = () => lab.lastTimestamp;

  const timeLocations = new WeakSet();
  const sunLocations = new WeakSet();
  const locations = new WeakMap();
  let activeProgram = null;
  const proto = WebGL2RenderingContext.prototype;

  const origUseProgram = proto.useProgram;
  proto.useProgram = function (program) {
    if (this === lab.gl || !lab.gl) activeProgram = program;
    return origUseProgram.call(this, program);
  };

  const origGetLoc = proto.getUniformLocation;
  proto.getUniformLocation = function (program, name) {
    const loc = origGetLoc.call(this, program, name);
    if (loc && name === 'uTime') timeLocations.add(loc);
    if (loc && name === 'uSun') sunLocations.add(loc);
    if (loc) {
      if (!locations.has(program)) locations.set(program, Object.create(null));
      locations.get(program)[name] = loc;
    }
    return loc;
  };

  const origUniform3f = proto.uniform3f;
  proto.uniform3f = function (loc, x, y, z) {
    if (loc && sunLocations.has(loc)) lab.sun = [x, y, z];
    return origUniform3f.call(this, loc, x, y, z);
  };

  const origUniform3fv = proto.uniform3fv;
  proto.uniform3fv = function (loc, value, ...rest) {
    if (loc && sunLocations.has(loc)) lab.sun = Array.from(value);
    return origUniform3fv.call(this, loc, value, ...rest);
  };

  const origUniform1f = proto.uniform1f;
  proto.uniform1f = function (loc, value) {
    if (lab.frame && timeLocations.has(loc)) value = lab.sequence / 60;
    return origUniform1f.call(this, loc, value);
  };

  function inspectProgram(gl) {
    if (lab.inspect && activeProgram && lab.observed !== activeProgram) {
      const loc = locations.get(activeProgram);
      if (loc?.uVp && loc.uEye && loc.uSun && loc.uTime) {
        const val = name => gl.getUniform(activeProgram, loc[name]);
        lab.observed = activeProgram;
        lab.scene = {
          vp: Array.from(val('uVp')),
          eye: Array.from(val('uEye')),
          sun: Array.from(val('uSun')),
          time: val('uTime'),
          viewport: Array.from(gl.getParameter(gl.VIEWPORT)),
        };
      }
    }
  }

  for (const method of ['drawElements', 'drawArrays', 'drawElementsInstanced', 'drawArraysInstanced']) {
    const orig = proto[method];
    proto[method] = function (...args) {
      if (lab.frame && this === lab.gl) {
        inspectProgram(this);
        lab.frame.calls++;
      }
      return orig.apply(this, args);
    };
  }

  window.requestAnimationFrame = callback => raf(() => {
    const f = window.__FORZERO__;
    if (!lab.active) {
      const now = Number.isFinite(f?.pendingCampus?.at) ? preludeEpoch : lab.lastTimestamp;
      lab.lastTimestamp = now;
      callback(now);
      if (f?.ready && lab.readyAt === null) lab.readyAt = clock();
      if (f?.ready && f.activeCampus === campus && !f.pendingCampus && lab.arrivedAt === null) {
        lab.arrivedAt = clock();
      }
      return;
    }
    lab.frame = { calls: 0 };
    lab.observed = null;
    lab.scene = null;
    lab.lastTimestamp = lab.origin + lab.sequence * (1000 / 60);
    lab.callbackStart = clock();
    callback(lab.lastTimestamp);
    const frameDone = lab.frame;
    lab.frame = null;
    if (!frameDone.calls) return;
    if (lab.onFrame) lab.onFrame(lab.sequence);
    lab.sequence++;
  });
}

export async function openVisualPage(rpc, campus) {
  const { browserContextId } = await rpc('Target.createBrowserContext', { disposeOnDetach: true });
  const { targetId } = await rpc('Target.createTarget', { url: 'about:blank', browserContextId });
  const { sessionId } = await rpc('Target.attachToTarget', { targetId, flatten: true });
  const call = (method, params = {}) => rpc(method, params, sessionId);
  const evaluate = async expression => {
    const r = await call('Runtime.evaluate', { expression, awaitPromise: true, returnByValue: true });
    if (r.exceptionDetails) {
      throw new Error(r.exceptionDetails.exception?.description ?? r.exceptionDetails.text);
    }
    return r.result.value;
  };
  const wait = async condition => {
    const deadline = Date.now() + 60000;
    while (!await evaluate(condition)) {
      if (Date.now() > deadline) throw new Error('Timed out waiting for: ' + condition);
      await delay(40);
    }
  };
  await call('Page.enable');
  await call('Emulation.setDeviceMetricsOverride', {
    width: 1280,
    height: 720,
    mobile: false,
    deviceScaleFactor: 1,
  });
  await call('Emulation.setEmulatedMedia', {
    features: [{ name: 'prefers-reduced-motion', value: 'no-preference' }],
  });
  await call('Page.addScriptToEvaluateOnNewDocument', {
    source: `(${instrumentPage})(${JSON.stringify(campus)}, ${CAPTURE_ORIGIN_MS})`,
  });
  await rpc('Target.activateTarget', { targetId });
  return { browserContextId, call, evaluate, wait };
}

export async function setupRidePage(page, weather, quality = "standard", campus = "tai-tam-tuk") {
  const { call, evaluate, wait } = page;
  await call('Page.navigate', {
    url: pathToFileURL(join(DESKTOP_DIR, 'index.html')).href + `?baseline=${weather}`,
  });
  await wait('globalThis.baselineVisuals?.readyAt > 0');
  if (await evaluate('__FORZERO__.activeCampus') !== campus) {
    await evaluate('(()=>{const {ui}=__FORZERO__; ui.exitActivity.click(); ui.travel.click(); if (!ui.travelDialog.open) ui.travel.click();})()');
    const selector = JSON.stringify('[data-destination="' + campus + '"]:not(:disabled)');
    await wait('__FORZERO__.ui.travelChoices.querySelector(' + selector + ') !== null');
    await evaluate('__FORZERO__.ui.travelChoices.querySelector(' + selector + ').click()');
  }
  await wait('globalThis.baselineVisuals?.arrivedAt > 0');

  const meta = await evaluate(`(() => {
    const f = __FORZERO__;
    Object.assign(f.preferences, {
      graphicsQuality: ${JSON.stringify(quality)},
      resolution: 'sharp',
      aa: 'fxaa',
      weather: ${JSON.stringify(weather)},
      cameraView: 'third',
      cameraMotion: false,
      collision: true,
      traffic: 'off',
      windSpeed: 0,
      rideMode: 'standard',
      sound: false,
    });
    const picker = f.ui.coursePicker;
    if (f.activeCampus === 'tai-tam-tuk') {
      picker.value = 'tai-tam-endurance';
      picker.dispatchEvent(new Event('change'));
    }
    f.setActiveWeather(${JSON.stringify(weather)});
    f.race.abandon();
    const gl = f.canvas.getContext('webgl2');
    const info = gl.getExtension('WEBGL_debug_renderer_info');
    return {
      campus: f.activeCampus,
      courseId: f.race.event.id,
      mapRevision: f.race.event.mapRevision,
      vehicle: f.race.rider.vehicle,
      renderer: info ? gl.getParameter(info.UNMASKED_RENDERER_WEBGL) : gl.getParameter(gl.RENDERER),
      canvas: [gl.drawingBufferWidth, gl.drawingBufferHeight],
    };
  })()`);

  assert.equal(meta.campus, campus);
  if (campus === 'tai-tam-tuk') {
    assert.equal(meta.courseId, 'tai-tam-endurance');
    assert.equal(meta.mapRevision, '5');
  }
  assert.equal(meta.vehicle, 'bike');
  assert.ok(meta.canvas[0] > 0 && meta.canvas[1] > 0);
  return meta;
}

// Browser-side helper for Part A: hold exact pose from trace for N settle frames, then readPixels + uniforms.
function browserCaptureStill(pose, settleFrames, originMs) {
  const f = window.__FORZERO__;
  const lab = window.baselineVisuals;
  const race = f.race;
  const gl = f.canvas.getContext('webgl2');

  f.stage.focus();
  race.abandon();
  race.moved = true;
  f.cameraRevision++;

  function applyPose() {
    const r = race.rider;
    r.position = [...pose.position];
    r.heading = pose.heading;
    r.speed = pose.speed;
    r.lateralSpeed = pose.lateralSpeed;
    r.steering = pose.steering;
    r.lean = pose.lean;
    r.yawRate = pose.yawRate;
    r.slideAngle = pose.slideAngle;
    r.travel = pose.travel;
    r.pedalPhase = pose.travel * 0.45;
    r.surfaceKind = pose.surfaceKind;
    r.paved = pose.paved;
    r.terrainContact = {
      position: r.position,
      pitch: pose.terrainContact?.pitch ?? 0,
      front: true,
      rear: true,
      groundedSupport: true,
      overDeck: false,
      offset: pose.terrainContact?.offset ?? 0.043,
      verticalSpeed: pose.terrainContact?.verticalSpeed ?? 0,
      frontGap: 0,
      rearGap: 0,
      centerSurface: pose.surfaceKind,
      frontSurface: pose.surfaceKind,
      rearSurface: pose.surfaceKind,
      awaitingLanding: false,
      landing: 0,
    };
  }

  applyPose();
  const origAdvance = race.advance;
  race.advance = function () {
    this.freeClock = lab.sequence / 60;
    applyPose();
    return;
  };

  Object.assign(lab, {
    active: true,
    gl,
    sequence: 0,
    origin: originMs,
    inspect: false,
  });

  return new Promise(resolveStill => {
    lab.onFrame = seq => {
      if (seq === settleFrames - 2) {
        lab.inspect = true;
      }
      if (seq === settleFrames - 1) {
        const w = gl.drawingBufferWidth;
        const h = gl.drawingBufferHeight;
        const bytes = new Uint8Array(w * h * 4);
        gl.readPixels(0, 0, w, h, gl.RGBA, gl.UNSIGNED_BYTE, bytes);
        const c = document.createElement('canvas');
        c.width = w;
        c.height = h;
        const ctx = c.getContext('2d');
        const img = ctx.createImageData(w, h);
        for (let y = 0; y < h; y++) {
          img.data.set(bytes.subarray(y * w * 4, (y + 1) * w * 4), (h - y - 1) * w * 4);
        }
        ctx.putImageData(img, 0, 0);
        const pngBase64 = c.toDataURL().split(',')[1];

        const glError = gl.getError();
        const scene = lab.scene;
        const r = race.rider;
        lab.active = false;
        lab.onFrame = null;
        lab.inspect = false;
        race.advance = origAdvance;
        resolveStill({
          glError,
          canvas: [w, h],
          scene,
          sun: lab.sun,
          rider: {
            position: [...r.position],
            heading: r.heading,
            speed: r.speed,
            lean: r.lean,
            surfaceKind: r.surfaceKind,
          },
          pngBase64,
        });
      }
    };
  });
}

// Browser-side helper for Part B: replay exact recorded DriveInput ticks via race.advance(1/60)
// and capture 12 evenly spaced 640x360 frames + a 4x3 contact sheet.
function browserCaptureMotion(inputs, captureFrames, originMs) {
  const f = window.__FORZERO__;
  const lab = window.baselineVisuals;
  const race = f.race;
  const gl = f.canvas.getContext('webgl2');

  f.stage.focus();
  race.abandon();
  f.cameraRevision++;

  let tickCursor = 0;
  const origAdvance = race.advance;
  race.advance = function () {
    return origAdvance.call(this, 1 / 60, () => {
      if (tickCursor < inputs.length) return inputs[tickCursor++];
      return { gas: false, brake: false, left: false, right: false, sprint: false };
    });
  };

  const captureSet = new Set(captureFrames);
  const lastFrame = captureFrames[captureFrames.length - 1];
  const captured = [];

  Object.assign(lab, {
    active: true,
    gl,
    sequence: 0,
    origin: originMs,
    inspect: false,
  });

  return new Promise(resolveMotion => {
    lab.onFrame = seq => {
      lab.inspect = captureSet.has(seq + 1);
      if (captureSet.has(seq)) {
        const w = gl.drawingBufferWidth;
        const h = gl.drawingBufferHeight;
        const bytes = new Uint8Array(w * h * 4);
        gl.readPixels(0, 0, w, h, gl.RGBA, gl.UNSIGNED_BYTE, bytes);
        const full = document.createElement('canvas');
        full.width = w;
        full.height = h;
        const fctx = full.getContext('2d');
        const img = fctx.createImageData(w, h);
        for (let y = 0; y < h; y++) {
          img.data.set(bytes.subarray(y * w * 4, (y + 1) * w * 4), (h - y - 1) * w * 4);
        }
        fctx.putImageData(img, 0, 0);

        const outW = 640;
        const outH = 360;
        const scaled = document.createElement('canvas');
        scaled.width = outW;
        scaled.height = outH;
        scaled.getContext('2d').drawImage(full, 0, 0, outW, outH);

        const r = race.rider;
        captured.push({
          frame60Hz: seq,
          tickIndex: tickCursor - 1,
          glError: gl.getError(),
          scene: lab.scene,
          sun: lab.sun,
          rider: {
            position: [...r.position],
            speed: r.speed,
            heading: r.heading,
            lean: r.lean,
            surfaceKind: r.surfaceKind,
          },
          canvasElem: scaled,
          pngBase64: scaled.toDataURL().split(',')[1],
        });
      }

      if (seq >= lastFrame) {
        // Build 4x3 contact sheet
        const cols = 4;
        const rows = Math.ceil(captured.length / cols);
        const tileW = 640;
        const tileH = 360;
        const sheet = document.createElement('canvas');
        sheet.width = cols * tileW;
        sheet.height = rows * tileH;
        const sctx = sheet.getContext('2d');
        sctx.fillStyle = '#111';
        sctx.fillRect(0, 0, sheet.width, sheet.height);
        captured.forEach((item, idx) => {
          const cx = (idx % cols) * tileW;
          const cy = Math.floor(idx / cols) * tileH;
          sctx.drawImage(item.canvasElem, cx, cy);
          sctx.fillStyle = 'rgba(0,0,0,0.65)';
          sctx.fillRect(cx + 10, cy + 10, 230, 30);
          sctx.fillStyle = '#fff';
          sctx.font = 'bold 16px monospace';
          sctx.fillText(`#${idx + 1} tick=${item.tickIndex} v=${item.rider.speed.toFixed(1)}`, cx + 18, cy + 31);
        });
        const contactSheetBase64 = sheet.toDataURL().split(',')[1];

        lab.active = false;
        lab.onFrame = null;
        lab.inspect = false;
        race.advance = origAdvance;

        resolveMotion({
          frames: captured.map(({ canvasElem, ...rest }) => rest),
          contactSheetBase64,
        });
      }
    };
  });
}

async function main() {
  await mkdir(STILLS_DIR, { recursive: true });
  await mkdir(MOTION_DIR, { recursive: true });

  const manifest = JSON.parse(await readFile(join(BASELINE_DIR, 'manifest.json'), 'utf8'));
  const inputs = await readJsonl(join(BASELINE_DIR, 'drive_inputs.jsonl'));
  const traceDay = await readJsonl(join(BASELINE_DIR, 'trace-standard-day.jsonl'));
  const traceRain = await readJsonl(join(BASELINE_DIR, 'trace-standard-rain.jsonl'));
  const traces = { day: traceDay, rain: traceRain };

  const gameJsSha256 = await sha256File(join(DESKTOP_DIR, 'game.js'));

  const stillSpecs = [
    { name: 'dam-start', tick: 360 },
    { name: 'bend-entry', tick: manifest.landmarks.bendEntry.tick },
    { name: 'bend-apex', tick: manifest.landmarks.bendApex.tick },
    { name: 'bend-exit', tick: manifest.landmarks.bendExit.tick },
  ];

  // 12 evenly spaced frames across cornering: ~ticks 1500..2468 (frames60Hz 750..1234)
  const motionFrames60 = Array.from({ length: 12 }, (_, i) => 750 + i * 44);

  const { rpc, close } = await openTestBrowser({ hardwarePreferred: true, timeoutMs: 120000 });
  const stillsMeta = { day: {}, rain: {} };
  const motionMeta = { day: null, rain: null };
  let browserProduct = null;
  let gpuRenderer = null;

  try {
    browserProduct = (await rpc('Browser.getVersion')).product;

    // Part A: Same-camera day & rain stills (1280x720)
    for (const weather of ['day', 'rain']) {
      const page = await openVisualPage(rpc, 'tai-tam-tuk');
      try {
        const meta = await setupRidePage(page, weather);
        gpuRenderer = meta.renderer;
        for (let specIdx = 0; specIdx < stillSpecs.length; specIdx++) {
          const spec = stillSpecs[specIdx];
          const pose = traceDay[spec.tick];
          const originMs = CAPTURE_ORIGIN_MS + specIdx * 1000;
          const res = await page.evaluate(
            `(${browserCaptureStill})(${JSON.stringify(pose)}, ${STILL_SETTLE_FRAMES}, ${originMs})`
          );
          assert.equal(res.glError, 0, `GL error on still ${weather}-${spec.name}`);
          assert.deepEqual(res.canvas, [1600, 900]);
          assert.ok(res.scene, `No scene uniforms observed for ${weather}-${spec.name}`);
          assert.ok(
            res.sun.every((v, idx) => Math.abs(v - weatherChoices[weather].sun[idx]) < 1e-4),
            `Sun mismatch for ${weather}-${spec.name}`
          );

          const outPath = join(STILLS_DIR, `${weather}-${spec.name}.png`);
          await writeFile(outPath, Buffer.from(res.pngBase64, 'base64'));
          stillsMeta[weather][spec.name] = {
            file: `stills/${weather}-${spec.name}.png`,
            tick: spec.tick,
            canvas: res.canvas,
            scene: res.scene,
            rider: res.rider,
          };
          console.log(`[OK] Still ${weather}-${spec.name} captured (${res.canvas[0]}x${res.canvas[1]})`);
        }
      } finally {
        await rpc('Target.disposeBrowserContext', { browserContextId: page.browserContextId });
      }
    }

    // Assert identical camera/pose between day and rain stills
    for (const spec of stillSpecs) {
      const d = stillsMeta.day[spec.name];
      const r = stillsMeta.rain[spec.name];
      assert.deepEqual(d.scene.viewport, r.scene.viewport, `Viewport mismatch on ${spec.name}`);
      for (const k of ['eye', 'vp']) {
        assert.ok(
          d.scene[k].every((v, idx) => Math.abs(v - r.scene[k][idx]) < 2e-4),
          `Camera ${k} mismatch between day and rain on ${spec.name}`
        );
      }
      for (const idx of [0, 1, 2]) {
        assert.ok(Math.abs(d.rider.position[idx] - r.rider.position[idx]) < 1e-6);
      }
      assert.ok(Math.abs(d.rider.heading - r.rider.heading) < 1e-6);
      assert.ok(Math.abs(d.rider.lean - r.rider.lean) < 1e-6);
    }
    console.log('[OK] Verified day vs rain same-camera pose and matrix parity across all 4 stills');

    // Part B: Real-input cornering motion sequence (640x360 + contact sheet) & live browser vs Node physics check
    for (const weather of ['day', 'rain']) {
      const page = await openVisualPage(rpc, 'tai-tam-tuk');
      try {
        await setupRidePage(page, weather);
        const motionRes = await page.evaluate(
          `(${browserCaptureMotion})(${JSON.stringify(inputs)}, ${JSON.stringify(motionFrames60)}, ${CAPTURE_ORIGIN_MS})`
        );
        const refTrace = traces[weather];
        const savedFrames = [];
        for (let i = 0; i < motionRes.frames.length; i++) {
          const item = motionRes.frames[i];
          assert.equal(item.glError, 0, `GL error on motion ${weather} frame ${i + 1}`);
          const ref = refTrace[item.tickIndex];
          const posErr = Math.hypot(
            item.rider.position[0] - ref.position[0],
            item.rider.position[1] - ref.position[1],
            item.rider.position[2] - ref.position[2]
          );
          const speedErr = Math.abs(item.rider.speed - ref.speed);
          const headingErr = Math.abs(Math.atan2(
            Math.sin(item.rider.heading - ref.heading),
            Math.cos(item.rider.heading - ref.heading)
          ));
          assert.ok(posErr < 1e-4, `Browser vs Node pos mismatch (${weather} tick=${item.tickIndex}): ${posErr}`);
          assert.ok(speedErr < 1e-4, `Browser vs Node speed mismatch (${weather} tick=${item.tickIndex}): ${speedErr}`);
          assert.ok(headingErr < 1e-5, `Browser vs Node heading mismatch (${weather} tick=${item.tickIndex}): ${headingErr}`);

          const fname = `${weather}-frame-${String(i + 1).padStart(2, '0')}.png`;
          await writeFile(join(MOTION_DIR, fname), Buffer.from(item.pngBase64, 'base64'));
          savedFrames.push({
            file: `motion/${fname}`,
            frame60Hz: item.frame60Hz,
            tickIndex: item.tickIndex,
            posErrFromNode: posErr,
            speedErrFromNode: speedErr,
            headingErrFromNode: headingErr,
            rider: item.rider,
          });
        }
        const sheetName = `${weather}-contact-sheet.png`;
        await writeFile(join(MOTION_DIR, sheetName), Buffer.from(motionRes.contactSheetBase64, 'base64'));
        motionMeta[weather] = {
          resolution: [640, 360],
          contactSheet: `motion/${sheetName}`,
          frames: savedFrames,
        };
        console.log(`[OK] Motion ${weather}: 12 frames + contact sheet captured; browser physics matches Node (< 1e-4 m)`);
      } finally {
        await rpc('Target.disposeBrowserContext', { browserContextId: page.browserContextId });
      }
    }

    const visualManifest = {
      schema: 'forzero-hk-dam-visuals-v1',
      capturedAt: new Date().toISOString(),
      sourceBundle: {
        path: '../FORZERO-6/dist-v2/desktop/game.js',
        sha256: gameJsSha256,
      },
      environment: {
        browser: browserProduct,
        gpuRenderer,
        softwareRenderer: isSoftwareRenderer(gpuRenderer),
        viewport: [1280, 720],
        drawingBuffer: [1600, 900],
        deviceScaleFactor: 1,
        graphicsQuality: 'standard',
        resolution: 'sharp',
        aa: 'fxaa',
        cameraView: 'third',
        cameraMotion: false,
      },
      stills: stillsMeta,
      motion: motionMeta,
    };

    await writeFile(join(VISUALS_DIR, 'visual-manifest.json'), JSON.stringify(visualManifest, null, 2) + '\n');
    console.log('[OK] Wrote', join(VISUALS_DIR, 'visual-manifest.json'));
  } finally {
    await close();
  }
}

if (process.argv[1] && import.meta.url === pathToFileURL(resolve(process.argv[1])).href) main().catch(err => {
  console.error(err);
  process.exit(1);
});
