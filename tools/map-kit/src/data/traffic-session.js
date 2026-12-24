// @ts-check
// The tag is also a replay dispatch key. Untagged seeds use the 5.4 timetable.
export const trafficTag = 'dc1';
export const tideStarts = [0, 390, 540, 690, 810, 1020, 1200];
/** @param {number} minute */
export function tideAt(minute) {
  for(let i=tideStarts.length-1;i>0;i--) if(minute>=tideStarts[i]) return i;
  return 0;
}

/** @param {unknown} seed @returns {seed is string} */
export function dynamicSeed(seed) {
  return typeof seed==='string' && /^dc1-[0-6]-[0-9]{1,10}$/.test(seed) && Number(seed.slice(6))<=0xffffffff;
}

/** @param {number} tide @param {number} nonce */
export const sessionSeed = (tide,nonce) => [trafficTag,tide,nonce>>>0].join('-');

/** Only group the nonce field. Exact evidence, gust phase, traffic rules,
 * time band, course and all other settings remain independently verifiable.
 * @param {string} key */
export function trafficGroup(key) {
  if(!key?.startsWith('env3|') || !key.includes(trafficTag+'-')) return key;
  try {
    const fields=JSON.parse(key.slice(5));
    if(!Array.isArray(fields) || !dynamicSeed(fields[6])) return key;
    fields[6]=sessionSeed(Number(fields[6][4]),0);
    return 'env3|'+JSON.stringify(fields);
  } catch { return key; }
}
