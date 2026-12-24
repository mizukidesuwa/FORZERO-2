// @ts-check

/** @typedef {{ main: number } | { bridge: number } | { point: readonly [number, number] }} RoadAnchor */
/** @typedef {keyof typeof import('./shunde2-places.js').shunde2Names} PlaceName */
/** @typedef {{ road: 'main' | 'bridge' | PlaceName, at: RoadAnchor, toward: PlaceName,
 *   direction?: 1 | -1, lead?: number, arrow: '↑' | '←' | '→' | '↗' }} DirectionSign */

const westCrossing = /** @type {const} */ ([-149, 225]);
const westFork = /** @type {const} */ ([-148, 262]);
const dikeVillageFork = /** @type {const} */ ([-100, 492]);
const villageWestMerge = /** @type {const} */ ([-73, 535]);
const villageCrossing = /** @type {const} */ ([-23, 593]);
const eastCrossing = /** @type {const} */ ([414, 195]);
const eastReturn = /** @type {const} */ ([406, 231]);
const westLakeEntry = 700;
const villageLakeWest = 1190;
const villageLakeEast = 1297;
const eastLakeEntry = 1802.5;
const eastBridgeExit = 95;
const northBridgeTurn = /** @type {const} */ ([399, 70]);

export const shunde2Workshop = /** @type {const} */ ({
  minimum: 150,
  approach: { gateInset: 7, rollIn: 5.2 },
  gateClearance: .24,
  junctions: {
    bridgeNorth: { main: 0 },
    gate: { main: 501 },
    westEntry: { main: westLakeEntry },
    westPathExit: { main: 894 },
    westExit: { main: 991 },
    westDikeExit: { main: 1180 },
    villageEntry: { main: villageLakeWest },
    villagePathEntry: { main: 1257 },
    villageExit: { main: villageLakeEast },
    bridgeSouth: { main: eastLakeEntry },
    eastEntry: { bridge: eastBridgeExit },
    westCrossing: { point: westCrossing },
    westFork: { point: westFork },
    dikeVillageFork: { point: dikeVillageFork },
    villageWestMerge: { point: villageWestMerge },
    villageCrossing: { point: villageCrossing },
    eastCrossing: { point: eastCrossing },
    eastReturn: { point: eastReturn },
  },
  // Array order defines the published edge IDs.
  roads: [
    ['main', 'bridgeNorth', 'gate', 'westEntry', 'westPathExit', 'westExit', 'westDikeExit',
      'villageEntry', 'villagePathEntry', 'villageExit', 'bridgeSouth'],
    ['bridge', 'bridgeNorth', 'eastEntry', 'bridgeSouth'],
    ['westLane', 'westEntry', 'westCrossing', 'westFork', 'westExit'],
    ['westPath', 'westCrossing', 'westPathExit'],
    ['westDikeRoad', 'westFork', 'dikeVillageFork', 'westDikeExit'],
    ['villageLane', 'villageEntry', 'villageWestMerge', 'villageCrossing', 'villageExit'],
    ['dikeVillageLane', 'dikeVillageFork', 'villageWestMerge'],
    ['villagePath', 'villagePathEntry', 'villageCrossing'],
    ['eastLane', 'eastEntry', 'eastCrossing', 'eastReturn', 'bridgeSouth'],
    ['eastPath', 'eastCrossing', 'eastReturn'],
  ],
  labels: {
    bridgeNorth: 'bridge', gate: 'gate', westEntry: 'westQuarter', westPathExit: 'westPath',
    westExit: 'westLane', westDikeExit: 'westDikeRoad', villageEntry: 'villageQuarter',
    villagePathEntry: 'villagePath', villageExit: 'villageLane', bridgeSouth: 'bridge',
    eastEntry: 'eastQuarter', westCrossing: 'westPath', westFork: 'westDikeRoad',
    dikeVillageFork: 'dikeVillageLane', villageWestMerge: 'dikeVillageLane',
    villageCrossing: 'villagePath', eastCrossing: 'eastPath', eastReturn: 'eastLane',
  },
});

// Pool order and edges are part of the Q1 seed contract. Both directions are rideable.
export const shunde2SeedRoutes = /** @type {const} */ ([
  ['e11','e14'],
  ['e1','e11','e12','e15','e20','e18','e19'],
  ['e9','e22','e23','e24'],
]);

export const shunde2Road = /** @type {const} */ ({
  // Reference road chainage, before the local alignments in shunde2/layout.js.
  mountainGravel: { from: 2459, to: 2599 },
  asphalt: '#53564f',
  mergeApron: { count:5, step:1.52, inner:2.41, outer:3.60, width:.24, color:'#ded4b8', stone:'#a79979' },
  gravel: '#aa956d',
  gravelShoulder: '#8b7d5c',
  footpath: '#a89572',
  meshStep: 1.4,
  perimeterMeshStep: 2.0,
  roadBedDepth: .085,
  mainRoadBlend: 40,
  branchSpacing: 45,
  bridgeRail: { from: 17, to: 66, postStep: 6, beamStep: 3, postWidth: .18, height: .9,
    curbOffset: 3.5, curbDrop: .18, curbRadius: .22, railOffset: 3.4, railRadius: .07 },
  bridgeSupports: { stations: [25, 52], capInset: .39 },
  northLanding: { minZ: 55, maxZ: 74, innerMinZ: 57, innerMaxZ: 70, core: 1.35, fullBlend: 3.65, flatAt: 9, bankFade: 3 },
  southLanding: {
    x: 361.5, z: 232, height: 5.5, gradeX: .105, gradeZ: .028,
    coreRadius: 13, fadeRadius: 22, roadCore: 1.2, roadFade: 4.8,
    westVerge: { fullX: 354, maxX: 361, minZ: 234.5, fullMinZ: 239, fullMaxZ: 247, maxZ: 258, width: 9 },
  },
  northRoads: [
    // The west turn starts on the dry approach and merges into the lake road.
    { name: 'bridgeTurn', halfWidth: 3.85, kind: 'paved', nodes: [
      northBridgeTurn, [398.8, 66], [397.2, 62], [394.5, 58.3], [390.2, 55.6], [384.5, 53.4], [375.5, 52],
    ] },
    { name: 'gardenStreet', halfWidth: 3.35, kind: 'paved', nodes: [
      [399, 67], [399.3, 55], [400, 40], [397, 24], [389, 13], [376, 5], [356, -.5],
      [326, -5.5], [305, -11], [279, -17], [256, -19], [243, -13], [239, -8], [235, 4],
      [227.5, 12.5], [220.4, 15.2], [214.5, 14.4],
    ] },
    { name: 'gardenPath', halfWidth: 1.55, kind: 'gravel', nodes: [
      [366.7, 53.7], [362, 48], [358.5, 40], [349, 31], [333, 22], [319, 9], [306, -4], [305, -11],
    ] },
    // Pave the inside of the return bend, clear of the gateway columns and the surveyed race line.
    { name: 'gate', halfWidth: 2.06, kind: 'paved', nodes: [
      [12.3, -46.3], [8.8, -43.7], [7.15, -40.65], [6.63, -36.7], [6.6, -32.6],
    ] },
  ],
  // Survey stations anchor the entries to the existing lake road or bridge approach.
  perimeterRoads: [
    { name: 'westLane', halfWidth: 2.65, kind: 'paved', from: { main: westLakeEntry }, to: { main: 991 }, via: [
      [-108, 99], [-125, 99], [-143, 108], [-152, 127], [-154, 156], [-153, 185], westCrossing,
      westFork, [-144, 285], [-128, 303], [-105, 307], [-86, 315],
    ] },
    { name: 'westPath', halfWidth: 1.9, kind: 'gravel', from: { point: westCrossing }, to: { main: 894 }, via: [
      [-134, 227], [-119, 223], [-102, 224], [-88, 231],
    ] },
    { name: 'westDikeRoad', halfWidth: 2.55, kind: 'paved', from: { point: westFork }, to: { main: 1180 }, via: [
      [-152, 283], [-155, 312], [-157, 344], [-160, 384], [-159, 420], [-153, 447], [-141, 471],
      [-121, 487], dikeVillageFork,
    ] },
    { name: 'villageLane', halfWidth: 2.7, kind: 'paved', from: { main: villageLakeWest }, to: { main: villageLakeEast }, via: [
      [-61, 511], [-65, 523], villageWestMerge, [-71, 556], [-62, 575], [-45, 588], villageCrossing, [-4, 585],
      [10, 571], [18, 554], [25, 539], [33, 525], [42, 509],
    ] },
    { name: 'dikeVillageLane', halfWidth: 2.7, kind: 'paved', from: { point: dikeVillageFork }, to: { point: villageWestMerge }, via: [
      [-89, 498], [-80, 507], [-75, 519],
    ] },
    { name: 'villagePath', halfWidth: 1.9, kind: 'gravel', from: { main: 1257 }, to: { point: villageCrossing }, via: [
      [7, 513], [1, 531], [-3, 550], [-8, 572], [-13, 584],
    ] },
    // The south entrance branches off the ring before the bridge climb.
    { name: 'eastLane', halfWidth: 2.65, kind: 'paved', from: { bridge: eastBridgeExit }, to: { main: eastLakeEntry }, via: [
      [400, 153], [409, 172], eastCrossing, [412, 215], eastReturn, [398, 237], [387, 236], [375, 233],
    ] },
    { name: 'eastPath', halfWidth: 1.95, kind: 'gravel', from: { point: eastCrossing }, to: { point: eastReturn }, via: [
      [408, 197], [403, 202], [400, 210], [401, 221],
    ] },
  ],
  wayfinding: {
    lead: 7,
    setback: 2.6,
    treeClearance: 3.25,
    signs: /** @satisfies {readonly DirectionSign[]} */ ([
      { road: 'main', at: { main: westLakeEntry }, toward: 'westQuarter', arrow: '→' },
      { road: 'westLane', at: { point: westFork }, toward: 'villageQuarter', arrow: '↗' },
      { road: 'westDikeRoad', at: { point: dikeVillageFork }, toward: 'villageQuarter', arrow: '↗' },
      { road: 'main', at: { main: villageLakeWest }, direction: -1, toward: 'villageQuarter', arrow: '←' },
      { road: 'villageLane', at: { main: villageLakeEast }, toward: 'eastQuarter', arrow: '→' },
      { road: 'main', at: { main: eastLakeEntry }, toward: 'eastQuarter', arrow: '↑', lead: 2.5 },
      { road: 'eastLane', at: { bridge: eastBridgeExit }, direction: -1, toward: 'bridge', arrow: '→' },
      { road: 'bridge', at: { point: northBridgeTurn }, direction: -1, toward: 'gate', arrow: '←', lead: -5.5 },
      { road: 'main', at: { point: [2.8, -39.3] }, toward: 'gate', arrow: '←', lead: 10 },
    ]),
  },
  switchback: {
    from: 1912, apex: 1949, to: 1988, core: 1.5, maxCoreFraction: .22, blendInner: 15, blendOuter: 23,
    ground: { minX: 305, maxX: 355, minZ: 325, maxZ: 365, bedInset: .06 },
  },
  shoreDistance: { exactTo: 30, boxFrom: 72, limit: 200 },
  shoreline: {
    shallows: 8, neckFraction: .43, foamUv: .98, deepUv: .42,
    reedSpacing: 14, reedSeed: 4183, woodSeed: 37867, woodSpacing: 17, bedSpacing: 6,
    sand: '#a5966a', rush: '#6f8959', meadow: '#8d9d60', copse: '#65815b',
    granite: '#827964', shoulder: '#8b805f',
  },
  terrain: { step: 5, inset: .185, seam: { minLift: .018, up: .69 }, shoreDepth: 1.4, east: 620, south: 870,
    stagingVerticesPerTile: 8 },
  lakeFoot: { from: 1342, to: 1694 },
  gravelPostSetback: .85,
  shorePlanting: { step: 7.5, minOffset: 1.8, maxOffset: 5.2, minHeight: .65, maxHeight: 1.35 },
  treeSpacing: { lake: 16, mountain: 11, nearRoad: 10, forestSamples: 1600 },
  rail: { step: 4, setback: 1.2, clearance: .55, collisionDepth: .62, endOverlap: .16 },
  cliffDrop: 1.6,
  recordPrefix: 'shunde2-loop-3:',
});
