// @ts-check
import data from './bloomsbury-survey.json' with { type: 'json' };
import { additionalRides } from './bloomsbury-rides.js';
import { mapDefinition } from './maps.js';

/** @typedef {{points:number[][],faces:number[]}} Sheet
 * @typedef {Sheet & {id:number,levels:number,height:number,walls:number[][][],name:string,kind:string}} Block
 * @typedef {[number,'path'|'street'|'city',number,number[][],string]} Line
 * @typedef {{bounds:{minX:number,minZ:number,maxX:number,maxZ:number}, lines:Line[],blocks:Block[],
 *   trees:number[][], parks:number[][][], grass:Sheet, pavement:Sheet,walk:Sheet} &
 *   Pick<typeof data,'origin'|'metresPerDegree'|'copyright'>} Survey */
/** @type {Survey} */
export const survey = { bounds:data.bounds,
  origin:data.origin, metresPerDegree:data.metresPerDegree, copyright:data.copyright,
  get blocks(){return data.blocks;}, get parks(){return data.parks;}, get trees(){return data.trees;},
  get grass(){return data.grass;}, get pavement(){return data.pavement;}, get walk(){return data.walk;},
  lines: data.lines.map(([id,kind,half,points,name])=>{
  if(typeof id!=='number'||(kind!=='city'&&kind!=='street'&&kind!=='path')||
    typeof half!=='number'||half<=0||!Array.isArray(points)||points.length<2||typeof name!=='string')
    throw new Error('Invalid Bloomsbury street '+id);
  return [id,kind,half,points,name];
}) };
export const campusId = 'bloomsbury';
const definition=mapDefinition(campusId);
if(!definition)throw Error('Missing London catalogue entry');
export const revision=definition.mapRevision;
const {arrival:[x,,z],heading}=definition.display;
export const arrival = {x,z,heading};

// Off-road patient transport bay, between the Euston Road doors and Gower Street.
export const ambulance = {x:-229.72,z:-146.82,yaw:-2.597,w:6.14,depth:2.16,height:2.88};

// OSM east face of Engineering Front Building. The main door looks across
// Malet Place (+u) and the open campus gates face Torrington Place (+v).
export const engineering = {
  front:802236339, x:70.1, z:121.85, yaw:.585, roof:16.7,
  ids:new Set([27703019,802236338,802236339]),
  gateV:7.07, posts:[1.24,7.88], returns:[.04,9.41],
};
// The door stays closed. Posts, railings and folded leaves use the same
// rectangles for rendering and collisions. Local u, v, width, depth, height.
export const entranceFixtures=engineering.posts.flatMap((u,i)=>{
  const edge=engineering.returns[i], v=engineering.gateV;
  return [[u,v,.31,.31,3.06],[(edge+u)/2,v,Math.abs(edge-u),.105,2.7],
    [u,v-1.42,.12,2.84,2.7]];
});
export const maletStreetLine=[[83.4,133.9],[72.7,117.8],[41.1,70.7],[29.8,53.6],[10.3,24.3]];
/** @type {[string,number,number][]} */
export const places = [
  // The station and rider are labelled separately on top of this layer.
  ['UCL Engineering',engineering.x,engineering.z],['Student Centre',30,-92],
  ['Gordon Square',148,-29],['Tavistock Square',276,-116],['Russell Square',481,256],
  ['Senate House',294,333],['大英博物馆',425,522],['大英图书馆',367,-668],['Bedford Square',206,560],
  ['Fitzroy Square',-490,115],
  ['Woburn Square',233,75],['Gower Street',-182,-140],['Chenies Mews',-53,144],
  ['Fitzrovia',-463,441],['Euston Road',222,-410],
  ['Malet Place',49,82],['Torrington Place',-84,239],['Gower Place',-95,-162],
];

export const rides=[
  {
    id:'quad',name:'高尔街与戈登广场',stations:[0,.20,.278,.42,.58,.69,.78,.90,1],
    description:'沿 Gower Place 向西，经校门前的 Gower Street，转入 Torrington Place，从花园西侧沿 Gordon Street 冲线。',
    line:[[-40,-194],[-96,-162],[-153,-132],[-164,-126],[-169.8,-120.7],[-160,-106],[-134,-67],[-110,-32],[-86,4],[-45,65],[9.4,146.1],[25.8,170.2],[49.8,155.2],[83.4,133.9],[102.8,121.4],[122,110],[127.8,106.2],[144.9,66.9],[157.2,57.8],[147.8,43.8],[114,-6],[73,-68],[55,-98],[33.8,-130.5],[14,-163]],
    gates:['Gower Place','高尔街北口','UCL 主门','达尔文楼','Torrington Place','Byng Place','戈登广场','学生中心','戈登街终点'],
  },
  {
    id:'malet',name:'后巷与工程学院正门',stations:[0,.19,.335,.53,.716,.827,1],
    description:'沿 University Street 和 Chenies Mews 骑到 Torrington Place，左转穿过铁校门，沿 Malet Place 从工程学院正门前经过。',
    line:[[-139,-75],[-112,-35],[-85.8,4.2],[-115,23],[-158.7,49.9],[-116.3,114],[-87.2,93.9],[-46,153.6],[-17.5,199.4],[13,180],[25.8,170.2],[49.8,155.2],...maletStreetLine],
    gates:['高尔街','大学街','亨特利街','Chenies Mews','托灵顿街','工程学院正门','Malet Place'],
  },
  ...additionalRides,
];
