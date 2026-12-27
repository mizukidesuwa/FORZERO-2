// @ts-check
// Survey parcels in the university precinct. Design dimensions are metres.
// Pitch, floors above the entrance course, masonry and trim are specified
// independently of the footprint and collision export. Short returns share
// their parent's courses. Existing entrance models still own their doors.
/** @typedef {{title:string,kind:string,pitch:number,floors:number,body:string,trim:string,
 * street:string,roof?:number}} College */
/** @type {Map<number,College>} */
export const colleges=new Map();
/** @param {number} id @param {string} title @param {string} kind @param {number} pitch
 * @param {number} floors @param {string} body @param {string} trim @param {string} street
 * @param {number} [roof] */
function register(id,title,kind,pitch,floors,body,trim,street,roof){
  if(colleges.has(id))throw new Error('Duplicate university parcel '+id);
  colleges.set(id,{title,kind,pitch,floors,body,trim,street,roof});
}

const portland='#e9deca',buff='#c6b49a',grey='#bfb6a6',steel='#416273',red='#9b5441';
register(40269405,'Kathleen Lonsdale','brick',2.83,4,'#a24e3d',portland,'Gower Place',19.2);
register(40205767,'25 Gordon Street','grid',2.46,6,'#a2917c',grey,'Gordon Street');
register(847530492,'Physics','brick',2.86,3,'#914536',portland,'Gordon Street');
register(50059831,'Nanotechnology','fins',1.89,4,'#567182','#d8dedd','Gordon Street');
register(40205764,'','grid',2.62,4,'#997458','#dacdb6','Gordon Street');
register(90016554,'Biochemical Eng.','fins',2.11,4,steel,grey,'');
register(681098584,'Bernard Katz','grid',2.51,5,'#ac9b83',portland,'',21);
register(27703112,'Andrew Huxley','fins',2.42,3,'#668492',steel,'');
register(848060317,'Learning Hub','fins',1.87,1,'#645849','#af805d','',7.8);
register(27702997,'Anatomy','classic',3.03,3,'#cfbca5',portland,'Gower Street');
register(875290551,'MRC','grid',2.85,3,'#8e6a54',buff,'');
register(27703147,'Medical Sciences','brick',2.62,3,'#a74d36',portland,'');
register(27703173,'Foster Court','brick',2.77,3,'#9c5039','#dcc7a3','Malet Place');
register(40205769,'Medawar','grid',3.26,4,'#a3896b','#cec4ab','');
register(27703085,'','brick',2.16,3,'#966147','#dbbc93','');
register(27702973,'Darwin Building','classic',2.87,4,'#cdbfa9',portland,'Gower Street',20.4);
register(224890389,"Dr Williams’s Library",'brick',2.35,5,'#864838',buff,'Gordon Square');
register(224890376,'Henry Morley','brick',2.47,3,'#95432f',buff,'');
register(849005554,'','brick',2.96,4,'#984d36',grey,'');
register(557821196,'The Cloisters','cloister',2.33,3,'#b79c78','#e6d2aa','Gordon Square');
register(27703019,'','fins',1.75,7,'#4c6d7c','#aec4c7','');
register(802236338,'Roberts Building','grid',2.83,10,'#cfbea1','#f1e4c9','Malet Place');
register(497522136,'William Penn House','brick',2.44,3,'#8b5142',buff,'Byng Place');
register(40253190,'SSEES','fins',2.18,4,'#658089','#b57c5a','Taviton Street');
register(40253191,'Anthropology','brick',2.75,3,'#a96447',portland,'');
register(40253189,'Gordon House','classic',2.73,3,'#c1ae91',portland,'Gordon Street');
register(51517614,'Rubin Building','grid',2.35,4,'#926d51',grey,'');
register(40269407,'','grid',2.57,4,'#95684f',grey,'');
register(1107194844,'Warburg Institute','classic',2.64,4,'#b49773',portland,'Woburn Square',18.7);
register(28032242,'Student Central','grid',3.22,4,'#8b553f','#ddc9ae','Malet Street',19.1);
register(802240716,'Clore Management','fins',2.61,4,'#688799',grey,'Torrington Square');
register(40770437,'Birkbeck','classic',2.48,4,'#a08970',buff,'Malet Street');
register(28006263,'Birkbeck','brick',2.97,5,'#90543f','#dfceb1','Malet Street',23.7);
register(875554592,'SOAS','soas',2.94,4,'#c2ae91',portland,'Thornhaugh Street',20.7);
register(161195701,'Brunei Gallery','brick',3.37,3,'#a56347','#e1cfac','Thornhaugh Street');
register(32984618,'SOAS Languages','classic',2.29,3,'#cbb493',portland,'Russell Square');
register(413975405,'LSHTM','classic',2.64,5,'#d2c6ae',portland,'Malet Street',22.4);
register(97237896,'Stewart House','classic',2.53,4,'#cbbda5',portland,'Russell Square',19.7);
register(-11948662,'Senate House','senate',2.42,4,'#e0d6c3','#f3e9d7','Malet Street');
register(51517608,'IOE','lasdun',1.62,5,'#806b57','#cfc7b9','Bedford Way',23.65);
register(868884091,'26 Bedford Way','lasdun',1.62,5,'#806b57','#cfc7b9','Bedford Way',23.65);
register(868884094,'IALS','lasdun',1.62,5,'#806b57','#cfc7b9','Bedford Way',23.65);
register(863409196,'Cruciform Building','cruciform',3.27,4,'#ac5038','#ebd8b0','Gower Street');
register(40269406,'Lewis Building','union',2.72,3,'#96513e','#d7bb91','Gower Street',16.4);
register(413975404,'Dilke House','classic',2.75,4,'#ab7053',portland,'Malet Street');
register(51517613,'Passfield Hall','brick',2.42,3,'#a68a6a',portland,'Endsleigh Place');
register(28270162,'UCL School of Pharmacy','classic',2.94,4,'#b78462',portland,'Brunswick Square',20.9);
register(1527797910,'Ian Baker House','grid',2.38,5,'#9e6449','#d4c2a4','Maple Street');
register(1527797911,'Ramsay Hall','brick',2.68,5,'#895441','#dbba97','Maple Street');
register(258952140,'Birkbeck','brick',2.5,3,'#94543b',buff,'');
register(847530475,'','grid',2.4,3,'#ad9179',grey,'');
register(868435456,'','classic',2.5,2,buff,portland,'');
register(868435454,'','classic',2.5,2,buff,portland,'');
register(75302749,'Garden Room','pavilion',2.04,1,'#496651',buff,'Russell Square',5.4);

// Subsidiary ranges and houses sharing a street composition, including
// unnamed fragments split off by the through arches.
for(const id of [90016556,845163822,847930398,849005555,849005558,875290549,875290550,
  591527747,591527748,591527749,748992329,877703027,161198499,413975406,413975407,-11814819])
  register(id,'','brick',2.69,3,red,buff,'');
for(const [street,ids] of /** @type {[string,number[]][]} */ ([
  ['Gower Street',[48161698,131667333,42112151,42112147,42112146,42112145,42112144,42112143,42112142,42112138]],
  ['Gordon Square',[557825734,557825735,557825736,557825737,557825738,557825739,557825740,557825741,
    557825742,557825743,557825744,557814835,557814834,557814833,557814831,557814832,557814837,
    557814844,557814845,557814846,557814847,557814848,557814862,90256339,497522137]],
  ['Woburn Square',[51517611,557814878,557814879,557814880,557814881,557814882,557814883,
    557814884,557814886,557814890,802240712,802240713,802240714,
    802240715,1361142036,1361142037,1361142038,1361142039,1361142040]],
  ['Torrington Square',[877530055,802240705,802240706,802240707,802240708,802240709,802240710]],
  ['Russell Square',[32983820,557159381,97237912,557159382,97237914,557159468]],
  ['Endsleigh Street',[40253192,40253193,845141128]],
  ['Chenies Mews',[748992330,748992331]],
  ['Gower Street',[42112565,422540673,422540669,422540666,878033663,878033670,422540667,422540674]],
])){
  ids.forEach((id,i)=>register(id,'','row',2.33,3,['#92735b','#a48465','#916b53','#88664c'][i%4],portland,street));
}

// Small addresses set into existing terraces. Keep the residential door
// and fanlight, with a plaque rather than a full-width shop fascia.
/** @type {Map<number,string>} */
export const houseNames=new Map([
  [557825738,'Science & Technology Studies'],[557825741,'Philosophy'],
  [557814832,'Birkbeck School of Arts'],[557814847,'Institute of the Americas'],
  [557814862,'SOAS Doctoral School'],[557814881,'IOE Confucius Institute'],
  [802240712,'Psychology & Human Development'],[802240714,'Thomas Coram Research Unit'],
  [422540673,'School of Law'],[422540669,'School of Law'],[422540666,'Department of Politics'],
  [1361142039,'Jill Dando Institute'],[557159382,'Wiener Library'],
]);

/** Outdoor anchors only. Keep these out of street naming and pavement generation.
 * @type {[string,number,number][]} */
const universityLabels=[
  ['UCL Main Quad',-77.5,-53.7],['Wilkins Building',-61,-65],
  ['Church of Christ the King',136.1,26.1],['UCL IOE · 20 Bedford Way',359.6,99.3],
  ['IOE · Level 4',330.8,119.2],['26 Bedford Way',300.2,11.3],['IALS',391.5,146.6],
  ['SOAS',269.1,232.6],['Birkbeck',168.5,236.1],['Torrington Square',199.4,172.9],
  ['Student Central',117.2,160.7],['Warburg Institute',193,58.8],['Stewart House',393.4,305],
  ['Darwin Building',-25.4,83.4],['UCL Physics',-.3,-169.8],
  ['Cruciform Building',-119.8,-32.3],['Lewis Building',-156.8,-110],
  ['Philips Building',290.1,147.5],['Slade Research Centre',208.2,76.4],
  ['UCL School of Pharmacy',736.8,-105.5],['Dilke House',105.2,172.1],['Passfield Hall',163.8,-136.2],
  ['Ian Baker House',-343.5,170.4],['Ramsay Hall',-366,185.7],
];

// The original survey centres still control street and pavement generation.
// For navigation select an outdoor landing in front of each entrance.
/** @param {[string,number,number][]} places */
export function campusLabels(places){
  /** @type {Map<string,[number,number]>} */
  const entrances=new Map([
    ['UCL Engineering',[73.2,119.8]],['Student Centre',[46.8,-97]],['Senate House',[283.6,334.4]],
  ]);
  return places.map(/** @returns {[string,number,number]} */ ([name,x,z])=>{
    const [u,v]=entrances.get(name)??[x,z];
    return [name,u,v];
  }).concat(universityLabels);
}

// Plan axes along Byng Place and Gordon Square. Each freestanding object
// has one footprint shared by the survey query and its visual model.
/** @type {[string,number,number,number,number,number,number][]} */
const furniture=[
  ['phones',62.16,120.24,3.36,1.01,2.58,0],
  ['beds',42,123,4.42,1.23,.68,0],['beds',69,123,4.42,1.23,.68,0],
  ['steps',49.79,435.9,8.62,2.94,.86,-1],['steps',70.13,435.9,8.62,2.94,.86,1],
  ['beds',42,421.2,5.34,1.58,.69,0],['beds',42,450.4,5.34,1.58,.69,0],
  ['beds',78,421.2,5.34,1.58,.69,0],['beds',78,450.4,5.34,1.58,.69,0],
  ['notice',239.65,278,.94,.21,2.23,1],
  ['notice',208.5,289.7,1.14,.24,2.23,-1],
  ['cycles',240,292,4.12,1.98,1.22,1],
  ['cycles',191,272,4.12,1.98,1.22,0],
  ['cycles',67,126,4.12,1.98,1.22,0],
  ['notice',43.2,120.25,1.11,.23,2.17,0],
  // Interrupt the garden rails at entrances. Lengths are measured along
  // the local street axis, with a matching footprint for each section.
  ['rail',104,45,17,.17,1.16,1],['rail',104,71,16,.17,1.16,1],
  ['rail',174,45,10,.17,1.16,1],['rail',174,69,16,.17,1.16,1],
  ['rail',139,160,13,.17,1.05,1],['rail',139,218,14,.17,1.05,1],
  ['rail',162,163,12,.17,1.05,1],['rail',162,208,14,.17,1.05,1],
  ['bench',111,55,2.12,.65,.89,1],['bench',164,40,2.12,.65,.89,-1],
  ['bench',145.5,179,2.12,.65,.89,1],['bench',155,211,2.12,.65,.89,-1],
  ['bench',71,276,2.12,.65,.89,-1],['bench',70,308,2.12,.65,.89,-1],
  ['bench',188,447,2.12,.65,.89,1],['bench',318,512,2.12,.65,.89,-1],
  ['bench',234.5,514.5,2.12,.65,.89,2],['bench',271,425,2.12,.65,.89,0],
  ['bust',118,21,.85,.85,2.05,0],['bust',147,94,.85,.85,2.15,2],
  ['garden',122,111,3.18,1.34,.54,0],['garden',165.5,69,3.18,1.34,.54,1],
  ['garden',148,150,3.18,1.34,.54,0],['garden',69,322,3.18,1.34,.54,1],
  ['garden',193,485,3.18,1.34,.54,1],['garden',236,535.5,3.18,1.34,.54,0],
  ['GORDON SQUARE',140,25,.99,.18,1.87,0],['WOBURN SQUARE',165.5,256.5,.99,.18,1.87,1],
  ['RUSSELL SQUARE',251,424,.99,.18,1.87,0],
];
export const universityFurniture=furniture.map(([kind,u,v,w,d,h,turn])=>{
  const a=.596,c=Math.cos(a),s=Math.sin(a);
  return {kind,x:u*c+v*s,z:v*c-u*s,w,d,h,yaw:a+turn*Math.PI/2};
});
