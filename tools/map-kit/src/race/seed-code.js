// @ts-check
import { randomSource } from '../core/math.js';
import { WEEKLY_SEED_PATTERN } from '../data/environment.js';
import { mapDefinition, mapDefinitions, startingMapId } from '../data/maps.js';

/** @param {string} campus */
export function hasSeedCourses(campus) {
  return Boolean(mapDefinition(campus)?.seed);
}

/**
 * Normalize a compact or prefixed seed string (`S2-...` / `U2-...`) for a campus.
 * @param {string} value
 * @param {string} [campus]
 * @param {string | null} [mapRevision]
 * @returns {string | null}
 */
export function readSeedCode(value, campus = startingMapId(), mapRevision) {
  const seed = mapDefinition(campus, mapRevision)?.seed;
  if (!seed || typeof value !== 'string') return null;
  const code = value.trim().toUpperCase();
  const parts = /^(?:([A-Z])(\d)-)?([A-Z0-9]{1,12})$/.exec(code);
  if (!parts) return null;
  const [, region, version, token] = parts;
  const { prefix, version: seedVersion } = seed;
  if (region && (region !== prefix || Number(version) !== seedVersion)) return null;
  return prefix + seedVersion + '-' + token;
}

/**
 * Compute the canonical Monday UTC weekly seed code for a campus.
 * @param {string} [campus]
 * @param {Date} [now]
 * @returns {string | null}
 */
export function weeklySeed(campus, now = new Date()) {
  const monday = new Date(Date.UTC(now.getFullYear(), now.getMonth(), now.getDate()));
  monday.setUTCDate(monday.getUTCDate() - (monday.getUTCDay() + 6) % 7);
  return readSeedCode('W' + monday.toISOString().slice(0, 10).replaceAll('-', ''), campus);
}

/** @param {unknown} code @returns {code is string} */
export function isWeeklySeed(code) {
  return typeof code === 'string' && WEEKLY_SEED_PATTERN.test(code) &&
    mapDefinitions().some(({id}) => readSeedCode(code,id) === code);
}

/**
 * Derive a deterministic PRNG function from a normalized seed string.
 * @param {string} code
 * @returns {() => number}
 */
export function seedRandom(code) {
  let seed = 2166136261;
  for (const symbol of code) seed = Math.imul(seed ^ symbol.charCodeAt(0), 16777619);
  return randomSource(seed);
}
