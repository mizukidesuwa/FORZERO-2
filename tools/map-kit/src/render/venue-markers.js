// @ts-check
import { TAU } from '../core/math.js';
import { Shape } from '../core/shape.js';

/**
 * Low-profile roadside entrance ring and floating diamond beacon for standard map venues.
 * @param {string} color
 * @returns {Shape}
 */
export function makeVenueMarkerShape(color) {
  const shape = new Shape();
  const segments = 12;
  for (let i = 0; i < segments; i++) {
    const a0 = (i / segments) * TAU;
    const a1 = ((i + 1) / segments) * TAU;
    shape.tube(
      [Math.cos(a0) * 2.4, 0.08, Math.sin(a0) * 2.4],
      [Math.cos(a1) * 2.4, 0.08, Math.sin(a1) * 2.4],
      0.075,
      0.075,
      color,
      6,
    );
    if (i % 2 === 0) {
      shape.tube(
        [Math.cos(a0) * 1.92, 0.08, Math.sin(a0) * 1.92],
        [Math.cos(a1) * 1.92, 0.08, Math.sin(a1) * 1.92],
        0.05,
        0.05,
        '#fff5de',
        5,
      );
    }
  }
  shape.tube([0, 0.08, 0], [0, 1.55, 0], 0.06, 0.03, color, 6);
  shape.tube([0, 2.15, 0], [0, 2.62, 0], 0.36, 0.02, color, 4);
  shape.tube([0, 2.15, 0], [0, 1.68, 0], 0.36, 0.02, color, 4);
  shape.ellipsoid([0, 2.15, 0], [0.22, 0.16, 0.22], '#fff6dd', 8, 4);
  return shape;
}
