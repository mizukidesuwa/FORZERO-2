// @ts-check
import { campusGeometry, createSurvey } from './campus-survey.js';

// GS2 plan with GS4 corrections. See campus-plan/SURVEY.md for uncertainty.
// GS4 has a measurable bar. Restore the compressed dormitory approach
// without moving the tunnel mouths, lengths of buildings or the south end.
export const gdut = createSurvey(500,400,2.12,v=>v+.44*Math.min(0,v-242));
const { link, lake, lot, route, court } = gdut;

// Representative parking bays. Positions are estimated along the clear apron.
for(const name of ['东区1栋','东区4栋','东区6栋','西区16栋','西区17栋','第一饭堂','第二饭堂','第三饭堂'])
  gdut.cycleParking.add(name);

gdut.labels.push(['生活西区',154,153],['生活东区',556,165],['体育馆',313,317],['文化活动中心',492,336],
  ['教学区',680,342],['大学城东门',899,395],['广工图书馆',607,436],['勤奋广场',759,422],
  ['团结湖',582,568],['工学一号馆',753,574],['大学城南门',692,646],['板球场西北门',163,316]);
court(704,647,54,46);
court(705,575,48,96);
court(752,589,66,25);
court(752,427,58,41,'ring');
court(611,427,86,58);
court(675,483,21,151);
court(773,404,185,22);
court(614,391,89,29);

link('知行大道',7,'street',['south',680,680],['plaza',680,632],['admin',680,589],
  ['complex',680,554],['southArts',680,519],['arts',680,480],['library',680,403],
  ['teach',680,346],['north',680,290],['midGate',680,250]);
link('环校南路',5,'street','plaza',['gateSide',717,632],['approach',753,631],['southTurn',788,629],['tech',866,589]);
link('工一南路',4,'path','approach',['cs',753,589]);
link('工学一号馆前场',4.5,'street','admin','cs',['csEast',788,589],'tech');
link('工学馆东路',5,'street','southTurn','csEast',['lab1',788,553],['lab2',788,518],
  ['lab3',788,480],['lab4',788,442],['eastJunction',788,403]);
link('实验楼东路',4,'street','tech',['arch1',872,553],['arch2',874,518],['arch3',876,480],['arch4',878,442],['east',880,403]);
link('工二南路',3.6,'street','complex','lab1','arch1',['studio1',939,553]);
link('工三南路',3.6,'street','southArts','lab2','arch2',['studio2',939,518]);
link('工四南路',3.6,'street','arts','lab3','arch3',['studio3',939,480]);
link('勤奋广场南路',3.6,'street',['artsFront',721,442],'lab4','arch4',['studio4',935,442]);
link('建艺东路',3.5,'street','studio1','studio2','studio3','studio4');
link('挑战路',5.5,'street',['stadium',265,343],['arena',265,408],['bend',409,443],
  ['fork',444,445],['fields',477,429],['shore',521,408],['culture',553,403],
  ['central',611,403],['bookN',658,403],'library',['square',721,403],'eastJunction',['eastWalk',846,403],'east',['eastRd',897,403]);
link('创新大道',5,'street','artsFront','square',['quad',721,346],['northQuad',721,290]);
link('环教路',5,'street','culture',['westClass',553,346],['tunnelS',553,290],['bridgeS',553,280]);
link('教学北路',4.5,'street','tunnelS',['northSix',611,290],'north','northQuad',['eastTop',788,290]);
link('教学中路',4,'path','westClass',['class',611,346],'teach','quad',['eastClass',812,346]);
link('教学西廊',3.4,'path','central','class','northSix');
link('板球场路',5.5,'street',['cricket',164,303],['oval',201,343],'stadium',['gym',355,343],['trackW',371,343]);
link('体育馆西路',4,'street','stadium',['sportsN',265,283],['sportsGate',265,263]);
link('体育馆前路',4,'path','gym',['sportsB',355,284]);
link('体育北路',4,'street','sportsN','sportsB',['sportsE',445,287],'tunnelS');
link('田径场东路',4,'path','sportsE',['trackE',445,343],['tennis',445,396],'fork');
link('环湖西路',4,'street','fork',['trackS',472,477],['westLake',475,576],['forest',457,663]);
link('湖滨路',3,'path','shore',['riverHead',541,449],['book',568,472],['libraryS',612,479],['libraryE',643,459],['bookCourt',658,441],'bookN');

// Middle ring passes above the campus underpass. No shared node at the crossing.
link('中环西路',9,'city',['art',99,337],'cricket',['pondRd',217,279],'sportsGate',['westJoin',280,262],
  ['park',350,258],['eastJoin',412,261],['rampW',500,268]);
link('中环西路跨线段',9,'deck','rampW',['rampE',606,268]);
link('中环西路东段',9,'city','rampE','midGate',['metro',738,227]);
link('大学城环校东路',8,'city','metro','eastRd',['outerEast',1002,510]);
link('外环西路',10,'city','outerEast',['outerB',911,572],['outerA',810,635],'south',
  ['outerLake',556,698],['outerW',422,684]);
link('广工通道',4.5,'street','bridgeS',['bridgeN',553,249],['dormSouth',553,242]);
link('东区南路',4,'street',['dormSW',500,242],'dormSouth',['dormSE',580,242],['eastEnd',633,241]);
link('东区中路',4,'street','dormSW',['dormW',500,177],['dormNW',500,134]);
link('东区校道',4,'street','dormSE',['eastDining',580,177],['east8',580,134]);
link('东区东路',3.5,'street','eastEnd',['eastTwo',633,177],['eastNorth',633,134],['eastEntry',650,134]);
link('生活东区西门',4,'street',['dormGate',428,177],'dormW','eastDining','eastTwo');
link('东区北路',3.5,'path','dormNW','east8','eastNorth');
link('广工二路',5.5,'city','eastJoin','dormGate',['eastFlat',440,96],['eastHill',468,24]);
link('东区东北门外路',5.5,'city','eastHill',['eastBend',525,52],['clinic',588,60],'eastEntry','metro');
link('国医东路',5.5,'city','westJoin',['westOut',283,181],['westNorth',317,86]);
link('生活西区外路',5.5,'city','westNorth',['wNorth',233,85],['wArc',164,102],['wCorner',64,70],['westIn',18,181],['wSouth',34,262],'art');
link('生活西区中路',4,'street','westIn',['westClub',95,181],['westDining',171,181],['westCentre',232,181],'westOut');
link('西区北门路',3.5,'street','wNorth',['w9',232,140],'westCentre',['w4',232,226]);
link('西区宿舍路',3.5,'path',['westL',44,140],['westM',95,140],['w10',171,140],'w9');
link('西区西街',3,'path','westM','westClub');

link('西区生活路',3,'path','w10','westDining',['w17',171,226],'w4');

lake([548,438],[561,438],[564,456],[577,468],[603,491],[619,509],[630,499],[628,479],[639,472],
  [669,500],[671,551],[640,552],[640,581],[670,582],[670,600],[638,600],[640,625],[660,628],
  [661,679],[632,659],[633,646],[620,643],[604,654],[564,652],[534,672],[499,669],[484,647],
  [493,632],[515,656],[540,654],[558,641],[579,644],[586,625],[600,639],[609,631],[597,610],
  [598,598],[620,615],[623,599],[605,570],[604,557],[628,574],[630,539],[619,516],[593,493],[557,477],[547,463]);
lake([24,201],[43,225],[50,264],[97,302],[112,279],[150,272],[168,248],[164,275],[97,320],[43,287],[26,250]);
lake([331,89],[354,51],[405,43],[425,66],[405,95],[369,98],[354,122],[373,138],[355,153],[334,127],[299,224],[306,147]);

lot('G02','图书馆','cube',611,436,40,38,6);
lot('G06','综合楼','office',657,569,33,17,6);
lot('G06','行政楼','office',657,612,34,17,6);
lot('G06','文化活动中心','hall',505,335,54,29,3);
lot('G07','体育馆','arena',320,313,43,40,3);
for (let i=0;i<4;i++) {
  lot(i ? 'G04' : 'G03','工学'+ '一二三四'[i] +'号馆','engineering',753,[573,536,499,461][i],65,16,6);
  lot('G04','实验'+ '一二三四'[i] +'号楼','lab',836,[573,536,499,423][i],55,16,5);
}
for (let i=0;i<3;i++) lot('G04','建艺'+ '一二三'[i] +'号楼','studio',906,[535,499,461][i],44,16,5);
for (let i=0;i<6;i++) lot('G05','教学'+ '一二三四五六'[i] +'号楼','teaching',
  [773,645,773,583,645,583][i],[370,370,322,370,322,322][i],i===0 || i===2 ? 77 : 48,17,4);
lot('G06','医院','clinic',554,88,44,22,4);
lot('G06','综合服务中心','office',545,119,52,17,3);
// GS4, north at the top. Numbering runs across different spines in each area.
const eastDorms=[
  [666,216],[666,191],[653,165],[607,229],[607,212],[607,191],[607,162],[607,144],
  [536,229],[536,211],[536,191],[467,165],[467,145],[470,123],
];
const westDorms=[
  [258,169],[259,151],[264,130],[270,108],[202,212],[202,192],[201,166],[201,151],
  [201,125],[127,167],[127,150],[127,125],[67,166],[68,149],[68,124],[77,103],[128,198],
];
eastDorms.forEach(([u,v],i)=>lot('G08','东区'+(i+1)+'栋','dorm',u,v,
  i>=11?47:i>=8?49:i===2?25:i<3?39:38,10,i<8?6:7));
westDorms.forEach(([u,v],i)=>lot('G09','西区'+(i+1)+'栋','dorm',u,v,
  i<4?37:i===15?24:41,10,6));
lot('G08','第一饭堂','dining',461,202,49,30,3);
lot('G09','第二饭堂','dining',258,205,33,31,3);
// The continuous lakeside walk sits between two tree pits. Record the
// short paved links as courts so tyres use tiles, without new road edges.
court(663.5,481.7,25.3,1.6,'lakeWalk');
const hall=gdut.lots.find(lot=>lot.name==='第二饭堂');
const street=gdut.roads.find(line=>line.nodes.includes('w4') && line.nodes.includes('westCentre'));
const walkStart=gdut.nodes.westCentre[0]+street.half+campusGeometry.walk;
const walkEnd=hall.x-hall.w*.493;
// The existing avenue tree stands 1.4 m north of the door axis.
const pitZ=hall.z-1.4;
for(const [l,r,n,s] of [[walkStart,walkEnd,hall.z-12.6,pitZ-2.3],
                         [walkStart,walkEnd,pitZ+2.3,hall.z+12.6],
                         [walkStart+2.84,walkEnd,pitZ-2.3,pitZ+2.3]]) {
  gdut.courts.push({x:(l+r)/2,z:(n+s)/2,rx:(r-l)/2,rz:(s-n)/2,form:'hallWalk'});
}
lot('G09','第三饭堂','dining',66,200,43,23,3);
lot('G08','东区研究生公寓 A','tower',471,83,29,21,12);
lot('G08','东区研究生公寓 B','tower',506,83,27,21,12);
lot('G08','东区综合服务楼','hall',596,112,23,23,4);
lot('G09','西区活动楼','hall',134,240,25,21,3);
lot('G09','西区研究生公寓','tower',202,112,35,9,10);
lot('G05','教学四号楼北翼','teaching',584,303,45,8,3);
lot('G04','科技南楼 · 立德 A','research',837,461,56,15,7);
lot('G04','求是科技楼 A','tower',744,272,28,16,11);
lot('G04','求是科技楼 B','tower',706,270,26,15,11);
lot('G04','创新科技楼 A','research',664,280,14,8,5);
lot('G04','创新科技楼 B','research',642,280,26,8,5);
lot('G01','广东工业大学','southGate',692,646,84,15,7);
lot('G01','教学区东门','sideGate',885,403,13.8,5,1,Math.PI/2);
lot('G01','教学区西北门','sideGate',178,316,19,4,1,-2.4);
lot('G07','板球场','cricket',152,377,74,75,1);
lot('G07','田径场','track',411,334,43,77,1);
lot('G07','西田径场','track',511,518,41,78,1);
lot('G07','足球场','ball',225,377,50,66,1,Math.PI/2);
lot('G07','游泳馆','pool',336,360,34,26,1);
lot('G07','网球场','courts',359,394,66,27,1,0,{sport:'tennis',across:3,rows:4,rotate:true});
lot('G07','篮球场','courts',499,450,40,20,1,0,{sport:'basketball',across:4,rows:1});
lot('G06','艺术中心','studio',730,611,19,14,3);
lot('G06','第四饭堂','dining',492,307,48,16,3);
for(let k=0;k<6;k++) {
  lot('G11','中环东侧街区 '+(k+1),'city',804+36*k,164+38*k,39,28,4+k%3,-.8);
  lot('G11','大学城南站街区 '+(k+1),'city',765+40*k,85+39*k,36,25,7+k%4,-.8);
}
for(let k=0;k<4;k++) lot('G11','美院沿街 '+(k+1),'city',32+k*16,340+k*35,28,21,4,-1.18);
for(let k=0;k<6;k++) lot('G11','南亭村 '+(k+1),'village',215+k*34,480+k*6,26,17,4+k%3,-.14);
link('西区南路',3,'path','westDining',['diningPath',159,199],['westPath',159,242],['westPond',155,267]);
link('东区东西步道',3,'path','dormW',['eastCourt',518,163],['eastGreen',566,163],'eastDining');
link('正门广场东路',3.6,'path','gateSide',['gateFront',720,648]);
link('体育中心支路',3.6,'path','gym',['gymEast',375,343],['gymCourt',376,370],['courtEast',408,382],'tennis');

// The park between Guoyi East Road and Guangong Road 2 has one approach
// from the middle ring. Bends are survey geometry, not extra junctions.
// GS2 and the July 2026 walk-through are listed in campus-plan/SURVEY.md.
const bank=link('南二路公园步道',2.5,'path','park',['nanerBank',314,198]);
bank.garden={
  name:'南二路公园',caption:'沿林荫步道到南亭西街涌边的长廊',
  via:[[352,247],[352,242],[350,237],[345,232],[338,228],[326,223],[320,220],
    [316,217],[313,213],[312,208],[313,203]].map(([u,v])=>gdut.point(u,v)),
  // Terrace in local metres, long edge parallel to the existing water.
  yaw:-Math.atan(35/(97*1.44)),board:[-10.6,7,-25,16],
  // Grove centres in plan coordinates, radii in metres. Leave the
  // south-east lawn, entrance sightline and the creek banks open.
  groves:[[308,239,35,30],[338,240,26,24],[368,241,32,25],[399,242,26,25],
    [356,219,57,27],[331,207,25,34],[319,179,14,30],[378,185,66,41],
    [408,165,19,47],[369,156,28,24],[312,150,21,29],[388,120,43,50]],
};


// GS2 and GS8. The wooded slope south of the activity centre is much
// lower than Houshan. The game line links the sports path to Ring Road.
gdut.rise(483,375,37,25,7.6);
gdut.rise(516,376,25,21,3.2);
gdut.labels.push(['活动中心南坡',491,377]);
gdut.trail('grove-crossing','南坡林径','从田径场东路上碎石坡，穿过文化活动中心南侧树林，滑降至环教路。',
  [[445,393,0],[456,393,0],[465,389,1.2],[471,381,3.4],[478,376,5.8],[488,374,7.6],
    [499,368,6.5],[510,365,4.6],[520,369,3.3],[527,378,2.3],[535,383,.6],[544,384,0],[553,384,0]],
  [[0,'田径场东路'],[3,'林下弯'],[5,'活动中心南坡'],[8,'东坡缓弯'],[12,'环教路']]);

route('gongyi','工一迎新线','从南门沿知行大道骑到工一馆，过实验楼抵达东门。',
  'south plaza admin cs csEast lab1 lab2 lab3 lab4 eastJunction eastWalk east',
  [['south','大学城南门'],['admin','综合楼'],['cs','工学一号馆'],['lab2','工学三号馆'],['lab4','勤奋广场'],['east','大学城东门']]);

route('tuanknot','团结湖东环','沿团结湖东岸，绕勤奋广场和四座工学馆一圈。',
  'southArts arts library square eastJunction lab4 lab3 lab2 lab1 csEast cs admin complex southArts',
  [['southArts','团结湖东岸'],['library','广工图书馆'],['square','勤奋广场'],['lab4','工学四号馆'],['lab1','工学二号馆'],['cs','工学一号馆'],['southArts','团结湖东岸']]);
route('dorm-express','东区早八','从生活东区穿过广工通道，经教学区到计算机学院。',
  'eastEntry eastNorth eastTwo eastDining dormSE dormSouth bridgeN bridgeS tunnelS westClass culture central bookN library arts southArts complex admin cs',
  [['eastEntry','东区东北门'],['eastTwo','生活东区'],['bridgeN','广工通道北口'],['tunnelS','教学北路'],['westClass','教学六号楼'],['culture','文化活动中心'],['central','图书馆北广场'],['arts','团结湖'],['cs','计算机学院']]);
route('cricket','板球场折线','从西区食堂外出校，经中环西路折回体育馆和湖畔。',
  'westCentre westOut westJoin sportsGate pondRd cricket oval stadium arena bend fork fields shore culture central',
  [['westCentre','第二饭堂'],['westJoin','生活西区'],['cricket','板球场西北门'],['stadium','体育馆'],['bend','网球场'],['fields','田径场'],['culture','文化活动中心'],['central','图书馆北广场']]);
route('outer-ring','大学城双环','走中环西路上层，沿环校东路接外环西路回到南门。',
  'westJoin park eastJoin rampW rampE midGate metro eastRd outerEast outerB outerA south',
  [['westJoin','中环西路'],['park','南二路公园'],['rampW','上跨西坡'],['rampE','上跨东坡'],['metro','大学城南站'],['eastRd','东门路口'],['outerEast','外环东弯'],['outerA','工学馆南侧'],['south','大学城南门']]);
