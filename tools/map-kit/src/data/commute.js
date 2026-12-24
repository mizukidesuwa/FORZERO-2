// @ts-check
/** Travel in metres and seconds. Lane offsets are measured from the path centre. */
export const commuteRules=Object.freeze({
  motorRender:{detailDistance:60,fadeDistance:184,drawDistance:226},
  cycleRender:{detailDistance:38,fadeDistance:164,drawDistance:204},
  entryGrace:5.5,entryFade:1.65,transitionRange:244,transitionSeconds:1,
  bucketSeconds:.5,cellSize:64,guard:24,near:10,fade:18,reentry:42,collisionOpacity:.7,
  pitch:3.5,bendScale:.45,stopSeconds:4,brakingDistance:18,spawnRadius:31,sight:110,sightDot:.66,
  pedalMeters:2,groupSpacing:8,spacingJitter:.14,
  cycleLane:.71,motorLane:.35,
  shapes:{
    bike:{paint:'#d3523c',halfL:.94,halfW:.34,height:1.84,speed:4.9},
    shared:{paint:'#3e79a6',halfL:.94,halfW:.34,height:1.84,speed:4.3},
    ebike:{paint:'#448772',halfL:.94,halfW:.37,height:1.84,speed:6.25},
    shuttle:{paint:'#369781',halfL:1.92,halfW:.76,height:1.88,speed:6},
    car:{paint:'#d3c8ae',halfL:2,halfW:.84,height:1.5,speed:8.2},
    service:{paint:'#d99144',halfL:1.36,halfW:.72,height:1.65,speed:4.4},
  },
});
/** City lanes share a speed to maintain headway. Campus shuttles have their own timetable.
 * @param {string} campus @param {number} base Metres per second. @returns {number} */
export function motorTrafficSpeed(campus,base) {
  return campus==='whut'?base*1.15:base;
}
// Local campus day. A race stores the concrete density and seed.
export const commuteSchedule=Object.freeze([
  [0,'sparse'],[390,'standard'],[450,'rush'],[540,'standard'],
  [690,'rush'],[780,'standard'],[1020,'rush'],[1140,'standard'],[1320,'sparse'],
]);

/** @param {number} minute @returns {'sparse'|'standard'|'rush'} */
export function trafficAtMinute(minute) {
  for(let i=commuteSchedule.length-1;i>=0;i--) {
    const [start,mode]=commuteSchedule[i];
    if(minute>=Number(start)) return mode==='rush'||mode==='standard'?mode:'sparse';
  }
  return 'sparse';
}

// Fractions travelling in the authored direction, only in the optional WHUT
// day. Thin less busy links without exceeding their normal rush count.
/** @type {Readonly<Record<string,number[][]>>} */
const whutFlows=Object.freeze({
  dorm:[[.78,1],[.21,.85],[.16,1]],
  wen:[[.33,.76],[.84,1],[.72,.9]],
  westBus:[[.8,1],[.24,1],[.22,.72]],
  eastGate:[[.8,1],[.15,.86],[.23,.74]],
  boE:[[.34,.79],[.78,1],[.85,1]],
});
/** @param {number} minute */
export function schoolRush(minute) {
  if(minute>=390&&minute<540)return 1;
  if(minute>=690&&minute<780)return 2;
  return minute>=1020?3:0;
}
/** @param {string|number} via @param {number} period */
export function schoolFlow(via,period) {
  return typeof via==='string'?whutFlows[via.split(' ')[0]]?.[period-1]:undefined;
}

/** @typedef {keyof typeof commuteRules.shapes} VehicleKind */
/** @typedef {{via:string|number,kind:VehicleKind,counts:[number,number,number],stop?:number,lane?:number,oneWay?:boolean}} Line */
/** @type {Record<string,Line[]>} */
export const commuteLines={
  whut:[
    {via:'nh west boW bo boE ridge east circle portal mouth exit turn plaza bend jh main eastGate',kind:'shuttle',counts:[1,2,3],stop:.81},
    {via:'dorm nh west boW bo boE ridge east circle portal mouth exit turn plaza bend jh main',kind:'bike',counts:[3,6,11]},
    {via:'wen liE libE libS libW canteen dormS hui',kind:'ebike',counts:[2,5,9]},
    {via:'jh jhWest jhN ballN inc parkN parking gate1 trackE rose dining pegW horse wut westBus',kind:'shuttle',counts:[1,2,3],stop:.72},
    {via:'westBus luo eastDoor eastPlaza eastClass teach4 eastBus youth eastGym field fieldS',kind:'shared',counts:[3,5,9]},
    {via:'westDorm pegW horse wut westBus luo eastDoor eastPlaza eastClass teach4 eastBus',kind:'shuttle',counts:[1,1,2],stop:.39},
    {via:'eastGate northB north court jhN jhWest jh main',kind:'ebike',counts:[2,4,8]},
    {via:'shop mall mallGate corner junction ding culture south southEast',kind:'car',counts:[2,4,6]},
    {via:'boE bookE libE liE yue park southCircle south',kind:'bike',counts:[1,3,5]},
  ],
  gdut:[
    {via:'south plaza admin complex southArts arts library teach north midGate',kind:'bike',counts:[3,6,10]},
    {via:'midGate north teach library arts southArts complex admin plaza gateSide approach southTurn tech',kind:'shuttle',counts:[1,3,4],stop:.35},
    {via:'cricket oval stadium arena bend fork fields shore culture central bookN library square eastJunction eastWalk east',kind:'shared',counts:[3,6,12]},
    {via:'westIn westClub westDining westCentre westOut',kind:'ebike',counts:[2,4,8]},
    {via:'dormGate dormW eastDining dormSE dormSouth bridgeN bridgeS tunnelS westClass culture',kind:'shared',counts:[2,5,10]},
    {via:'dormSW dormSouth bridgeN bridgeS tunnelS northSix north northQuad eastTop',kind:'ebike',counts:[1,4,7],lane:1.28},
    {via:'westClass class teach quad eastClass',kind:'bike',counts:[1,3,6]},
    {via:'tech arch1 arch2 arch3 arch4 east',kind:'service',counts:[1,2,3]},
    {via:'southTurn csEast lab1 lab2 lab3 lab4 eastJunction',kind:'car',counts:[1,3,4]},
    {via:'admin cs csEast tech',kind:'shared',counts:[1,3,6]},
    {via:'forest westLake trackS fork tennis trackE sportsE',kind:'bike',counts:[1,3,7]},
    {via:'complex lab1 arch1 studio1',kind:'ebike',counts:[1,3,5]},
  ],
  zzu:[
    {via:'southL fiveW liu peach he lingW eastHedgeW fields suiW historic ju pine',kind:'shared',counts:[4,9,17]},
    {via:'southR fiveE tech sci pei towerE yu wen curve hou med medHall',kind:'bike',counts:[4,10,18]},
    {via:'south southR fiveE tech sci pei towerE yu wen curve hou med renE renW pine',kind:'shuttle',counts:[2,5,7],stop:.52},
    {via:'pine ju historic suiW fields eastHedgeW lingW he peach liu fiveW centre fiveE',kind:'car',counts:[1,4,6]},
    {via:'westBo bo newBo liu tech boEast boEnd',kind:'ebike',counts:[2,5,9]},
    {via:'westTing juN songSouth ju hill hou house ne neGate',kind:'bike',counts:[2,5,10]},
    {via:'nw songFood songN pine renW renE med medEast autumn',kind:'ebike',counts:[2,5,9]},
    {via:'renW northSports hospitalW north',kind:'shared',counts:[1,3,6]},
    {via:'southWest qingji southL south southR garden southEast',kind:'ebike',counts:[2,4,8]},
    {via:'pool canteen liuLane sport fiveW centre fiveE mech studios spring',kind:'bike',counts:[2,5,9]},
    {via:'southEast spring boEnd se peiEnd east yuEnd arts ne autumn riverNE',kind:'shuttle',counts:[1,4,6],stop:.43},
    {via:'liuLane liuMid newBo heMid heN',kind:'shared',counts:[1,3,7]},
    {via:'eastHedgeE coreN yu artsS qimingN yuEnd',kind:'service',counts:[1,2,3]},
    {via:'lingE coreS pei peiEast qimingS peiEnd',kind:'bike',counts:[1,3,6]},
    {via:'arts artsN wen shoreN shoreNW suiE eastHedgeE bank lingE jadeE shoreS sci',kind:'shared',counts:[2,5,10]},
    {via:'westHe heFood heMid shops peach shoreS',kind:'ebike',counts:[1,3,5]},
  ],
  szu:[
    {via:0,kind:'bike',counts:[2,5,8]},{via:1,kind:'shared',counts:[2,5,9]},
    {via:2,kind:'ebike',counts:[2,4,7]},{via:3,kind:'shared',counts:[1,2,4]},
    {via:4,kind:'bike',counts:[2,4,7]},{via:5,kind:'shared',counts:[1,3,6]},
    {via:6,kind:'ebike',counts:[1,2,4]},{via:7,kind:'bike',counts:[1,2,4]},
    {via:13,kind:'shared',counts:[1,3,5]},
  ],
  ucl:[
    {via:0,kind:'bike',counts:[2,5,10],lane:4.4},{via:1,kind:'shared',counts:[1,3,6],lane:3.5},
    {via:3,kind:'bike',counts:[2,5,10],lane:5.7},{via:7,kind:'bike',counts:[1,3,6],lane:3.8},
    {via:10,kind:'shared',counts:[1,3,6],lane:3.6},{via:14,kind:'bike',counts:[1,2,4]},
  ],
  shunde:[{via:0,kind:'bike',counts:[2,5,8],lane:2.95}],
  shunde2:[{via:0,kind:'bike',counts:[5,12,20],lane:1.32}],
};
