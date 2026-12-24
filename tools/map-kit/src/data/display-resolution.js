// @ts-check
import { frameTiming } from './frame-timing.js';

// Logical label sizes stay independent of screen orientation and device pixel ratio.
export const touchSignWidth = 512;

// During rotation the layout viewport and browser chrome can settle on
// different frames. Keep presenting to the old surface in the meantime.
export const viewportSettleMs = 120;

// Keep the pixel budget independent of the cost of multisampled attachments.
const touchPixels = Object.freeze({ ratio: 2.4, maximum: 2600000, multisample: 950000 });

/** @param {boolean} touch @param {string} resolution @param {number} pixels */
export function allowAutoSamples(touch, resolution, pixels) {
  return !touch || (resolution !== 'native' && pixels <= touchPixels.multisample);
}

export const nearShadowResolution = Object.freeze({
  economy: 384, compact: 640, full: 1024, clear: 1792, enterCompact: 480, leaveCompact: 540,
});

export const graphicsPresets = Object.freeze({
  economy: Object.freeze({ effects: 'off', propDistance: 64, propFade: [46, 62], propShadowDistance: 24, propDensity: .5,
    farShadow: 896, mirrorScale: .33, mirrorEdge: 384, mirrorHz: 20 }),
  standard: Object.freeze({ effects: 'auto', propDistance: 95, propFade: [64, 84], propShadowDistance: 34, propDensity: 1,
    farShadow: 1536, mirrorScale: .44, mirrorEdge: 640, mirrorHz: 30 }),
  clear: Object.freeze({ effects: 'full', propDistance: 134, propFade: [96, 128], propShadowDistance: 44, propDensity: 1,
    farShadow: 2048, mirrorScale: .625, mirrorEdge: 960, mirrorHz: 60 }),
  ultra: Object.freeze({ effects: 'full', propDistance: 188, propFade: [142, 182], propShadowDistance: 68, propDensity: 1,
    nearShadow: 2560, farShadow: 3072, mirrorScale: .875, mirrorEdge: 1600, mirrorHz: 120 }),
});

const touchStandard = Object.freeze({ ...graphicsPresets.standard, nearShadow: nearShadowResolution.compact });
// Preserve the selected standard preset's local road cues while reducing the
// number of full-screen passes and distant props.
const touchLimited = Object.freeze({ ...graphicsPresets.economy, ripples: true });

/** The upload and draw paths must agree before the source vertices are consumed.
 * @param {boolean} touch @param {string} effects */
export function usesRadiance(touch, effects) {
  return effects !== 'off' && (!touch || effects === 'full');
}

/** Use a compact shadow and post-processing path on dense touch displays.
 * @param {keyof typeof graphicsPresets} quality @param {boolean} touch
 * @param {number} pixels @param {boolean} limited */
export function ridingPreset(quality, touch, pixels, limited) {
  if (!touch || quality !== 'standard') return graphicsPresets[quality];
  if (limited) return touchLimited;
  return pixels > touchPixels.multisample ? touchStandard : graphicsPresets.standard;
}

/** @param {unknown} value @returns {keyof typeof graphicsPresets} */
export function knownGraphicsQuality(value) {
  return value === 'economy' || value === 'clear' || value === 'ultra' ? value : 'standard';
}

/** @param {{ resolution?: unknown, fixedShortEdge?: unknown, aa?: unknown, graphicsQuality?: unknown }} [saved] */
export function displayPreferences(saved = {}) {
  const { resolution, fixedShortEdge, aa, graphicsQuality } = saved;
  return {
    resolution: knownResolution(resolution),
    fixedShortEdge: knownShortEdge(fixedShortEdge),
    aa: aa === 'off' || aa === 'fxaa' || aa === 'msaa' ? aa : 'auto',
    graphicsQuality: knownGraphicsQuality(graphicsQuality),
  };
}

export const terrainFieldLayout = Object.freeze({ size: 512, metersPerTexel: 0.5 });

export const fixedShortEdges = Object.freeze([540, 720, 900, 1080, 1440]);
export const defaultShortEdge = 1080;

/** @param {unknown} value */
export function knownShortEdge(value) {
  return typeof value === 'number' && fixedShortEdges.includes(value) ? value : defaultShortEdge;
}

/** @param {unknown} value */
export function knownResolution(value) {
  return value === 'native' || value === 'fixed' || value === 'sharp' || value === 'fast' ? value : 'auto';
}

/** @param {string} mode @param {number} shortEdge @param {number} width @param {number} height
 * @param {number} pixelRatio @param {number} adaptive @param {boolean} [touch] */
export function requestedRenderScale(mode, shortEdge, width, height, pixelRatio, adaptive, touch = false) {
  if (width <= 0 || height <= 0) return 1;
  if (mode === 'native') return pixelRatio;
  if (mode === 'fixed') return shortEdge / Math.min(width, height);
  if (touch && mode === 'auto') {
    return Math.min(pixelRatio, touchPixels.ratio * adaptive, Math.sqrt(touchPixels.maximum / (width * height)));
  }
  // Keep the 3.1.7 adaptive, performance and supersampling budgets for existing profiles.
  const factor = mode === 'sharp' ? 1.25 : mode === 'fast' ? .75 : adaptive;
  const budget = mode === 'sharp' ? 2580000 : mode === 'fast' ? 930000 : 1680000;
  return Math.min(Math.min(pixelRatio, 1.60) * factor, Math.sqrt(budget / (width * height)));
}

const adaptiveLimits = Object.freeze({
  minScale: .64, windowSeconds: .55, downshiftSeconds: .021, upshiftSeconds: .0178,
  recoverSeconds: 6, touchStep: .18, touchTrialSeconds: 2, retrySeconds: 24,
  slowFrameSeconds: frameTiming.slowMs / 1000, sustainedSeconds: .04,
  overloadSeconds: .075, reliefScale: .5, reliefExitSeconds: .028, reliefStableSeconds: 4,
});

/** A canvas resize can wait on outstanding GPU work. Start touch devices near one
 * render pixel per CSS pixel and establish headroom before increasing the load.
 * @param {{touch?:boolean, pixelRatio?:number}} [device]
 */
export function createAdaptiveQuality({ touch = false, pixelRatio = 1 } = {}) {
  const levels = ['fxaa', 'msaa2', 'msaa'];
  const limits = adaptiveLimits;
  let level = touch ? 0 : levels.length - 1;
  let scale = touch ? Math.max(limits.minScale, 1 / Math.max(1, pixelRatio)) : 1;
  let elapsed = 0, frames = 0, stable = 0, skipNext = false;
  let trial = touch, retry = 0, slowRun = 0;
  let relief = false;
  return {
    get scale() { return scale; },
    get aa() { return levels[level]; },
    get sceneScale() { return relief ? limits.reliefScale : 1; },
    /** @param {number} dt @param {boolean} suspended @param {string} aa @param {string} resolution
     * @param {boolean} [allowSamples] @param {boolean} [thirty] @param {boolean} [shedEffects] */
    sample(dt, suspended, aa, resolution, allowSamples = true, thirty = false, shedEffects = true) {
      if (!allowSamples) level = 0;
      const automatic = touch && aa === 'auto' && resolution === 'auto';
      if (!automatic) relief = false;
      if (suspended || skipNext || !(dt > 0)) {
        elapsed = frames = stable = slowRun = 0;
        skipNext = suspended;
        return;
      }
      if (!touch && dt < .004) return;
      retry = Math.max(0, retry - dt);
      // A lone hitch is a poor throughput estimate. Avoid paying for a resize
      // directly after it. Consecutive long frames still trigger a fast drop.
      slowRun = dt >= limits.slowFrameSeconds ? slowRun + 1 : 0;
      if (touch && slowRun === 1) {
        stable = 0;
        return;
      }
      frames++;
      elapsed += touch ? dt : Math.min(dt, frameTiming.maxFreeStep);
      const urgent = touch && slowRun >= 2;
      if (!urgent && elapsed < limits.windowSeconds) return;
      const interval = elapsed / frames;
      const oldScale = scale, oldLevel = level;
      if (relief) {
        // Keep the canvas and attachments intact while changing the scene viewport.
        stable = interval < (thirty ? .036 : limits.reliefExitSeconds) ? stable + elapsed : 0;
        if (stable >= limits.reliefStableSeconds) {
          relief = false;
          stable = 0;
          retry = limits.retrySeconds;
        }
      } else if (urgent || interval > (thirty ? .038 : limits.downshiftSeconds)) {
        stable = 0;
        if (touch && (urgent || interval >= limits.sustainedSeconds)) {
          if (aa === 'auto') level = 0;
          if (resolution === 'auto') scale = limits.minScale;
          relief = automatic && oldScale === scale && oldLevel === level &&
            (urgent || interval >= limits.overloadSeconds);
        } else if (aa === 'auto' && level > 0) level--;
        else if (resolution === 'auto' && shedEffects) scale = Math.max(limits.minScale, scale - (touch ? limits.touchStep : .09));
        if (touch && (scale !== oldScale || level !== oldLevel)) retry = limits.retrySeconds;
        trial = false;
      } else if (interval < (thirty ? .035 : limits.upshiftSeconds) && !retry) {
        stable += elapsed;
        if (stable >= (trial ? limits.touchTrialSeconds : limits.recoverSeconds)) {
          if (resolution === 'auto' && scale < 1) scale = Math.min(1, scale + (touch ? limits.touchStep : .06));
          else if (allowSamples && !thirty && aa === 'auto' && level < levels.length - 1) level++;
          trial = false;
          stable = 0;
        }
      } else stable = 0;
      if (touch && (scale !== oldScale || level !== oldLevel)) skipNext = true;
      elapsed = frames = 0;
    },
  };
}
