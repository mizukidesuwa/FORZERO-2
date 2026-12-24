// @ts-check
// Gordon Street. Heights in metres refer to the parapets, excluding plant.
// The footprint and every return of the elevations come from the survey.
export const studentCentre = 681098586;
export const theatre = 383553353;
export const archaeology = 40205772;
export const ingold = 40205764;

// Chenies Mews. The frontage index is the first vertex of the street edge.
// Only the two-storey houses on the east side use the carriage-door design.
export const mewsHouses = new Map([
  [748992334,1],[748992335,0],[748992336,0],[748992337,1],
  [748992340,0],[748992339,0],[748992338,1],
]);
export const rogerWilliams = 748992327;
export const mewsWest = new Set([748992328,1392117018]);
export const campusRoofs = new Map([
  [studentCentre,20.6], [theatre,21.8], [archaeology,24.45],
  [rogerWilliams,13.6], [748992328,14.4], [1392117018,14.4],
]);
export const campusIds = new Set([...campusRoofs.keys(),...mewsHouses.keys()]);

// The north-west corner of Gordon Square is the origin. +v follows the
// west side of the square towards Byng Place. +u points towards the garden.
export const gordon = {x:72.8,z:-68.4,yaw:.588};
export const gordonBanners = [
  [-3.9,-116],[8.7,-106],[-3.6,-88],[8.3,-71],[-3.5,-54],
  [7.4,-31],[-5.1,-14],[4.7,12],[-5.2,34],[4.65,58],[-5.1,83],[4.7,110],
];
export const gordonBeds = [
  [-2.8,-108],[8.1,-99],[8,-82],[-3.25,-78],[8,-63],[-3.6,-47],
  [-4.7,-22],[6.2,-18],[-5.1,-6],[-5.2,12],[4.6,23],[-5.2,31],
  [4.75,45],[-5.3,54],[-5.2,69],[4.75,88],[-5.2,94],[4.8,102],[-5.15,122],
];
export const gordonTables = [
  [8.1,-76],[7.8,-57],[-4.2,-27],[-4.75,-17],[6.3,-23],
  [-5.1,17],[4.85,28],[-5.1,49],[4.7,50],[-5.2,62],[4.75,93],[-5.1,99],
];
export const gordonCycleStands = [[-3.3,-99],[8.1,-88],[7.5,-6],[4.7,36],[-5.1,89]];
