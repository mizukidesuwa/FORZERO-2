// @ts-check
import { createSurvey } from './campus-survey.js';

// North is up. Survey coordinates are relative to the Nanhu GIS view.
export const whut=createSurvey(900,180,1.36);
whut.speedBumps=true;
const {link,lot,lake,court,route}=whut;
link('智园路',5,'street',['dorm',262,236],['nh',306,245],['west',392,259]);
link('博学西路',5,'street',['canteen',365,393],'west',['boW',411,201]);
link('博学楼前路',6,'street','boW',['bo',516,225],['boE',625,246],['ridge',654,252],['east',712,264],['circle',747,248],['portal',783,212]);
link('雄楚门内路',5,'street','portal',['mouth',800,185]);
link('南湖地下通道',4.3,'tunnel','mouth',['exit',928,57]);
link('鉴湖迎宾路',5.4,'street','exit',['turn',951,42],['plaza',979,45],['bend',1026,84],['jh',1078,154],['main',1194,172],['eastGate',1266,184]);
link('雄楚大道',10,'city',['xWest',624,-119],['xGate',904,161],['xBend',958,213],['xLake',1012,241],['xSouth',1169,269],['gong',1250,281],['xEast',1550,314]);
link('雄楚门',6,'street','portal',['round',818,220],'xGate');
link('鉴湖大门',5,'street','main','xSouth');
link('图书馆西路',5,'street','bo',['bookW',496,304],['libW',468,417]);
link('图书馆东路',5,'street','boE',['bookE',609,315],['libE',593,437]);
link('理工大道',7,'street',['hui',213,364],['dormS',271,377],'canteen','libW',['libS',530,428],'libE',['liE',696,458],['wen',807,479]);
link('博学东路',5,'street','east',['boleE',706,333],'liE');
link('博学广场南路',4,'path','bookW',['library',554,311],'bookE');
link('运动场东路',5,'street','canteen',['sports',316,605],['arena',292,727],['culture',273,794]);
link('慧园路',4.5,'street','hui',['food',250,399],['huiB',214,520],['ball',213,587],'sports');
link('体育馆北路',5,'street','sports',['poolN',430,626],['park',553,650],['yue',662,662]);
link('理工南路',5,'street','libW','poolN',['southCircle',477,705],['south',432,851]);
link('文治街',8,'city','culture','south',['southEast',646,925]);
link('卓园路',5,'street','liE','yue',['zhuo',627,814],'southEast');
link('文荟路',5,'street','wen',['yueE',755,598],'yue');
link('卓越门内路',5,'street','park','southCircle');
link('越苑食堂北路',4,'street','boleE',['labs',794,352],['college',863,328]);
link('新一楼前路',5,'street','labs',['eat',770,470],'wen');
link('龙韵湖畔',4,'path','boW',['bankW',431,141],['bank',599,100],['bankE',716,133],'portal');
link('理工北路',4,'path','dorm',['zhiyuan',278,159],['zhiN',343,145],'boW');
link('学海路',5,'street','jh',['jhWest',1082,90],['jhN',1103,-1],['ballN',1126,-84],['inc',1190,-124],['parkN',1232,-118]);
link('北教一路',4.8,'street','jhN',['court',1180,13],['north',1255,27],['gongMid',1288,36]);
link('鉴主东路',5,'street','north',['northB',1270,98],'eastGate');
link('工大路',7.2,'city','gong','eastGate','gongMid',['three',1312,-75],['hong',1312,-178],['oldGate',1312,-243],['sportW',1332,-357],['back',1339,-485],['alley',1340,-581]);
link('学海公寓路',4.6,'street','three',['academy',1376,-72],['apart',1473,-62],['eastJoin',1595,-36]);
link('学海西路',5,'street','north',['nGate',1262,-61], 'three');
link('鉴湖东街',4,'street','eastGate',['lane',1369,195],['res',1400,82],'academy');
link('珞狮路',9,'city','xEast',['luoS',1581,117],'eastJoin',['luoGate',1611,-246],['luoB',1636,-401],['luo',1663,-504],['luoN',1693,-600]);
link('孵化楼地库口',4.6,'street','parkN',['incTurn',1219,-91],['incLane',1215,-42],'court');
link('西院地下通道',3.5,'tunnel','parkN',['parking',1392,-238]);
link('西院南门路',5,'street','oldGate',['westGate',1349,-242],'parking',['gate1',1450,-217],['southLab',1511,-232],['labGate',1590,-236],'luoGate');
link('运动场东路北段',5.5,'street','gate1',['trackE',1440,-304],['rose',1442,-359],['dining',1451,-428],['pegW',1457,-502],['hallW',1452,-569]);
link('西院生活路',4.5,'street','sportW',['trackN',1387,-359],'rose',['xiyuan',1493,-329],['work',1570,-322]);
link('西院图书馆路',4.5,'street','back',['westDorm',1407,-490],'pegW',['horse',1491,-502],['wut',1521,-502],['westBus',1574,-502],'luo');
link('西院教工路',4,'street','alley','hallW',['aud',1521,-578],['sakura',1590,-575],'luoN');
link('工大楼东路',5,'street','sakura','westBus',['material',1571,-420],'work','southLab');
link('工大楼南路',4.5,'street','dining',['gongda',1500,-428],'material');
link('飞马广场北路',4,'path','hallW',['horseN',1493,-544],'aud');
link('飞马广场东路',4,'path','horseN','wut','gongda');
link('东院迎宾路',6,'street','luo',['eastDoor',1718,-504],['eastPlaza',1779,-508],['eastN',1865,-511]);
link('思源路',5,'street','eastDoor',['siyuan',1695,-429],['eastLife',1696,-341],['eastSW',1672,-273],'luoGate');
link('东院教学路',5,'street','eastPlaza',['eastClass',1776,-445],['teach4',1778,-393],['eastBus',1778,-340],['youth',1778,-281],['eastGym',1778,-207],['field',1778,-122],['fieldS',1778,-50]);
link('东院北路',4.8,'street','siyuan','eastClass',['eastLibraryN',1871,-443],['lab',1956,-376]);
link('东院图书馆路',5,'street','eastLife','eastBus',['eastLib',1851,-340],['eastLane',1920,-341],'lab');
link('桂竹园路',4,'path','eastN','eastLibraryN','eastLib',['garden',1850,-268],['machine',1850,-190],['eastTrack',1850,-119],['eastS',1850,-53]);
link('东院南路',4.6,'street','fieldS','eastS',['eastEnd',1946,-61]);
link('东院西南路',5,'street','eastSW','youth','garden');
link('文治街西段',7,'city','culture',['ding',132,751],['junction',16,715]);
link('丁字桥南路',7.6,'city','junction',['corner',-47,823],['mallGate',-106,988],['jianan',-140,1087]);
link('建安街',6,'city','jianan',['parkGate',-5,1128],['market',192,1155]);
link('佰港城外街',5,'street','mallGate',['mall',-34,1009],['shop',39,1032],'parkGate');
link('智园南路',4,'street','dorm','dormS');
lot('W01','智园一舍','dorm',218,182,70,18,6,-.05);
lot('W01','智园二舍','dorm',223,210,68,16,6,-.05);
lot('W01','智园三舍','dorm',230,264,59,16,6,-.05);
lot('W01','智园四舍','dorm',232,297,57,16,6,-.05);
lot('W01','智园五舍','dorm',235,330,52,16,6,-.05);
lot('W01','智苑食堂','dining',335,216,74,34,3,-.16);
lot('W01','智园篮球场','courts',321,319,69,95,1,-.16,{sport:'basketball',across:4,rows:3,fenced:false});
lot('W02','博学西楼','class',475,189,82,36,6,-.19);
lot('W02','博学主楼','boxue',577,180,95,68,7,-.18);
lot('W02','博学东楼','faculty',673,218,65,33,6,-.2);
lot('W02','南湖图书馆','nanhu',542,369,76,65,8,Math.PI-.19);
lot('W02','管理学院楼','office',431,369,75,35,6,-.19);
lot('W02','理学院','science',657,367,72,51,6,-.19);
court(565,290,80,75);
court(817,220,44,44,'ring');
lake([1079,188],[1090,181],[1126,188],[1121,232],[1080,224],[1074,210]);
lot('W03','鉴湖主楼','jianhu',1182,111,72,62,24,-.15);
lot('W03','北教二','class',1118,91,48,29,5,-.15);
// Keep the northern edge of the surveyed parcel clear of the paved street.
lot('W03','鉴湖篮球场','courts',1136,32,66,50,1,-.15,{sport:'basketball',across:2,rows:2,rotate:true,offset:[7,6],fenced:false});
lot('W03','北二舍','dorm',1067,23,18,63,6,-.15);
lot('W03','北三舍','dorm',1040,19,18,63,6,-.15);
// The square is bookended by the crescent of Boxue and the library steps.
lake([442,143],[475,126],[530,110],[572,109],[555,128],[501,150],[466,155]);
lake([622,117],[676,131],[726,156],[741,193],[726,229],[704,212],[710,174],[680,151],[620,134]);
lot('W01','智园六舍','dorm',314,176,39,13,6,-.07);
lot('W01','慧苑食堂','dining',195,399,65,30,3,-.1);
for(let i=0;i<6;i++)lot('W01','慧园'+(i+1)+'舍','dorm',184-i*4,434+26*i,48,15,6,-.04);
lot('W01','慧园田径场','track',307,461,56,99,1,-.1);
lot('W01','南湖网球场','courts',271,547,82,50,1,-.1,{sport:'tennis',across:5,rows:2});
lot('W01','南湖体育场','stadium',228,687,101,140,2);
lot('W01','南湖体育馆','arena',362,666,75,66,2,-.12);
lot('W01','南湖游泳馆','pool',355,749,62,64,1,-.18);
lot('W01','文化大厦','tower',328,793,43,18,11,-.27);
lot('W02','南湖体育中心','hall',402,506,58,140,4,-.16);
lot('W02','南湖科教楼','research',617,527,94,113,7,-.17);
lot('W02','越苑食堂','dining',815,438,48,37,3,-.2);
lot('W02','立心楼','faculty',865,282,69,40,6,.1);
lot('W02','立言楼','lab',832,382,41,35,6,-.24);
lot('W02','资环学院','class',762,300,62,35,6,-.17);
lot('W02','化生学院','lab',739,399,50,68,7,-.14);
for(let i=0;i<4;i++)lot('W02','越园'+(i+1)+'舍','dorm',735-i*5,496+i*25,61,16,7,-.18);
for(let i=0;i<5;i++)lot('W02','卓园'+(i+1)+'舍','tower',695-i*7,677+40*i,44,19,9,-.19);
lot('W02','卓越书院','science',559,764,100,112,6,-.19);
lot('W02','南湖校史馆','hall',546,486,46,41,3,-.17);
lot('W03','鉴湖足球场','ball',1155,-43,63,79,1,-.16);
lot('W03','孵化楼','research',1193,-82,25,56,10,-.13);
lot('W03','北教三','class',1236,92,31,64,6,-.15);
lot('W03','学海楼','science',1342,-34,39,60,8,-.09);
lot('W03','韵苑食堂','dining',1232,54,37,21,3,-.14);
for(let i=0;i<5;i++)lot('W03','学海'+(i+1)+'舍','tower',1383+28*i,-128,18,70,9,-.04);
lot('W03','北院运动场','track',1527,20,77,121,1);
lot('W04','西院运动场','track',1387,-295,79,107,1);
lot('W04','西院体育馆','arena',1477,-264,45,47,2);
lot('W04','西院图书馆','class',1421,-538,39,39,5);
lot('W04','西院大礼堂','hall',1483,-597,45,22,3);
lot('W04','工大楼','office',1484,-471,32,33,4);
lot('W04','腾飞楼','office',1497,-607,46,16,4);
lot('W04','西院材料大楼','lab',1541,-461,36,42,10);
lot('W04','逸夫楼','class',1540,-540,52,33,6);
lot('W04','恬苑食堂','dining',1419,-397,37,40,2);
for(let i=0;i<3;i++)lot('W04','西'+(i+1)+'舍','dorm',1383,-464+27*i,54,15,6);
lot('W04','西教学楼','academic',1587,-289,32,37,6);
lot('W04','材料实验中心','science',1517,-382,64,61,6);
court(1486,-519,65,51);
lot('W04','飞马广场','pegasus',1487,-520,16,16,1,-.14);
lot('W02','卓越门','whutGate',436,837,39,6,1,-.265);
lot('W02','雄楚门','whutGate',870,184,39,6,1,Math.PI-.83);
lot('W03','鉴湖大门','whutGate',1173,253,39,6,1,-.2);
lot('W04','西院大门','whutGate',1625,-503,39,6,1,Math.PI/2);
lot('W05','东院大门','whutGate',1698,-504,39,6,1,-Math.PI/2);
lot('W01','智园站','station',304.5,251.9,6,2,1,-.20);
lot('W03','鉴湖站','station',1080,161.3,6,2,1,-.15);
lot('W04','西院站','station',1590,-495,6,2,1,0);
lot('W05','东院站','station',1771,-326,6,2,1,-Math.PI/2);
lot('W05','思源楼','class',1740,-471,46,34,5);
lot('W05','求实楼','office',1821,-475,66,38,5);
lot('W05','东院教四楼','eastFour',1820,-390,58,47,11,-Math.PI/2);
court(1790,-390,28,49);
lot('W05','武工楼','class',1903,-375,47,30,5);
lot('W05','东院图书馆','office',1814,-310,50,30,5);
lot('W05','东院体育馆','arena',1813,-231,50,52,2);
lot('W05','东院体育场','track',1813,-126,58,110,1);
lot('W05','机电学院楼','science',1903,-222,72,60,6);
lot('W05','致远楼','lab',1913,-299,88,37,8);
lot('W05','莘子苑食堂','dining',1730,-313,52,29,3);
for(let i=0;i<4;i++)lot('W05','东'+(i+1)+'舍','dorm',1734,-402+16*i,54,10,6);
court(1798,-277,62,19);
lot('W06','维佳佰港城','mall',-11,944,113,82,6,-.28);
lot('W06','文治街商铺','shops',92,782,72,21,2,-.31);
lot('W06','南湖街坊','city',123,966,102,149,9,-.25);
lot('W06','建安街商业楼','office',104,1080,72,39,6,-.12);
court(-32,1018,82,93);
court(1181,297,78,48);
// Beyond the two existing dead ends, pave a turning apron without adding a
// through street to the workshop graph. The same courts drive wheel contact.
export const whutTurnarounds=[
  {end:'xWest',approach:'xGate',radius:22,advance:16},
  {end:'market',approach:'parkGate',radius:12,advance:8},
].map(({end,approach,radius,advance})=>{
  const [u,v]=whut.nodes[approach],[a,b]=whut.nodes[end];
  const heading=Math.atan2(b-v,a-u);
  const x=a+advance*Math.cos(heading),z=b+advance*Math.sin(heading);
  whut.courts.push({x,z,rx:radius,rz:radius,form:'ring',seating:false});
  return {x,z,yaw:-heading,radius,end};
});
// Secondary wings and services. Small service clusters are approximations
// between the road axes, not a directory of current tenants.
lot('W01','智园服务站','shops',347,266,36,11,2,-.16);
lot('W01','南湖生活服务中心','hall',166,281,40,62,4,-.08);
lot('W01','智园快递点','shops',191,360,29,11,1,-.12);
lot('W01','慧园配套楼','class',155,595,35,14,2,-.1);
lot('W01','南湖运动看台','shops',163,689,19,93,2);
lot('W02','博学西配楼','class',461,268,22,48,4,-.19);
lot('W02','博学南连翼','office',494,465,44,23,5,-.16);
lot('W02','理学院东配楼','academic',668,418,48,22,4,-.18);
lot('W02','越园生活街','shops',791,580,24,76,2,-.2);
lot('W02','卓园服务点','shops',597,678,57,15,2,-.13);
lot('W02','科教楼西翼','research',514,548,61,51,6,-.18);
lot('W02','新一楼附楼','class',812,309,32,27,4,-.13);
lot('W03','鉴三教学楼','class',1023,-49,71,24,6,-.15);
lot('W03','鉴四教学楼','science',1051,-97,73,29,5,-.15);
lot('W03','北院综合服务楼','shops',1055,-18,58,11,2,-.15);
lot('W03','学海公寓配楼','academic',1436,-19,54,22,6,-.1);
lot('W03','学海生活街','shops',1436,4,83,17,2,-.1);
lot('W03','鉴湖东配楼','class',1328,128,47,22,5,-.12);
lot('W03','鉴湖教学南翼','academic',1038,156,36,18,4,-.16);
lot('W04','西院第一行政楼','office',1388,-595,52,22,4);
lot('W04','西院品字楼','academic',1560,-253,40,23,5);
lot('W04','西院生活服务点','shops',1365,-540,35,17,2);
lot('W04','西院科技楼','research',1606,-375,28,47,6,-.12);
lot('W04','西院实验楼','class',1506,-308,27,24,4);
lot('W05','东院教学配楼','class',1746,-249,35,24,5);
lot('W05','东院工学实验楼','science',1714,-179,69,37,5,-.05);
lot('W05','东院生活服务点','shops',1726,-291,45,12,2);
lot('W05','东院实训楼','research',1937,-472,48,43,6);
lot('W05','东院运动看台','shops',1870,-111,19,76,2);
lot('W06','建安街店铺','shops',-82,1044,64,17,3,-.26);
lot('W06','丁字桥南路街坊','city',-126,869,66,110,11,-.29);
lot('W06','文治街社区','city',74,643,97,71,13,-.26);
for(const name of ['智园一舍','慧园五舍','越苑食堂','思源楼','西院图书馆','北教二'])whut.cycleParking.add(name);
whut.labels.push(['博学广场',...whut.point(565,290)],['鉴湖',...whut.point(1102,208)]);
route('morning','南湖赶早八','穿过博学楼前，从雄楚大道下方直奔鉴湖主楼。',
  'dorm nh west boW bo boE ridge east circle portal mouth exit turn plaza bend jh main eastGate',
  [['dorm','智园'],['west','智苑食堂'],['bo','博学楼'],['east','博学广场东'],['mouth','南湖坡口'],['exit','鉴湖坡口'],['jh','鉴湖站'],['eastGate','鉴湖主楼东']]);
route('lake-ring','鉴湖穿行','沿湖向东出发，穿过北院教学区和球场，绕回迎宾路。',
  'main eastGate northB north court jhN jhWest jh main',
  [['main','鉴湖主楼'],['eastGate','鉴湖东门'],['north','北教三'],['court','北院球场'],['jhN','学海路'],['jh','鉴湖站'],['main','鉴湖主楼']]);
route('campus-link','东西院通勤','从学海路下穿工大路，经西院运动场、飞马广场前往东院。',
  'jhWest jhN ballN inc parkN parking gate1 trackE rose dining pegW horse wut westBus luo eastDoor eastPlaza eastClass teach4 eastBus youth eastGym',
  [['jhWest','北教二'],['ballN','北院球场'],['parkN','孵化楼'],['parking','南门停车场'],['trackE','西院运动场'],['dining','恬苑食堂'],['horse','飞马广场'],['westBus','西院站'],['eastDoor','东院大门'],['teach4','东院教四楼'],['eastBus','东院站'],['eastGym','东院体育馆']]);
route('night-return','佰港城夜归','由商场外街返回校园，经过体育馆，终点在图书馆东侧。',
  'shop mall mallGate corner junction ding culture arena sports poolN park yue liE libE bookE boE',
  [['shop','佰港城外街'],['mallGate','丁字桥南路'],['junction','文治街口'],['culture','文化大厦'],['sports','南湖体育场'],['poolN','体育馆北路'],['yue','越园'],['liE','理工大道'],['libE','南湖图书馆'],['boE','博学东楼']]);
route('avenue','雄楚跨线','从西院经工大路上层穿过北院路口，再沿雄楚大道西行。',
  'back sportW oldGate hong three gongMid eastGate gong xSouth xLake xBend xGate xWest',
  [['back','西院生活区'],['oldGate','西院南门'],['hong','洪达巷口'],['three','工大路三号门'],['eastGate','鉴湖东门'],['gong','雄楚大道'],['xSouth','鉴湖大门'],['xGate','雄楚门'],['xWest','雄楚大道西']]);
whut.hillStep=2;
whut.paintLift=.022;
whut.rise(658,290,48,46,11);
whut.rise(684,315,34,30,6.8);
whut.trail('bole','伯乐山起伏','沿博学东楼背后的林道越过山脊，回到理学院前。',
  [[654,252,0],[651,269,0],[665,276,1.1],[682,283,3.2],[680,298,5.4],[662,299,7.3],[648,293,7.8],
    [641,301,6.9],[642,318,5.4],[654,327,3.5],[676,331,1.1],[691,332,0],[706,333,0]],
  [[0,'博学东楼'],[3,'林荫弯'],[5,'北坡'],[7,'伯乐山'],[9,'南坡'],[12,'理学院']]);
