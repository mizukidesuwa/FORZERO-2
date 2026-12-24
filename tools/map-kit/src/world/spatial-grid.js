// @ts-check
// Small deterministic uniform grid for broad-phase world queries.
// Callers keep their exact distance or footprint test after querying.

export const ROAD_CELL = 12;

/**
 * Pack 2D world coordinates into an integer road-grid cell key.
 * @param {number} x
 * @param {number} z
 * @returns {number}
 */
export const streetCell = (x, z) => Math.floor(x / ROAD_CELL) * 4096 + Math.floor(z / ROAD_CELL);

/** @param {readonly {x:number,z:number}[]|undefined} candidates
 * @param {number} x @param {number} z @param {number} margin */
export function trunkInCell(candidates, x, z, margin) {
  return candidates?.some(tree => Math.abs(tree.x - x) < margin && Math.abs(tree.z - z) < margin) ?? false;
}

/**
 * Each cell contains the segments whose expanded bounds overlap it. Supply a
 * world-space reach for a query with a known influence radius. The default
 * retains the road width and shoulder used by the riding collision index.
 * @template {{width: number, rows: readonly {p: readonly number[]}[]}} P
 * @param {readonly P[]} paths
 * @param {number} [reach]
 * @param {boolean} [shareBuckets] Share immutable candidate lists for long straight streets.
 * @returns {Map<number, {path: P, x: number, z: number, dx: number, dz: number, ratio: number, row: number}[]>}
 */
export function indexStreets(paths, reach, shareBuckets = false) {
  const index = new Map();
  // All cells with the same prefix receive the same next list. Keep the
  // transition table only for the current segment. Dense curves with many
  // short links still use the in-place builder.
  const extensions = shareBuckets ? new Map() : null;
  for (const path of paths) {
    const edge = reach ?? path.width + 7.5;
    for (let row = 1; row < path.rows.length; row++) {
      const a = path.rows[row - 1].p, b = path.rows[row].p;
      const dx = b[0] - a[0], dz = b[2] - a[2];
      const ratio = 1 / Math.max(.000001, dx * dx + dz * dz);
      const segment = { path, x: a[0], z: a[2], dx, dz, ratio, row };
      const left = Math.floor((Math.min(a[0], b[0]) - edge) / ROAD_CELL);
      const right = Math.floor((Math.max(a[0], b[0]) + edge) / ROAD_CELL);
      const top = Math.floor((Math.min(a[2], b[2]) - edge) / ROAD_CELL);
      const bottom = Math.floor((Math.max(a[2], b[2]) + edge) / ROAD_CELL);
      extensions?.clear();
      for (let col = left; col <= right; col++) for (let line = top; line <= bottom; line++) {
        const key = streetCell(col * ROAD_CELL, line * ROAD_CELL);
        const bucket = index.get(key);
        if (extensions) {
          let next = extensions.get(bucket);
          if (!next) {
            next = bucket ? bucket.concat(segment) : [segment];
            extensions.set(bucket, next);
          }
          index.set(key, next);
        } else if (bucket) bucket.push(segment);
        else index.set(key, [segment]);
      }
    }
  }
  return index;
}

/**
 * @param {number} x
 * @param {number} z
 * @param {number} [cellSize]
 * @returns {string}
 */
export function spatialCellKey(x, z, cellSize = 32) {
  const ix = Math.floor(x / cellSize), iz = Math.floor(z / cellSize);
  return `${ix},${iz}`;
}

/**
 * @template T
 * @param {number} [cellSize]
 */
export function createSpatialGrid(cellSize = 32) {
  /** @type {Map<string, T[]>} */
  const cells = new Map();
  /**
   * @param {T} item
   * @param {number} x
   * @param {number} z
   * @param {number} [radius]
   * @returns {T}
   */
  const add = (item, x, z, radius = 0) => {
    const minX = Math.floor((x - radius) / cellSize), maxX = Math.floor((x + radius) / cellSize);
    const minZ = Math.floor((z - radius) / cellSize), maxZ = Math.floor((z + radius) / cellSize);
    for (let ix = minX; ix <= maxX; ix++) for (let iz = minZ; iz <= maxZ; iz++) {
      const key = `${ix},${iz}`;
      let bucket = cells.get(key);
      if (!bucket) cells.set(key, bucket = []);
      bucket.push(item);
    }
    return item;
  };
  /**
   * @param {number} x
   * @param {number} z
   * @param {number} [radius]
   * @returns {T[]}
   */
  const query = (x, z, radius = 0) => {
    const minX = Math.floor((x - radius) / cellSize), maxX = Math.floor((x + radius) / cellSize);
    const minZ = Math.floor((z - radius) / cellSize), maxZ = Math.floor((z + radius) / cellSize);
    /** @type {Set<T>} */
    const found = new Set();
    for (let ix = minX; ix <= maxX; ix++) for (let iz = minZ; iz <= maxZ; iz++) {
      for (const item of cells.get(`${ix},${iz}`) ?? []) found.add(item);
    }
    return [...found];
  };
  return Object.freeze({ cellSize, add, query, size: () => cells.size });
}
