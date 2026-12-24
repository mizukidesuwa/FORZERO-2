// @ts-check
import { clamp } from '../../core/math.js';
import { masonryArchStyle as archStyle, stoneParapetStyle as parapetStyle } from '../../data/map-authoring.js';

/**
 * @typedef {{ box(center: number[], size: number[], color: string, yaw?: number): void, quad(a: number[], b: number[], c: number[], d: number[], color: string, normal?: number[]): void }} MasonryShapeSink
 * @typedef {(x: number, z: number, width: number, depth: number, yaw: number, height: number) => void} MasonryFootprintSink
 */

/**
 * Emit a multi-bay dressed granite arched viaduct or reservoir dam wall along local X.
 * @param {{ x: number, z: number, width: number, depth?: number, height: number, bays?: number, yaw?: number }} spec
 * @param {{ scenery: MasonryShapeSink, footprint?: MasonryFootprintSink | null }} sinks
 */
export function emitMasonryArch({ x, z, width, depth = 3.2, height, bays = 3, yaw = 0 }, { scenery, footprint = null }) {
  const cos = Math.cos(yaw), sin = Math.sin(yaw);
  /** @param {number} u @param {number} y @param {number} v */
  const point = (u, y, v) => [x + u * cos + v * sin, y, z - u * sin + v * cos];
  /** @param {number} nu @param {number} ny @param {number} nv */
  const normal = (nu, ny, nv) => [nu * cos + nv * sin, ny, nv * cos - nu * sin];

  const bayCount = Math.max(1, Math.round(bays));
  // Leave clear spans even for a 4 m wall with eight requested bays.
  const pierW = Math.min(width / (bayCount + 1) * 0.45, clamp(width / bayCount * 0.24, 0.55, 1.45));
  const innerSpan = width - pierW;
  const bayPitch = innerSpan / bayCount;
  const corniceBase = height - 0.35;
  const footingTop = 0.35;
  const wallHalfD = depth * 0.47;
  const openW = bayPitch - pierW;
  const r = openW * 0.5;
  const springY = clamp(height - Math.min(height * 0.46, r + 0.85), 0.75, corniceBase - 0.75);
  const ry = Math.min(r * 0.90, corniceBase - springY - 0.35);
  const rimThickness = Math.min(0.26, r * 0.22);

  // Continuous darkened granite footing for grounded Contact AO.
  scenery.box(point(0, (footingTop - archStyle.groundInset) * 0.5, 0),
    [width + 0.24, footingTop + archStyle.groundInset, depth + 0.26], archStyle.base, yaw);

  // Buttress piers spaced along local X within [-width/2, +width/2].
  for (let i = 0; i <= bayCount; i++) {
    const u = -innerSpan * 0.5 + i * bayPitch;
    scenery.box(point(u, (corniceBase + footingTop) * 0.5, 0),
      [pierW, corniceBase - footingTop, depth * 1.04], archStyle.pier, yaw);
    // Projecting impost at the spring line anchors both adjacent arch rings.
    scenery.box(point(u, springY - 0.12, 0),
      [pierW + rimThickness, 0.24, depth * 1.09], archStyle.coping, yaw);
  }

  // Arched spandrel bays and shadowed recesses between piers.
  const archSegments = r < 0.6 ? 4 : 6;
  for (let i = 0; i < bayCount; i++) {
    const uc = -innerSpan * 0.5 + (i + 0.5) * bayPitch;

    // Deep recessed shadowed backing inside each arch bay.
    scenery.box(point(uc, (footingTop + springY + ry) * 0.5, 0),
      [openW + 0.04, springY + ry - footingTop + 0.02, depth * 0.50], archStyle.recess, yaw);

    // Continue to the cornice in one pass. Stopping at the crown collapses the two centre faces.
    const frontN = normal(0, 0, 1);
    const backN = normal(0, 0, -1);
    for (let k = 0; k < archSegments; k++) {
      const a0 = (k / archSegments) * Math.PI;
      const a1 = ((k + 1) / archSegments) * Math.PI;
      const u0 = uc - r * Math.cos(a0), y0 = springY + ry * Math.sin(a0);
      const u1 = uc - r * Math.cos(a1), y1 = springY + ry * Math.sin(a1);

      scenery.quad(point(u0, y0, wallHalfD), point(u1, y1, wallHalfD),
        point(u1, corniceBase, wallHalfD), point(u0, corniceBase, wallHalfD), archStyle.wall, frontN);
      scenery.quad(point(u1, y1, -wallHalfD), point(u0, y0, -wallHalfD),
        point(u0, corniceBase, -wallHalfD), point(u1, corniceBase, -wallHalfD), archStyle.wall, backN);

      // Curved shadowed stone intrados soffit.
      const length = Math.hypot(u1 - u0, y1 - y0);
      const soffitN = normal((y1 - y0) / length, (u0 - u1) / length, 0);
      scenery.quad(point(u0, y0, wallHalfD), point(u0, y0, -wallHalfD),
        point(u1, y1, -wallHalfD), point(u1, y1, wallHalfD), archStyle.soffit, soffitN);

      // Proud voussoir/keystone ring band for crisp LMD readability.
      const rimOut = 0.045;
      const uo0 = uc - (r + rimThickness) * Math.cos(a0), yo0 = springY + (ry + rimThickness) * Math.sin(a0);
      const uo1 = uc - (r + rimThickness) * Math.cos(a1), yo1 = springY + (ry + rimThickness) * Math.sin(a1);
      const key = Math.abs((k + 0.5) - archSegments / 2) < 1;
      const rimColor = key ? archStyle.coping : k === 0 || k === archSegments - 1 ? archStyle.voussoir : archStyle.pier;
      scenery.quad(point(u0, y0, wallHalfD + rimOut), point(u1, y1, wallHalfD + rimOut),
        point(uo1, Math.min(corniceBase, yo1), wallHalfD + rimOut),
        point(uo0, Math.min(corniceBase, yo0), wallHalfD + rimOut), rimColor, frontN);
      scenery.quad(point(u1, y1, -wallHalfD - rimOut), point(u0, y0, -wallHalfD - rimOut),
        point(uo0, Math.min(corniceBase, yo0), -wallHalfD - rimOut),
        point(uo1, Math.min(corniceBase, yo1), -wallHalfD - rimOut), rimColor, backN);
    }
  }

  // Recessed stringcourse and jointed granite paving inset from the coping.
  scenery.box(point(0, corniceBase + 0.09, 0), [width + 0.16, 0.18, depth * 1.08], archStyle.joint, yaw);
  scenery.box(point(0, height - 0.085, 0), [width + 0.24, 0.17, depth * 1.12], archStyle.coping, yaw);
  const flags = Math.ceil(width / 2.2);
  const edge = depth * 0.48, span = (width - 0.24) / flags;
  const top = height + 0.009;
  for (let i = 0; i < flags; i++) {
    const l = (i - flags * 0.5) * span + 0.022, r = l + span - 0.044;
    scenery.quad(point(l, top, edge), point(r, top, edge), point(r, top, -edge), point(l, top, -edge),
      i % 2 ? archStyle.wall : archStyle.paving, [0, 1, 0]);
  }

  footprint?.(x, z, width, depth, yaw, height);
}

/**
 * Emit a low Hong Kong dressed granite dam parapet or hillside retaining wall along local X.
 * @param {{ x: number, z: number, width: number, depth?: number, height?: number, yaw?: number }} spec
 * @param {{ scenery: Pick<MasonryShapeSink, 'box'>, footprint?: MasonryFootprintSink | null }} sinks
 */
export function emitStoneParapet({ x, z, width, depth = 0.7, height = 1.15, yaw = 0 }, { scenery, footprint = null }) {
  const cos = Math.cos(yaw), sin = Math.sin(yaw);
  /** @param {number} u @param {number} y @param {number} v */
  const point = (u, y, v) => [x + u * cos + v * sin, y, z - u * sin + v * cos];

  const plinthTop = Math.min(0.16, height * 0.28);
  const copingBottom = Math.max(plinthTop + 0.15, height - parapetStyle.bevel);
  const wallTop = copingBottom - 0.08;
  const pierTop = height + 0.05;

  // The piers are flush with the plinth and the drip ends are flush with the
  // wall ends. Share each joint height so neither pair draws coplanar faces.
  scenery.box(point(0, (plinthTop - parapetStyle.groundInset) * 0.5, 0),
    [width + 0.08, plinthTop + parapetStyle.groundInset, depth + 0.12], parapetStyle.base, yaw);
  scenery.box(point(0, (plinthTop + wallTop) * 0.5, 0),
    [width, wallTop - plinthTop, depth], parapetStyle.wall, yaw);
  scenery.box(point(0, (wallTop + copingBottom) * 0.5, 0),
    [width, copingBottom - wallTop, depth + 0.055], parapetStyle.drip, yaw);
  scenery.box(point(0, (copingBottom + height) * 0.5, 0),
    [width + 0.14, height - copingBottom, depth + 0.14], parapetStyle.coping, yaw);

  const pilasterCount = Math.max(1, Math.round(width / 4.5));
  const span = Math.max(0.4, width - 0.44);
  for (let i = 0; i <= pilasterCount; i++) {
    const u = -span * 0.5 + (span * i) / pilasterCount;
    if (i < pilasterCount) {
      const pitch = span / pilasterCount;
      scenery.box(point(u + pitch * 0.5, (plinthTop + copingBottom) * 0.5 - 0.025, 0),
        [pitch - 0.66, (copingBottom - plinthTop) * 0.60, depth + 0.045], parapetStyle.panel, yaw);
    }
    scenery.box(point(u, (plinthTop + pierTop) * 0.5, 0),
      [0.42, pierTop - plinthTop, depth + 0.12], parapetStyle.pier, yaw);
    scenery.box(point(u, height + 0.08, 0),
      [0.48, 0.08, depth + 0.18], parapetStyle.coping, yaw);
  }

  footprint?.(x, z, width, depth, yaw, height);
}
