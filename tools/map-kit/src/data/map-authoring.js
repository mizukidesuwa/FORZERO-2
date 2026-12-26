// @ts-check

export const mapPackageFormat = 'forzero-map';
export const legacyMapPackageVersion = 1;
export const mapPackageVersion = 2;
export const trafficMapPackageVersion = 3;
export const legacyMapAssetCatalogVersion = 1;
export const mapAssetCatalogVersion = 9;
export const mapTrafficDirections = Object.freeze(['forward', 'reverse', 'both']);
export const mapTrafficVehicleKinds = Object.freeze(['bike', 'shared', 'ebike', 'shuttle', 'car', 'service', 'cab', 'bus']);
export const mapTrafficBarrierTypes = Object.freeze(['panel', 'ballast']);
// Authoring geometry/clearance bounds matching src/world/traffic.cpp safe_site and work_barrier.hpp anchor.
// No L1 physics parameters (mass, inertia, friction, restitution, joint limits) live here.
export const mapTrafficSiteRules = Object.freeze({
  minRouteLength: 25,
  minWorkHalfWidth: 4.72,
  curbInset: 1.12,
  minWorkBypass: 3.6,
  workEndMargin: 59,
  workApproach: 42,
  workRecovery: 25,
  workStraightDot: 0.99,
  workSampleStep: 3.5,
  workSeparation: 145,
  coneCount: 4,
  coneSpacing: 3.8,
  coneTaper: 0.28,
  barrierLead: 10,
});
export const cycleBridgeStyle = Object.freeze({
  halfWidth: 1.85, rampLength: 49, height: 5.58,
  steel: '#365c59', concrete: '#b9bcaf', deck: '#ba9e82', accent: '#dca776',
});
export const streetTreeBedStyle = Object.freeze({
  width: 1.38, length: 2.36, rim: '#cabca4', soil: '#725a46', planting: '#607d50',
});
const fullTurn = Math.PI * 2;

export const mapAuthoringLimits = Object.freeze({
  bytes: 16 * 1024 * 1024,
  installedBytes: 1024 * 1024 * 1024,
  installedRevisions: 1000,
  mapCoordinate: 64_000,
  minMapSpan: 20,
  maxAngle: fullTurn,
  terrainHeight: 10_000,
  terrainGrid: 513,
  roads: 1024,
  roadNodes: 2048,
  // Cap the actual work expanded by street() and joinTrack(), even if
  // hundreds of short declarations refer to the same long road.
  totalRoadNodes: 65_536,
  roadMeters: 200_000,
  minRoadNodeSeparation: 1,
  minRoadHalfWidth: 1.5,
  maxRoadHalfWidth: 12,
  courses: 256,
  sections: 128,
  gates: 1024,
  totalCourseMeters: 160_000,
  totalSections: 4096,
  totalGates: 16_384,
  assets: 20_000,
  resetPoints: 512,
  hazardRegions: 512,
  minHazardSpan: 0.5,
  courierSites: 512,
  trafficRoutes: 512,
  trafficWorks: 256,
  trafficVehicleKinds: 8,
  label: 96,
  description: 160,
  minGateHalfWidth: 1,
  maxGateHalfWidth: 12,
  defaultGateHalfWidth: 3,
  id: 48,
  revision: 64,
  sectionConnection: 0.5,
  minCourseLength: 25,
  maxCourseLength: 100_000,
  minGateSpacing: 5,
});

export const mapTerrainAppearance = Object.freeze({ ground: '#8d9b75', paved: '#4d585d', gravel: '#827766', water: '#6caa99' });
export const mapColliderMargin = 0.24;

export const barrierDefaults = Object.freeze({ yaw: 0, kind: 'works' });
export const quarryBlockStyle = Object.freeze({
  bevelFraction: .16,
  groundInset: .12,
  wall: '#ab9f8d',
  bevel: '#c2b6a2',
  top: '#d3c6af',
});
export const masonryArchStyle = Object.freeze({
  groundInset: 0.25,
  base: '#6d685f',
  wall: '#9b9588',
  pier: '#aba496',
  paving: '#867f73',
  joint: '#605d54',
  voussoir: '#b8b1a4',
  coping: '#c5bfb2',
  soffit: '#4b4843',
  recess: '#3a3834',
});
export const stoneParapetStyle = Object.freeze({
  groundInset: 0.22,
  base: '#6d685f',
  wall: '#8f8b80',
  panel: '#747369',
  drip: '#65645e',
  pier: '#aba496',
  coping: '#c5bfb2',
  bevel: 0.14,
});
export const colonialHouseStyle = Object.freeze({
  hall: Object.freeze({ minWidth: 12, minDepth: 7, minWall: 4.4 }),
  plinth: '#6e695f',
  quoin: '#c8c0b0',
  trim: '#ddd4c0',
  glass: '#475e66',
  fanlight: '#31525c',
  shutter: '#385654',
  slate: '#4b565c',
  slateDark: '#364149',
  sill: '#b5ab98',
  roof: '#8f4b39',
  roofDark: '#6c3629',
  eaves: '#3f352e',
  ridge: '#b6a893',
  walls: Object.freeze({ brick: '#a45f4b', ochre: '#c7a772', stone: '#a6a092' }),
});
export const cliffOutcropStyle = Object.freeze({
  base: '#4f4b45',
  shadow: '#6c675e',
  mid: '#7d776d',
  top: '#959085',
  moss: '#78865c',
});
export const trailArchStyle = Object.freeze({
  plinth: '#7c766b',
  timber: '#5a4332',
  sign: '#3c6055',
  roof: '#486354',
  roofDark: '#395144',
});
export const roadChevronStyle = Object.freeze({
  post: '#2c3235',
  board: '#262e31',
  chevron: '#e8b44c',
  chevronBack: '#d8a33e',
});
export const valveTowerStyle = Object.freeze({
  plinth: '#69655c',
  masonry: '#9a9386',
  rib: '#aba496',
  recess: '#343a3d',
  cornice: '#c3bdb0',
  dome: '#4e6358',
  finial: '#3e4c44',
});
export const brickChimneyStyle = Object.freeze({
  plinth: '#6e695f',
  brick: '#9e5846',
  brickDark: '#864838',
  band: '#c8c0b0',
  flue: '#2d2a28',
});
export const timberJettyStyle = Object.freeze({
  pile: '#584434',
  beam: '#6b533f',
  plankA: '#8b7158',
  plankB: '#7d644d',
  kerb: '#5c4736',
  bollard: '#393f42',
});
export const mountainPineStyle = Object.freeze({
  trunk: '#634c3a',
  low: '#4d6f49',
  mid: '#587c4f',
  high: '#658b57',
  crown: '#739860',
});
const propPlacement = Object.freeze({
  x: { type: 'number', unit: 'm', required: true },
  z: { type: 'number', unit: 'm', required: true },
  yaw: { type: 'number', unit: 'rad', default: 0, min: -fullTurn, max: fullTurn },
});
const facadePlacement = Object.freeze({
  ...propPlacement,
  y: { type: 'number', unit: 'm', default: 0, min: 0, max: 128 },
  width: { type: 'number', unit: 'm', required: true, min: .30, max: 24 },
  height: { type: 'number', unit: 'm', required: true, min: .30, max: 24 },
  collides: { type: 'boolean', default: false, values: [false] },
});
const facadeDefinition = Object.freeze({
  since: 4, source: 'src/world/assets/architectural-frontage.js', parameters: facadePlacement,
  collision: 'Visual facade component. The origin is the bottom centre. At yaw zero the outside faces +Z.',
});
export const facadeMaterials = Object.freeze({
  frame: '#d5c3a7', glass: '#52616a', sill: '#c0ab8f', apron: '#a96850', trim: '#cb9671', wall: '#a4634b',
});
const scaledPlacement = Object.freeze({
  ...propPlacement,
  scale:{type:'number',default:1,min:.5,max:2},
  collides:{type:'boolean',default:false},
});
/** @param {string} name @param {string} emitter @param {string} description @param {string} collision */
function industrialAsset(name,emitter,description,collision) {
  return Object.freeze({
    name,emitter,description,since:8,source:'src/world/assets/industry.js',
    collision:'Decorative by default. With collides enabled: '+collision,
    parameters:scaledPlacement,
  });
}
export const mapAssetDefinitions = Object.freeze({
  'cycle-shelter': Object.freeze({
    since:9, name:'Bicycle parking shelter', emitter:'emitCycleShelter', source:'src/world/assets/street-furniture.js',
    description:'A 6.87 × 2.83 m metal roof and six bicycles. Approach from local +Z.',
    collision:'Decorative by default. The occupied 6.4 × 2.12 m rack blocks riders when enabled.',
    parameters:scaledPlacement,
  }),
  'campus-arcade': Object.freeze({
    since:9, name:'Campus sun gallery', emitter:'emitCampusArcade', source:'src/world/assets/campus-architecture.js',
    description:'A 12 × 5.35 m slatted canopy. Join flat sections along local X.',
    collision:'Decorative by default. Six separate column feet when enabled. Keep the centre lane open.',
    parameters:scaledPlacement,
  }),
  'rock-bench': industrialAsset('Stepped rock cut','emitRockBench',
    'A stratified 24 × 9 m face with ledges and a turf cap, front facing +Z.','Full rectangular base.'),
  'transfer-plant': industrialAsset('Conveyor and silos','emitTransferPlant',
    'A 51 × 19 m processing platform with an inclined belt and three bins.','Full platform footprint.'),
  'portal-crane': industrialAsset('Portal crane','emitPortalCrane',
    'Quayside gantry with lifting cables and a suspended load.','Four separate support pads. Keep the centre open.'),
  'sawtooth-hall': industrialAsset('Sawtooth factory','emitSawtoothHall',
    'Five glazed north-light bays on a 25.3 × 12.35 m brick plinth.','Full plinth footprint.'),
  'lock-gate': industrialAsset('Canal lock gate','emitLockGate',
    'Two mitred leaves meeting at the origin. Align the terrain with water level.','Two leaves, their extended balance beams and both hinge posts.'),
  'colonial-house': Object.freeze({
    since: 7, name: 'Hong Kong colonial building', emitter: 'emitColonialHouse', source: 'src/world/assets/mountain-scenery.js',
    description: 'Edwardian villa with shutters and a hipped roof. Brick buildings at least 12 m wide, 7 m deep and 4.4 m to the eaves form a gabled waterworks hall with arched windows.',
    collision: 'The rectangular building footprint blocks the rider.',
    parameters: Object.freeze({
      ...propPlacement,
      width: { type: 'number', unit: 'm', required: true, min: 6, max: 20 },
      depth: { type: 'number', unit: 'm', required: true, min: 5, max: 14 },
      height: { type: 'number', unit: 'm', default: 6.5, min: 4, max: 11 },
      style: { type: 'enum', values: ['brick', 'ochre', 'stone'], default: 'brick' },
    }),
  }),
  'tree-grove': Object.freeze({
    since: 7, name: 'Hillside tree grove', emitter: 'emitTreeGrove', source: 'src/world/assets/mountain-scenery.js',
    description: 'Cluster of 3 to 7 South China broadleaf hillside trees grounded individually to the slope.',
    collision: 'Individual tree trunks block the rider while canopies stay clear overhead.',
    parameters: Object.freeze({
      ...propPlacement,
      radius: { type: 'number', unit: 'm', default: 7, min: 3, max: 14 },
      height: { type: 'number', unit: 'm', default: 6.5, min: 4, max: 11 },
      density: { type: 'number', default: 5, min: 3, max: 7 },
    }),
  }),
  'cliff-outcrop': Object.freeze({
    since: 7, name: 'Sculpted granite cliff outcrop', emitter: 'emitCliffOutcrop', source: 'src/world/assets/mountain-scenery.js',
    description: 'Multi-faceted granite crag formation embedded into mountain slopes.',
    collision: 'When collides is true, registers a solid rectangular footprint matching the crag.',
    parameters: Object.freeze({
      ...propPlacement,
      width: { type: 'number', unit: 'm', required: true, min: 3, max: 24 },
      depth: { type: 'number', unit: 'm', required: true, min: 2.5, max: 18 },
      height: { type: 'number', unit: 'm', required: true, min: 2, max: 16 },
      collides: { type: 'boolean', default: true },
    }),
  }),
  'coastal-palm': Object.freeze({
    since: 7, name: 'Subtropical coastal palm', emitter: 'emitCoastalPalm', source: 'src/world/assets/mountain-scenery.js',
    description: 'Curved Hong Kong waterfront palm with arched V-fold fronds.',
    collision: 'A narrow trunk footprint blocks the rider.',
    parameters: Object.freeze({
      ...propPlacement,
      height: { type: 'number', unit: 'm', default: 6.5, min: 4, max: 10 },
    }),
  }),
  'trail-arch': Object.freeze({
    since: 7, name: 'Country park trail archway', emitter: 'emitTrailArch', source: 'src/world/assets/mountain-scenery.js',
    description: 'Twin-column timber and granite trailhead arch with pitched tiled roof and open ride-through center.',
    collision: 'The two outer columns block the rider while the center lane stays open.',
    parameters: Object.freeze({
      ...propPlacement,
      width: { type: 'number', unit: 'm', default: 7.2, min: 5.5, max: 10 },
      height: { type: 'number', unit: 'm', default: 4.6, min: 3.8, max: 5.5 },
    }),
  }),
  'road-chevron': Object.freeze({
    since: 7, name: 'Corner apex chevron boards', emitter: 'emitRoadChevron', source: 'src/world/assets/mountain-scenery.js',
    description: 'Row of high-contrast mountain-road corner chevron boards along local X.',
    collision: 'Decorative placement without a collision footprint.',
    parameters: Object.freeze({
      ...propPlacement,
      count: { type: 'number', default: 3, min: 1, max: 5 },
      spacing: { type: 'number', unit: 'm', default: 2.4, min: 1.6, max: 4 },
    }),
  }),
  'hillside-tree': Object.freeze({
    since: 7, name: 'Hillside broadleaf tree', emitter: 'emitMountainTree', source: 'src/world/assets/trees.js',
    description: 'Forked South China broadleaf hillside tree with layered sculpted canopy.',
    collision: 'A narrow trunk footprint blocks the rider while leaving the canopy open overhead.',
    parameters: Object.freeze({
      ...propPlacement,
      height: { type: 'number', unit: 'm', default: 5.5, min: 2.5, max: 11 },
    }),
  }),
  'masonry-arch': Object.freeze({
    since: 7, name: 'Granite masonry arch wall', emitter: 'emitMasonryArch', source: 'src/world/assets/masonry-arch.js',
    description: 'Multi-bay granite arched viaduct or reservoir dam wall along local X with buttress piers and coping.',
    collision: 'When collides is true, registers a solid rectangular footprint matching width, depth, yaw, and height.',
    parameters: Object.freeze({
      ...propPlacement,
      width: { type: 'number', unit: 'm', required: true, min: 4, max: 32 },
      depth: { type: 'number', unit: 'm', default: 3.2, min: 1.4, max: 8 },
      height: { type: 'number', unit: 'm', required: true, min: 3, max: 18 },
      bays: { type: 'number', default: 3, min: 1, max: 8 },
      collides: { type: 'boolean', default: true },
    }),
  }),
  'stone-parapet': Object.freeze({
    since: 7, name: 'Granite parapet wall', emitter: 'emitStoneParapet', source: 'src/world/assets/masonry-arch.js',
    description: 'Low granite dam parapet or hillside retaining wall along local X with pilasters and chamfered coping.',
    collision: 'When collides is true, registers a solid rectangular footprint matching width, depth, yaw, and height.',
    parameters: Object.freeze({
      ...propPlacement,
      width: { type: 'number', unit: 'm', required: true, min: 2, max: 48 },
      depth: { type: 'number', unit: 'm', default: 0.7, min: 0.4, max: 2.4 },
      height: { type: 'number', unit: 'm', default: 1.15, min: 0.6, max: 4.5 },
      collides: { type: 'boolean', default: true },
    }),
  }),
  'flowering-tree': Object.freeze({
    since: 6, name: 'Flowering orchid tree', emitter: 'emitFloweringTree', source: 'src/world/assets/trees.js',
    description: 'Five spreading branches with pink blossom clusters. The trunk blocks the rider.',
    collision: 'A narrow trunk footprint leaves the area under the canopy open.', parameters: propPlacement,
  }),
  'reed-clump': Object.freeze({
    since: 6, name: 'Waterside reeds', emitter: 'emitReedClump', source: 'src/world/assets/trees.js',
    description: 'A small patch of rushes and seed heads. Place at the waterline or on a damp bank.',
    collision: 'Decorative vegetation.', parameters: propPlacement,
  }),
  'park-pavilion': Object.freeze({
    since: 6, name: 'Hexagonal park pavilion', emitter: 'emitParkPavilion', source: 'src/world/assets/park-pavilion.js',
    description: 'Open timber pavilion with a swept tile roof. Place its centre on level ground with at least 4.65 m of roof clearance on every side.',
    collision: 'Six column bases block the rider. The interior and entrances are open.', parameters: propPlacement,
  }),
  'street-frontage': Object.freeze({...facadeDefinition,since:5,source:'src/world/assets/frontage-course.js',
    name:'Masonry window courses',emitter:'emitFrontageCourse',
    description:'A street wall with glazed window bays. Masonry finish and steel ribbon finish share the same placement.',
    parameters:Object.freeze({...facadePlacement,finish:{type:'enum',default:'brick',values:['brick','stone','steel']}})}),
  'boundary-rail': Object.freeze({since:5,name:'Stone and iron perimeter rail',emitter:'emitBoundaryRail',source:'src/world/assets/rail-fence.js',
    description:'A low stone kerb, square iron posts and two rails along local X. Adjacent runs may meet at either endpoint.',
    collision:'The entire rail span blocks the rider.',parameters:Object.freeze({...propPlacement,
      width:{type:'number',unit:'m',required:true,min:.5,max:64},collides:{type:'boolean',default:true,values:[true]}})}),
  'sash-window': Object.freeze({...facadeDefinition, name:'Sash window', emitter:'emitSashWindow',
    description:'Stone sill and two glazed sashes. Height above terrain is given by y.'}),
  'canted-bay': Object.freeze({...facadeDefinition, name:'Canted window bay', emitter:'emitCantedBay',
    description:'Three glazed faces with an apron and cornice. Projects one fifth of the width, up to 1.5 m.'}),
  'stepped-gable': Object.freeze({...facadeDefinition, name:'Stepped gable', emitter:'emitSteppedGable',
    description:'A stepped masonry parapet with a pediment, coping and attic light.'}),
  'campus-portal': Object.freeze({
    since: 3, name: 'Campus entry portal', emitter: 'emitCampusPortal', source: 'src/world/assets/street-furniture.js',
    description: 'Twin stone piers and a green entry header. The opening follows local Z.',
    collision: 'The two piers block the rider. The center stays open.',
    parameters: propPlacement,
  }),
  'cycle-footbridge': Object.freeze({
    since: 3, name: 'Cycle footbridge', emitter: 'emitCycleFootbridge', source: 'src/world/assets/cycle-footbridge.js',
    description: 'A raised crossing along local X. Both rideable ramps descend 49 m toward local +Z. Span is measured between the ramp centers.',
    collision: 'Riders can cross on the upper deck or pass below. Bridge piers block ground traffic.',
    parameters: Object.freeze({...propPlacement, span: { type: 'number', unit: 'm', default: 32, min: 12, max: 48 }}),
  }),
  'tree-planter': Object.freeze({
    since: 3, name: 'Street tree planter', emitter: 'emitStreetTreeBed', source: 'src/world/assets/street-furniture.js',
    description: 'A planted 2.36 m stone-edged tree bed. Its long axis follows local X. Includes a small street tree in author maps.',
    collision: 'The planted bed blocks ground traffic within its rim.',
    parameters: propPlacement,
  }),
  barrier: Object.freeze({
    since: 1,
    name: 'Construction barrier',
    emitter: 'emitBarrier',
    source: 'src/world/assets/barriers.js',
    description: 'Striped roadworks barrier or lower clearance barrier. At zero yaw its width lies on X. Positive yaw turns its +X end toward −Z.',
    collision: 'When collides is true, the same width and yaw register a footprint that blocks riders.',
    parameters: Object.freeze({
      x: { type: 'number', unit: 'm', required: true },
      z: { type: 'number', unit: 'm', required: true },
      width: { type: 'number', unit: 'm', required: true, min: 0.6, max: 14 },
      yaw: { type: 'number', unit: 'rad', default: barrierDefaults.yaw, min: -fullTurn, max: fullTurn },
      kind: { type: 'enum', values: ['works', 'clearance'], default: barrierDefaults.kind },
      collides: { type: 'boolean', default: false },
    }),
  }),
  'quarry-block': Object.freeze({
    since: 2,
    name: 'Cut quarry block',
    emitter: 'emitQuarryBlock',
    source: 'src/world/assets/quarry-block.js',
    description: 'A pale cut-stone block with bevelled upper edges. At zero yaw its width lies on X and its depth on Z.',
    collision: 'With collides enabled, riders are blocked by the rectangular footprint at the specified size, yaw and height.',
    parameters: Object.freeze({
      x: { type: 'number', unit: 'm', required: true },
      z: { type: 'number', unit: 'm', required: true },
      width: { type: 'number', unit: 'm', required: true, min: 0.4, max: 8 },
      depth: { type: 'number', unit: 'm', required: true, min: 0.4, max: 6 },
      height: { type: 'number', unit: 'm', required: true, min: 0.25, max: 3 },
      yaw: { type: 'number', unit: 'rad', default: 0, min: -fullTurn, max: fullTurn },
      collides: { type: 'boolean', default: false },
    }),
  }),
  'park-bench': Object.freeze({
    since: 2,
    name: 'Park bench',
    emitter: 'emitParkBench',
    source: 'src/world/assets/street-furniture.js',
    description: 'A wooden bench with three backrest slats. At zero yaw the seat faces +Z.',
    collision: 'Decorative placement without a collision footprint.',
    parameters: propPlacement,
  }),
  'street-lamp': Object.freeze({
    since: 2,
    name: 'Street lamp',
    emitter: 'emitStreetLamp',
    source: 'src/world/assets/lamps.js',
    description: 'A curved-arm street lamp. At zero yaw the arm points along +X.',
    collision: 'Decorative placement without a collision footprint.',
    parameters: propPlacement,
  }),
  'valve-tower': Object.freeze({
    since: 7,
    name: 'Dam sluice valve tower',
    emitter: 'emitValveTower',
    source: 'src/world/assets/mountain-scenery.js',
    description: 'Octagonal granite reservoir valve tower with flared base, arched openings and conical slate-green roof.',
    collision: 'Registers a square granite tower footprint that blocks the rider.',
    parameters: Object.freeze({
      ...propPlacement,
      height: { type: 'number', unit: 'm', default: 7.5, min: 4, max: 12 },
      radius: { type: 'number', unit: 'm', default: 2.0, min: 1.2, max: 3.2 },
    }),
  }),
  'brick-chimney': Object.freeze({
    since: 7,
    name: 'Waterworks brick chimney',
    emitter: 'emitBrickChimney',
    source: 'src/world/assets/mountain-scenery.js',
    description: 'Square tapered pumping station chimney with arched vents, granite plinth and corbelled brick crown.',
    collision: 'Registers a square chimney plinth footprint that blocks the rider.',
    parameters: Object.freeze({
      ...propPlacement,
      height: { type: 'number', unit: 'm', default: 14, min: 8, max: 22 },
      width: { type: 'number', unit: 'm', default: 2.2, min: 1.4, max: 3.2 },
    }),
  }),
  'timber-jetty': Object.freeze({
    since: 7,
    name: 'Waterside timber jetty',
    emitter: 'emitTimberJetty',
    source: 'src/world/assets/mountain-scenery.js',
    description: 'Timber-pile reservoir pier extending along local +Z with planked deck, kerbs and mooring bollards.',
    collision: 'Decorative by default; set collides: true to register a pier deck footprint.',
    parameters: Object.freeze({
      ...propPlacement,
      length: { type: 'number', unit: 'm', default: 12, min: 6, max: 22 },
      width: { type: 'number', unit: 'm', default: 3.2, min: 2.2, max: 5 },
      collides: { type: 'boolean', default: false },
    }),
  }),
  'mountain-pine': Object.freeze({
    since: 7,
    name: 'Layered mountain pine',
    emitter: 'emitMountainPine',
    source: 'src/world/assets/mountain-scenery.js',
    description: 'Layered conical subtropical mountain pine that contrasts with rounded broadleaf hillside crowns.',
    collision: 'A narrow trunk footprint blocks the rider while tiered boughs clear the roadbed.',
    parameters: Object.freeze({
      ...propPlacement,
      height: { type: 'number', unit: 'm', default: 7.5, min: 4, max: 12 },
    }),
  }),
});
