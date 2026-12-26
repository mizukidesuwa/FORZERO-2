// @ts-check
import { TAU, add, lerpPoint, scale, tint, unitRight } from '../../core/math.js';

/**
 * @typedef {{ tube: Function, ellipsoid: Function, box: Function }} PropScenerySink
 * @typedef {{ ellipsoid: Function, triangle: Function }} PropFoliageSink
 * @typedef {{ x: number, z: number, r: number, color: number }} TreeSiteEntry
 * @typedef {(root: number[], top: number[], radius: number) => void} TreeTrunkSink
 */

/**
 * Emit a procedural deciduous tree with branching limbs, multi-bulb canopy, and root flares.
 * @param {{ x: number, z: number, size: number, variant?: number, light?: boolean }} spec
 * @param {{ scenery: PropScenerySink, foliage: PropFoliageSink, treeSites: TreeSiteEntry[], range: (lo: number, hi: number) => number, trunkFootprint?: TreeTrunkSink }} sinks
 */
export function emitDeciduous({ x, z, size: s, variant = 0, light = true }, { scenery, foliage, treeSites, range, trunkFootprint }) {
  const b = [x, -.008, z];
  const h = range(3.1, 4.7) * s;
  const bend = [range(-.37, .37) * s, h * .72, range(-.37, .37) * s];
  const crown = add(b, [bend[0] * 1.6, h * .97, bend[2] * 1.6]);
  const palette = variant === 1
    ? ['#66814a', '#79914f', '#6f8745', '#869957', '#4b6b3c']
    : variant === 2
      ? ['#727d4a', '#8c955a', '#9ca36a', '#6c7c45', '#597342']
      : ['#4b7443', '#567f49', '#698b4b', '#487144', '#567b43'];
  const trunk = ['#675c43', '#6c5b42', '#7a6547'][variant];
  const fork = add(b, bend), trunkRadius = s * .184;
  scenery.tube(b, fork, trunkRadius, s * .101, trunk, light ? 6 : 8);
  trunkFootprint?.(b, fork, trunkRadius);
  scenery.tube(add(b, scale(bend, .85)), crown, s * .095, s * .048, '#786647', light ? 5 : 7);
  const radius = range(1.42, 2.01) * s;
  foliage.ellipsoid(crown, [radius * 1.05, radius * .92, radius], palette[0], light ? 8 : 11, light ? 5 : 7);
  for (let i = 0; i < 7; i++) {
    const a = TAU * i / 7 + range(-.30, .30), r = radius * range(.48, .98);
    const end = add(crown, [Math.cos(a) * r, range(-.5, .73) * s, Math.sin(a) * r]);
    const bulb = radius * range(.49, .79);
    const bt = i < 5 ? range(.66, .99) : 0;
    if (i < 5 && !light) scenery.tube(add(b, scale(bend, bt)), end, s * .085, s * .026, trunk, 6);
    foliage.ellipsoid(end, [bulb * range(.90, 1.27), bulb * range(.66, 1.17), bulb * range(.89, 1.22)], palette[i % palette.length], light ? 6 : 8, light ? 3 : 4, range(-.19, .19), a);
    const high = add(end, [range(-.4, .4) * s, .53 * s, range(-.4, .4) * s]);
    if (i % 2 === 0) foliage.ellipsoid(high, [bulb * .64, bulb * .53, bulb * .72], tint(palette[(i + 1) % palette.length], 1.07), light ? 5 : 7, light ? 3 : 4);
    if (variant === 1 && i % 3 === 0 && s > 1) {
      for (let j = 0; j < 7; j++) {
        const pos = add(end, [range(-.47, .47), -bulb * .62 + range(-.13, .10), range(-.43, .43)]);
        if (j % 2 === 0) scenery.box(pos, [.115, .120, .115], '#b6533e');
      }
    }
  }
  for (let i = 0; i < 4; i++) {
    const a = TAU * i / 4 + variant;
    scenery.tube([x + Math.sin(a) * .42 * s, .018, z + Math.cos(a) * .43 * s], add(b, [0, .31 * s, 0]), .035 * s, .12 * s, trunk, light ? 4 : 5, false);
  }
  treeSites.push({ x, z, r: radius * 1.35, color: variant });
}

/**
 * Emit a curved palm tree with arched frond triangles.
 * @param {{ x: number, z: number, size: number, light?: boolean }} spec
 * @param {{ scenery: PropScenerySink, foliage: PropFoliageSink, treeSites: TreeSiteEntry[], range: (lo: number, hi: number) => number }} sinks
 */
export function emitPalm({ x, z, size, light = true }, { scenery, foliage, treeSites, range }) {
  const base = [x, 0, z], trunk = '#8a8063';
  const top = [x + size * .55, size * 4.8, z - size * .2];
  let root = base;
  const trunkSteps = light ? 6 : 12, trunkSides = light ? 6 : 8, frondSteps = light ? 6 : 10;
  for (let i = 1; i <= trunkSteps; i++) {
    const u = i / trunkSteps, next = lerpPoint(base, top, u);
    next[0] -= .43 * Math.sin(Math.PI * u) * size;
    scenery.tube(root, next, (.168 - u * 12 * .0057) * size, (.163 - u * 12 * .0057) * size, tint(trunk, .91 + .055 * (i % 4)), trunkSides, false);
    root = next;
  }
  scenery.ellipsoid(top, [.31 * size, .41 * size, .31 * size], '#5b7141', light ? 6 : 10, light ? 4 : 5);
  for (let i = 0; i < 12; i++) {
    const bearing = i * 2.39996 + range(-.08, .08);
    const d = [Math.cos(bearing), 0, Math.sin(bearing)], side = unitRight(d);
    const reach = size * range(1.65, 3.13);
    const origin = add(top, [0, size * (i % 4) * .07, 0]);
    /** @param {number} t */
    const point = (t) => add(origin, [d[0] * t * reach, (Math.sin(t * Math.PI) * (.60 + (i % 5) * .16) - t * t * .63) * size, d[2] * t * reach]);
    for (let j = 0; j < frondSteps; j++) {
      const t = j / frondSteps, n = (j + 1) / frondSteps;
      const a = point(t), b = point(n), w = Math.pow(Math.sin(Math.PI * n), .77) * .45 * size;
      foliage.triangle(a, b, add(lerpPoint(a, b, .7), add(scale(side, w), [0, -.14 * size, 0])), i % 2 ? '#638043' : '#839454', [.07, .97, .20]);
      foliage.triangle(b, a, add(lerpPoint(a, b, .7), add(scale(side, -w), [0, -.19 * size, 0])), i % 3 ? '#738c4c' : '#556c39', [-.13, .95, -.20]);
    }
  }
  treeSites.push({ x, z, r: 2.2 * size, color: 1 });
}

/**
 * Emit a compact ornamental courtyard tree without consuming the map RNG stream.
 * @param {{ x: number, z: number, size: number, crown: string }} spec
 * @param {{ scenery: Pick<PropScenerySink, 'tube'>, foliage: Pick<PropFoliageSink, 'ellipsoid'>, trunkFootprint?: TreeTrunkSink }} sinks
 */
export function emitLowTree({ x, z, size, crown }, { scenery, foliage, trunkFootprint }) {
  const h = 2.45 * size;
  const root = [x, .02, z], top = [x, h, z], radius = .13 * size;
  scenery.tube(root, top, radius, .07 * size, '#6d5d45', 6, false);
  trunkFootprint?.(root, top, radius);
  foliage.ellipsoid([x, h + .18 * size, z], [1.15 * size, .92 * size, 1.04 * size], crown, 8, 4);
  foliage.ellipsoid([x - .42 * size, h - .05 * size, z + .18 * size],
    [.72 * size, .58 * size, .70 * size], crown, 7, 3);
  foliage.ellipsoid([x + .38 * size, h + .06 * size, z - .16 * size],
    [.68 * size, .55 * size, .64 * size], crown, 7, 3);
}

/**
 * Emit a lightweight hillside tree silhouette with optional LOD trunk detail.
 * @param {{ x: number, y: number, z: number, height: number, roadside?: boolean, compactBranches?: boolean, canopyClearance?: number, withTrunk?: boolean, habitat?: 'grove' | 'ridge' | 'bank' }} spec
 * @param {{ scenery: Pick<PropScenerySink, 'tube'>, foliage: Pick<PropFoliageSink, 'ellipsoid'> & Partial<Pick<import('../../core/shape.js').Shape,'vertex'|'indices'>>, trunkFootprint?: TreeTrunkSink }} sinks
 */
export function emitMountainTree({ x, y, z, height, roadside = false, compactBranches = false, canopyClearance = 0, withTrunk = true, habitat }, { scenery, foliage, trunkFootprint }) {
  // Keep each stand related, with individual changes in height and lean.
  const stand = habitat ? Math.sin(x * .069 + z * .047) + .8 * Math.cos(z * .115 - x * .038) : 0;
  if (!roadside || !withTrunk || height < 1.6) {
    if (habitat && !withTrunk) {
      foliage.ellipsoid([x, y + height * .29, z], [height * .83, height * .48, height * .64],
        stand > .25 ? '#819247' : '#50784c', 5, 3, .08 * stand, x + z);
    } else if (habitat && foliage.vertex && foliage.indices) {
      // Two staggered whorls. The high pine skirt and low, spreading broadleaf
      // canopy use the same twelve vertices, with individual lean and colour.
      const h = height, lean = .13 * Math.sin(x * .38 + z * .32);
      const pine = habitat === 'ridge' && stand < .72;
      const color = pine ? '#3f735c' : stand > .38 ? '#789844' : stand < -.83 ? '#47785c' : '#5f8c47';
      // Raise the lowest whorl on pedestrian verges. Taper the correction
      // to zero before the crown tip. Root, trunk and collision stay put.
      const low = pine ? .45 : .28;
      const lift = Math.min(h * .42, Math.max(0, canopyClearance - h * low));
      /** @param {number} t */
      const level = t => y + h*t + lift * Math.max(0, (.94-t)/(.94-low));
      const bottom = foliage.vertex([x, level(low), z], [0, -1, 0], tint('#385846', .84));
      const top = foliage.vertex([x + h * lean, y + h * (pine ? 1.34 : 1.06 + lean * .22), z], [0, 1, 0], tint(color, 1.24));
      for (let i = 0; i < 5; i++) {
        const angle = x + z + TAU * i / 5, c = Math.cos(angle), s = Math.sin(angle);
        const spread = (pine ? .36 : .54) + .11 * Math.sin(angle * 2 + z);
        const skirt = (pine ? .59 : .52) + .12 * Math.cos(angle * 2 - x);
        foliage.vertex([x + c * h * spread, level(skirt), z + s * h * spread],
          [.94*c, -.33, .94*s], tint(color, .73));
        const shoulder = spread * (pine ? .63 : .92);
        foliage.vertex([x + h * ((c - s*.24) * shoulder + lean), level(skirt + .30), z + h * (s + c*.24) * shoulder],
          [.8*c, .60, .8*s], tint(color, 1 + .08 * s));
        const a = bottom + 2 + 2 * i, b = bottom + 2 + 2 * ((i + 1) % 5);
        foliage.indices.push(bottom, a, b, a, a+1, b, b, a+1, b+1, top, b+1, a+1);
      }
    } else {
      foliage.ellipsoid([x, y + height * .73, z], [height * .52, height * .47, height * .51],
        height > 5 ? '#4f7245' : '#668248', 6, 3);
    }
    if (withTrunk) {
      const root = [x, y - .13, z], top = [x, y + height * .73, z], radius = .15;
      scenery.tube(root, top, radius, .07, '#756750', habitat && !roadside ? 3 : 4, false);
      trunkFootprint?.(root, top, radius);
    }
    return;
  }
  const hash = Math.sin(x * 2.894 + z * 4.172) * 43758.5453;
  const seed = hash - Math.floor(hash), yaw = seed * Math.PI * 2;
  const c = Math.cos(yaw), s = Math.sin(yaw);
  const wide = Math.sin(x * .12 + z * .083) + .45 * Math.cos(z * .33) > -.31;
  const bark = seed < .48 ? '#716452' : '#665741';
  const palettes = [['#618551','#51754a','#78914e'], ['#729051','#607e4a','#899b5c'], ['#587a4e','#4e704c','#769151']];
  const palette = habitat === 'ridge' ? ['#527d5c', '#32594b', '#759557']
    : habitat === 'bank' ? (stand > 1.05 ? ['#bc8042', '#67783d', '#d8aa49'] : ['#639152', '#406747', '#a5ad51'])
    : palettes[Math.floor(seed * palettes.length)];
  /** @param {number} u @param {number} h @param {number} v */
  const point = (u, h, v) => [x + height * (u*c - v*s), y + h*height, z + height * (u*s + v*c)];
  const root = point(0, -.026, 0), fork = point(.035, .43, -.018), radius = height * .045;
  scenery.tube(root, fork, radius, height * .030, bark, 5, false);
  trunkFootprint?.(root, fork, radius);
  /** @param {number} u @param {number} h @param {number} v @param {number} width @param {number} rise
   * @param {number} hue @param {number} sides */
  function branch(u, h, v, width, rise, hue, sides) {
    const end = point(u, h, v);
    if (canopyClearance) end[1] = Math.max(end[1], y + canopyClearance + height * rise);
    // The secondary crowns overlap the main crown. A single equator is
    // enough for their small lobes. Keep the trunk and fork anchors intact.
    const small = compactBranches && hue !== 0;
    scenery.tube(fork, end, height * .028, height * .013, bark, compactBranches ? 3 : 4, false);
    foliage.ellipsoid(end, [height * width, height * rise, height * width * .87], palette[hue],
      compactBranches ? Math.min(6, sides) : sides, small ? 2 : 3, .055*s, yaw+u);
  }
  if (habitat === 'bank' && wide) {
    // Banyans overhang the lake. Hanging aerial roots stop well above
    // the verge, preserving the single trunk footprint of each tree.
    branch(.12, .91, .04, .63, .31, 0, 7);
    branch(-.47, .70, .05, .45, .23, 1, 5);
    branch(.06, .71, -.45, .44, .20, 2, 5);
    if (height > 4.4 && stand < 1.05) {
      branch(.44, .68, .28, .42, .20, 1, 5);
      for (let i = 0; i < 5; i++) {
        const u = i < 3 ? -.41 + i * .063 : .34 + (i - 3) * .071;
        const v = i < 3 ? .05 : .24;
        scenery.tube(point(u, .63, v), point(u - .012, .34 + .045 * (i % 3), v), .031, .008, bark, 3, false);
      }
    }
  } else if (habitat === 'ridge') {
    branch(.14, 1.02, .03, .33, .43, 0, 7);
    branch(-.20, .68, .04, .31, .24, 1, 5);
    branch(.15, .66, -.17, .26, .19, 2, 5);
  } else if (wide) {
    branch(.15, .86, .05, .46, .26, 0, 7);
    branch(-.33, .71, .10, .37, .22, 1, 5);
    branch(.06, .66, -.35, .34, .19, 2, 5);
  } else {
    branch(.065, .91, .015, .31, .41, 0, 7);
    branch(-.21, .67, .07, .29, .25, 1, 5);
    branch(.12, .61, -.14, .23, .16, 2, 5);
  }
}

/**
 * A mound of overlapping azalea shoots. The skirts close below ground.
 * @param {{x:number,y:number,z:number,size:number,yaw:number,flowering:boolean}} spec
 * @param {{foliage:Pick<import('../../core/shape.js').Shape,'vertex'|'indices'>}} sinks
 */
export function emitAzaleaBed({ x, y, z, size, yaw, flowering }, { foliage }) {
  const c = Math.cos(yaw), s = Math.sin(yaw);
  for (let i = 0; i < 3; i++) {
    const dx = (i - 1) * 1.24, dz = i === 1 ? .34 : -.27, h = i === 1 ? .86 : .59;
    const px = x + size * (dx*c - dz*s), pz = z + size * (dx*s + dz*c);
    const leaf = i === 1 ? '#639141' : '#457646';
    const tip = i === 1 ? '#8da647' : '#759956';
    const top = foliage.vertex([px + size * .20, y + size * h, pz], [0, 1, 0], tint(tip, 1));
    for (let j = 0; j < 5; j++) {
      const angle = yaw + j * TAU / 5 + i, a = Math.cos(angle), b = Math.sin(angle);
      foliage.vertex([px + size * a, y - size * .23, pz + size * b], [a, 0, b], tint(leaf, .64));
      foliage.vertex([px + size * a * .75, y + size * (.58 * h + a * .11), pz + size * b * .75],
        [.8 * a, .6, .8 * b], tint(j === 1 ? tip : leaf, 1.04));
      const l = top + 1 + j * 2, r = top + 1 + (j + 1) % 5 * 2;
      foliage.indices.push(l, l+1, r, r, l+1, r+1, top, r+1, l+1);
    }
    if (!flowering || i === 0) continue;
    // A rosette of bright calyces above the leaves. Keep the colour mass
    // distinct from the green base even at a grazing angle.
    const inner = foliage.vertex([px + .20*size,y + h*size,pz], [0,1,0], tint('#b72e38',1));
    for(let k=0;k<5;k++) {
      const a = yaw + TAU*k/5, l = Math.cos(a), r = Math.sin(a);
      foliage.vertex([px + size*(.2 + .38*l),y + size*(h + .08*(k%2)),pz + size*.38*r],
        [l*.6,.8,r*.6], tint(k%2 ? '#fb8781' : '#df465f',1));
      foliage.indices.push(inner, inner+1+(k+1)%5, inner+1+k);
    }
  }
}

/**
 * Broad, folded blades and pale panicles on a shallow patch of open water.
 * Local +x follows the bank. y is water level, in metres.
 * @param {{x:number, y:number, z:number, yaw:number, size:number}} spec
 * @param {{foliage:Pick<import('../../core/shape.js').Shape,'triangle'>}} sinks
 */
export function emitSedgeBank({ x, y, z, yaw, size }, { foliage }) {
  const c = Math.cos(yaw), s = Math.sin(yaw);
  /** @param {number} u @param {number} h @param {number} v */
  const point = (u, h, v) => [x + size * (u*c - v*s), y + size*h, z + size * (u*s + v*c)];
  for (let i = 0; i < 10; i++) {
    const u = (i - 4.5) * .32, v = Math.sin(i * 2.4 + x) * .38;
    const h = (.83 + .30 * Math.cos(i * 2.58 + z)) * (1 - .20 * Math.abs(u));
    const a = point(u - .23, -.12, v), b = point(u + .23, -.12, v);
    const ridge = point(u, .04, v - .18), tip = point(u * 1.29 + .10, h, v * 1.48);
    foliage.triangle(a, ridge, tip, i % 2 ? '#4c7247' : '#608045', [-.48, .8, .36]);
    foliage.triangle(ridge, b, tip, i % 2 ? '#89a255' : '#a3a75e', [.5, .86, .1]);
    if (i % 3 === 1) foliage.triangle(point(u * 1.29 + .02, h * .86, v * 1.48),
      point(u * 1.29 + .18, h * .86, v * 1.48), point(u * 1.29 + .22, h + .34, v * 1.48), '#dfc78b');
  }
}

/**
 * Low, split fern fronds under the canopy. All leaf bases share the terrain contact.
 * @param {{x:number, y:number, z:number, yaw:number, size:number}} spec
 * @param {{foliage:Pick<import('../../core/shape.js').Shape,'triangle'|'ellipsoid'>}} sinks
 */
export function emitWoodlandFloor({ x, y, z, yaw, size }, { foliage }) {
  foliage.ellipsoid([x, y + size * .12, z], [size, size * .45, size * .60], '#456b42', 5, 2, 0, yaw);
  const root = [x, y - size * .08, z];
  for (let i = 0; i < 6; i++) {
    const angle = yaw + i * 2.4, c = Math.cos(angle), s = Math.sin(angle);
    const span = size * (.83 + .17 * (i % 3)), h = size * (i % 2 ? .55 : .80);
    const left = [x + span * (.54*c - .14*s), y + h, z + span * (.54*s + .14*c)];
    const right = [x + span * (.54*c + .14*s), y + h * .84, z + span * (.54*s - .14*c)];
    foliage.triangle(root, left, right, '#527a45');
    foliage.triangle(right, left, [x + span*c, y + h * .68, z + span*s], i % 2 ? '#759646' : '#97a754');
  }
}

/** Flowering trees. Cherry blossoms open before the dense summer foliage.
 * @param {{x:number,y:number,z:number,size:number,yaw:number,cherry?:boolean}} spec
 * @param {{scenery:Pick<PropScenerySink,'tube'>,foliage:Pick<PropFoliageSink,'ellipsoid'>}} sinks
 */
export function emitFloweringTree({ x, y, z, size, yaw, cherry = false }, { scenery, foliage }) {
  const fork = [x, y + 2.4 * size, z];
  scenery.tube([x, y - .08, z], fork, .24 * size, .15 * size, '#736251', 7);
  const colors = cherry ? ['#eab7c2', '#f1d3d6', '#dca2af', '#f5c9d2', '#e2b4bd'] : ['#c28da4', '#d9a7ba', '#bf829b', '#cf9eb0', '#b8839a'];
  for (let i = 0; i < 5; i++) {
    const a = yaw + i * TAU / 5, dx = Math.cos(a) * size, dz = Math.sin(a) * size;
    const tip = [x + dx * 1.7, y + (3.7 + (i % 2) * .45) * size, z + dz * 1.7];
    scenery.tube(fork, tip, .11 * size, .05 * size, '#786452', 5, false);
    if (cherry) {
      foliage.ellipsoid(tip, [1.55 * size, 1.14 * size, 1.62 * size], colors[i], 8, 4);
      continue;
    }
    foliage.ellipsoid(tip, [1.45 * size, .95 * size, 1.6 * size], '#718a64', 7, 4);
    foliage.ellipsoid([tip[0]+dx*.24,tip[1]+size*.45,tip[2]+dz*.24],
      [1.45*size,.84*size,1.46*size], colors[i], 7, 4);
  }
}

/** Emergent marsh plants; the base is just below the water surface.
 * @param {{x:number,y:number,z:number,yaw:number}} spec
 * @param {{foliage:Pick<import('../../core/shape.js').Shape,'triangle'|'tube'>}} sinks
 */
export function emitReedClump({ x, y, z, yaw }, { foliage }) {
  for (let i = 0; i < 9; i++) {
    const a = yaw + i * 2.4, c = Math.cos(a), s = Math.sin(a);
    const radius = .15 + (i % 4) * .16, h = .62 + (i % 3) * .18;
    const px = x + c * radius, pz = z + s * radius;
    foliage.triangle([px - s * .055, y, pz + c * .055], [px + s * .055, y, pz - c * .055],
      [px + c * .35, y + h, pz + s * .35], i % 2 ? '#7e914f' : '#687e49');
    if (i % 3 === 0) {
      const tip = [px + c * .12, y + h + .33, pz + s * .12];
      foliage.tube([px, y, pz], tip, .022, .017, '#738044', 4, false);
      foliage.tube(tip, [tip[0], tip[1] + .19, tip[2]], .036, .028, '#876742', 5);
    }
  }
}

/**
 * Emit a symmetrical entrance palm using a local frame projection function.
 * @param {{ point: (u: number, y: number, v: number) => number[], u: number, v: number, height: number }} spec
 * @param {{ scenery: Pick<PropScenerySink, 'tube'>, foliage: Pick<PropFoliageSink, 'triangle'>, solid?: ((u: number, v: number, w: number, depth: number, height: number) => void) | null }} sinks
 */
export function emitGatePalm({ point: p, u, v, height: h }, { scenery, foliage, solid = null }) {
  const root = p(u, 0, v), top = p(u + .18, h, v - .15);
  scenery.tube(root, top, .14, .087, '#8e8271', 8);
  for (let i = 0; i < 13; i++) {
    const a = i * 2.39996, len = 1.65 + .22 * (i % 4);
    /**
     * @param {number} t
     * @param {number} off
     */
    const frond = (t, off) => p(u + .18 + Math.cos(a) * len * t - Math.sin(a) * off,
      h + .8 * Math.sin(t * Math.PI) - .46 * t * t, v - .15 + Math.sin(a) * len * t + Math.cos(a) * off);
    for (let j = 0; j < 5; j++) {
      const t = j / 5, next = (j + 1) / 5, wide = .24 * Math.sin(Math.PI * (next - .08));
      const tip = frond(next, 0), base = frond(t, 0);
      for (const side of [-1, 1]) foliage.triangle(base, tip, frond((t + next) / 2, wide * side),
        (i + j) % 3 ? '#557d45' : '#79964e', [.07, .96, .16]);
    }
  }
  solid?.(u, v, .30, .30, h);
}
