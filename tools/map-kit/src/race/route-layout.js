// @ts-check

/**
 * Geometry used for timing and replay identity. Distances and coordinates are in meters.
 * @typedef {{ length: number, path: { rows: readonly {p: readonly number[]}[] },
 * gates: readonly {distance: number, p: readonly number[], f: readonly number[], rise: number, half: number, minCross?: number, maxCross?: number}[] }} CourseLayout
 */

/** @param {CourseLayout} event @returns {string} */
export function courseLayoutFingerprint(event) {
  let hash = 2166136261;
  const addNumber = (/** @type {number} */ value) => { hash = Math.imul(hash ^ Math.round(value * 100), 16777619); };
  addNumber(event.length);
  addNumber(event.path.rows.length);
  const rows=event.path.rows;
  for (let i=0;i<rows.length;i++) {
    const p=rows[i].p;
    addNumber(p[0]); addNumber(p[2]);
  }
  for (let i=0;i<event.gates.length;i++) {
    const gate=event.gates[i];
    addNumber(gate.distance); addNumber(gate.p[0]); addNumber(gate.p[2]);
    addNumber(gate.f[0]); addNumber(gate.f[2]); addNumber(gate.rise);
    addNumber(gate.minCross ?? -gate.half); addNumber(gate.maxCross ?? gate.half);
  }
  return (hash >>> 0).toString(16).padStart(8, '0');
}
