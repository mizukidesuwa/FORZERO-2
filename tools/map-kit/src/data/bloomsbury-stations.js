// @ts-check
// Street entrances from the 2026-12-15 London extract (© OpenStreetMap
// contributors, ODbL). Source nodes and façade references in BLOOMSBURY-STATIONS.md.
// Keep this module independent of the survey for travel menus and shared rules.
/** @typedef {{id:string,name:string,enName:string,doorX:number,doorZ:number,
 *   x:number,z:number,heading:number}} Station
 * The door is the surface access, not the transport stop or platform centroid.
 * Arrival is outside the doors, heading measured from +X towards +Z in radians. */

/** @type {Station[]} */
export const stations = [
  {id:'euston-square',name:'尤斯顿广场',enName:'Euston Square',doorX:-170.1,doorZ:-148.1,x:-172.2,z:-142.4,heading:1.23},
  {id:'warren-street',name:'沃伦街',enName:'Warren Street',doorX:-352.9,doorZ:-70.7,x:-349.3,z:-71.7,heading:1.19},
  {id:'goodge-street',name:'古奇街',enName:'Goodge Street',doorX:-103.1,doorZ:378.6,x:-100.1,z:376.5,heading:.985},
  {id:'russell-square',name:'罗素广场',enName:'Russell Square',doorX:607.3,doorZ:92.6,x:606.4,z:90,heading:2.78},
  {id:'euston',name:'尤斯顿',enName:'Euston',doorX:-29,doorZ:-411.6,x:-25.61,z:-406.5,heading:-.582},
  {id:'st-pancras',name:'圣潘克拉斯国际',enName:'St Pancras International',doorX:536.5,doorZ:-651,x:538,z:-647.2,heading:-.36},
  {id:'kings-cross',name:'国王十字',enName:"King's Cross",doorX:685.7,doorZ:-769,x:685.4,z:-763.4,heading:-3.1},
  {id:'kings-cross-st-pancras',name:'国王十字圣潘克拉斯',enName:"King's Cross St. Pancras",doorX:642.9,doorZ:-713,x:647.2,z:-715.7,heading:-1.83},
  {id:'great-portland-street',name:'大波特兰街',enName:'Great Portland Street',doorX:-744.6,doorZ:29.5,x:-742.6,z:29.4,heading:-1.48},
  {id:'tottenham-court-road',name:'托特纳姆宫路',enName:'Tottenham Court Road',doorX:204.5,doorZ:854.5,x:201.3,z:850.2,heading:1.97},
  {id:'holborn',name:'霍尔本',enName:'Holborn',doorX:898.2,doorZ:737.8,x:894.6,z:739.3,heading:-1.91},
  {id:'oxford-circus',name:'牛津广场',enName:'Oxford Circus',doorX:-616.9,doorZ:952.7,x:-619.1,z:951.1,heading:1.46},
  {id:'chancery-lane',name:'衡平巷',enName:'Chancery Lane',doorX:1484,doorZ:635.5,x:1482.2,z:639.2,heading:-3.005},
];

// Only the renderer is replaced. Footprints remain owned by the layout.
export const stationBlocks = new Set([
  310882263,95023723,227879539,230341556,232225105,4960746,4256246,
  15694166,260720558,303377742,80888198,628699078,42785390,
]);
