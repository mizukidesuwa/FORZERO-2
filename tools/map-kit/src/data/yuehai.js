// @ts-check
import input from './yuehai-survey.json' with { type: 'json' };
import { mapDefinition } from './maps.js';

/** @typedef {{points:number[][],faces:number[]}} Sheet */
/** @typedef {Sheet & {id:number,levels:number,height:number,walls:number[][][]}} Block */
/** @typedef {[number,'path'|'street'|'city',number,number[][]]} SurveyLine */
/** @typedef {[string,number,number]} Label */

// Short connections between the Baishi pavement and the surveyed
// parallel paths (764380662, 1302660162) near Xuefu. End edges follow
// the existing triangles, leaving both paths flush across each join.
export const xuefuWalks=[
  [[-43.3755,674.0691],[-50.3177,670.8491],[-51.6861,673.8521],[-44.764,677.0627]],
  [[-60.4161,710.8096],[-67.1116,707.7041],[-68.48,710.7071],[-61.8046,713.8033]],
  [[-14.4047,684.7568],[-8.1158,687.6418],[-6.6633,684.6775],[-13.0261,681.7585]],
];
const walk={points:input.walk.points.slice(),faces:input.walk.faces.slice()};
for(const apron of xuefuWalks) {
  const i=walk.points.length;
  walk.points.push(...apron);
  walk.faces.push(i,i+1,i+2,i,i+2,i+3);
}

// Local east/south metres. OSM way ids are provenance keys, not game route ids.
// The four negative ids are provisional links between the two paths and ramps.
export const survey = {
  origin:input.origin, metresPerDegree:input.metresPerDegree, copyright:input.copyright,
  bounds:input.bounds, lakes:input.lakes, islands:input.islands, blocks:input.blocks, heights:input.heights,
  get pavement(){return input.pavement;}, walk,
  get water(){return input.water;}, get fields(){return input.fields;},
  lines: /** @type {SurveyLine[]} */ (input.lines),
};
export const campusId = 'yuehai';
const definition=mapDefinition(campusId);
if(!definition) throw Error('Missing Yuehai catalogue entry');
export const revision = definition.mapRevision;
const {arrival,heading}=definition.display;
export const previewStation = { x:arrival[0],z:arrival[2],heading };
// One metre per texel, with a guard band around the west shore and the hill.
export const lakeCanopy = { x:-680, z:-340, shoulders:false };
export const lakeCircuit = {
  id: 'wenshan', name: '文山湖畔',
  description: '从汇智楼东侧向西出发，馆西左转走杜鹃山脚，过文山湖餐厅，沿两湖之间的校道返回上湖北岸。',
  north:231530787, hill:231530782, south:231436808, west:231407864,
  start:[104.4,-.2], end:[-96.6,38.5],
  gates:['汇智楼东','南馆前场','馆西弯','山湖之间','杜鹃山西麓','文山湖餐厅','下文山湖','两湖之间','上湖北岸','湖畔终点'],
};
/** Chainage in metres along the survey way. Keep the crossings clear of turns.
 * @type {Readonly<Record<number,number[]>>} */
export const zebraCrossings = {
  222088986:[33,133,259], 222088985:[38], 231676385:[294,367,586], 231676383:[147,229,579],
  231664133:[57,151,267,408],1434756580:[125,298,392,581],488453361:[35,272,427,662,835,1069,1197],
  231086120:[76,149,265],220883468:[95,407,548,784,929,1096,1210,1390],
  231530787:[51,171.4,234,453], 231530782:[12,98,260], 231436808:[91,165], 231407864:[128,248,438],
};
/** Way, chainage, side, destination, subtitle. Faces the approaching rider.
 * @type {[number,number,number,string,string][]} */
export const wayfinding = [
  [222088986,241,1,'元平体育馆  ↑','YUANPING GYM'],
  [1434756580,249,-1,'图书馆北馆  →','NORTH LIBRARY'],
  [1434756580,352,1,'汇星楼  ←','HUIXING'],
  [231676383,352,1,'荔枝林','LYCHEE GROVE'],
  [488453361,294,-1,'周南桥  ←','ZHOUNAN BRIDGE'],
  [488453361,694,1,'召南桥  ←','ZHAONAN BRIDGE'],
  [488453361,1136,1,'西南生活区','RESIDENCES'],
  [231086120,231,1,'致远门  ↑','ZHIYUAN GATE'],
  [220883468,1099,-1,'南区餐厅  ↑','SOUTH CANTEEN'],
  [231530787,125,1,'图书馆南馆  ←','SOUTH LIBRARY'],
  [231530787,209,1,'杜鹃山  ←','DUJUAN HILL'],
  [231530787,275,-1,'上文山湖','WENSHAN LAKE'],
  [231530782,62,1,'文山湖  →','WENSHAN LAKE'],
  [231530782,132,-1,'杜鹃山  ←','DUJUAN HILL'],
  [231530782,250,1,'文山湖餐厅  →','WENSHAN DINING'],
  [231407864,196,-1,'下文山湖  ←','LOWER LAKE'],
  [231407864,424,1,'图书馆南馆  →','SOUTH LIBRARY'],
  [256680440,238,1,'杜鹃山','DUJUAN HILL'],
  [256680438,39,1,'山林步道','WOODLAND WALK'],
  [256680456,122,-1,'杜鹃山','DUJUAN HILL'],
];
export const terrainStep = 12.5;
export const heightSampleStep = 50;
export const bridgeSpecs = [
  { from: [165.7,196.5], via: [[210,244.9],[223.8,257.8],[250.2,267],[266.3,278.6],[300,318.8]],
    to: [341.5,351.5], width: 7, clearance: 6.2 },
  { from: [372.6,-113.6], via: [[398,-90],[421,-59],[492,82],[519,130]],
    to: [536,161], width: 10, clearance: 6.5, piers: [.125,.25,.375,.5,.84,.9] },
  { from:[-419.2,-1050], via:[[-419.2,-914.3],[-417.8,-803.2]], to:[-414.4,-694.6],
    width:11.2,clearance:5.6,riseEnd:.162,piers:[] },
  { from:[-401.2,-693.1], via:[[-404.3,-791.4],[-405.6,-963.1],[-405.2,-1023.3]], to:[-404.56,-1050],
    width:11.2,clearance:5.6,piers:[] },
];
export const viaductWays=new Set([633620699,25482633,1131996507,25482638,614426111]);

/** @type {Label[]} */
export const places = [
  ['立德门',-315,-105],['文山湖',-222,145],['杜鹃山',-3,226],['南区',259,466],
  ['荔香公园',-692,-548],['立功门',368,-749],['深圳虚拟大学园',830,246],
  ['荔香湖',-517,-551],['南山明珠',-740,-790],['深圳市软件产业基地',309,872],
  ['汇典楼',-44,-159],['汇智楼',20,71],['元平体育馆',285,-427],['汇星楼',70,-354],
  ['汇元楼',-115,-82],['演会中心',-176,-179],['时光广场',-160,-102],
  ['汇萃楼',135,-694],['汇文楼',-93,-600],['北区田径场',505,-459],['下文山湖',-467,298],
  ['学生区',246,-165],['南区运动场',390,46],['立言门',219,279],['致远门',275,337],
  ['召南桥',255,270],['周南桥',491,80],['南区餐厅',501,203],['致理楼',456,396],
  ['南海大道',-410,-424],['深南大道',99,-871],['白石路',705,-28],
  ['高新南十道',378,779],['南区宿舍',601,124],['致工楼',103,652],['桂庙片区',-497,603],
  ['文山湖餐厅',-194,261],['荔天餐厅',262,-180],['致信楼',193,495],
];

/** Study height estimates in metres for prominent silhouettes. The remaining
 * blocks prefer source height, then floor count, then district estimates.
 * @type {Readonly<Record<number,number>>} */
export const heights = {
  533466839:36.2, 533466821:18.7, 7662981:15.2, 7662982:15.2,
  230847105: 25, 237484981: 23, 230847104: 21, 230847103: 37,
  1455962776: 14, 938357240: 31, 230956723: 12, 230957349: 14,
  319101979: 14, 231436813: 12, 971088922: 13, 231795526: 13,
};
export const trial = {
  id: 'first-ride', name: '荔园初见', description: '从立德门内侧沿深大西路向北，经汇星楼骑往元平体育馆。',
  west: 231407864, north: 1434756580, start: [-334.3,-35.1], finish: [317.2,-359.1],
  gates: ['立德门内侧','师范学院','环校道西弯','汇星楼前','校友广场','元平体育馆'],
};
