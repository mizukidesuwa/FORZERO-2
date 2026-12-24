// @ts-check

import { ROAD_Y, clamp, transform } from '../core/math.js';
import { tireContacts, tirePresentation as rules } from '../data/ride-presentation.js';
import { createTireParticles } from './tire-particles.js';
import { createTireTracks } from './tire-tracks.js';

/** @typedef {{ vehicle: string, speed: number, surfaceKind?: string, slip?: number, brake?: number,
 *   brakeDeceleration?: number, inPuddle?: boolean, hazard?: string|null, terrainContact?: {front: boolean, rear: boolean} }} TireRider */
/** @typedef {{ rider: TireRider, pose: { heading: number }, root: Float32Array, query: ReturnType<typeof import('../world/query.js').createWorldQuery>, event: { id?: string, flyover?: boolean }, reducedMotion: boolean, dt: number }} TireFrame */
/** @typedef {{ eye: number[], right: number[], up: number[], vp: Float32Array }} TireCamera */
/** @typedef {{ rain?: boolean, wetness: number, fillHigh: number[], sunColor: number[] }} TireWeather */
/** @typedef {(vertex: string, fragment: string, uniforms: string[], feedback?: string[]) => { p: WebGLProgram, u: Record<string, WebGLUniformLocation | null> }} Program */

/**
 * @param {TireRider} rider
 * @param {boolean} rain
 */
export function tireEffectRates(rider, rain) {
  const speed = Math.abs(rider.speed);
  const loose = rider.surfaceKind === 'gravel' || rider.surfaceKind === 'grass';
  const wet = rain || Boolean(rider.inPuddle);
  const slip = rider.slip ?? 0;
  const deceleration = rider.brakeDeceleration ?? 0;
  const pressure = rider.brake ?? 0;
  const hardBrake = pressure >= rules.markBrake && deceleration >= rules.markDeceleration;
  const contact = rider.terrainContact;
  if (rider.hazard || contact && !contact.front && !contact.rear) return { speed, wet, particleRate: 0, markStrength: 0 };
  const start = wet ? rules.sprayMinSpeed : rules.dryMinSpeed;
  const rate = (wet || loose) ? Math.max(0, speed - start) * rules.rateAtSpeed : 0;
  const particleRate = Math.min(rules.maxBurstRate, rate * (loose && !wet ? .60 + slip * .60 : .78));
  const markStrength = speed >= rules.markMinSpeed && (slip >= rules.markSlip || hardBrake)
    ? clamp(Math.max(slip * .50, deceleration * .063), .20, .48) : 0;
  return { speed, wet, particleRate, markStrength };
}

/** @param {TireFrame} frame @param {readonly [number, number]} offset */
export function tireContactPoint(frame, [front, side]) {
  const [x, y, z] = transform(frame.root, [front, 0, side]);
  const ground = frame.query.rideElevation(x, z);
  const deck = frame.query.flyoverAt(x, z, frame.event.id);
  const onDeck = deck !== null && deck >= ground && Math.abs(y - deck) < Math.abs(y - ground);
  const surface = frame.query.surfaceKindAt(x, z, false, onDeck);
  const surfaceY = onDeck ? /** @type {number} */ (deck) : ground + (surface === 'grass' ? 0 : ROAD_Y);
  return { point: [x, surfaceY + rules.markLift, z], gravel: surface === 'gravel' };
}

/** @param {WebGL2RenderingContext} gl @param {Program} program @param {boolean} [softSpray] */
export function createTireEffects(gl, program, softSpray=false) {
  const particles = createTireParticles(gl, program, softSpray);
  const tracks = createTireTracks(gl, program);
  const fractions = [0, 0];
  /** @type {(number[] | null)[]} */
  const previous = [null, null];
  /** @type {object | undefined} */
  let world;
  /** @type {TireRider | undefined} */
  let previousRider;
  let clock = 0, reduced = false, previousPuddle = false, splashPulse = 0;

  function releaseContacts() {
    previous.fill(null);
    fractions.fill(0);
    previousPuddle = false;
    splashPulse = 0;
  }

  /** @param {TireCamera} camera @param {object} scene @param {TireFrame | undefined} frame @param {TireWeather} weather */
  return function drawTireEffects(camera, scene, frame, weather) {
    if (scene !== world) {
      world = scene;
      clock = 0;
      releaseContacts();
      particles.reset();
      tracks.reset();
    }
    if (!frame) return;
    if (frame.rider !== previousRider) {
      previousRider = frame.rider;
      releaseContacts();
    }
    if (frame.reducedMotion && !reduced) {
      particles.reset();
      fractions.fill(0);
    }
    reduced = frame.reducedMotion;
    const step = clamp(frame.dt, 0, rules.maxStep);
    clock += step;
    particles.begin(clock);
    if (step > 0) {
      const { rider } = frame;
      const inPuddle = Boolean(rider.inPuddle);
      if (inPuddle && !previousPuddle) splashPulse = .15;
      else splashPulse = Math.max(0, splashPulse - step);
      previousPuddle = inPuddle;
      const puddleSplash = inPuddle && splashPulse > 0;
      const { speed, wet, particleRate, markStrength } = tireEffectRates(rider, weather.wetness >= .32);
      const spawnRate = reduced ? 0 : particleRate * (puddleSplash ? 1.65 : 1);
      if (spawnRate || markStrength) {
        const offsets = tireContacts[rider.vehicle] ?? tireContacts.bike;
        const heading = frame.pose.heading + (rider.speed < 0 ? Math.PI : 0);
        for (const [wheel, offset] of offsets.entries()) {
          if (rider.terrainContact && !(offset[0] > 0 ? rider.terrainContact.front : rider.terrainContact.rear)) {
            fractions[wheel] = 0;
            previous[wheel] = null;
            continue;
          }
          fractions[wheel] += spawnRate * step;
          const emit = Math.min(rules.maxSpawnPerWheel, Math.floor(fractions[wheel]));
          fractions[wheel] -= emit;
          if (!markStrength) previous[wheel] = null;
          if (!markStrength && !emit) continue;
          const { point, gravel } = tireContactPoint(frame, offset);
          if (emit) particles.spawn(wheel, emit, point, heading, speed, wet, gravel, puddleSplash);
          if (!markStrength) {
            continue;
          }
          const from = previous[wheel];
          if (from) {
            const distance = Math.hypot(point[0] - from[0], point[2] - from[2]);
            if (distance < rules.markSpacing) continue;
            if (distance <= rules.markJoinLimit && Math.abs(point[1] - from[1]) < .45) {
              const width = rules.markHalfWidth * (rider.vehicle === 'bike' ? 1 : 1.24);
              tracks.addMark(from, point, clock, markStrength, width, wet);
            }
          }
          previous[wheel] = point;
        }
      } else releaseContacts();
    }
    tracks.render(camera, clock);
    if (!reduced && particles.visible(clock)) {
      const fill = weather.fillHigh.map((value, i) => clamp(value * 1.5 + weather.sunColor[i] * .36, .12, 1.25));
      particles.render(camera, step, clock, fill);
    }
  };
}
