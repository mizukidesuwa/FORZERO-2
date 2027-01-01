// @ts-check
import { createSurvey } from './campus-survey.js';

// ZS1 at half resolution. ZS6 distinguishes the two carriageways at North Gate.
export const zzu = createSurvey(480,900,1.35);
const { link, lake, lot, route, court } = zzu;

// ZS3 dormitory approach. Rack counts and the choice of bays are estimates.
for(const name of ['柳园 1 号楼','柳园 6 号楼','荷园 3 号楼','荷园 5 号楼','菊园 1 号楼','松园 18 号楼','松园竞舸园','嵩阳食府'])
  zzu.cycleParking.add(name);

zzu.labels.push(['钟楼',571,902],['郑大图书馆',724,915],['眉湖',378,896],['松园',296,441],['菊园',260,618],
  ['荷园',208,1113],['柳园',218,1332],['本源体育场',238,897],['厚山',481,451],['医科园',634,267],
  ['工科园',720,1392],['理科园',714,1107],['文科园',714,774],['五星广场',453,1538],['北门',509,99],['东门',862,925]);
court(576,907,91,101,'ring');
court(617,910,42,78);
court(526,903,23,153);
court(767,916,91,99);
court(460,1440,95,43);
court(453,1656,111,49);
court(281,445,54,54,'ring');

link('河园路',5,'street',['southWest',161,1635],['qingji',296,1638],['southL',396,1640],['south',454,1642],
  ['southR',514,1643],['garden',612,1644],['southEast',816,1647]);
link('南门广场',7,'street',['avenue',454,1690],'south');
link('厚德大道',6,'street','southL',['fiveW',395,1464],['liu',367,1245],['peach',355,1124],
  ['he',349,1031],['lingW',349,967],['eastHedgeW',350,820],['fields',353,784],['suiW',354,763],
  ['historic',366,676],['ju',386,550],['pine',430,368]);
link('天健大道',6,'street','southR',['fiveE',519,1472],['tech',568,1254],['sci',589,1156],
  ['pei',609,978],['towerE',612,909],['yu',615,843],['wen',616,711],['curve',608,637],
  ['hou',595,561],['med',566,374],['medHall',667,273]);
link('春华路',5,'street',['pool',69,1448],['canteen',133,1451],['liuLane',246,1456],['sport',299,1459],
  'fiveW',['centre',462,1468],'fiveE',['mech',618,1477],['studios',730,1480],['spring',824,1483]);
link('庆吉路',3.4,'path','qingji','sport');
link('泊月路',6,'street',['westBo',78,1226],['bo',139,1229],['newBo',251,1234],'liu','tech',['boEast',733,1261],['boEnd',831,1265]);
link('至善路',4,'street','canteen',['liuFood',136,1314],'bo',['heFood',143,1120],['heNorth',145,1029]);
link('新民路',4,'street','liuLane',['liuMid',249,1318],'newBo',['heMid',254,1121],['heN',257,1030]);
link('柳园社区路',3.3,'path','liuFood','liuMid',['liuThree',337,1322]);
link('桃李路',4.5,'street',['westHe',85,1118],'heFood','heMid',['shops',330,1123],'peach',['shoreS',496,1129]);
link('荷园商业街',3,'path',['shopsS',326,1209],'shops',['shopsN',334,1031]);
link('竞技路',4,'street',['westGym',92,1027],'heNorth','heN','shopsN','he');
link('河园西路',4,'street','pool','westBo','westHe','westGym',['stadium',106,888],['basket',116,774],
  ['juFood',126,663],['westTing',137,540],['nw',153,355],['northWest',168,203]);
link('本源体育场北路',4,'path','basket',['arena',194,777],['volley',296,781],'fields');
link('广业路',4,'street','juFood',['juLane',190,667],'historic',['xingtan',463,681]);
link('菊园路',3.6,'path','juLane',['juN',195,545]);
link('亭云路',5,'street','westTing','juN',['songSouth',275,547],'ju',['hill',489,556],'hou',['house',748,572],['ne',853,584],['neGate',898,585]);
link('秋实路',5.5,'street','nw',['songFood',217,358],['songN',282,360],'pine',['renW',489,368],
  ['renE',518,369],'med',['medEast',747,384],['autumn',861,389]);
link('松园至善路',4,'street','juN',['activity',214,463],'songFood');
link('松园新民路',3.6,'path','songSouth',['songMid',280,459],['circle',281,444],'songN');
link('松园社区路',3.5,'path','activity','songMid',['lodge',386,459]);
link('河园北路',4,'street','northWest',['pineTwo',241,205],['sportsGate',313,206],['northSports',492,211]);
link('松园二期',3.5,'path','pineTwo',['northBath',235,318]);
link('仁和大道西侧',5,'street','renW','northSports',['hospitalW',497,115],['north',509,99]);
link('仁和大道东侧',5,'street','renE',['hospitalE',522,116],'north',['lotus',510,65]);
link('医科园北路',4,'street','hospitalE',['hospital',665,121],['medN',754,123],['riverNE',870,128]);
link('河园东路',5,'street','southEast','spring','boEnd',['se',835,1154],['peiEnd',840,988],['east',843,923],
  ['yuEnd',845,850],['arts',849,720],'ne','autumn','riverNE');
link('医科园东路',4,'street','medN','medEast','house',['curveE',744,642],['artsN',741,714],['artsS',736,846]);
link('湖滨路北段',4.6,'street','arts','artsN','wen',['shoreN',580,657],['shoreNW',482,734],
  ['suiE',417,764],['eastHedgeE',407,829]);
link('湖滨路',4.6,'street','eastHedgeE',['bank',394,903],['lingE',399,975],['jadeE',423,1040],'shoreS','sci');
link('岁寒桥',3.6,'bridge','suiW','suiE');
link('东篱桥',4,'bridge','eastHedgeW','eastHedgeE');
link('凌波桥',4,'bridge','lingW','lingE');
link('碧玉桥',3.6,'bridge','he','jadeE');
link('毓秀路',5,'street','eastHedgeE',['coreN',529,835],'yu','artsS',['qimingN',802,849],'yuEnd');
link('培英路',5,'street','lingE',['coreS',521,976],'pei',['peiEast',730,983],['qimingS',797,987],'peiEnd');
link('核心教学区',4.5,'path',['northCore',534,737],'coreN',['core',526,903],'coreS',['southCore',518,1078]);
link('元和广场北弧',3.4,'path','core',['yuanNW',549,863],['yuanN',585,857],'towerE');
link('元和广场南弧',3.4,'path','core',['yuanSW',545,939],['yuanS',581,952],'towerE');
link('启明广场东路',3.6,'path','qimingN',['qiming',801,920],'qimingS');
link('东门广场',6,'street','qiming','east',['eastGate',886,926]);
link('明时路',4,'street','artsS','peiEast',['science',728,1153],'boEast',['chem',732,1360],'studios');
link('理科园南路',4,'street','sci','science','se',['seGate',877,1156]);
link('工科园南路',4,'path','mech',['mechCourt',622,1410],['lab',680,1358],'chem');
link('友谊林东路',3.6,'path','garden','mech');
link('新校医院西路',3.6,'path','hospitalE',['medSW',539,342],'med');
link('校友路',4,'street','curve','curveE','arts');
link('西北门',4.8,'street','nw',['ring',112,354]);

// Keep the two junctions with the ring road as scenery at the boundary.
link('科学大道',10,'city',['scienceW',177,1683],['nursing',298,1686],'avenue',['scienceE',686,1695],['corner',865,1699]);
link('长椿路',9,'city','corner','seGate','eastGate','neGate',['avenueNE',910,74]);
link('莲花街',9,'city','avenueNE','lotus',['lotusW',181,57]);

lake([389,724],[410,728],[436,724],[431,751],[409,774],[395,812],[386,853],[384,908],
  [391,971],[412,1017],[441,1060],[425,1070],[386,1058],[365,1037],[364,1007],[370,974],
  [361,899],[370,839],[366,813],[378,770],[379,736]);
lake([446,620],[487,595],[512,607],[495,634],[454,653],[431,649]);
// Yingyue Pool, the western inlet from the falls and the head of Caoxi.
lake([501,506],[517,492],[545,505],[543,523],[529,530],[520,538],[509,544],[501,549],[496,549],
  [502,544],[515,536],[522,530],[517,517],[510,519],[501,520],[495,516],[491,511],
  [493-3/zzu.scale,505],[493+3/zzu.scale,505],[497,510],[503,513],[510,513]);
lot('Z01','综合管理中心','office',465,1391,114,45,8);
lot('Z01','校史馆','hall',467,1317,62,47,4);
lot('Z02','钟楼','clock',576,907,7,7,14);
lot('Z02','图书馆','library',675,911,77,80,5);
lot('Z02','中核心教学区','core',469,897,73,44,8);
lot('Z02','外国语与国际关系学院','core',477,857,65,14,5);
lot('Z02','计算机与人工智能学院','core',467,952,66,13,5);
lot('Z10','中心体育馆','arena',188,722,61,63,4);
lot('Z10','南体育馆','hall',235,1480,64,25,3);
lot('Z10','北体育馆','hall',270,332,59,25,3);
lot('Z10','校医院','clinic',669,153,54,23,5);
// The summit is an estimate. Keep the surveyed paths and pond level.
zzu.rise(486,450,72,66,15);
zzu.rise(536,442,39,52,6);
// Estimated landscape berms, NOT surveyed road elevations. Preserve the NW
// grid origin of the gravel course. All lawns taper to grade at paths and lots.
for (const [u,v,rx,rz,h] of [
  [486,1570,24,59,1.45],[546,1594,25,41,1.15],[550,1527,26,31,1.75],
  [501,1360,36,66,1.65],[568,1349,23,44,1.48],[526,1287,25,26,1.05],
  [599,1224,22,33,1.25],[552,1198,23,42,1.7],[605,1116,17,38,1.3],
  [569,1187,18,25,.7],[548,569,24,11,.72],[574,533,20,22,1.22],
  [443,525,11,18,1.06],[432,541,16,12,.75],[454,876,28,37,1.1],
]) zzu.rise(u,v,rx,rz,h);
zzu.trail('houshan-trail','厚山越野','由亭云路沿瀑布西侧上山，翻过望瀑亭北侧的山脊，从东坡下到天健大道。',
  [[472,555,0],[472,536,0],[477,515,0],[477,497,1.1],[468,484,3.8],[453,477,5.7],
    [444,462,7.2],[448,445,9.4],[459,435,11.5],[472,434,14.0],[486,441,15],
    [501,440,14.1],[514,429,11.1],[529,422,8.2],[543,428,6.4],[549,443,5.4],
    [550,458,3.6],[558,471,1.3],[568,475,0],[581.66,475,0]],
  [[0,'亭云路'],[4,'望瀑亭西坡'],[7,'松园东坡'],[10,'厚山山脊'],[13,'东岭'],[16,'映月潭北坡'],[19,'天健大道']]);
// ZS1/ZS7. Water steps run south from the upper pool to the west inlet
// of the lower one. Widths, drop heights and pavilion positions are estimates.
for(const [u,v,half,y] of [
  [486,450,1.5,15],[486,453,6,15],[487,457,6.7,15],[487,460,3.4,15],
  [488,463,3.6,13.9],[489,465,4.5,12.1],[489,468,4.9,12.1],[490,471,4,10],
  [491,473,5,8.3],[492,476,4,8.3],[493,479,3.2,6.5],[494,482,4,4.4],
  [494,485,4.8,4.4],[494,488,3.7,2],[494,493,3.2,.6],[493,499,3.6,0],
  [493,505,3,0],
]) {
  const [x,z]=zzu.point(u,v);
  zzu.cascade.push({x,z,half,y});
}
zzu.pavilions.push({center:zzu.point(475,448),y:15},{center:zzu.point(484,509),y:0});

// Meihu's arc is echoed by the two curved No. 1 teaching blocks.
// The open radial courts separate the shorter east and west wings.
for (const sign of [-1,1]) {
  const north=sign<0, name=north?'北核':'南核';
  for(const [i,u,v,yaw] of [[0,454,786,1.04],[1,486,748,.79],[2,521,719,.62],[3,555,696,.53]]) {
    lot('Z02',name+'一号楼 '+(i+1),'arc',u-(north?0:10),north?v:1810-v+(i===0?0:12),[45,43,38,36][i],13,4,-sign*yaw);
  }
  for(let j=0;j<4;j++) {
    const v=north?810-j*28:998+j*31;
    const u=north?502+j*6:491+j*6;
    if(j<3) lot('Z02',name+(j+2)+'号楼西','class',u,v,[39,30,20][j],13,5);
    else lot('Z02',name+'五号楼','class',north?549:536,v,28,14,5);
    if(j<2) lot('Z02',name+(j+2)+'号楼东','class',north?554:543,v,24,14,5);
  }
  lot('Z02',name+'六号楼','class',north?576:565,north?753:1058,13,112,5);
}
lot('Z01','郑州大学','southGate',454,1659,189,14,4);
lot('Z01','东门','sideGate',863,925,44,11,3,Math.PI/2);
lot('Z01','北门','sideGate',509,91,35,10,2,Math.PI);
lot('Z01','东南门','sideGate',858,1155,26,7,2,Math.PI/2);
lot('Z01','东北门','sideGate',877,584,22,6,2,Math.PI/2);

// From the educational map and the annotated satellite plan, west first.
const artsLots=[
  ['历史学院',649,791,33,18],['考古学院',646,766,22,14],['文学院',660,818,52,15],
  ['新闻与传播学院',697,789,45,23],['商学院',708,818,37,15],['信息管理学院',763,822,35,17],
  ['管理学院',802,822,35,16],['政治与公共管理学院',793,792,49,20],['法学院',795,761,45,20],
  ['马克思主义学院',685,749,39,18],['教育与认知科学学院',767,735,36,14],['美术学院',674,730,40,12],
];
for(const [n,u,v,w,d] of /** @type {[string,number,number,number,number][]} */ (artsLots))
  lot('Z05',n,'faculty',u,v,w,d,5);
for(const [i,n] of ['生命科学学院','生态与环境学院','数学与统计学院','物理学院','水利与交通学院','化学学院','地球科学与技术学院','材料科学与工程学院'].entries()) {
  const u=[662,649,687,688,653,690,650,695][i],v=[1197,1074,1100,1060,1119,1173,1027,1126][i];
  lot('Z06',n,'science',u,v,[72,34,30,31,29,31,49,40][i],18,5+i%2);
}
for (let k=0;k<8;k++) lot('Z06','理科实验楼 '+(k+1),'research',780,1019+29*k+(k>=5?10:0),63,16,4+k%3);
for(const [i,n] of ['力学与安全工程学院','电气与信息工程学院','机械与动力工程学院','智慧建筑与城乡规划学院','土木工程学院','化工学院'].entries()) {
  lot('Z07',n,'science',[591,671,662,779,783,782][i],[1423,1450,1297,1307,1375,1439][i],
    [20,69,63,62,54,57][i],[51,22,24,24,32,26][i],5+i%2);
}
lot('Z07','工科实验中心','research',609,1320,24,66,5);
lot('Z07','中原网络安全研究院','research',660,1329,57,14,5);
for(const [i,n] of ['现代分析与基因测序中心','医科园 C 区','医科园 B 区','基础医学院','医科园 D 区','公共卫生学院','药学院'].entries())
  lot('Z10',n,'faculty',[589,586,588,592,572,666,710][i],[155,190,228,267,318,336,319][i],
    [66,65,66,75,37,41,34][i],22,5);
lot('Z10','本源体育场','stadium',245,894,148,176,2);
lot('Z10','篮球与排球场','courts',283,726,109,69,1,0,{sport:'basketball-volleyball',across:7,rows:2});
lot('Z10','游泳池','pool',79,1503,23,84,1);
for(const [k,u,v] of [[1,143,1525],[2,225,1561],[3,356,281],[4,440,284]])
  lot('Z10',(k<=2?'南':'北')+'体育场 '+k,'track',u,v,74,125,1);

// The dormitory directories read from east to west. Keep each building as
// its own address even where the same gallery and balcony module repeats.
for (const [column,ids] of [[1,2,3,4,5],[6,7,8,9,10,11],[12,13,14,15,16,17],[23,19,20,21,24,22]].entries()) {
  ids.forEach((n,i)=>lot('Z08','柳园 '+n+' 号楼','dorm',[337,279,220,166][column],
    (column===0?[1436,1404,1360,1299,1265]:[1430,1401,1372,1343,1292,1262])[i],column===0?47:42,13,6,-.04));
}
lot('Z08','柳园聚英园','dining',100,1356,42,64,3);
lot('Z08','柳园风华园','dining',103,1280,40,52,3);
for (const [i,u,v] of [[1,290,1202],[2,289,1172],[3,289,1144],[4,294,1100],[5,295,1073],[6,295,1045],
  [7,219,1146],[8,222,1098],[9,223,1068],[10,199,1199],[11,166,1143],[12,183,1094],[13,192,1045]])
  lot('Z08','荷园 '+i+' 号楼','dorm',u,v,i===10?72:i===11||i===12?28:44,12,6,-.032);
lot('Z08','荷园一餐厅','dining',112,1156,31,55,3);
lot('Z08','荷园二餐厅','dining',118,1060,34,46,3);
lot('Z08','荷园商业街南段','shops',318,1169,6,65,2,.032);
lot('Z08','荷园商业街北段','shops',323,1075,7,71,2,.032);
for(let i=0;i<6;i++) lot('Z09','菊园 '+(i+1)+' 号楼','dorm',i<3?316:235,650-i%3*31,63,15,6,-.03);
lot('Z09','秋穗园','dining',161,606,32,48,3);
for(const [i,u,v] of [[1,351,527],[2,359,478],[3,370,432],[4,378,383],[5,303,527],[6,306,481],[7,307,421],
  [8,317,378],[9,240,526],[10,241,479],[11,247,418],[12,250,375],[13,191,373],[14,333,503],[15,349,404],
  [16,205,294],[17,274,294],[18,206,258],[19,275,258],[20,211,221],[21,278,221]])
  lot('Z09','松园 '+i+' 号楼','dorm',u,v,i<=15?42:52,13,6,-.035);
lot('Z09','松园竞舸园','dining',182,441,36,65,3);
lot('Z09','大学生活动中心','hall',171,513,41,32,3);
lot('Z09','嵩阳食府','dining',190,395,39,17,2);
lot('Z09','松园洗浴中心','hall',209,331,34,23,2);
for(let k=0;k<11;k++) lot('Z11','长椿路东街 '+(k+1),'city',940-k*3.2,286+k*125,33,74,7+k%5);
for(let k=0;k<7;k++) lot('Z11','科学大道南街 '+(k+1),'city',274+k*81,1727,53,23,4+k%3);
route('yuanhe','元和书香线','从五星广场东侧出发，沿天健大道经过钟楼与图书馆，转入毓秀路。',
  'southR fiveE tech sci pei towerE yu artsS qimingN yuEnd east',
  [['southR','五星广场'],['tech','工科园'],['sci','理科园'],['towerE','元和广场'],['artsS','文科园'],['east','东门']]);

route('meihu','眉湖双桥','绕眉湖中段，过凌波桥和东篱桥，沿湖滨路回到中核。',
  'bank lingE lingW eastHedgeW eastHedgeE bank',
  [['bank','中核西岸'],['lingE','凌波桥东'],['lingW','本源体育场南'],['eastHedgeW','本源体育场北'],['eastHedgeE','东篱桥东'],['bank','中核西岸']]);
route('four-gardens','四园南行','由北体育馆南下，串联松园、菊园、荷园和柳园。',
  'nw songFood songN pine ju historic suiW fields eastHedgeW lingW he peach liu fiveW southL south',
  [['nw','西北门'],['songN','北体育馆'],['pine','松园'],['ju','菊园'],['fields','本源体育场'],['lingW','凌波桥西'],['he','荷园'],['liu','柳园'],['fiveW','综合管理中心'],['south','郑大南门']]);
route('heyuan','河园通学线','穿荷园商业街，经碧玉桥、中核和钟楼前的广场到文科园。',
  'heFood heMid shops peach he jadeE lingE coreS core coreN yu artsS qimingN yuEnd',
  [['heFood','荷园一餐厅'],['shops','荷园商业街'],['he','碧玉桥西'],['jadeE','南核心教学区'],['coreS','培英路'],['core','钟楼西侧'],['yu','图书馆北侧'],['artsS','文科园'],['yuEnd','启明广场']]);
route('houshan','厚山北环','从医科园出发，沿厚山两侧的大道绕回秋实路。',
  'med medEast autumn ne house hou hill ju pine renW renE med',
  [['med','医科园'],['medEast','药学院'],['ne','东北门'],['hou','亭云路'],['hill','厚山'],['ju','菊园'],['pine','松园'],['renE','仁和大道'],['med','医科园']]);
