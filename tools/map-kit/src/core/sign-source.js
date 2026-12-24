// @ts-check
import { sizeCanvas } from './canvas-size.js';

/** @typedef {(ctx: CanvasRenderingContext2D, width: number, height: number, mask?: boolean) => void} SignPainter */
/** @typedef {Readonly<{width: number, height: number, paint: SignPainter, palette?: Float32Array}>} SignSource */

/** Keep one identity per label, with no backing store until its first upload.
 * @param {number} width @param {number} height @param {SignPainter} paint
 * @param {Float32Array} [palette] Opaque paper and ink RGB, for painters supporting a coverage mask.
 * @returns {SignSource} */
export function signSource(width, height, paint, palette) {
  return Object.freeze({ width, height, paint, palette });
}

/** The scratch pixels are valid only until the next synchronous texture upload.
 * @param {number} maxWidth
 * @param {() => HTMLCanvasElement} [createCanvas] */
export function createSignRasterizer(maxWidth, createCanvas = () => document.createElement('canvas')) {
  /** @type {HTMLCanvasElement | undefined} */
  let scratch;
  /** @param {SignSource | HTMLCanvasElement} source @param {boolean} [mask] @returns {HTMLCanvasElement} */
  return function rasterize(source, mask = false) {
    if (!('paint' in source)) return source;
    const { width, height, paint } = source;
    const canvas = scratch ??= createCanvas();
    const w = Math.min(width, maxWidth);
    const h = Math.max(1, Math.round(height * w / width));
    sizeCanvas(canvas, w, h);
    const ctx = canvas.getContext('2d');
    if (!ctx) throw new Error('Cannot draw map labels');
    ctx.save();
    try {
      ctx.clearRect(0, 0, w, h);
      ctx.beginPath();
      ctx.scale(w / width, h / height);
      paint(ctx, width, height, mask);
    } finally {
      ctx.restore();
    }
    return canvas;
  };
}
