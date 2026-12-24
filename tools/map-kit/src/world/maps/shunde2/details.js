// @ts-check
import { shunde2Names } from '../../../data/shunde2-places.js';

export const shunde2LakeSculpture = { x: 114, z: 270, yaw: -.70, size: 2.62, name: shunde2Names.sculpture };

export const shunde2Backdrop = /** @type {const} */ ({
  bounds: { minX: -800, maxX: 950, minZ: -680, maxZ: 1140 },
  // Bands outside the riding bounds, with the lighter hills behind the closer ones.
  hills: [
    { x: -523, z: 276, rx: 152, rz: 278, height: 95, color: '#677f78', yaw: -.13 },
    { x: -405, z: 779, rx: 213, rz: 179, height: 86, color: '#6b827b', yaw: -.35 },
    { x: 459, z: 980, rx: 251, rz: 145, height: 99, color: '#6a827b', yaw: .15 },
    { x: 724, z: 550, rx: 205, rz: 248, height: 106, color: '#68817a', yaw: -.24 },
    { x: 74, z: -397, rx: 247, rz: 125, height: 88, color: '#6a817a', yaw: -.34 },
    { x: -322, z: -8, rx: 133, rz: 128, axis: 'z', height: 42, color: '#6c836d', yaw: -.14 },
    { x: -322, z: 182, rx: 129, rz: 149, height: 36, color: '#718c66', yaw: -.30 },
    { x: -364, z: 395, rx: 174, rz: 171, axis: 'z', height: 48, color: '#70896e', yaw: .27 },
    { x: -289, z: 523, rx: 100, rz: 121, height: 28, color: '#718d64', yaw: .23 },
    { x: -282, z: 691, rx: 91, rz: 114, height: 23, color: '#708761', yaw: .12 },
    { x: -189, z: 857, rx: 157, rz: 100, height: 38, color: '#768c72', yaw: -.25 },
    { x: -28, z: 817, rx: 136, rz: 54, height: 20, color: '#7d906a', yaw: -.05 },
    { x: 38, z: 907, rx: 152, rz: 150, height: 52, color: '#718668', yaw: -.25 },
    { x: 231, z: 834, rx: 143, rz: 66, height: 25, color: '#718962', yaw: .10 },
    { x: 264, z: 968, rx: 209, rz: 161, height: 63, color: '#788f79', yaw: .18 },
    { x: 518, z: 940, rx: 174, rz: 173, axis: 'z', height: 44, color: '#6e8a6c', yaw: .27 },
    { x: 662, z: 689, rx: 195, rz: 183, axis: 'z', height: 59, color: '#70866c', yaw: -.44 },
    { x: 632, z: 419, rx: 158, rz: 156, axis: 'z', height: 37, color: '#778f69', yaw: .13 },
    { x: 552, z: 213, rx: 84, rz: 126, height: 29, color: '#758d69', yaw: .15 },
    { x: 584, z: -191, rx: 98, rz: 103, height: 30, color: '#778c74', yaw: .22 },
    { x: 278, z: -341, rx: 232, rz: 106, height: 32, color: '#819281', yaw: .10 },
  ],
  // Street distance, width, depth, wall height, optional setback.
  buildings: [
    { x: -198, z: -119, yaw: .07, blocks: [[0, 12, 10, 10], [20, 15, 13, 20], [41, 12, 10, 12], [62, 21, 15, 23, -28], [84, 15, 14, 14]] },
    { x: -51, z: -157, yaw: .05, blocks: [[0, 18, 14, 23], [23, 17, 14, 46, -34], [46, 19, 13, 18], [64, 17, 14, 46, -34], [97, 17, 14, 25], [127, 16, 13, 12]] },
    { x: 128, z: -139, yaw: -.12, blocks: [[0, 14, 12, 14], [24, 17, 14, 15], [48, 12, 10, 12], [69, 18, 14, 32, -22], [96, 18, 14, 32, -22], [117, 17, 15, 21]] },
    { x: 314, z: -155, yaw: .02, blocks: [[0, 19, 17, 23], [31, 16, 13, 32], [55, 20, 16, 19], [86, 15, 11, 15], [109, 12, 10, 12]] },
    { x: 468, z: -26, yaw: Math.PI / 2 - .09, blocks: [[0, 16, 11, 20], [22, 13, 10, 17], [52, 18, 14, 25], [79, 13, 10, 32], [104, 17, 13, 18], [127, 15, 12, 14]] },
    { x: -207, z: 222, yaw: Math.PI / 2 + .07, blocks: [[0, 12, 9, 9], [17, 12, 10, 14], [37, 16, 11, 12], [59, 12, 10, 18], [78, 16, 11, 11]] },
    { x: 466, z: 329, yaw: Math.PI / 2 + .18, blocks: [[0, 12, 10, 11], [20, 15, 12, 16], [45, 11, 10, 10], [62, 17, 13, 14]] },
  ],
  buildingColors: ['#c8b498', '#a2aaa9', '#ccbea6', '#b9afa3'],
  groveSeed: 89431,
  groves: [
    { x: -188, z: 62, rx: 13, rz: 55, count: 17, height: [3.4, 5.9] },
    { x: -191, z: 391, rx: 17, rz: 70, count: 22, height: [4.3, 7.0] },
    { x: -151, z: 643, rx: 14, rz: 67, count: 20, height: [3.9, 6.5] },
    { x: 73, z: 749, rx: 88, rz: 15, count: 29, height: [4.0, 6.8] },
    { x: 350, z: 756, rx: 64, rz: 17, count: 25, height: [4.8, 7.2] },
    { x: 445, z: 212, rx: 13, rz: 80, count: 26, height: [3.7, 6.0] },
    { x: 454, z: 553, rx: 17, rz: 90, count: 27, height: [4.4, 7.0] },
    { x: 217, z: -98, rx: 72, rz: 13, count: 18, height: [3.2, 5.7] },
  ],
  // Low rooflines between the planted margins and the distant apartment blocks.
  houses: [
    { x: -195, z: 93, yaw: Math.PI / 2, blocks: [[0, 10, 8, 4.2], [18, 14, 10, 6.0], [41, 11, 8, 4.8]] },
    { x: -201, z: 460, yaw: Math.PI / 2 + .06, blocks: [[0, 11, 10, 5.2], [21, 14, 11, 6.4], [47, 9, 8, 4.1]] },
    { x: 118, z: -95, yaw: .05, blocks: [[0, 11, 8, 4.9], [18, 10, 8, 3.8], [36, 13, 9, 6.3], [57, 11, 8, 5.0]] },
    { x: 294, z: -88, yaw: -.08, blocks: [[0, 14, 10, 5.3], [21, 10, 8, 4.2], [38, 15, 9, 6.1], [60, 10, 9, 4.6], [81, 12, 10, 5.6]] },
    { x: 439, z: -17, yaw: Math.PI / 2 + .03, blocks: [[0, 15, 11, 6.1], [22, 10, 8, 4.2], [41, 13, 9, 5.1], [64, 13, 10, 4.8]] },
    { x: 442, z: 129, yaw: Math.PI / 2 - .07, blocks: [[0, 15, 10, 5.2], [22, 10, 8, 4.1], [39, 17, 9, 6.7], [66, 11, 10, 4.8]] },
    { x: 444, z: 382, yaw: Math.PI / 2 - .04, blocks: [[0, 14, 10, 5.5], [22, 10, 9, 4.8], [42, 13, 10, 6.0]] },
    { x: 23, z: 759, yaw: -.05, blocks: [[0, 13, 10, 5.4], [23, 16, 11, 6.3], [48, 12, 8, 4.7], [66, 11, 9, 6.1]] },
  ],
  houseColors: ['#d5cbb3', '#8a9187', '#c4bbab', '#929489'],
  marginPlanting: {
    seed: 6781,
    streetSpacing: 11,
    streetOffset: 4.8,
    groves: [
      { x: 370, z: 29, rx: 36, rz: 18, count: 38, height: [3.3, 7.3] },
      { x: 414, z: 38, rx: 8, rz: 30, count: 18, height: [3.5, 6.9] },
      { x: 310, z: 38, rx: 34, rz: 25, count: 28, height: [3.3, 7.8] },
      { x: 269, z: 23, rx: 34, rz: 20, count: 24, height: [3.1, 6.8] },
      { x: 391, z: -32, rx: 37, rz: 33, count: 36, height: [3.5, 8.1] },
      { x: 324, z: -50, rx: 45, rz: 23, count: 32, height: [3.7, 7.5] },
      { x: 204, z: -50, rx: 49, rz: 25, count: 34, height: [3.1, 7.2] },
      { x: 137, z: -62, rx: 44, rz: 22, count: 27, height: [3.8, 7.2] },
      { x: 64, z: -93, rx: 39, rz: 19, count: 24, height: [3.7, 7.1] },
      { x: 382, z: 138, rx: 22, rz: 23, count: 29, height: [3.2, 7.7] },
      { x: 423, z: 136, rx: 19, rz: 24, count: 22, height: [3.4, 6.7] },
      { x: 423, z: 261, rx: 23, rz: 38, count: 32, height: [3.9, 8.4] },
      { x: 434, z: 345, rx: 19, rz: 42, count: 23, height: [3.5, 7.2] },
      { x: 407, z: 509, rx: 16, rz: 57, count: 37, height: [3.6, 8.1] },
      { x: 406, z: 654, rx: 35, rz: 58, count: 37, height: [3.6, 8.1] },
      { x: -126, z: 84, rx: 27, rz: 51, count: 30, height: [3.1, 7.0] },
      { x: -178, z: 201, rx: 23, rz: 54, count: 28, height: [3.6, 7.8] },
      { x: -182, z: 318, rx: 26, rz: 55, count: 29, height: [3.2, 7.6] },
      { x: -144, z: 499, rx: 39, rz: 43, count: 27, height: [3.2, 7.2] },
      { x: -67, z: 573, rx: 48, rz: 30, count: 29, height: [3.1, 7.7] },
      { x: 35, z: 625, rx: 40, rz: 32, count: 29, height: [3.5, 8.4] },
      { x: 104, z: 697, rx: 56, rz: 22, count: 33, height: [3.9, 8.4] },
      { x: 230, z: 729, rx: 59, rz: 19, count: 35, height: [3.6, 7.4] },
    ],
  },
});

// Occupied lots sit off the through routes, with open gaps between the houses.
// Each lot stores x, z, facade width, depth, wall height, and yaw.
export const shunde2Neighborhoods = /** @type {const} */ ([
  { name: shunde2Names.westQuarter, label: [-131, 196], lots: [
    [-134, 145, 12, 9, 4.2, .42], [-134, 165, 14, 10, 5.2, .29], [-132, 186, 11, 8, 4.8, 1.4],
    [-128, 205, 12, 9, 5.0, .08], [-128, 244, 10, 8, 4.2, -.16], [-120, 261, 12, 9, 5.6, -.12],
    [-133, 341, 14, 10, 5.5, 1.5], [-135, 365, 13, 9, 4.6, 1.5], [-139, 398, 13, 8, 4.2, 1.56],
    [-126, 427, 14, 10, 5.8, 1.34], [-128, 449, 11, 9, 4.6, 1.56],
  ] },
  { name: shunde2Names.villageQuarter, label: [-41, 556], lots: [
    [-46, 528, 13, 9, 4.3, .07], [-25, 528, 11, 9, 5.2, .08], [-44, 550, 15, 10, 6.1, 1.54],
    [-25, 553, 10, 8, 4.8, .12], [-37, 571, 13, 9, 4.7, .14], [16, 519, 8, 7, 3.6, .17],
  ] },
  { name: shunde2Names.eastQuarter, label: [399, 209], lots: [
    [398, 174, 9, 7, 4.4, .09], [401, 185, 9, 7, 4.0, .26], [391, 192, 9, 7, 4.8, .83],
    [387, 207, 11, 8, 5.0, .85], [390, 220, 9, 7, 3.8, .35],
  ] },
]);

// Smooth selected surveyed spans and keep endpoints for the adjacent roads.
export const roadRefinements = /** @type {const} */ ([
  { from: 179, to: 214, controls: [
    [-39.5, -10.0], [-46.2, 3.6], [-57.3, 11.5], [-66.8, 22.5], [-78.3, 28.7],
  ] },
  { from: 228, to: 279, controls: [
    [-91.8, 92.1], [-100.0, 96.4], [-106.8, 103.4], [-107.8, 117.9], [-103.2, 128.8],
    [-94.6, 134.9], [-94.2, 140.7], [-95.7, 146.6], [-98.7, 155.4],
  ] },
  // This was the meeting point of the original foot road and the lake road.
  { from: 448, to: 465, controls: [
    [91.5, 490.7], [97.0, 487.8], [102.6, 488.1], [107.2, 491.1], [112.0, 493.6],
  ] },
  { from: 563, to: 574, controls: [
    [300.3, 286.9], [302.6, 284.0], [305.3, 284.2], [308.8, 286.4],
  ] },
  { from: 1103, to: 1116, controls: [
    [287.1, 598.9], [286.0, 604.4], [283.8, 610.1], [283.0, 613.3],
  ] },
]);
export const westBankWalk = { from: 253, to: 268, halfWidth: 1.35 };

export const shunde2Detail = /** @type {const} */ ({
  widthTransitions: [
    { at: 1353, span: 30, before: 4.0, after: 6.0 },
    { at: 1604, span: 24, before: 6.0, after: 8.0 },
    { at: 2244, span: 18, before: 8.0, after: 9.0 },
    { at: 3105, span: 18, before: 9.0, after: 7.5 },
    { at: 3559, span: 14, before: 7.5, after: 8.0 },
  ],
  bridgeApron: { length: 10, extraHalfWidth: 1.35 },
  // Trees farther from the riding line still frame the lake between these views.
  viewOpenings: [
    [[-57, 0], [-37, -3], [28, 96], [-36, 105]],
    [[-106, 49], [-91, 33], [-68, 43], [-15, 86], [-51, 124], [-104, 75]],
    [[-88, 124], [-48, 130], [-46, 221], [-97, 208]],
    [[-78, 258], [-35, 237], [-13, 333], [-77, 352]],
    [[58, 505], [116, 502], [147, 444], [57, 426], [27, 450]],
    [[334, 259], [359, 276], [389, 226], [407, 145], [380, 142], [332, 208]],
    [[377, 450], [387, 473], [263, 441], [248, 404]],
  ],
  benches: [
    { x: -84, z: 59, yaw: Math.PI * .36 },
    { x: -83, z: 164, yaw: Math.PI * .5 },
    { x: -68, z: 300, yaw: Math.PI * .5 },
    { x: 85, z: 481, yaw: Math.PI },
    { x: 113, z: 475, yaw: Math.PI * .9 },
    { x: 344, z: 668, yaw: Math.PI * .66 },
    { x: 358, z: 32, yaw: .45 },
    { x: 411, z: 38, yaw: Math.PI / 2 },
    { x: 286, z: -27, yaw: .18 },
    { x: -145, z: 176, yaw: Math.PI / 2 },
    { x: -149, z: 380, yaw: Math.PI / 2 },
    { x: -61, z: 560, yaw: .84 },
  ],
  lookoutClusters: [
    { trees: [[-95, 39, 2.3], [-99, 44, 2.7]], rocks: [[-81, 67, .55], [-79, 68, .32], [-78, 65, .40]] },
    { trees: [[-94, 168, 2.1], [-96, 174, 2.6]], rocks: [[-79, 165, .46], [-77, 167, .33], [-79, 170, .58]],
      shrubs: [[-80, 156, .93], [-78, 155, 1.22], [-77, 157, .76], [-81, 173, 1.09], [-79, 174, .74]] },
    { trees: [[-69, 280, 2.2], [-64, 284, 2.4]], rocks: [[-62, 304, .58], [-60, 302, .40], [-61, 305, .30]] },
    { trees: [[67, 477, 2.5], [62, 471, 2.2], [121, 476, 2.1]],
      rocks: [[77, 470, .56], [80, 470, .38], [95, 468, .61], [98, 470, .42]],
      shrubs: [[76.6, 477, .8], [78.6, 476, 1.18], [77.3, 479, .88], [119, 471, 1.18], [121, 472, .8]] },
    { trees: [[382, 233, 2.0], [387, 239, 2.5], [390, 244, 2.7]],
      rocks: [[360, 212, .68], [357, 208, .49], [360, 206, .36]],
      shrubs: [[353, 214, 1.14], [356, 213, .84], [359, 208, 1.12], [358, 211, .7]] },
    { trees: [[338, 650, 2.1], [331, 648, 2.4], [339, 656, 2.3]],
      rocks: [[343, 674, .47], [340, 677, .63], [338, 674, .31]],
      shrubs: [[342, 676, .87], [339, 678, 1.08], [338, 675, .9]] },
  ],
  // Selected stretches of the bank carry low planting, with gaps at the viewpoints.
  shorePlanting: [2, 6, 8, 13, 14, 17, 19, 23, 26, 27, 31, 36, 42, 46],
  benchTreeClearance: 13,
  // The inside shoulder of the east loop. The summit fork stays open at the west end.
  mountainRail: [
    [267.6, 437.8], [272.6, 441.3], [288.3, 446.0], [330.0, 451.8],
    [361.2, 456.7], [368.7, 460.2], [373.4, 465.7], [374.3, 470.3],
    [371.8, 474.0], [361.5, 477.9], [348.8, 481.0], [315.0, 485.7],
    [307.1, 484.2],
  ],
  // Follow the outer shoulder where the two road offsets meet at a sharp angle.
  cliffRailJoins: [
    [[254.16, 422.82], [254.8, 421.15], [260.32, 421.18]],
    [[277.47, 619.13], [277.14, 621.86], [276.9, 624.59]],
  ],
  cliffRails: [
    { from: 1816, to: 1948, side: 1 },
    { from: 1972, to: 2020, side: -1 }, // Leave the graded inside of the switchback open.
    { from: 2032, to: 2147, side: 1 },
    { from: 2248, to: 2316, side: -1, setback: 2.2 },
    { from: 2428, to: 2448, side: -1 },
    { from: 2576, to: 2796, side: -1 },
    { from: 2800, to: 2964, side: -1 },
    { from: 2972, to: 3104, side: -1 },
    { from: 3124, to: 3328, side: 1, setback: 2.2 },
    { from: 3136, to: 3244, side: -1 },
    { from: 3340, to: 3368, side: 1, setback: 3.2 },
    { from: 3348, to: 3488, side: -1 },
    { from: 3388, to: 3440, side: 1 },
    { from: 3512, to: 3628, side: 1, setback: 2.2 },
  ],
});
