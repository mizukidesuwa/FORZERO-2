// @ts-check
// Each avenue follows one surveyed at-grade link. Paths in a choice share
// the same approach and diverge only at connected junctions.
/** @type {Record<string,import('../../../data/campus-events.js').EncounterDistrict>} */
export const districts = {
  whut:{
    sites:[
      {via:'dormS canteen',allow:['stop'],fraction:.48},
      {via:'libW poolN',allow:['works','stop'],fraction:.55},
      {via:'west canteen',allow:['stop'],fraction:.55},
      {via:'bo boE',allow:['stop','works'],fraction:.49},
      {via:'jh main',allow:['stop'],fraction:.47},
      {via:'eastGate gongMid',allow:['works','stop'],fraction:.54},
      {via:'junction corner',allow:['stop'],fraction:.55},
      {via:'luoGate luoB',allow:['works'],fraction:.53},
    ],
    trips:[
      ['liE libE libS libW canteen dormS dorm'],
      ['dorm nh west boW bo boE ridge east circle portal mouth exit turn plaza bend jh main',
        'hui dormS canteen west boW bo boE ridge east'],
      ['eastClass teach4 eastBus youth eastSW luoGate labGate southLab'],
      ['eastGate main jh bend plaza turn exit mouth portal circle east boleE liE libE libS libW canteen'],
      ['jh jhWest jhN ballN inc parkN parking gate1 trackE rose'],
      ['main jh bend plaza turn exit mouth portal circle east boleE liE yue park poolN sports'],
      ['boE bo boW west nh dorm','eastBus teach4 eastClass eastPlaza eastDoor luo westBus wut horse pegW westDorm'],
    ],
    gates:[
      ['luoB luo eastDoor eastPlaza','luoB luo westBus wut horse'],
      ['xLake xSouth main jh','xLake xSouth gong eastGate'],
      ['culture south southCircle poolN','culture south southEast zhuo'],
      ['gate1 trackE rose dining','gate1 trackE rose xiyuan work'],
    ],
  },
  gdut:{
    sites:[
      {via:'eastRd outerEast',allow:['stop','works'],fraction:.58},
      {via:'outerB outerA',allow:['stop'],fraction:.55},
      {via:'outerA south',allow:['works','stop'],fraction:.54},
      {via:'westJoin park',allow:['stop'],fraction:.54},
      {via:'eastDining dormSE',allow:['stop'],fraction:.52},
      {via:'library arts',allow:['stop','works'],fraction:.53},
      {via:'arena bend',allow:['works','stop'],fraction:.56},
    ],
    // Overnight returns, morning classes, class change, lunch, afternoon,
    // sport, library closing. Simulation bands are not official timetables.
    trips:[
      ['library bookN central culture westClass tunnelS bridgeS bridgeN dormSouth dormSE eastDining'],
      ['eastTwo eastDining dormSE dormSouth bridgeN bridgeS tunnelS westClass class teach',
       'eastTwo eastDining dormSE dormSouth bridgeN bridgeS tunnelS westClass culture central bookN library'],
      ['tech csEast lab1 lab2 lab3 lab4 eastJunction square quad teach class westClass'],
      ['teach class westClass tunnelS bridgeS bridgeN dormSouth dormSE eastDining'],
      ['eastDining dormSE dormSouth bridgeN bridgeS tunnelS northSix north teach library'],
      ['library bookN central culture shore fields fork bend arena stadium'],
      ['library bookN central culture westClass tunnelS bridgeS bridgeN dormSouth dormSW dormW'],
    ],
    gates:[
      ['metro eastRd outerEast outerB','metro eastRd east eastWalk eastJunction'],
      ['outerB outerA south plaza admin','outerB outerA south outerLake outerW'],
      ['eastJoin dormGate dormW eastDining','eastJoin dormGate eastFlat eastHill'],
      ['tunnelS northSix north northQuad eastTop','tunnelS northSix north teach library'],
    ],
  },
  zzu:{
    sites:[
      {via:'fiveE tech',allow:['stop'],fraction:.55},
      {via:'sci pei',allow:['works','stop'],fraction:.56},
      {via:'pine ju',allow:['stop','works'],fraction:.52},
      {via:'liu fiveW',allow:['works','stop'],fraction:.52},
      {via:'corner seGate',allow:['works','stop'],fraction:.62},
      {via:'eastGate neGate',allow:['stop'],fraction:.45},
      {via:'avenue scienceE',allow:['works','stop'],fraction:.54},
    ],
    trips:[
      ['yu coreN eastHedgeE bank lingE jadeE shoreS peach shops heMid heFood'],
      ['songFood songN pine ju historic suiW fields eastHedgeW lingW he peach liu tech sci',
       'songFood songN pine ju historic suiW fields eastHedgeW lingW he peach liu tech fiveE'],
      ['tech sci pei towerE yu artsS qimingN yuEnd'],
      ['tech liu newBo bo heFood'],
      ['heFood bo newBo liu tech sci pei'],
      ['yu towerE pei coreS lingE lingW eastHedgeW fields volley arena basket'],
      ['yu towerE pei coreS lingE lingW he peach shops heMid heFood'],
    ],
    gates:[
      ['neGate eastGate east qiming','neGate eastGate seGate se science sci'],
      ['boEnd se science sci tech','boEnd se science sci pei towerE'],
      ['lingE coreS pei peiEast qimingS peiEnd','lingE coreS pei towerE yu'],
    ],
  },
};
