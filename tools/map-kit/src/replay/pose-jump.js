// @ts-check
import { REJOIN_MS } from '../core/clock.js';

/** @param {readonly number[]} before @param {readonly number[]} after @param {number} [elapsed] */
export function poseJump(before,after,elapsed=after[0]-before[0]) {
  const distance=Math.hypot(after[1]-before[1],after[3]-before[3]);
  return distance>Math.max(18,elapsed*.05) ||
    distance>1 && elapsed>=REJOIN_MS-.01 && before[6]===after[6];
}
