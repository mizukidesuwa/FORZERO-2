// @ts-check
// Static authoring data for the 2.2.0 map detail pass.
// The 2.1.2 map meshes remain the legacy base layer and are intentionally retained.

// Architectural wall coordinates are expressed in bays and storeys. Every
// individual wall section must span fewer bays than one family stride.
export const frontageMaterial = Object.freeze({ origin: 32, familyStride: 128,
  sash: 0, stone: 1, steel: 2, shop: 3, rusticated: 4, louvre: 5, brickwork: 6, gallery: 7,
  roundHead: 8, arcade: 9, classroom: 10, curtainWall: 11, residence:12 });

export const teachingWing = Object.freeze({ ground: 2.48, storey: 1.93, bay: 2.1, overhang: .36 });
export const lakesidePlanting = Object.freeze({
  pads: ['#6b9056', '#5f834e', '#8fa35a'], petals: ['#f2b5aa', '#fedccb'],
  bridge: ['#9f3e63', '#cc5770', '#ea8292'], foliage: ['#4e774e', '#688644'],
});
export const londonBoundaryRail = Object.freeze({ pitch: 3.2, height: 1.24, curb: .24, northVerge: 3.2,
  rail: '#2e413f', stone: '#aca99b', cap: '#c6bda9' });

export const bloomsburyStreetParcels = Object.freeze({
  streets:['euston','court','grafton','university','warren','howland','whitfield','chenies','store','gower','capper','torrington'],
  sizes:[[24,13.5],[15.2,10.4],[8,7.8]], pitch:9, pavement:2.8, roadClearance:1.35,
  // Hospital courts, Euston Square Gardens, a mature tree, Main Quad and the Malet Place corner cut.
  courts:[[28,0,58,55],[-86,-69,69,28],[-32,-64,42,15],[185,-172.4,107,25],[-117,38,3,3],[45,187,25,6]],
  backdrop:[
    [-283,-159,58,12,Math.PI/2],[-283,-98,36,10,Math.PI/2],[-283,-58,33,13,Math.PI/2],
    [-283,32,49,11,Math.PI/2],[-283,82,34,14,Math.PI/2],[-283,162,42,13,Math.PI/2],
    [465,-137,51,13,-Math.PI/2],[465,-85,37,15,-Math.PI/2],[465,364,36,14,-Math.PI/2],
    [465,419,43,12,-Math.PI/2],[-14,574,43,12,Math.PI],[35,574,29,14,Math.PI],
    [56,574,12,11,Math.PI],[-118,574,34,12,Math.PI],[324,574,41,12,Math.PI],
  ]
});

export const legacyMapAssetVersion = '2.1.2';
export const activeMapAssetVersion = '2.2.0';

// UCL's official Bloomsbury map shows formal square gardens, clipped edges and
// connected pedestrian courts rather than empty lawns. These style values are
// consumed by the pure asset emitter and do not add gameplay collision.
export const uclGardenDetailStyles = {
  'Gordon Square': { treeRows: 3, treeScale: 1.08, planter: '#b6a68f', paving: '#c4b7a2', crown: '#667d4e' },
  'Tavistock Square': { treeRows: 2, treeScale: .98, planter: '#b9aa93', paving: '#c7bca9', crown: '#6e8552' },
  'Woburn Square': { treeRows: 2, treeScale: .92, planter: '#b2a18b', paving: '#c3b6a1', crown: '#607b4a' },
  'Malet Street Gardens': { treeRows: 2, treeScale: .86, planter: '#a99883', paving: '#c0b29d', crown: '#617d4d' },
  'Friends’ Garden': { treeRows: 2, treeScale: .88, planter: '#ab9c87', paving: '#c1b49f', crown: '#6b824e' },
  'Russell Square': { treeRows: 3, treeScale: 1.14, planter: '#b4a38d', paving: '#c8bca8', crown: '#6b824d' },
};

// The official Bloomsbury campus map shows continuous perimeter terraces and
// compact court blocks around the formal squares. These generic infill lots
// fill the remaining undeveloped parcels while keeping the existing shop and
// landmark names untouched. They are deliberately placed away from the road
// centre lines and use the existing campus collision model.
export const uclUrbanInfillLots = [
  { id: 'north-gower-court', use: 'Bloomsbury terrace', x: -248, z: -150, w: 18, depth: 20, height: 12.5, style: 'brick', yaw: 0 },
  { id: 'west-euston-court', use: 'Bloomsbury terrace', x: -219, z: -72, w: 20, depth: 18, height: 12, style: 'stone', yaw: 0 },
  { id: 'howland-court', use: 'Bloomsbury terrace', x: -211, z: 86, w: 19, depth: 22, height: 11.5, style: 'brick', yaw: 0 },
  { id: 'torrington-court', use: 'Bloomsbury terrace', x: -208, z: 210, w: 22, depth: 18, height: 13, style: 'stone', yaw: 0 },
  { id: 'keppel-court', use: 'Bloomsbury terrace', x: -190, z: 408, w: 23, depth: 19, height: 12, style: 'brick', yaw: 0 },
  { id: 'gower-south-court', use: 'Bloomsbury terrace', x: 28, z: 535, w: 24, depth: 17, height: 11.5, style: 'stone', yaw: 0 },
  { id: 'russell-east-court', use: 'Bloomsbury terrace', x: 401, z: 334, w: 22, depth: 19, height: 13.5, style: 'stone', yaw: 0 },
  { id: 'russell-south-court', use: 'Bloomsbury terrace', x: 403, z: 542, w: 23, depth: 17, height: 12.5, style: 'brick', yaw: 0 },
  { id: 'tavistock-east-court', use: 'Bloomsbury terrace', x: 304, z: 111, w: 20, depth: 21, height: 11.5, style: 'stone', yaw: 0 },
  { id: 'woburn-east-court', use: 'Bloomsbury terrace', x: 226, z: 232, w: 19, depth: 18, height: 11, style: 'brick', yaw: 0 },
];

export const uclUrbanInfillStyles = {
  brick: { wall: '#9d6d5a', trim: '#d2b394', roof: '#59625c', window: '#526b70', base: '#806657' },
  stone: { wall: '#b9b09f', trim: '#ded3bb', roof: '#62685f', window: '#536d70', base: '#988d7b' },
};

// The campus sits inside a continuous Bloomsbury street wall. These shallow
// visual shells close the open sight lines beside the arrival turn and the
// central academic blocks without entering the gameplay collision layer.
export const uclStreetWallLots = [
  { id: 'arrival-west-court', x: -18, z: 95, width: 16, depth: 3.0, height: 13.6, yaw: 0, style: 'georgian' },
  { id: 'arrival-west-court-south', x: -18, z: 110, width: 16, depth: 3.0, height: 13.6, yaw: 0, style: 'stone' },
  { id: 'arrival-east-court', x: 38, z: 95, width: 10, depth: 3.0, height: 13.6, yaw: 0, style: 'stone' },
  { id: 'arrival-east-court-south', x: 41, z: 110, width: 10, depth: 3.0, height: 13.6, yaw: 0, style: 'georgian' },
  { id: 'arrival-east-court-north', x: 38, z: 86, width: 10, depth: 3.0, height: 13.6, yaw: 0, style: 'georgian' },
  { id: 'north-gower-court', x: -140, z: 30, width: 20, depth: 5.2, height: 14.2, yaw: 0, style: 'georgian' },
  { id: 'gower-west-court', x: -50, z: 100, width: 22, depth: 5.2, height: 14.6, yaw: 0, style: 'stone' },
  { id: 'quad-east-court', x: 40, z: 50, width: 18, depth: 4.8, height: 13.8, yaw: 0, style: 'stone' },
  { id: 'torrington-court-east', x: 58, z: 181, width: 24, depth: 5.2, height: 15.0, yaw: 0, style: 'stone' },
  { id: 'woburn-west-court', x: 90, z: 210, width: 22, depth: 5.0, height: 14.4, yaw: Math.PI / 2, style: 'georgian' },
  { id: 'soas-south-court', x: 80, z: 310, width: 24, depth: 5.2, height: 14.8, yaw: Math.PI / 2, style: 'stone' },
  { id: 'russell-west-court', x: 150, z: 370, width: 24, depth: 5.0, height: 15.2, yaw: Math.PI / 2, style: 'georgian' },
  { id: 'russell-south-court', x: 160, z: 500, width: 24, depth: 5.0, height: 15.2, yaw: 0, style: 'stone' },
  { id: 'tavistock-east-court', x: 260, z: 220, width: 22, depth: 5.0, height: 14.8, yaw: Math.PI / 2, style: 'georgian' },
  { id: 'woburn-east-court', x: 397, z: 216, width: 24, depth: 5.0, height: 15.2, yaw: 0, style: 'stone' },
];

export const uclStreetWallStyles = {
  georgian: {
    wall: '#8f5b49', ground: '#c7b9a7', trim: '#e0d4c2', roof: '#515756',
    window: '#4e6266', rail: '#303a37', planter: '#707d58',
  },
  stone: {
    wall: '#b8b09f', ground: '#d6cbb9', trim: '#e4dbc9', roof: '#656965',
    window: '#52676a', rail: '#3d4541', planter: '#73805d',
  },
};

// The raised Woburn concourse meets the west teaching wing alongside Thornhaugh Street.
export const ioeConcourse = Object.freeze({
  foot: [193.75, 202.0, 254.0, 292.0], landing: [194.75, 200.5, 263.8, 269.8], rise: 2.48,
});

// Gower Street to Wilkins runs along z = 0. Keep the pavilion passage open.
export const uclCourts = {
  quad: {
    trees: [[18, 12, 2.28, '#739150'], [40.5, 13.2, 2.57, '#608147']],
    cafe: [[24.6, 8.4], [33.4, 8.4]],
  },
  garden: {
    paving: [[73,32.5],[92.2,32.5],[92.2,52.4],[73,52.4]],
    approach: [[90,23.3],[92.2,23.3],[92.2,32.5],[90,32.5]],
    monument: [77, 42.5],
    cherries: [[78.3,36.6,1.06], [78.3,48.4,1.19], [87.3,37.7,.94], [87.3,47.3,1.05]],
  },
};

export const uclArrivalCourtStyle = {
  wall: '#b9ab95', paving: '#c5b9a5', rail: '#4c574f',
  planter: '#7a6d56', crown: '#6f8555', trunk: '#675944',
  // These two gate-side beds are the single arrival planting source. Their
  // offsets are relative to the [11, 0] arrival anchor. Keep them outside
  // the paved arrival court so no planting footprint occupies the riding line.
  beds: [
    { xOffset: 6.8, zOffset: 31.5, width: 6.2, depth: 3.4, height: .68,
      ground: '#bfafa1', crown: ['#738057', '#82915e'] },
    { xOffset: 28.6, zOffset: 31.5, width: 6.2, depth: 3.4, height: .68,
      ground: '#bfafa1', crown: ['#738057', '#82915e'] },
  ],
};

// These existing street blocks are the best anchors for a denser Shenzhen
// frontage layer. The emitter adds facade depth and shade elements only.
export const szuFrontageDetailStyles = {
  tower: { frame: '#c0d0ca', glass: '#55757b', shade: '#6c918d', canopy: '#a98a68' },
  research: { frame: '#c9d0c3', glass: '#526f75', shade: '#6f8b7c', canopy: '#a27e5e' },
  housing: { frame: '#d0bda5', glass: '#647975', shade: '#8d9271', canopy: '#b27759' },
};

export const shundeLakeStyle = Object.freeze({ shallows: 6, deepUv: .42, foamUv: .98 });

export const shundeSummitStyle = Object.freeze({
  stationFromEnd: 7, offset: 11, floor: 34, radius: 5.45, entryHalfWidth: 1.75,
  gradingRadius: 7.6, gradingFeather: 5, maxTreeSlope: .72,
});

export const shundeGateDetailStyle = {
  stone: '#d1c5ad',
  trim: '#e4d6b7',
  rail: '#b9b7a6',
  roof: '#6f7c62',
  tile: '#a85b38',
};

// A texel spans one metre. Keep a neutral guard band outside the playable area.
export const groundCover = Object.freeze({
  size: 1024, compactSize: 512, margin: 4, rootMin: 1.65, canopyFactor: 1.38, verge: 2.15,
  campus: { x: -512, z: -512, shoulders: false },
  lake: { x: -256, z: -128, shoulders: true, trunkScale: .82 },
});

export const mapDetailPerformanceBudget = {
  maxTriangleMultiplier: 1.10,
  // Fixed allowance for the London street markings, shopfronts and campus.
  // Keep the original measured fixture and the shared mesh-cell limit.
  triangleLimits: { bloomsbury: 840000 },
  maxMeshCellMultiplier: 1.10,
};

export const distantDetail = Object.freeze({
  distance: 130, terrainError: .22, terrainBlock: 4, colorTolerance: .06,
  minColumns: 5, minRows: 3, ringScale: 2 / 3,
});
export const cloudDensityTexture = Object.freeze({ size: 1024, min: [-4, -14], span: [26, 35] });

export const groundMeshBatching = Object.freeze({ minTriangles: 8192, cellWidth: 128, compactCellWidth: 48 });

// Grow owned staging stores in small increments on engines that can extend
// them in place. This is a reservation limit, not a limit on map geometry.
export const sceneStorage = Object.freeze({ blockVertices: 8192, reserveVertices: 393216, visualReserve: 1048576 });
// Safe boundaries between independent models. Packed capacity is a growth
// hint, in vertices, for the first upload of the current survey revision.
export const solidPages = Object.freeze({
  batch: 32768, pagesPerStep: 4,
  capacity: {bloomsbury:801280, yuehai:956032, gdut:266240, zzu:301056, whut:237568},
});
// First-visit allocation hints in 8K-vertex blocks. The three solid writers
// are masonry, scenery and urban. Surface capacity includes paving and water.
export const surveyStorage = Object.freeze({
  yuehai: { solids:[41,72,16], surfaces:122 },
  bloomsbury: { solids:[90,16,0], surfaces:60 },
});
export const visibilityBlockSize = 16;
// Covers both diagonally opposite corners of the ±4 km package domain,
// including the seaward margin. The depth reconstruction uses this same far plane.
export const worldHorizon = 12800;
export const streetDetail = Object.freeze({
  furniture: [324, 434], canopy: [324, 412],
});
export const visibilityMargin = Object.freeze({ travel: 1.35, rise: .18, planes: 2.4, light: .65 });
// Regional silhouettes outside the playable survey. The phase sets the bearing
// of the main ridge. Lower profiles leave long sight lines over the plains.
/** @type {Readonly<Partial<Record<string,{phase:number,height:number}>>>} */
export const ridgeProfiles = Object.freeze({
  szu:     { phase: 2.6, height: 184 },
  shunde:  { phase: 1.7, height: 226 },
  shunde2: { phase: 4.1, height: 325 },
  gdut:    { phase: 5.3, height: 126 },
  zzu:     { phase: 1.2, height: 87 },
  whut:    { phase: 3.6, height: 132 },
});

// Coastal ranges behind the surveyed islands. Bearings are in radians from +X.
export const reservoirRanges = Object.freeze([
  { reach: 610, height: 136, phase: 1.86, inlet: 2.14, span: .25, foot: '#193f4e', crest: '#3a675f' },
  { reach: 987, height: 227, phase: 2.57, inlet: 2.21, span: .18, foot: '#5e7789', crest: '#94a5b8' },
]);

export const szuStreetRenewal = Object.freeze({
  bridgeAnchor: [114,185], bridgeSpan: 33.6,
  treeBedOffset: 2.86, treeThroughWidth: 2.1,
});

// Gate forecourts use the same local axes as their walls. Positive v faces the street.
export const szuEntrances = {
  '立德门': { form: 'west', apron: [34, 14, 4.4], accent: '#935947' },
  '立功门': { form: 'fold', apron: [21, 11.6, 1.4], accent: '#48565c' },
  '立言门': { form: 'towers', apron: [18.4, 18, 2.5], accent: '#655b55', offset: [-1.12, 2.19] },
  '立业门': { form: 'portal', apron: [13.8, 8, -.2], accent: '#315e55', setback: 8.5 },
  '立志门': { form: 'library', apron: [18, 9, 0], accent: '#8e5146' },
  '立心门': { form: 'east', apron: [18, 9, 0], accent: '#426b69' },
  '致和门': { form: 'south', apron: [17, 8, 0], accent: '#92684c' },
  '致远门': { form: 'south', apron: [17, 8.72, 1], accent: '#515e69' },
  '致新门': { form: 'walk', apron: [13, 7, 0], accent: '#4d746b' },
  '致诚门': { form: 'walk', apron: [13, 7, 0], accent: '#91533f' },
  '致恒门': { form: 'walk', apron: [13, 7, 0], accent: '#6b6356' },
};

export const szuGateGround = {
  asphalt: '#586765', stone: '#c9c5b6', paving: '#cec9b7',
  radius: 31, blendStart: 17, blendEnd: 26,
  junctionRadius: 14, cornerRadius: 2.9, walkRadius: 1.42, walkThreshold: 2.78,
  flatSpacing: 1.13, hillSpacing: .72, walkLift: -.0062, campusAsphalt: '#677a73', shoulder: .66,
  west: { left: -127, right: -98, north: -126, south: 1 },
};

// Cross sections from the tree pocket north of the lecture halls to Lide
// Gate. Each row is [z, avenue kerb x, campus kerb x] in local metres.
export const szuWestMedian = {
  stone: '#bdb9a4', coping: '#e3d9bf', leaf: '#6d9047', shade: '#506f40',
  // Walking island at the fork of the two campus roads. Its rounded nose
  // continues into a painted taper, clear of both centre lines.
  fork: { x: -105.46, z: -51.6, nose: 1.45, tip: [-106.79, -39.4] },
  sections: [
    [-119, -114.6, -114.0], [-117.5, -115.38, -113.07],
    [-110, -115.26, -113.09], [-102, -115.18, -113.17],
    [-91, -115, -113.36], [-80, -114.73, -113.51],
    [-70, -114.37, -113.52], [-60, -114.04, -113.34],
    [-50, -113.54, -112.94], [-40, -112.92, -112.32],
    [-32, -112.30, -111.52], [-24, -111.45, -110.26],
    [-16, -110.26, -108.62], [-9, -109.04, -107.11],
    [-2, -107.78, -105.88], [4.6, -106.70, -104.88], [6, -106.24, -105.63],
  ],
};
