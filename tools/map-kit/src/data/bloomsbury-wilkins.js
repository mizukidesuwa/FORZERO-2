// @ts-check

// Metres in the Bloomsbury survey. At the foot of the Portico, +u runs
// towards the South Wing and +v out through the gates onto Gower Street.
export const wilkinsSite = Object.freeze({ x:-56.61, z:-67.87, yaw:-.972 });

// OpenStreetMap contributors, ODbL. Keep the survey footprints for collision.
export const wilkinsIds = new Set([
  680050665, 877709713, // Wilkins and the overlapping North Cloisters
  50059489, 50059493, 50059498, 50059492, // courtyard and street wings
  4960709, 4960711, 90021958, 90021966, // observatories and gate lodges
]);

/** @typedef {{u:number,v:number,w:number,depth:number,height:number}} QuadObstacle */

// The two paved rectangles meet at the rear of the Gower Street wings.
export const quadPaving = [
  {left:-50.9, right:52, back:-16.74, front:38.9},
  {left:-11.7, right:10.95, back:38.9, front:56.45},
];
const c=Math.cos(wilkinsSite.yaw), s=Math.sin(wilkinsSite.yaw);

/** Does this world point lie on the Main Quad paving, including raised beds?
 * @param {number} x @param {number} z */
export function quadContains(x,z) {
  const dx=x-wilkinsSite.x, dz=z-wilkinsSite.z;
  const u=dx*c-dz*s, v=dx*s+dz*c;
  return quadPaving.some(({left,right,back,front})=>u>=left && u<=right && v>=back && v<=front);
}

// Raised lawns and island seats after the 2026 works. Preserve the two
// cross walks, both side aisles and the sightline to the ten columns.
export const quadBeds = [-1,1].flatMap(side=>[
  {u:side*12.7, v:26.6, w:11, depth:9, height:.51},
  {u:side*31.7, v:26.6, w:19, depth:9, height:.51},
  {u:side*29.6, v:11, w:15.5, depth:6, height:.51},
  {u:side*24.3, v:-3, w:9.4, depth:13, height:.51},
  {u:side*38.2, v:-3, w:8, depth:13, height:.51},
]);

export const quadCafe = [-1,1].map(side=>({u:side*12.55,v:14,w:2.3,depth:4.4,height:.85}));
// The leaves fold inwards against the quad side of the lodges.
export const quadGates = [-1,1].map(side=>({u:-.32+side*2.64,v:48.83,w:.23,depth:1.62,height:2.32}));
export const quadLetters = {u:0,v:.43,w:7.45,depth:.58,height:1.38};

// A few survey paths end inside a doorway or on a step. Stop at the
// visible risers and bow instead of continuing through to the path end.
export const southFlight = {u:9.43,v:-1.24,w:3.35,depth:1.46,height:1.08};
const thresholds = [
  southFlight,
  {u:12.69,v:-1.37,w:3.09,depth:2.54,height:2.92},
  {u:-48.18,v:10.72,w:4.41,depth:3.16,height:14},
];

// Gower Street ironwork (OSM ways 55445832 and 847530490). Set back the
// northern run at the narrow pavement and break both runs at the wing doors.
export const streetRails=[
  [-80.1,-49.96,56.61],[-46.14,-11.96,56.61],
  [11.15,45.95,57.21],[49.76,75.94,57.21],
].map(([a,b,v])=>({u:(a+b)/2,v,w:b-a,depth:.17,height:1.28}));

/** Full sizes in the same local frame as the architecture.
 * @type {QuadObstacle[]} */
export const quadObstacles = [...quadBeds, ...quadCafe, ...quadGates, quadLetters, ...thresholds, ...streetRails];
