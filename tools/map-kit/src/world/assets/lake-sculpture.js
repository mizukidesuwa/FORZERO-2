// @ts-check
import { faceNormal } from './local-model.js';
import { appendModel, ellipseSections, loftRings } from './sections.js';
import { Shape } from '../../core/shape.js';

/** @typedef {[number, number, number]} Point3 */

// From the narrow tail root to the nose. Each row gives the position,
// dorsal radius and side radius of a cross section.
const carpBody = [
  [-1.85, 1.85, .17, .16], [-1.35, 2.72, .32, .29],
  [-.72, 3.72, .53, .45], [.05, 4.68, .76, .60],
  [1.02, 5.36, .87, .64], [2.00, 5.62, .73, .53],
  [2.67, 5.60, .46, .39], [3.12, 5.49, .24, .26], [3.28, 5.42, .09, .16],
];

function buildLeapingCarp() {
  const mesh = new Shape();
  /** @param {Point3} a @param {Point3} b @param {Point3} c @param {string} color */
  const face = (a, b, c, color) => {
    mesh.triangle(a, b, c, color, faceNormal(a,b,c));
  };
  mesh.tube([0, -.55, 0], [0, .18, 0], 4.3, 4.13, '#77766b', 18);
  mesh.tube([0, .16, 0], [0, .50, 0], 3.88, 3.63, '#bbb19a', 18);

  /**
   * @param {Point3} offset @param {number} heading @param {number} scale
   * @param {{ body: string, back: string, belly: string, fin: string }} bronze
   */
  function carp(offset, heading, scale, bronze) {
    const c = Math.cos(heading), s = Math.sin(heading);
    /** @param {Point3} p @returns {Point3} */
    const at = ([u, v, w]) => [offset[0] + (u * c - w * s) * scale,
      offset[1] + v * scale, offset[2] + (u * s + w * c) * scale];
    const sides = 12;
    const rings = ellipseSections(carpBody, sides, at);
    loftRings(mesh, rings, j => j < 2 || j >= sides - 2 ? bronze.back : j >= 4 && j < 8 ? bronze.belly : bronze.body);
    const snout = at([3.32, 5.42, 0]);
    const rim = rings[rings.length - 1];
    for (let j = 0; j < sides; j++) face(snout, rim[j], rim[(j + 1) % sides], bronze.belly);

    /** @param {Point3} a @param {Point3} b @param {Point3} c */
    const fin = (a, b, c) => {
      face(at(a), at(b), at(c), bronze.fin);
      face(at(a), at(c), at(b), bronze.body);
    };
    const tail = /** @type {Point3} */ ([-1.72, 1.94, 0]);
    const notch = /** @type {Point3} */ ([-2.70, 1.43, 0]);
    fin(tail, [-3.46, 2.40, .14], notch);
    fin(tail, notch, [-3.20, .44, -.19]);
    fin([-.55, 3.82, 0], [-.77, 5.24, 0], [1.58, 6.16, 0]);
    for (const side of [-1, 1]) {
      fin([1.45, 4.80, side * .51], [.30, 4.12, side * 1.60], [-.12, 4.49, side * .64]);
      const eye = .12 * scale, pupil = eye * .48;
      mesh.ellipsoid(at([2.73, 5.68, side * .36]), [eye, eye, eye], '#c59a57', 6, 4);
      mesh.ellipsoid(at([2.76, 5.69, side * .43]), [pupil, pupil, pupil], '#243933', 6, 3);
    }
    // The cast support rises from the plinth to the tail.
    const base = at([-1.40, .33, .12]), crest = at([-2.28, 1.12, -.06]);
    mesh.tube(base, crest, .43 * scale, .25 * scale, bronze.back, 7);
    mesh.tube(crest, at(tail), .25 * scale, .14 * scale, bronze.body, 7);
  }

  carp([-1.65, .03, -.98], .16, 1.27, { body: '#578575', back: '#346054', belly: '#a98c55', fin: '#8b754f' });
  carp([2.12, .02, 1.10], 2.97, .92, { body: '#94774b', back: '#62543b', belly: '#c0a267', fin: '#b18e51' });
  return mesh;
}

/** @type {Shape | undefined} */
let model;

/**
 * Two cast-bronze carp and their stone base as one transformable asset.
 * @param {{ x: number, y: number, z: number, yaw?: number, size?: number }} spec
 * @param {{ masonry: Pick<Shape, 'vertices' | 'vertex' | 'indices'> }} sinks
 */
export function emitLeapingCarp({ x, y, z, yaw = 0, size = 1 }, { masonry }) {
  // This sculpture historically measures heading from +X towards +Z.
  appendModel(masonry, model ??= buildLeapingCarp(), {x,y,z,yaw:-yaw,scale:size});
}
