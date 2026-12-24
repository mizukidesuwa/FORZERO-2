// @ts-check
import { knownWeather } from '../data/weather.js';

/** @typedef {import('../data/weather.js').WeatherId} WeatherId */
/** @type {WeatherId} */
let activeWeatherId = 'day';
/** @type {Set<(weather: WeatherId) => void>} */
const listeners = new Set();

export function getActiveWeatherId() {
  return activeWeatherId;
}

/** @param {unknown} id */
export function setActiveWeather(id) {
  const next = knownWeather(id);
  if (activeWeatherId === next) return;
  activeWeatherId = next;
  for (const listener of listeners) listener(next);
}

/** @param {(weather: WeatherId) => void} listener */
export function subscribeWeather(listener) {
  listeners.add(listener);
  listener(activeWeatherId);
  return () => listeners.delete(listener);
}
