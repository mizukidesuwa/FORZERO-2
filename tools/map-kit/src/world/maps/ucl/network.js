// @ts-check
import { seedRoadNetwork } from '../../road-network.js';
import { junction, londonRoads } from './layout.js';

export function londonSeedRoads() {
  const points = {
    ...junction, quad: [34, 0], hospital: [-61, -139], books: [0, 46], heal: [-148, 353],
    site: [-224, 178], tube: [406, 382], ioe: [260, 234], senate: [67, 392], russell: [272, 523],
    street: [-106, 395], cheniesGower: [5, 303], cheniesCourt: [-150, 280], storeCourt: [-145, 391],
    soas: [185, 255], stPancras: [368, -119], woburnEndsleigh: [335, -51], endsleighGordon: [121, -63],
    endsleighTaviton: [174, -58], endsleighStreetN: [217, -56], endsleighTavistock: [257, -52],
    tavitonGordon: [182, 79], tavistockNW: [251, 79], tavistockNorthMid: [292, 78], tavistockNE: [336, 78],
    capperCourt: [-164, 111], capperHuntley: [-103, 119], huntleyTorrington: [-104, 180], huntleyMed: [-104, 86],
    torringtonSqEnd: [126, 264], soasCorner: [126, 331], brunei: [162, 331], galleryThornhaugh: [199, 331],
    maletCourt: [50, 94], museum: [158, 515],
  };
  const roadList = [
    ['quad', 'Main Quad', 'quadGate', 'quad'],
    ['euston', 'Euston Road', 'eustonCourt', 'hospital', 'eustonGower', 'eustonGordon', 'eustonWoburn', 'stPancras'],
    ['gower', 'Gower Street', 'eustonGower', 'gowerPlaceWest', 'graftonGower', 'quadGate', 'books', 'universityGower',
      'torringtonGower', 'cheniesGower', 'gowerKeppel'],
    ['court', 'Tottenham Court Road', 'eustonCourt', 'graftonCourt', 'universityCourt', 'capperCourt',
      'torringtonCourt', 'cheniesCourt', 'heal', 'storeCourt'],
    ['grafton', 'Grafton Way', 'graftonCourt', 'huntleyGrafton', 'graftonGower'],
    ['huntley', 'Huntley Street', 'huntleyGrafton', 'universityHuntley', 'huntleyMed', 'capperHuntley', 'huntleyTorrington'],
    ['capper', 'Capper Street', 'capperCourt', 'capperHuntley'],
    ['university', 'University Street', 'universityCourt', 'universityHuntley', 'universityGower'],
    ['gowerPlace', 'Gower Place', 'gowerPlaceWest', 'gowerPlaceEast'],
    ['gordon', 'Gordon Street', 'eustonGordon', 'gowerPlaceEast', 'endsleighGordon', 'gordonNW', 'gordonSW', 'byngGordon'],
    ['gordonNorth', 'Gordon Square', 'gordonNW', 'tavitonGordon', 'gordonNE'],
    ['gordonEast', 'Gordon Square', 'gordonNE', 'gordonSE'],
    ['gordonSouth', 'Gordon Square', 'gordonSW', 'gordonSE', 'bedfordTavistock'],
    ['endsleigh', 'Endsleigh Gardens', 'endsleighGordon', 'endsleighTaviton', 'endsleighStreetN', 'endsleighTavistock', 'woburnEndsleigh'],
    ['taviton', 'Taviton Street', 'endsleighTaviton', 'tavitonGordon'],
    ['endsleighStreet', 'Endsleigh Street', 'endsleighStreetN', 'gordonNE'],
    ['endsleighPlace', 'Endsleigh Place', 'gordonNE', 'tavistockNW'],
    ['tavistockWest', 'Tavistock Square', 'endsleighTavistock', 'tavistockNW', 'bedfordTavistock'],
    ['tavistockNorth', 'Tavistock Square', 'tavistockNW', 'tavistockNorthMid', 'tavistockNE'],
    ['torrington', 'Torrington Place', 'site', 'torringtonCourt', 'huntleyTorrington', 'torringtonGower', 'maletTorrington'],
    ['byng', 'Byng Place', 'maletTorrington', 'byngGordon', 'byngTorrington', 'byngWoburn'],
    ['maletPlace', 'Malet Place', 'maletTorrington', 'maletCourt'],
    ['woburn', 'Woburn Square', 'byngWoburn', 'soas'],
    ['woburnEast', 'Woburn Square', 'gordonSE', 'soas'],
    ['torringtonSq', 'Torrington Square', 'byngTorrington', 'torringtonSqEnd'],
    ['soasWalk', 'Torrington Square', 'torringtonSqEnd', 'soasCorner'],
    ['galleryWalk', 'Brunei Gallery', 'soasCorner', 'brunei', 'galleryThornhaugh'],
    ['thornhaugh', 'Thornhaugh Street', 'soas', 'galleryThornhaugh', 'russellNW'],
    ['bedford', 'Bedford Way', 'bedfordTavistock', 'ioe', 'russellNW'],
    ['tavistockSouth', 'Tavistock Place', 'bedfordTavistock', 'tavistockWoburn'],
    ['woburnPlace', 'Upper Woburn Place', 'eustonWoburn', 'woburnEndsleigh', 'tavistockNE', 'tavistockWoburn'],
    ['woburnLower', 'Woburn Place', 'tavistockWoburn', 'russellNE'],
    ['russellNorth', 'Russell Square', 'russellNW', 'russellNE'],
    ['bernard', 'Bernard Street', 'russellNE', 'tube'],
    ['russellEast', 'Russell Square', 'russellNE', 'russellSE'],
    ['russellSouth', 'Russell Square', 'russellSW', 'russell', 'russellSE'],
    ['russellWest', 'Russell Square', 'russellNW', 'russellSW'],
    ['malet', 'Malet Street', 'maletTorrington', 'senate', 'maletKeppel', 'maletMontague'],
    ['montague', 'Montague Place', 'maletMontague', 'museum', 'russellSW'],
    ['keppel', 'Keppel Street', 'gowerKeppel', 'maletKeppel'],
    ['store', 'Store Street', 'storeCourt', 'street', 'gowerKeppel'],
    ['chenies', 'Chenies Street', 'cheniesCourt', 'cheniesGower'],
  ];
  /** @type {import('../../road-network.js').NetworkRoad[]} */
  const network = roadList.map(([id, name, ...stops]) => {
    const path = londonRoads.get(id);
    if (!path) throw new Error('Missing London street: ' + id);
    return [path, name, ...stops];
  });
  return seedRoadNetwork(points, network, {
    quad: 'UCL 主庭院', hospital: 'UCLH · Euston Road', heal: 'Tottenham Court Road',
    senate: 'Senate House', ioe: 'IOE · Bedford Way', tube: 'Russell Square 地铁站', russell: 'Russell Square 南侧',
    stPancras: '圣潘克拉斯教堂', tavistockNorthMid: 'Tavistock Square 北侧', huntleyMed: 'UCL 医学区 · Huntley St',
    brunei: 'SOAS · Brunei Gallery', maletCourt: 'Malet Place 工程院', museum: '大英博物馆 · Montague Pl',
  }, 370, 1280);
}
