// @ts-check
// Only scheduled fleet fixtures use this seed format.
/** @param {unknown} seed @returns {seed is string} */
export function dynamicSeed(seed) {
  return typeof seed==='string' && /^dc1-[0-6]-[0-9]{1,10}$/.test(seed) && Number(seed.slice(6))<=0xffffffff;
}
