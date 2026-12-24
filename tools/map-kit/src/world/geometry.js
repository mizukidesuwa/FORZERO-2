import { signSource } from '../core/sign-source.js';
import { signCanvas } from '../core/canvas.js';
import {
  ROAD_Y, add, clamp, dot, length, lerpPoint, mix,
  placement, range, rgb, scale, subtract, transform,
} from '../core/math.js';
import { PreparedShape, SceneShape, Shape, readShapeGeometry } from '../core/shape.js';
import { FoliageLayer } from './foliage-layer.js';
import { getActiveCampus } from '../core/state.js';
import { getCampusProvider } from './registry.js';
import { courseDeckRiseAt } from './query.js';
import { mapDefinition, startingMapId } from '../data/maps.js';
import { emitStreetLamp } from './assets/lamps.js';
import { emitParkBench } from './assets/street-furniture.js';
import { emitDeciduous, emitPalm } from './assets/trees.js';
import { ROAD_CELL, streetCell } from './spatial-grid.js';

export const terrain = new PreparedShape();
export const masonry = new SceneShape();
export const pavement = new SceneShape();
export const road = new PreparedShape();
export const foliage = new FoliageLayer();
export const scenery = new SceneShape();
export const water = new Shape();
export const urban = new SceneShape();

// Each checkpoint must end between complete models. Cross-model references
// (terrain, traffic, tree sites, labels and collision) never use these indices.
/** @type {(()=>boolean)|undefined} */
let flushModels;
export function finishSolidModels() { return flushModels?.(); }

/** @template T @param {()=>boolean} flush @param {()=>T} draw */
export function withSolidModels(flush,draw) {
  const previous=flushModels;
  flushModels=flush;
  try { return draw(); } finally { flushModels=previous; }
}

// Visual LOD uses the same vertices as these full-detail solids.
scenery.lodEllipsoids = [];

export const signs = [];
const namedSigns = new Map();
export const treeSites = [];
/** @type {number[][]} */
export const lampSites = [];
export const cityJunctions = [];
export const cityVehicles = [];
export const commuters = [];
/** @type {{mode:string,index:number,x:number,z:number,yaw:number,accent:string,scale?:number,y?:number}[]} */
export const transitSites=[];
export const trafficSources = () => cityVehicles.concat(commuters);
export const citySolid = [];
export const campusFixtures = [];
export const uclFixtures = [];
export const lawnSpans = [];
export const terrainSpans = [];

/**
 * Emit solid ground into the terrain layer or a chunked render mesh.
 * @param {(mesh: Shape) => void} draw
 * @param {Shape} [mesh]
 */
export function emitTerrain(draw, mesh = terrain) {
  const from = readShapeGeometry(mesh).indices.length;
  draw(mesh);
  if (mesh !== terrain) {
    const to = readShapeGeometry(mesh).indices.length;
    if (to > from) terrainSpans.push({ mesh: mesh instanceof PreparedShape ? mesh.uploadLayer ?? mesh : mesh, from, to });
  }
}

export const worldShapes = [masonry, scenery, urban, foliage, road, pavement, water, terrain];
export const sceneLists = [cityJunctions, cityVehicles, commuters, transitSites, citySolid, campusFixtures, treeSites, lawnSpans, uclFixtures, lampSites];

export function clearWorldShapes() {
  for (const shape of worldShapes) shape.clearGeometry();
  foliage.lodEllipsoids.length = scenery.lodEllipsoids.length = 0;
  signs.length = 0;
  namedSigns.clear();
  terrainSpans.length = 0;
}

export { ROAD_CELL, streetCell };

export function putObstacle(index, entry, x, z, halfWidth, halfDepth) {
  const minX = Math.floor((x - halfWidth) / ROAD_CELL), maxX = Math.floor((x + halfWidth) / ROAD_CELL);
  const minZ = Math.floor((z - halfDepth) / ROAD_CELL), maxZ = Math.floor((z + halfDepth) / ROAD_CELL);
  for (let column = minX; column <= maxX; column++) {
    for (let row = minZ; row <= maxZ; row++) {
      const key = column * 4096 + row;
      if (!index.has(key)) index.set(key, []);
      index.get(key).push(entry);
    }
  }
}

export function indexFootprint(index, entry, part, margin) {
  const w = part.w / 2 + margin, d = part.depth / 2 + margin;
  const c = Math.abs(part.c ?? 1), s = Math.abs(part.s ?? 0);
  putObstacle(index, entry, part.x, part.z, c * w + s * d, s * w + c * d);
}

export { indexStreets } from './spatial-grid.js';

export function streetGapSquared(segment, x, z) {
  const dx = x - segment.x, dz = z - segment.z;
  const t = clamp((dx * segment.dx + dz * segment.dz) * segment.ratio, 0, 1);
  return (dx - segment.dx * t) ** 2 + (dz - segment.dz * t) ** 2;
}

export function plate(canvas, center, width, height, yaw = 0, layer = signs) {
  const shape = new Shape();
  const m = placement(center, 0, yaw);
  const p = ([x, y]) => transform(m, [x * width / 2, y * height / 2, 0]);
  shape.quad(p([-1, -1]), p([1, -1]), p([1, 1]), p([-1, 1]), '#ffffff', transform(m, [0, 0, 1], 0));
  layer.push({ shape, canvas });
}

export function bench(x, z, yaw) {
  emitParkBench({ x, z, yaw }, { scenery });
}

export function lamppost(x, z, dir) {
  emitStreetLamp({ x, z, direction: dir }, { scenery, lamp: addLampSite });
}

/** @param {number[]} position */
export function addLampSite(position) {
  lampSites.push(position);
}

// The scene supplies its current random stream and retains map-specific placement guards.
const treeSinks = { scenery, foliage, treeSites, range };

export function deciduous(x, z, size, variant = 0, light = true) {
  if (getCampusProvider(getActiveCampus())?.isProtectedGround?.(x, z)) return;
  emitDeciduous({ x, z, size, variant, light }, treeSinks);
}

export function palm(x, z, size, light = true) {
  if (getCampusProvider(getActiveCampus())?.isProtectedGround?.(x, z)) return;
  emitPalm({ x, z, size, light }, treeSinks);
}

export function wallPanel(shape, x, y, z, w, h, color, nx, nz) {
  const dx = nz * w * .5, dz = -nx * w * .5, lo = y - h * .5, hi = y + h * .5;
  shape.quad([x - dx, lo, z - dz], [x + dx, lo, z + dz], [x + dx, hi, z + dz], [x - dx, hi, z - dz], color, [nx, 0, nz]);
}

export function travelTable(positions, width = 3.52) {
  const rows = positions.map((p, i) => ({
    p, distance: i ? length(subtract(p, positions[i - 1])) : 0
  }));
  for (let i = 1; i < rows.length; i++) rows[i].distance += rows[i - 1].distance;
  return { rows, width, length: rows[rows.length - 1].distance };
}

export function street(nodes, width = 3.5) {
  const node = i => nodes[clamp(i, 0, nodes.length - 1)];
  const count = (nodes.length - 1) * 24;
  return travelTable(Array.from({ length: count + 1 }, (_, n) => {
    const t = n / 24, i = Math.floor(t), f = t - i;
    const [a, b, c, d] = [node(i - 1), node(i), node(i + 1), node(i + 2)];
    const axis = j => .5 * (2 * b[j] + (c[j] - a[j]) * f
      + (2 * a[j] - 5 * b[j] + 4 * c[j] - d[j]) * f * f
      + (3 * b[j] - a[j] - 3 * c[j] + d[j]) * f * f * f);
    return [axis(0), ROAD_Y, axis(1)];
  }), width);
}

// Supplying destination vectors is optional. Guide lines, gates and replay
// samples keep their own positions, while traffic can reuse a probe.
export function along(path, distance, out = [0,0,0]) {
  const d = clamp(distance, 0, path.length);
  const rows = path.rows;
  let lo = 0, hi = rows.length - 1;
  while (hi - lo > 1) {
    const mid = (lo + hi) >> 1;
    if (rows[mid].distance < d) lo = mid;
    else hi = mid;
  }
  const a = rows[lo], b = rows[hi];
  const t = (d - a.distance) / Math.max(b.distance - a.distance, .0001);
  out[0] = mix(a.p[0], b.p[0], t);
  out[1] = mix(a.p[1], b.p[1], t);
  out[2] = mix(a.p[2], b.p[2], t);
  return out;
}

/** The three output vectors must be distinct and must not alias the path. */
export function courseFrame(path, d, loop = false, frame = {p:[0,0,0], f:[0,0,0], side:[0,0,0]}) {
  const {p,f,side}=frame;
  along(path, d, p);
  courseDirection(path,d,loop,f,side);
  side[0]=-f[2]; side[1]=0; side[2]=f[0];
  return frame;
}

/** Heading-only path for timetable generation. The second vector is scratch
 * storage. The full frame reuses its side vector for the same calculation.
 * @param {{length:number,rows:readonly {p:readonly number[],distance:number}[]}} path
 * @param {number} d @param {boolean} loop @param {number[]} f @param {number[]} scratch */
export function courseDirection(path,d,loop,f,scratch) {
  const before = d - .67, after = d + .67;
  along(path, loop && after > path.length ? after - path.length : after, f);
  along(path, loop && before < 0 ? before + path.length : before, scratch);
  const dx=f[0]-scratch[0], dy=f[1]-scratch[1], dz=f[2]-scratch[2];
  const inv=1/Math.max(Math.hypot(dx,dy,dz),1e-8);
  f[0]=dx*inv; f[1]=dy*inv; f[2]=dz*inv;
}

export function offsetVertex(frame, offset, height, out = [0,0,0]) {
  out[0]=frame.p[0] + frame.side[0] * offset;
  out[1]=height;
  out[2]=frame.p[2] + frame.side[2] * offset;
  return out;
}

export function ribbon(mesh, path, lo, hi, y, color, from, to, spacing = .72, target = mesh) {
  const sections = Math.max(1, Math.ceil((to - from) / spacing));
  // Only the current cross-section and its predecessor are needed. The
  // standard mesh consumes all four corners synchronously. Custom sinks
  // still receive independent positions they can keep after the call.
  let a = courseFrame(path, from), spare;
  const reuse=target.quad===Shape.prototype.quad;
  const corners=reuse ? [[0,0,0],[0,0,0],[0,0,0],[0,0,0]] : [];
  const provider = getCampusProvider(getActiveCampus());
  for (let i = 1; i <= sections; i++) {
    const b = courseFrame(path, mix(from, to, i / sections),false,spare);
    const slope = (mesh === road || mesh === pavement) && provider?.shouldSubdivideRibbon?.(a) === true;
    const strips = slope ? Math.max(1, Math.ceil((hi - lo) / 1.25)) : 1;
    for (let edge = 0; edge < strips; edge++) {
      const left = mix(lo, hi, edge / strips), right = mix(lo, hi, (edge + 1) / strips);
      target.quad(offsetVertex(a, left, y,corners[0]), offsetVertex(b, left, y,corners[1]),
        offsetVertex(b, right, y,corners[2]), offsetVertex(a, right, y,corners[3]), color);
    }
    spare = a;
    a = b;
  }
}

export function pointDistance(path, xy) {
  let closest = path.rows[0], error = Infinity;
  for (const row of path.rows) {
    const squared = (row.p[0] - xy[0]) ** 2 + (row.p[2] - xy[1]) ** 2;
    if (squared < error) { error = squared; closest = row; }
  }
  return closest.distance;
}

export function section(path, a, b) {
  return { path, start: a ? pointDistance(path, a) : 0, end: b ? pointDistance(path, b) : path.length };
}

export function joinTrack(sections, starts) {
  const positions = [];
  const at = (part, t) => along(part.path, mix(part.start, part.end, t));
  for (let i = 0; i < sections.length; i++) {
    const part = sections[i];
    const span = Math.abs(part.end - part.start);
    const cut = Math.min(.19, 4.2 / Math.max(1, span));
    const from = i === 0 ? 0 : cut, end = i + 1 === sections.length ? 1 : 1 - cut;
    const count = Math.max(3, Math.ceil(span * (end - from) / .61));
    starts?.push(positions.length);
    for (let j = 0; j <= count; j++) positions.push(at(part, mix(from, end, j / count)));
    if (i === sections.length - 1) continue;
    const more = sections[i + 1];
    const toCut = Math.min(.19, 4.2 / Math.max(1, Math.abs(more.end - more.start)));
    const inlet = at(part, end), joint = lerpPoint(at(part, 1), at(more, 0), .5), outlet = at(more, toCut);
    for (let j = 1; j <= 8; j++) {
      const f = j / 9;
      positions.push(lerpPoint(lerpPoint(inlet, joint, f), lerpPoint(joint, outlet, f), f));
    }
  }
  return travelTable(positions);
}

export function maxSafeSpeed(path, d) {
  const at = clamp(d, 2.45, path.length - 2.45);
  const before = courseFrame(path, at - 2.4).f;
  const after = courseFrame(path, at + 2.4).f;
  const curvature = Math.acos(clamp(dot(before, after), -1, 1)) / 4.8;
  return clamp(Math.sqrt(7.9 / Math.max(.001, curvature)), 5.35, 14.9);
}

export function coursePlan(path, length) {
  const count = Math.ceil(length / 2.35) + 1;
  const spacing = length / (count - 1);
  const raw = Array.from({ length: count }, (_, i) => maxSafeSpeed(path, i * spacing));
  const speeds = raw.slice();
  for (let i = count - 2; i >= 0; i--) speeds[i] = Math.min(speeds[i], Math.sqrt(speeds[i + 1] ** 2 + 2 * 4.65 * spacing));
  return { spacing, speeds, raw };
}

export function plannedSpeed(event, distance) {
  const a = event.plan;
  const i = clamp(distance / a.spacing, 0, a.speeds.length - 1);
  return mix(a.speeds[Math.floor(i)], a.speeds[Math.ceil(i)], i % 1);
}

/** @param {number} x @param {number} z @param {number} w @param {number} depth @param {number} [yaw] @param {number | null} [height] */
export function campusFootprint(x, z, w, depth, yaw = 0, height = null) {
  return { x, z, w, depth, yaw, height, c: Math.cos(yaw), s: Math.sin(yaw) };
}

export function lotPoint(lot, u, y, v) {
  return [lot.x + lot.c * u + lot.s * v, y, lot.z - lot.s * u + lot.c * v];
}

export function lotPart(lot, u, v, w, depth, height) {
  const [x, , z] = lotPoint(lot, u, 0, v);
  return campusFootprint(x, z, w, depth, lot.yaw, height);
}

export function landmark(name, use, kind, x, z, w, depth, floors, yaw, palette, priority = 8) {
  return { ...campusFootprint(x, z, w, depth, yaw), name, use, kind, floors, palette, priority };
}

export function footprintCorners(lot) {
  if (lot.outline) return lot.outline.map(([u, v]) => lotPoint(lot, u, 0, v));
  const rect = [[-1, -1], [1, -1], [1, 1], [-1, 1]];
  if (lot.yaw === undefined) return rect.map(([u, v]) => [lot.x + u * lot.w / 2, 0, lot.z + v * lot.depth / 2]);
  return rect.map(([u, v]) => lotPoint(lot, u * lot.w / 2, 0, v * lot.depth / 2));
}

export function closeToBlock(x, z, block, padding = 0) {
  const dx = x - block.x, dz = z - block.z;
  if (!block.yaw) return Math.abs(dx) < block.w / 2 + padding && Math.abs(dz) < block.depth / 2 + padding;
  return Math.abs(block.c * dx - block.s * dz) < block.w / 2 + padding &&
    Math.abs(block.s * dx + block.c * dz) < block.depth / 2 + padding;
}

export function fitsBetweenBuildings(a, b) {
  const ac = a.c ?? 1, as = a.s ?? 0, bc = b.c ?? 1, bs = b.s ?? 0;
  const radius = (p, c, s, u, v) => (Math.abs(c * u - s * v) * p.w + Math.abs(s * u + c * v) * p.depth) / 2;
  return [[ac, -as], [as, ac], [bc, -bs], [bs, bc]].some(([u, v]) =>
    Math.abs((a.x - b.x) * u + (a.z - b.z) * v) >= 1.4 + radius(a, ac, as, u, v) + radius(b, bc, bs, u, v));
}

export function namedSign(title, subtitle, background, ink) {
  // Exact text, paper and ink share one texture layer within this scene.
  // Keep the original plate, placement, culling and draw order for every sign.
  const fields = [title, subtitle, background, ink];
  const key = fields.every(value => typeof value === 'string') ? JSON.stringify(fields) : null;
  if (key && namedSigns.has(key)) return namedSigns.get(key);
  const opaque = /^#[0-9a-f]{6}$/i;
  const palette = opaque.test(background) && opaque.test(ink) ? new Float32Array([...rgb(background), ...rgb(ink)]) : undefined;
  const source = signSource(1050, 205, (ctx, w, h, mask) => {
    ctx.fillStyle = mask ? '#000' : background; ctx.fillRect(0, 0, w, h);
    ctx.textAlign = 'center'; ctx.fillStyle = mask ? '#fff' : ink;
    ctx.font = '700 104px "Microsoft YaHei","PingFang SC",sans-serif';
    ctx.fillText(title, w * .5, 113);
    if (subtitle) {
      ctx.font = '600 34px "Microsoft YaHei","PingFang SC",sans-serif';
      ctx.fillText(subtitle, w * .5, 165);
    }
  }, palette);
  if (key) namedSigns.set(key, source);
  return source;
}

export function lotBox(block, u, y, v, w, h, d, color, mesh = masonry) {
  mesh.box(lotPoint(block, u, y, v), [w, h, d], color, block.yaw);
}

export function facadeOf(block, quarter = 0, inset = 0) {
  const yaw = block.yaw + quarter * Math.PI / 2, c = Math.cos(yaw), s = Math.sin(yaw);
  const width = quarter % 2 ? block.depth : block.w;
  const depth = quarter % 2 ? block.w : block.depth;
  // Separate close facade layers so the depth buffer can resolve them at oblique angles.
  const point = (u, y, v = 0) => {
    const lift = v > 0 ? v + .10 * v / (v + .12) : v;
    const outward = depth / 2 + lift - inset;
    return [block.x + c * u + s * outward, y, block.z - s * u + c * outward];
  };
  const panel = (u, y, w, h, color, v = .022) => masonry.quad(
    point(u - w / 2, y - h / 2, v), point(u + w / 2, y - h / 2, v),
    point(u + w / 2, y + h / 2, v), point(u - w / 2, y + h / 2, v), color, [s, 0, c]);
  return { panel, point, width, yaw, normal: [s, 0, c] };
}

export function facadeName({ point, yaw }, title, subtitle, y, w, h, skin = '#d9d8ce', ink = '#394847') {
  plate(namedSign(title, subtitle, skin, ink), point(0, y, .051), w, h, yaw);
}

export function glazing(face, y, bays, color = '#45646a', h = 1.02) {
  const w = face.width - .65;
  face.panel(0, y, w, h, color);
  for (let i = 1; i < bays; i++) face.panel(w * (i / bays - .5), y, .061, h, '#b7c2bd', .035);
}

export function buildingNameplate(block) {
  const { name, use } = block;
  const canvas = signSource(820, 196, (ctx, w, h) => {
    ctx.fillStyle = '#314a41';
    ctx.fillRect(0, 0, w, h);
    ctx.textAlign = 'center';
    ctx.fillStyle = '#f0e8c9';
    ctx.font = '700 94px "Microsoft YaHei", "PingFang SC", sans-serif';
    ctx.fillText(name, w / 2, 101);
    ctx.font = '500 35px "Microsoft YaHei", "PingFang SC", sans-serif';
    ctx.fillStyle = '#d5dbbd';
    ctx.fillText(use, w / 2, 153);
  });
  const w = Math.max(3.3, 1.12 * block.name.length);
  plate(canvas, [block.x, 2.87, block.z + block.depth / 2 + .66], w, .90);
  if (block.x > 37) plate(canvas, [block.x + block.w / 2 + .176, 3.36, block.z], w, .90, Math.PI / 2);
}

export function trackBanner(gate, mesh, decals, total) {
  const terminal = gate.index === 0 || gate.index === total - 1;
  const tone = gate.color ?? (terminal ? '#e9eabb' : '#d3e894');
  const left = gate.minCross ?? -gate.half, right = gate.maxCross ?? gate.half;
  const scaleWidth = ((right - left) / 2 + .08) / 4.13;
  const p = (o, y) => offsetVertex(gate, (left + right) / 2 + o * scaleWidth, y + (gate.rise ?? 0) + (y >= 3.45 ? 1.38 : 0));
  const yaw = -Math.atan2(gate.f[0], -gate.f[2]);
  const lateralYaw = Math.atan2(-gate.f[0], -gate.f[2]);
  mesh.tube(p(-4.15, 3.71), p(4.15, 3.71), .082, .082, '#314a3f', 8);
  mesh.tube(p(-4.15, 4.14), p(4.15, 4.14), .079, .079, '#3a5646', 8);
  for (const side of [-1, 1]) {
    mesh.tube(p(side * 4.13, .008), p(side * 4.13, 4.32), .109, .091, '#375747', 9);
    mesh.tube(p(side * 4.13, 3.50), p(side * 4.13, 4.34), .118, .118, tone, 9);
    mesh.box(p(side * 4.13, .078), [.58, .156, .49], '#626553', yaw);
    mesh.box(p(side * 4.13, 1.26), [.27, .54, .23], '#cfddac', yaw);
  }
  const color = gate.color ?? (terminal ? '#e9eabb' : '#cddd97');
  const backdrop = signCanvas(1220, 142, (ctx, w, h) => {
    ctx.fillStyle = color;
    ctx.fillRect(0, 0, w, h);
    ctx.fillStyle = '#2f4936';
    ctx.fillRect(0, 0, 199, h);
    ctx.textAlign = 'center';
    ctx.fillStyle = '#f4efd3';
    ctx.font = '700 76px "Microsoft YaHei", "PingFang SC", sans-serif';
    ctx.fillText(gate.number, 99, 99);
    ctx.fillStyle = '#283c2c';
    ctx.font = '700 75px "Microsoft YaHei", "PingFang SC", sans-serif';
    ctx.fillText(gate.name, w * .61, 99);
  });
  const front = add(p(0, 3.93), scale(gate.f, -.096));
  plate(backdrop, front, 7.94 * scaleWidth, .53, lateralYaw, decals);
  const rear = add(p(0, 3.93), scale(gate.f, .096));
  plate(backdrop, rear, 7.94 * scaleWidth, .53, lateralYaw + Math.PI, decals);
  for (let i = 0; i < 13; i++) {
    const col = terminal ? (i % 2 ? '#f2e7c6' : '#34443d') : (i % 2 ? '#dae6b0' : '#ccd99e');
    const x = -3.4 + i * .525;
    const q = (o, depth) => add(p(o, ROAD_Y + .018), scale(gate.f, depth));
    mesh.quad(q(x - .20, -.30), q(x + .20, -.30), q(x + .20, .30), q(x - .20, .30), col);
  }
}

export function timingSpan(frame, cityAccess, fallback, minimum = 0, campus = startingMapId(), mapRevision) {
  const provider = getCampusProvider(campus, mapRevision);
  if (provider?.timingSpan) return provider.timingSpan(frame, cityAccess, fallback, minimum);
  return { half: Math.max(minimum, fallback + .34) };
}

export function makeCourse(id, name, description, path, spec, finish, options = {}) {
  const campus = options.campus ?? startingMapId();
  const mapRevision = options.mapRevision ?? mapDefinition(campus)?.mapRevision;
  const provider = getCampusProvider(campus, mapRevision);
  const surfaces = options.surfaces ?? provider;
  const deckReference = { id, flyover: options.flyover };
  const stations = options.gateStations?.(path, spec.map(([at]) => options.absolute ? at : at * finish));
  const labels = spec.map(([at, gateName, half], i) => {
    const distance = stations?.forward[i] ?? (options.absolute ? at : at * finish);
    const frame = courseFrame(path, distance);
    const rise = courseDeckRiseAt(surfaces, frame.p, deckReference, frame.f);
    const span = rise > .4 && provider?.flyoverHalf != null
      ? { half: provider.flyoverHalf - .12 }
      : half
        ? { half }
        : timingSpan(frame, options.cityAccess, path.width, 2.75, campus, mapRevision);
    return { ...frame, ...span, rise, distance, name: gateName, index: i, number: i === 0 ? '起点' : i === spec.length - 1 ? '终点' : String(i).padStart(2, '0') };
  });
  const extent = path.rows.reduce((b, r) => {
    if (r.distance > finish) return b;
    return {
      minX: Math.min(b.minX, r.p[0]), maxX: Math.max(b.maxX, r.p[0]),
      minZ: Math.min(b.minZ, r.p[2]), maxZ: Math.max(b.maxZ, r.p[2])
    };
  }, { minX: Infinity, maxX: -Infinity, minZ: Infinity, maxZ: -Infinity });
  const first = labels[0];
  const course = {
    id, name, description, path, length: finish, gates: labels, extent, markerStep: 6.2, oldKey: options.oldKey ?? null,
    markers: Array.from({ length: Math.floor(finish / 6.2) + 1 }, (_, i) => {
      const distance = i * 6.2, p = along(path, distance);
      const forward=options.flyover && surfaces?.deckAligned ? courseFrame(path,distance).f : undefined;
      return { distance, p, rise: courseDeckRiseAt(surfaces, p, deckReference, forward) };
    }),
    campus, mapRevision, flyover: options.flyover ?? false, revision: options.revision ?? 5,
    plan: coursePlan(path, finish), heading: Math.atan2(first.f[2], first.f[0]), spawn: add(first.p, scale(first.f, -5.2)),
    thresholds: options.thresholds ?? [.93, 1.04, 1.22], cityAccess: options.cityAccess ?? false
  };
  if (stations) course.reverseGateDistances = stations.reverse;
  if (options.bounds) {
    Object.defineProperty(course, 'bounds', {
      value: Object.freeze({ ...options.bounds }),
      configurable: true,
      enumerable: false,
    });
  }
  return course;
}

export function nearestPathSpot(paths, x, z, elevFn) {
  let bestPath = paths[0], bestRow = paths[0].rows[0], bestD2 = Infinity;
  for (const path of paths) {
    const rows = path.rows;
    for (let i = 0; i < rows.length; i++) {
      const r = rows[i], dx = r.p[0] - x, dz = r.p[2] - z, d2 = dx * dx + dz * dz;
      if (d2 < bestD2) { bestD2 = d2; bestPath = path; bestRow = r; }
    }
  }
  const f = courseFrame(bestPath, bestRow.distance);
  const [rx, , rz] = f.p;
  return { p: [rx, elevFn(rx, rz) + ROAD_Y, rz], heading: Math.atan2(f.f[2], f.f[0]) };
}

export function inOutline(x, z, outline) {
  let inside = false;
  for (let i = 0, j = outline.length - 1; i < outline.length; j = i++) {
    const [ax, az] = outline[i], [bx, bz] = outline[j];
    if ((az > z) !== (bz > z) && x < ax + (bx - ax) * (z - az) / (bz - az)) inside = !inside;
  }
  return inside;
}

export function londonPaving(mesh, outline, y, color) {
  const points = outline.map(([x, z]) => [x, y, z]);
  for (let i = 1; i < points.length - 1; i++) mesh.triangle(points[0], points[i], points[i + 1], color, [0, 1, 0]);
}

export function placeTravelSign(x, z, title, subtitle, yaw = 0) {
  const image = namedSign(title, subtitle, '#243945', '#f2e8d1');
  scenery.box([x, 1.03, z], [.085, 2.06, .085], '#444b47');
  scenery.box([x, 1.88, z], [2.75, .58, .13], '#243945', yaw);
  const dx = .069 * Math.sin(yaw), dz = .069 * Math.cos(yaw);
  plate(image, [x + dx, 1.88, z + dz], 2.70, .53, yaw);
  plate(image, [x - dx, 1.88, z - dz], 2.70, .53, yaw + Math.PI);
}

export function namedCourse(id, name, description, path, start, stations, finish, thresholds) {
  const gates = [[0, start], ...stations.map(([xy, label]) => [pointDistance(path, xy), label]), [path.length, finish]];
  return makeCourse(id, name, description, path, gates, path.length, { absolute: true, thresholds });
}
