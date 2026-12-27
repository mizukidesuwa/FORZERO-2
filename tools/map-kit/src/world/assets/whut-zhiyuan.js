// @ts-check
import { ROAD_Y, UP } from '../../core/math.js';
import { campusGeometry as style } from '../../data/campus-survey.js';
import { frontageMaterial } from '../../data/map-assets.js';
import { courseFrame, offsetVertex } from '../geometry.js';
import { localModel } from './local-model.js';
import { emitAcademicWing } from './campus-architecture.js';
import { emitFrontageCourse } from './frontage-course.js';
import { emitFloweringTree, emitAzaleaBed } from './trees.js';
import { emitStreetLamp } from './lamps.js';

/** @typedef {import('../../data/campus-survey.js').CampusLot} Lot */
/** @typedef {import('../../core/shape.js').Shape} Mesh */
/** @typedef {import('./local-model.js').Footprint} Footprint */
/** @typedef {{masonry:Mesh,scenery:Mesh,footprint:Footprint,lamp?:(xyz:number[])=>void}} ArchSinks */

// Cohesive WHUT Nanhu Zhiyuan palette (warm brick/terracotta, pale granite, deep slate steel, WHUT teal).
const PLINTH = '#b5afa2';
const PLINTH_CAP = '#d8d0c0';
const IVORY = '#ebe3d0';
const SAND = '#d4c8b2';
const TERRACOTTA = '#b86847';
const TERRACOTTA_DEEP = '#944d34';
const TEAL = '#13747e';
const TEAL_DARK = '#0f565e';
const SLATE = '#2e3c42';
const STEEL = '#495a5e';
const GLASS = '#365864';
const GLASS_WARM = '#c89b62';
const GLASS_LIT = '#e8c488';
const WOOD = '#a87447';
const WOOD_DARK = '#7c5332';
const CREAM = '#f6eedb';
const YELLOW_TACTILE = '#d8ad46';
const AC_BODY = '#dedbd2';
const AC_GRILLE = '#536062';

/**
 * Helper: emit a local architectural box + optional solid footprint.
 * @param {Lot} site
 * @param {ArchSinks} sinks
 */
function buildFrame(site, sinks) {
  const { masonry, footprint } = sinks;
  const model = localModel({ ...site, collides: true }, { scenery: masonry, footprint });
  /**
   * @param {number} u @param {number} v @param {number} w @param {number} h @param {number} d @param {string} paint
   */
  function volume(u, v, w, h, d, paint) {
    model.box([u, h * 0.5, v], [w, h, d], paint);
    model.solid(u, v, w, d, h);
  }
  /**
   * @param {number} u @param {number} v @param {number} w @param {number} depth
   * @param {number} floors @param {string} wall @param {Partial<import('./campus-architecture.js').Wing>} [options]
   */
  function wing(u, v, w, depth, floors, wall, options = {}) {
    const [x, , z] = model.p(u, 0, v);
    return emitAcademicWing({ x, z, w, depth, floors, wall, trim: IVORY, yaw: site.yaw, ...options }, sinks);
  }
  /**
   * @param {number} side @param {number} x @param {number} z @param {number} span @param {number} h
   * @param {string} color @param {number} [family]
   */
  function endWall(side, x, z, span, h, color, family = frontageMaterial.classroom) {
    const face = { point: (u, y, v) => model.p(x + side * v, y, z - side * u), normal: model.direction(side, 0, 0) };
    const inset = Math.min(span * 0.14, 0.84);
    emitFrontageCourse({
      face, left: -span * 0.5 + inset, right: span * 0.5 - inset,
      base: 0.72, top: h - 0.56, bays: Math.max(1, Math.floor(span / 3.2)),
      floors: site.floors, family, color,
    }, { masonry });
    model.box([x, h - 0.12, z], [0.54, 0.28, span + 0.36], IVORY);
  }
  return { ...model, volume, wing, endWall };
}

/**
 * A double-sided bowl and steam blade at each end of the entrance fascia.
 * The street runs parallel to the nameplate. The two blades face approaching
 * riders over the racks and leave the full 3 m clearance below the canopy.
 * @param {Mesh} masonry
 * @param {ReturnType<typeof buildFrame>} frame
 * @param {number} x
 * @param {number} edge
 */
function diningBlade(masonry, {box, p, direction}, x, edge) {
  const center = edge + 1.52;
  box([x, 5.82, edge - 0.14], [0.34, 0.24, 6.44], TEAL_DARK);
  box([x, 4.36, edge], [0.21, 0.18, 1.12], STEEL);
  box([x, 4.39, center], [0.22, 2.68, 2.72], CREAM);
  box([x, 4.39, center], [0.28, 2.42, 2.46], '#c4522c');
  for (const side of [-1, 1]) {
    const normal = direction(side, 0, 0);
    /** @param {number} u @param {number} y */
    const at = (u, y) => p(x + side * 0.164, y, center + side * u);
    masonry.quad(at(-0.52, 3.75), at(-0.98, 4.35), at(0.98, 4.35), at(0.52, 3.75), CREAM, normal);
    masonry.quad(at(-0.46, 3.5), at(-0.46, 3.66), at(0.46, 3.66), at(0.46, 3.5), CREAM, normal);
    for (const u of [-0.54, 0, 0.54]) {
      const top = u === 0 ? 5.28 : 5.09;
      masonry.quad(at(u - 0.19, 4.53), at(u, top), at(u + 0.2, top), at(u + 0.04, 4.53), CREAM, normal);
    }
  }
}

/**
 * High-readability canteen frontage for WHUT Zhiyuan Canteen (`智苑食堂`).
 * Preserves the exact solid collision footprints of `publicHall` while adding:
 * - Granite plinth & warm terracotta architectural framing
 * - Grand south entrance vestibule (+Z) aligned with the crosswalk and existing floating sign
 * - Cantilevered steel-and-timber entrance canopy with tie-rods & warm soffit lamps
 * - Visible warm dining-hall counter bays behind glazed ground-floor frontage
 * - Flanking menu boards, vending alcove, and sheltered seating strip tucked tight to the plinth
 * - Clean east/west end walls and rear façade for bidirectional riding
 * @param {Lot} site
 * @param {ArchSinks} sinks
 */
export function emitWhutCanteenFrontage(site, sinks) {
  const { w, depth, floors } = site;
  const frame = buildFrame(site, sinks);
  const { box, solid, p, volume, wing, endWall } = frame;
  const { masonry, scenery, lamp } = sinks;
  const h = wing(0, 0, w * 0.87, depth * 0.86, floors, TERRACOTTA, { shade: 0.72, storey: 3.7, bay: 3.4 });

  // End wings & 8 front porch piers strictly match original `publicHall` order and exact centers/dimensions.
  const frontZ = depth * 0.43; // outer face of center wing (+19.88m for depth=46.2)
  const wingFrontZ = depth * 0.465; // outer face of end wings (+21.5m)
  const canopyBaseZ = depth * 0.423;
  for (const s of [-1, 1]) {
    const x = w * 0.428 * s;
    volume(x, 0, w * 0.13, h + 0.54, depth * 0.93, '#bf845e');
    endWall(s, s * w * 0.493, 0, depth * 0.93, h + 0.54, '#c49674', frontageMaterial.curtainWall);
    // Granite plinth wrap around end wing
    box([x, 0.34, 0], [w * 0.13 + 0.24, 0.68, depth * 0.93 + 0.22], PLINTH);
    box([x, 0.71, 0], [w * 0.13 + 0.30, 0.08, depth * 0.93 + 0.28], PLINTH_CAP);
    // Floor stringcourses on end gable
    const gx = s * w * 0.493;
    for (let k = 1; k <= floors; k++) box([gx, k * h / floors, 0], [1.62, 0.30, depth * 0.95], IVORY);
    // Side service canopy & double doors
    box([gx + s * 0.68, 3.42, 0], [3.4, 0.34, depth * 0.38], STEEL);
    box([gx + s * 0.68, 3.24, 0], [3.2, 0.08, depth * 0.36], WOOD);
    for (const t of [-1, 1]) box([gx + s * 0.14, 1.66, t * 2.1], [0.24, 3.16, 3.5], '#3d5a58');
    // 4 front porch piers emitted immediately after each side's end wing (exact `publicHall` order & center depth*0.473).
    for (let i = 0; i < 4; i++) {
      const origX = s * (0.11 + 0.09 * i) * w;
      solid(origX, depth * 0.473, 0.52, 0.50, 4.6);
      box([origX, 0.36, depth * 0.473], [0.64, 0.72, 0.64], PLINTH);
      box([origX, 2.52, depth * 0.473], [0.54, 3.68, 0.52], IVORY);
      box([origX, 4.18, depth * 0.473], [0.60, 0.24, 0.58], TEAL_DARK);
    }
    // Under-eave wall lamp housing + light site on each wing colonnade (no floating lights)
    const wx = s * 22.0;
    box([wx, 4.24, depth * 0.473], [0.52, 0.10, 0.28], SLATE);
    box([wx, 4.18, depth * 0.473], [0.42, 0.05, 0.20], '#fff3cf');
    if (lamp) lamp(p(wx, 4.14, depth * 0.473));
  }

  // Main continuous granite plinth along front/back center span.
  const midSpan = w * 0.76;
  box([0, 0.34, 0], [midSpan, 0.68, depth * 0.86 + 0.26], PLINTH);
  box([0, 0.71, 0], [midSpan + 0.18, 0.08, depth * 0.86 + 0.32], PLINTH_CAP);

  // Upper cornice, pitched accent roof band, and central daylight monitor skylight.
  box([0, h + 0.47, 0], [w + 1.0, 0.66, depth + 0.9], TERRACOTTA_DEEP);
  box([0, h + 0.82, 0], [w + 1.32, 0.16, depth + 1.2], IVORY);
  box([0, h + 1.34, 0], [w * 0.46, 1.22, depth * 0.56], '#4a6b73');
  box([0, h + 1.98, 0], [w * 0.48, 0.14, depth * 0.59], IVORY);

  // Front continuous colonnade awning (south, facing Zhiyuan Road).
  // Kept slightly shorter than existing canopy sign box at v = depth*0.5 + 1.82.
  box([0, 4.58, canopyBaseZ], [w * 0.88, 0.54, depth * 0.21], IVORY);
  box([0, 4.28, canopyBaseZ + depth * 0.10], [w * 0.88, 0.14, 0.34], TEAL);

  // Front ground-floor warm glazed dining bays.
  for (const s of [-1, 1]) {
    // Three glazed dining hall windows per wing with warm interior glow backing & dining silhouettes.
    for (let i = 0; i < 3; i++) {
      const bx = s * (16.5 + i * 8.4);
      // Warm interior backplate behind transparent window frame
      box([bx, 2.38, frontZ + 0.06], [6.8, 3.16, 0.12], i === 1 ? GLASS_LIT : GLASS_WARM);
      // Subtle interior dining-counter & upper menu-band silhouettes readable through glass
      box([bx, 1.38, frontZ + 0.13], [5.8, 0.52, 0.05], '#92704e');
      box([bx, 3.22, frontZ + 0.13], [5.6, 0.34, 0.05], i % 2 ? '#1f7072' : '#ad5138');
      // Dark window transom/mullion frame
      box([bx, 3.98, frontZ + 0.18], [7.0, 0.16, 0.22], SLATE);
      box([bx, 0.82, frontZ + 0.18], [7.0, 0.16, 0.24], SLATE);
      box([bx, 2.02, frontZ + 0.18], [7.0, 0.11, 0.18], SLATE);
      for (const mx of [-3.42, -1.14, 1.14, 3.42]) {
        box([bx + mx, 2.40, frontZ + 0.18], [0.14, 3.24, 0.20], SLATE);
      }
      // Crisp level architectural sun-shade hood projecting outward (+Z) — no Z-axis roll!
      const shadeColor = i % 2 ? TEAL : '#c96b42';
      box([bx, 3.68, frontZ + 0.68], [6.85, 0.12, 1.18], shadeColor);
      box([bx, 3.55, frontZ + 1.24], [6.85, 0.22, 0.10], shadeColor);
      box([bx, 3.45, frontZ + 1.26], [6.85, 0.05, 0.12], CREAM);
      for (const sx of [-3.0, 3.0]) {
        masonry.tube(p(bx + sx, 3.62, frontZ + 1.15), p(bx + sx, 4.18, frontZ + 0.10), 0.035, 0.035, STEEL, 3, false);
      }
      // Low stone planter / outdoor shelf tucked tight under sill (within wing front line)
      if (i !== 2) {
        box([bx, 0.34, frontZ + 0.58], [4.6, 0.68, 0.72], PLINTH);
        box([bx, 0.72, frontZ + 0.58], [4.2, 0.10, 0.58], '#4c6e3b');
      }
    }
  }

  // Grand double-height central entrance portico & glazed vestibule (aligned to x=0, z=+frontZ).
  // Frame pillars left & right of 16m entrance opening.
  for (const s of [-1, 1]) {
    box([s * 9.2, 0.42, wingFrontZ + 0.25], [1.45, 0.84, 1.45], PLINTH);
    box([s * 9.2, 4.10, wingFrontZ + 0.25], [1.18, 6.52, 1.18], IVORY);
    box([s * 9.2, 7.20, wingFrontZ + 0.25], [1.38, 0.32, 1.38], TERRACOTTA_DEEP);
    // Warm menu display boards flanking entrance doors
    const mx = s * 6.45;
    box([mx, 1.85, frontZ + 0.24], [2.45, 2.05, 0.22], SLATE);
    box([mx, 1.85, frontZ + 0.36], [2.20, 1.78, 0.06], CREAM);
    // Illustrated menu strips (热干面 / 豆皮 / 瓦罐汤 / 绿豆汤 color blocks)
    const menuColors = s < 0 ? ['#c95736', '#e0a943', '#197978'] : ['#3d7a58', '#d97a42', '#4c688c'];
    for (let m = 0; m < 3; m++) {
      box([mx, 2.38 - m * 0.54, frontZ + 0.41], [1.92, 0.36, 0.04], menuColors[m]);
      box([mx + 0.55, 2.38 - m * 0.54, frontZ + 0.43], [0.52, 0.14, 0.03], CREAM);
    }
    // Small rain hood over menu board
    box([mx, 2.94, frontZ + 0.46], [2.62, 0.12, 0.56], TEAL);
    // Steel tension tie-rods holding cantilevered entrance canopy up into masonry facade
    masonry.tube(p(s * 6.8, 3.30, depth * 0.5 + 1.25), p(s * 6.8, 5.75, frontZ + 0.1), 0.055, 0.055, STEEL, 3, false);
    masonry.tube(p(s * 2.8, 3.30, depth * 0.5 + 1.25), p(s * 2.8, 5.75, frontZ + 0.1), 0.055, 0.055, STEEL, 3, false);
  }

  // Deep cantilevered entrance canopy (bottom y=2.92m clears riders; top y=3.16m stays below sign box bottom 3.17m)
  const canopyZ = (frontZ + depth * 0.5 + 1.65) * 0.5;
  const canopyDepth = (depth * 0.5 + 1.65) - frontZ;
  box([0, 3.04, canopyZ], [20.4, 0.24, canopyDepth], STEEL);
  box([0, 2.90, canopyZ], [20.0, 0.06, canopyDepth - 0.16], WOOD);
  // Flanking teal fascia extensions on either side of the existing sign box (|x| > 3.65 avoids z-fighting)
  for (const s of [-1, 1]) {
    box([s * 7.05, 3.88, depth * 0.5 + 1.78], [6.6, 0.92, 0.20], TEAL);
    box([s * 7.05, 4.38, depth * 0.5 + 1.80], [6.6, 0.10, 0.24], CREAM);
    diningBlade(masonry, frame, s * 9.2, depth * 0.5 + 1.88);
  }
  // Upper portal header beam tying the two columns together above the sign
  box([0, 7.05, wingFrontZ + 0.22], [19.8, 0.92, 1.35], IVORY);
  box([0, 7.56, wingFrontZ + 0.28], [20.2, 0.20, 1.50], TEAL_DARK);
  // Glazed upper lobby curtain wall behind the sign
  box([0, 5.65, frontZ + 0.12], [16.8, 2.2, 0.18], GLASS_WARM);
  for (let i = -3; i <= 3; i++) box([i * 2.4, 5.65, frontZ + 0.22], [0.16, 2.24, 0.18], SLATE);

  // Recessed glazed double-door entrance & warm interior serving counters visible inside
  box([0, 1.98, frontZ - 0.08], [9.4, 2.84, 0.20], GLASS_LIT);
  for (let s of [-1, 1]) {
    // Serving-stall glow bands inside lobby
    box([s * 2.4, 2.75, frontZ + 0.04], [3.6, 0.48, 0.08], s < 0 ? '#c95736' : '#197978');
    // Framed automatic glass sliding doors
    box([s * 1.45, 1.55, frontZ + 0.20], [2.45, 2.55, 0.14], GLASS);
    box([s * 1.45, 1.55, frontZ + 0.27], [0.08, 2.50, 0.08], CREAM);
    box([s * 0.55, 1.25, frontZ + 0.30], [0.08, 0.65, 0.08], '#d4b46c');
  }
  box([0, 2.84, frontZ + 0.24], [9.8, 0.16, 0.32], SLATE);
  for (const dx of [-4.75, -2.75, 0, 2.75, 4.75]) {
    box([dx, 1.48, frontZ + 0.24], [0.18, 2.76, 0.28], SLATE);
  }
  // Low welcoming threshold mat flush with plinth
  box([0, 0.04, frontZ + 1.05], [10.4, 0.08, 2.1], '#8f8878');
  box([0, 0.085, frontZ + 1.05], [6.4, 0.02, 1.2], '#4b453e');
  // Entrance soffit physical light fixtures & warm lamp sites (recessed flush into timber soffit)
  for (const lx of [-5.2, 0, 5.2]) {
    box([lx, 2.87, depth * 0.5 + 0.85], [0.68, 0.06, 0.28], SLATE);
    box([lx, 2.835, depth * 0.5 + 0.85], [0.56, 0.03, 0.20], '#fff3cf');
    if (lamp) lamp(p(lx, 2.80, depth * 0.5 + 0.85));
  }

  // Rear façade (north, -Z) plinth & modest rear service doors so riding around feels finished.
  box([0, 3.65, -frontZ - 0.72], [22, 0.34, 1.6], STEEL);
  for (const rx of [-6.5, 6.5]) {
    box([rx, 1.65, -frontZ - 0.12], [2.6, 2.6, 0.16], '#4d5d5e');
  }
  void solid;
  void scenery;
}

/**
 * Ground-floor convenience & campus service arcade for `智园服务站`.
 * Fixes the blank 49m north wall facing `智园路` and `zhiyuan-service` (-750, 106.5).
 * Preserves exact original `publicHall` shop solid footprint.
 * @param {Lot} site
 * @param {ArchSinks} sinks
 */
export function emitWhutServiceFrontage(site, sinks) {
  const { w, depth, floors } = site;
  const { box, p, wing } = buildFrame(site, sinks);
  const { lamp } = sinks;
  // Keep storey=3.7 to preserve the exact original `publicHall` collider height (2 * 3.7 = 7.4m).
  const h = wing(0, 0, w * 0.87, depth * 0.86, floors, '#d9cfc0', { shade: 0.5, storey: 3.7, bay: 3.2 });
  const frontW = w * 0.87;
  const halfD = depth * 0.43; // ~6.45m; local -Z faces Zhiyuan Road (north)!

  // Full-perimeter granite plinth & clean roof parapet.
  box([0, 0.32, 0], [frontW + 0.28, 0.64, depth * 0.86 + 0.28], PLINTH);
  box([0, 0.67, 0], [frontW + 0.36, 0.08, depth * 0.86 + 0.36], PLINTH_CAP);
  box([0, h + 0.28, 0], [frontW + 0.65, 0.56, depth * 0.86 + 0.65], IVORY);
  box([0, h + 0.60, 0], [frontW + 0.80, 0.12, depth * 0.86 + 0.80], TEAL_DARK);
  // Subtle rooftop mechanical box
  box([-frontW * 0.22, h + 1.02, 0], [5.8, 0.88, 3.6], '#8f9694');
  box([frontW * 0.26, h + 0.90, 0], [3.6, 0.64, 2.4], '#9aa09d');

  // 6 distinct convenience / drink / print / night-snack / parcel storefront bays facing north (-Z).
  const bays = 6;
  const bayW = (frontW - 2.4) / bays;
  const awnings = [TEAL, '#c96942', '#d49a42', '#1d6f7c', '#b9583e', '#3a7a5c'];
  const interiors = [GLASS_LIT, GLASS_WARM, GLASS_LIT, GLASS_WARM, '#9cc9cf', GLASS_LIT];
  for (let i = 0; i < bays; i++) {
    const bx = -frontW * 0.5 + 1.2 + (i + 0.5) * bayW;
    const isParcel = i === 4;
    // Storefront backing (parcel bay shows bright locker grid; others show warm illuminated shop interiors)
    box([bx, 1.92, -halfD - 0.08], [bayW - 0.55, 2.52, 0.14], interiors[i]);
    if (isParcel) {
      for (let gx = -2; gx <= 2; gx++) {
        for (let gy = 0; gy < 3; gy++) {
          box([bx + gx * 0.92, 1.08 + gy * 0.62, -halfD - 0.18], [0.80, 0.52, 0.08], gy === 2 ? '#e5b249' : '#1b6d75');
        }
      }
    } else {
      // Dark aluminum storefront framing & door mullions
      for (const mx of [-1, 0, 1]) {
        box([bx + mx * (bayW * 0.43), 1.92, -halfD - 0.18], [0.14, 2.56, 0.20], SLATE);
      }
      box([bx, 0.68, -halfD - 0.18], [bayW - 0.5, 0.14, 0.20], SLATE);
      // Keep the counter and sign 4 cm in front of the backing (0.15 m), behind the frame (0.28 m).
      box([bx, 1.24, -halfD - 0.16], [bayW - 1.0, 0.56, 0.06], '#7d6852');
      box([bx, 2.66, -halfD - 0.16], [bayW - 1.0, 0.26, 0.06], awnings[i]);
      box([bx - bayW * 0.14, 1.62, -halfD - 0.19], [0.09, 1.98, 0.18], SLATE);
      box([bx, 2.18, -halfD - 0.19], [bayW - 0.54, 0.09, 0.18], SLATE);
    }
    // Shop fascia signboard beam with crisp cream nameplate accent
    box([bx, 3.52, -halfD - 0.34], [bayW - 0.20, 0.66, 0.44], awnings[i]);
    box([bx, 3.52, -halfD - 0.58], [bayW * 0.56, 0.28, 0.06], CREAM);
    box([bx, 3.16, -halfD - 0.42], [bayW - 0.22, 0.09, 0.30], CREAM);
    // Clean level architectural projecting canopy (zero Z-axis roll!) with steel tie-rods & valance lip
    box([bx, 3.06, -halfD - 1.04], [bayW - 0.26, 0.12, 1.56], awnings[i]);
    box([bx, 2.94, -halfD - 1.78], [bayW - 0.26, 0.22, 0.09], awnings[i]);
    box([bx, 2.84, -halfD - 1.80], [bayW - 0.26, 0.05, 0.11], CREAM);
    for (const sx of [-1, 1]) {
      const rx = bx + sx * (bayW * 0.38);
      sinks.masonry.tube(p(rx, 3.04, -halfD - 1.68), p(rx, 3.68, -halfD - 0.22), 0.036, 0.036, STEEL, 3, false);
    }
    if (i % 2 === 0) {
      // Flush under-canopy ceiling fixture housing + warm lens directly above lamp site
      box([bx, 2.98, -halfD - 0.95], [0.62, 0.06, 0.26], SLATE);
      box([bx, 2.94, -halfD - 0.95], [0.50, 0.03, 0.18], '#fff3cf');
      if (lamp) lamp(p(bx, 2.86, -halfD - 0.95));
    }

    // Upper-floor AC condenser units paired cleanly under second-floor windows
    if (i < 5) {
      box([bx + bayW * 0.28, 4.78, -halfD - 0.24], [0.92, 0.62, 0.42], AC_BODY);
    }
  }

  // East & west rounded/chamfered corner piers so both approaches read clearly as retail.
  for (const s of [-1, 1]) {
    box([s * (frontW * 0.5 + 0.12), h * 0.5, -halfD - 0.12], [0.95, h, 0.95], TEAL_DARK);
    box([s * (frontW * 0.5 + 0.12), 3.48, 0], [0.90, 0.62, depth * 0.86 + 0.36], TEAL);
    // Wall-mounted corner sconce lamp (attached directly to pier, illuminating sidewalk with zero added ground collider)
    box([s * (frontW * 0.5 + 0.12), 3.30, -halfD - 0.72], [0.28, 0.14, 0.30], SLATE);
    box([s * (frontW * 0.5 + 0.12), 3.21, -halfD - 0.76], [0.22, 0.05, 0.22], '#fff3cf');
    if (lamp) lamp(p(s * (frontW * 0.5 + 0.12), 3.16, -halfD - 0.76));
    // Keep modest shop awning on east end (+X) too for compatibility with approach from Boxue West Rd
    for (let j = -1; j <= 1; j++) {
      const vz = j * (depth * 0.26);
      box([frontW * 0.5 + 0.56, 3.02, vz], [1.18, 0.14, depth * 0.22], j === 0 ? TEAL : '#c96942');
      box([frontW * 0.5 + 0.08, 1.72, vz], [0.16, 2.4, depth * 0.20], GLASS_WARM);
    }
  }
}

/**
 * Upgraded WHUT Zhiyuan dormitory frontage (`智园一舍`..`六舍`).
 * Preserves exact solid footprints of `residences` while adding:
 * - Granite plinth base eliminating orange-wall-straight-into-grass seam
 * - Articulated entrance lobby canopy, warm duty window, and unit stripe identifier
 * - Balcony dividers, dark iron railings, and AC condenser rhythm
 * - Dorm vending machine & notice frame tucked tight to the wall on Zhiyuan 2 (near `zhiyuan-dorm`)
 * @param {Lot} site
 * @param {ArchSinks} sinks
 */
export function emitWhutDormFrontage(site, sinks) {
  const { w, depth, floors } = site;
  const { wing, box, volume, p } = buildFrame(site, sinks);
  const { lamp } = sinks;
  const wainscot = '#c4bdb0';
  const wall = '#cf8566';
  const h = wing(0, -0.6, w - 1, depth - 2.5, floors, wall, {
    residence: true, storey: 3.15, bay: 3.1, shade: 0.58, trim: wainscot,
  });

  // Full-perimeter granite plinth base.
  box([0, 0.34, -0.6], [w - 0.55, 0.68, depth - 2.1], PLINTH);
  box([0, 0.70, -0.6], [w - 0.42, 0.08, depth - 1.98], PLINTH_CAP);

  // Stairwell towers (matches exact `residences` solid footprints).
  const stair = w * 0.34;
  for (const s of [-1, 1]) {
    volume(s * stair, depth * 0.4, 3.65, h + 1.35, depth * 0.18, wainscot);
    box([s * stair, h + 1.50, depth * 0.4], [4.1, 0.33, depth * 0.2], IVORY);
    box([s * stair, h * 0.52, depth * 0.49 + 0.05], [1.57, h * 0.88, 0.22], GLASS);
    // Rooftop teal cap accent
    box([s * stair, h + 1.72, depth * 0.4], [4.25, 0.12, depth * 0.22], TEAL_DARK);
  }

  // Balcony bands, railings, and street-facing facade rhythm (detailed dividers/AC only on Halls 1-3 facing Zhiyuan Rd).
  const streetFacing = site.name === '智园一舍' || site.name === '智园二舍' || site.name === '智园三舍';
  const units = Math.max(4, Math.floor(w / 7.5));
  for (let i = 1; i < floors; i++) {
    const y = 3.15 * i;
    box([0, y + 0.44, depth * 0.5 - 0.22], [w - 0.54, 0.82, 0.30], '#a6624a');
    box([0, y + 0.99, depth * 0.5 - 0.22], [w - 0.42, 0.11, 0.18], SLATE);
    if (streetFacing) {
      for (let u = 0; u < units; u++) {
        const ux = (u + 0.5) * (w - 4) / units - (w - 4) * 0.5;
        // Balcony divider fin
        box([ux + (w - 4) / (units * 2), y + 0.55, depth * 0.5 - 0.38], [0.16, 1.15, 0.72], IVORY);
        // AC condenser unit staggered slightly
        if ((u + i) % 2 === 0 && Math.abs(ux - stair) > 3.2 && Math.abs(ux + stair) > 3.2) {
          box([ux - 0.9, y + 1.55, depth * 0.5 - 0.26], [0.84, 0.56, 0.36], AC_BODY);
        }
      }
    }
  }

  // Reinforced dorm main entrance canopy, glass door, duty window, and unit header band.
  box([0, 3.14, depth * 0.445], [7.8, 0.32, 3.9], IVORY);
  box([0, 3.30, depth * 0.445 + 1.75], [7.9, 0.18, 0.42], TEAL);
  box([0, 1.50, depth * 0.449], [4.8, 2.86, 0.16], GLASS_WARM);
  for (const s of [-1, 1]) {
    box([s * 2.55, 1.55, depth * 0.455], [0.42, 3.08, 0.42], PLINTH_CAP);
    box([s * 0.72, 1.54, depth * 0.464], [0.12, 2.93, 0.14], IVORY);
    // Warm dorm-keeper duty window on one side
    if (s > 0) {
      box([s * 4.5, 1.65, depth * 0.448], [1.9, 1.35, 0.16], GLASS_LIT);
      box([s * 4.5, 0.96, depth * 0.455], [2.1, 0.12, 0.24], PLINTH_CAP);
    }
  }
  // Physical canopy soffit light above entrance lamp site
  box([0, 2.97, depth * 0.445 + 1.25], [0.58, 0.06, 0.24], SLATE);
  box([0, 2.935, depth * 0.445 + 1.25], [0.46, 0.03, 0.16], '#fff3cf');
  if (lamp) lamp(p(0, 2.90, depth * 0.445 + 1.25));

  // On Zhiyuan Hall 2 (closest to `zhiyuan-dorm` at -853, 70), add vending & notice detail on east gable & south wall.
  if (site.name === '智园二舍') {
    // East gable (+X) faces the Zhiyuan Road arrival turn directly!
    const ex = w * 0.5 - 0.5;
    box([ex, 3.18, 0], [1.4, 0.28, 7.6], IVORY);
    box([ex + 0.65, 3.18, 0], [0.16, 0.28, 7.6], TEAL);
    // Vending machine tucked flush to east gable (with colored drink shelf rows!)
    box([ex + 0.08, 1.05, 1.8], [0.55, 1.92, 1.15], '#d44c3c');
    box([ex + 0.37, 1.28, 1.8], [0.06, 1.12, 0.88], '#e8f4f5');
    for (let row = 0; row < 3; row++) {
      box([ex + 0.405, 1.58 - row * 0.30, 1.8], [0.03, 0.14, 0.72], ['#2c8eaa', '#e0a629', '#3a8f63'][row]);
    }
    box([ex + 0.38, 0.44, 1.8], [0.06, 0.28, 0.72], SLATE);
    // Dorm notice frame beside vending machine
    box([ex + 0.06, 1.55, -1.5], [0.22, 1.45, 2.6], TEAL_DARK);
    box([ex + 0.19, 1.55, -1.5], [0.05, 1.18, 2.3], CREAM);
    // Physical canopy soffit light above east gable lamp site
    box([ex + 0.25, 3.02, 0], [0.24, 0.06, 0.58], SLATE);
    box([ex + 0.25, 2.985, 0], [0.16, 0.03, 0.46], '#fff3cf');
    if (lamp) lamp(p(ex + 0.25, 2.95, 0));
  }
}

/**
 * Draw a flush paving rectangle in world coords with optional yaw.
 * @param {Mesh} pavement
 * @param {number} cx @param {number} cz @param {number} w @param {number} d @param {number} yaw
 * @param {number} y @param {string} color
 */
function pavedRect(pavement, cx, cz, w, d, yaw, y, color) {
  const c = Math.cos(yaw), s = Math.sin(yaw);
  const hw = w * 0.5, hd = d * 0.5;
  const pt = (u, v) => [cx + c * u + s * v, y, cz - s * u + c * v];
  pavement.quad(pt(-hw, -hd), pt(-hw, hd), pt(hw, hd), pt(hw, -hd), color, UP);
}

/**
 * Ground-level paving transitions, crosswalk tactile strips, bus-bay markings,
 * drainage grates, avenue tree pits, campus banner street lamps, and south-lawn
 * mid-ground garden path for the WHUT Zhiyuan demonstration corridor.
 *
 * Called at the very end of `whutGrounds` so existing RNG streams & instance
 * ordering across the rest of WHUT remain completely untouched.
 *
 * @param {import('../campuses/layout.js').CampusLayout} layout
 * @param {{ clear:(x:number,z:number,r:number)=>boolean, indexSolid:(f:any)=>void, put:(x:number,z:number,w:number,d:number,yaw:number,top:number)=>void }} ctx
 * @param {{ pavement:Mesh, scenery:Mesh, foliage:Mesh, transitSites:any[], addLampSite:(p:number[])=>void }} sinks
 */
export function emitWhutZhiyuanGrounds(layout, ctx, { pavement, scenery, foliage, transitSites, addLampSite }) {
  const { lines, survey } = layout;
  const zhiyuan = lines.find(l => l.name === '智园路');
  const boxueW = lines.find(l => l.name === '博学西路');
  if (!zhiyuan) return;

  const yBase = ROAD_Y - 0.003;
  const yMark = ROAD_Y + 0.015;

  // 1. Canteen forecourt upgrade (智苑食堂, center -768.4, 49.0, yaw -0.16)
  // Layered warm sandstone welcome carpet aligned from crosswalk straight to main entrance.
  const canteen = survey.lots.find(l => l.name === '智苑食堂');
  if (canteen) {
    const cy = canteen.yaw;
    const c = Math.cos(cy), s = Math.sin(cy);
    const local = (u, v) => [canteen.x + c * u + s * v, canteen.z - s * u + c * v];

    // Main forecourt apron between canteen wall (v=23.1) and Zhiyuan Road sidewalk (v~39.5)
    const [ax, az] = local(0, 30.8);
    pavedRect(pavement, ax, az, 62.0, 15.2, cy, yBase - 0.002, '#c8c0af');
    // Subtle checkerboard accent stone strips
    for (let k = -3; k <= 3; k++) {
      const [sx, sz] = local(k * 8.2, 30.8);
      pavedRect(pavement, sx, sz, 0.45, 15.0, cy, yBase + 0.002, '#e2d9c4');
    }
    // Continue the timber soffit colour along both sides of the approach.
    // The venue stop lies on the centre line, 13.35 m beyond the threshold.
    const threshold = canteen.depth * 0.5;
    const [wx, wz] = local(0, threshold + 8.1);
    pavedRect(pavement, wx, wz, 11.4, 16.2, cy, yBase + 0.004, '#d7be98');
    for (const side of [-1, 1]) {
      const [bx, bz] = local(side * 5.95, threshold + 8.1);
      pavedRect(pavement, bx, bz, 0.42, 16.2, cy, yBase + 0.006, '#e8dfc9');
      const [ux, uz] = local(side * 5.36, threshold + 8.1);
      pavedRect(pavement, ux, uz, 0.68, 16.2, cy, yBase + 0.008, TERRACOTTA);
    }
    // Follow the actual forecourt and rack axes, including their individual
    // six-bike spacings. No parking marks are added over the welcome carpet.
    for (const site of transitSites) {
      if (site.mode !== 'shelter' && site.mode !== 'rack') continue;
      const dx = site.x - canteen.x, dz = site.z - canteen.z;
      const u = Math.abs(c * dx - s * dz), v = s * dx + c * dz;
      const bayWidth = site.mode === 'rack' ? 6.72 : 7.1;
      if (u < 6.16 + bayWidth / 2 || u > 31 - bayWidth / 2 || Math.abs(v - 30.8) > 6) continue;
      const yaw = site.yaw ?? cy, sc = Math.cos(yaw), ss = Math.sin(yaw);
      pavedRect(pavement, site.x, site.z, bayWidth, 3.1, yaw, yBase + 0.006, '#748b83');
      for (const sd of [-1, 1]) {
        const lx = site.x + ss * (sd * 1.56);
        const lz = site.z + sc * (sd * 1.56);
        pavedRect(pavement, lx, lz, bayWidth, 0.14, yaw, yBase + 0.008, CREAM);
      }
      const pitch = site.mode === 'rack' ? 1.02 : 0.95;
      for (let i = -3; i <= 3; ++i) {
        const lx = site.x + sc * i * pitch + ss * 1.91;
        const lz = site.z - ss * i * pitch + sc * 1.91;
        pavedRect(pavement, lx, lz, 0.15, 0.56, yaw, yBase + 0.008, CREAM);
      }
    }
  }

  // 2. Zhiyuan Station (`智园站`, -809.9, 97.8, yaw -0.20) platform apron & yellow bus-bay box
  const station = survey.lots.find(l => l.name === '智园站');
  if (station) {
    const sy = station.yaw;
    const c = Math.cos(sy), s = Math.sin(sy);
    const local = (u, v) => [station.x + c * u + s * v, station.z - s * u + c * v];
    // Seamless granite boarding apron linking shelter straight north to Zhiyuan Rd sidewalk
    const [px, pz] = local(0, -1.65);
    pavedRect(pavement, px, pz, 13.6, 5.2, sy, yBase + 0.001, '#cfc7b7');
    const [tx, tz] = local(0, -2.85);
    pavedRect(pavement, tx, tz, 11.8, 0.34, sy, yBase + 0.005, YELLOW_TACTILE);
    // Shortened yellow bus-bay stopping box (13.6m) shifted west so it clears the zebra crossing cleanly
    const bayCenterU = -2.2;
    for (const sd of [-1, 1]) {
      const [lx, lz] = local(bayCenterU + sd * 6.8, -5.65);
      pavedRect(pavement, lx, lz, 0.22, 2.25, sy, yMark, YELLOW_TACTILE);
    }
    const [fx, fz] = local(bayCenterU, -6.72);
    pavedRect(pavement, fx, fz, 13.8, 0.22, sy, yMark, YELLOW_TACTILE);
    // Dashed bay ticks
    for (let i = -2; i <= 2; i++) {
      const [dx, dz] = local(bayCenterU + i * 2.4, -4.65);
      pavedRect(pavement, dx, dz, 1.35, 0.16, sy, yMark, YELLOW_TACTILE);
    }
  }

  // 3. Zhiyuan Service Station (`智园服务站`, -752.1, 117.0, yaw -0.16) north retail forecourt
  const service = survey.lots.find(l => l.name === '智园服务站');
  if (service) {
    const sy = service.yaw;
    const c = Math.cos(sy), s = Math.sin(sy);
    const local = (u, v) => [service.x + c * u + s * v, service.z - s * u + c * v];
    const [fx, fz] = local(0, -9.8);
    pavedRect(pavement, fx, fz, 48.0, 7.6, sy, yBase + 0.001, '#cfc6b6');
    const [ex, ez] = local(0, -13.45);
    pavedRect(pavement, ex, ez, 48.0, 0.36, sy, yBase + 0.004, '#e2d9c5');
    // Warm brick-colored shopfront apron bands every two shops
    for (const u of [-14.0, 0, 14.0]) {
      const [ux, uz] = local(u, -9.2);
      pavedRect(pavement, ux, uz, 8.2, 5.4, sy, yBase + 0.003, '#c2b39c');
    }
  }

  // 4. Zhiyuan Dorm arrival apron linking `zhiyuan-dorm` (-853, 70) to Hall 2 / Zhiyuan Rd
  const dorm2 = survey.lots.find(l => l.name === '智园二舍');
  if (dorm2) {
    const [dx, dz] = [-861.5, 65.5];
    pavedRect(pavement, dx, dz, 24.0, 9.5, -0.12, yBase, '#c8c1b2');
    pavedRect(pavement, -853.0, 69.5, 7.6, 4.8, -0.20, yBase + 0.004, '#b8ab92');
    pavedRect(pavement, -853.0, 67.2, 7.6, 0.28, -0.20, yBase + 0.006, '#e5dcc8');
  }

  // 5. South-lawn mid-ground garden path connecting Zhiyuan Station -> Service Station -> Basketball Court
  const pathPts = [
    [-802.0, 102.0], [-790.0, 111.0], [-776.5, 116.5], [-764.0, 121.5],
  ];
  for (let i = 1; i < pathPts.length; i++) {
    const [ax, az] = pathPts[i - 1], [bx, bz] = pathPts[i];
    const len = Math.hypot(bx - ax, bz - az);
    const yaw = -Math.atan2(bz - az, bx - ax);
    pavedRect(pavement, (ax + bx) * 0.5, (az + bz) * 0.5, len + 0.8, 3.0, yaw, yBase - 0.001, '#ded6c3');
    pavedRect(pavement, (ax + bx) * 0.5, (az + bz) * 0.5, len + 0.8, 2.5, yaw, yBase + 0.002, '#c5bba7');
  }

  // 6. Road drainage gutters, iron grates, manhole covers & crosswalk tactile strips along `智园路`
  const zp = zhiyuan.path;
  for (let d = 14; d < zp.length - 12; d += 24) {
    const frame = courseFrame(zp, d);
    const yaw = -Math.atan2(frame.f[2], frame.f[0]);
    for (const s of [-1, 1]) {
      const [gx, , gz] = offsetVertex(frame, s * (zp.width - 0.28), 0);
      // Dark gutter recess frame + iron drain grate bars
      pavedRect(pavement, gx, gz, 0.72, 0.36, yaw, yMark - 0.002, '#3d4548');
      for (let b = -2; b <= 2; b++) {
        const [bx, , bz] = offsetVertex(frame, s * (zp.width - 0.28), 0);
        const cx = bx + frame.f[0] * b * 0.12;
        const cz = bz + frame.f[2] * b * 0.12;
        pavedRect(pavement, cx, cz, 0.05, 0.30, yaw, yMark, '#5f696c');
      }
    }
    // Occasional manhole cover offset cleanly in travel lane
    if (d % 48 === 14) {
      const [mx, , mz] = offsetVertex(frame, (d % 96 === 14 ? 1 : -1) * 1.9, 0);
      pavedRect(pavement, mx, mz, 0.78, 0.78, yaw + 0.785, yMark - 0.001, '#485054');
      pavedRect(pavement, mx, mz, 0.62, 0.62, yaw + 0.785, yMark, '#5b6367');
    }
  }
  // The crossing on the second street segment runs from +7 to +10 m.
  const crossFrame = courseFrame(zp, zp.rows[1].distance + 8.5);
  const crossYaw = -Math.atan2(crossFrame.f[2], crossFrame.f[0]);
  for (const s of [-1, 1]) {
    const [tx, , tz] = offsetVertex(crossFrame, s * (zp.width + 0.38), 0);
    pavedRect(pavement, tx, tz, 3.6, 0.45, crossYaw, yMark, YELLOW_TACTILE);
  }

  // 7. Granite tree pits & ornamental grass tufts around EXISTING `plane` trees along `智园路` & `博学西路` junction
  const pitPlaced = new Set();
  for (const site of transitSites) {
    if (site.mode !== 'plane') continue;
    const x = site.x, z = site.z;
    if (x < -895 || x > -670 || z < 20 || z > 155) continue;
    const key = `${Math.round(x)},${Math.round(z)}`;
    if (pitPlaced.has(key)) continue;
    pitPlaced.add(key);
    const yaw = site.x < -700 ? -0.17 : 0.25;
    // Flush square granite edging (h=0.07m, safe and non-blocking, right around existing solid trunk!)
    scenery.box([x, 0.035, z], [1.68, 0.07, 1.68], '#b9b2a2', yaw);
    scenery.box([x, 0.068, z], [1.40, 0.025, 1.40], '#4e4133', yaw);
    // Low ornamental grass blades nestled around bark root
    for (let k = 0; k < 3; k++) {
      const a = k * 2.1 + (x * 0.37);
      const gx = x + Math.cos(a) * 0.56;
      const gz = z + Math.sin(a) * 0.56;
      foliage.triangle(
        [gx - 0.10, 0.07, gz], [gx + 0.10, 0.07, gz],
        [gx + Math.cos(a) * 0.12, 0.28, gz + Math.sin(a) * 0.12],
        k % 2 ? '#597a3e' : '#6f8e46', UP
      );
    }
  }

  // Round 4: No new off-road ground colliders (`ctx.put`) are added, preserving original lawn & verge passability.
  // Building-mounted & canopy-mounted light fixtures replace standalone poles so there are zero floating lights.
  void ctx;
  void addLampSite;
  void boxueW;
}
