// @ts-check
// Outdoor estimates on the survey grid. The local +v axis points out of
// campus. Setbacks include the two *different* paths by each dual carriageway.
/** @typedef {[keyof typeof import('./map-assets.js').szuEntrances,number,number,number,number,number]} Entry */
/** Gate, centre, yaw and distances to the left and right gatehouses.
 * @type {Entry[]} */
export const gateSites = [
  ['立德门',-317,-108.9,-1.594,14.9,14.9],
  ['立功门',368.3,-750,-3.116,13.9,11.6],
  ['立言门',218,278,.791,11,7.45],
  ['立业门',-594,469.8,-1.567,6.44,10.38],
  ['立志门',-152.6,-777,3.105,5.98,5.98],
  ['立心门',608.6,-778,-3.054,5.98,5.98],
  ['致远门',268,329.3,-2.41,7.18,7.18],
  ['致新门',666,156.4,1.975,7.18,7.18],
  ['致恒门',244.8,749,.013,5.32,5.32],
  ['致和门',63.5,536.7,-2.035,11.6,17.5],
  ['致诚门',379,582.7,1.588,13.7,16],
];

/** A door is anchored to one actual wall of one surveyed component.
 * Use an approach point to distinguish split footprints and courtyards.
 * @typedef {[number,number,number,string,string,string]} FrontDoor
 * @type {FrontDoor[]} */
export const frontDoors = [
  [230847105,-51,-122,'图书馆北馆','HUIDIAN LIBRARY','library'],
  [230847103,68,-321,'汇星楼','HUIXING BUILDING','tower'],
  [230847104,-137,-44,'汇元楼','HUIYUAN BUILDING','hall'],
  [1455962776,-169,-152,'演会中心','PERFORMING ARTS CENTER','arts'],
  [938357240,138,-654,'汇萃楼','HUICUI BUILDING','arts'],
  [1081134194,282,-671,'汇意楼','HUIYI BUILDING','hall'],
  [231406259,-91,-559,'汇文楼','HUIWEN BUILDING','hall'],
  [1271852287,-31,-718,'汇语楼','HUIYU BUILDING','hall'],
  [230956722,296,-383,'元平体育馆','YUANPING GYMNASIUM','gym'],
  [230956723,287,-500,'北夏馆','BEIXIA HALL','sport'],
  [230957349,248,-584,'至柔馆','ZHIROU HALL','sport'],
  [971088922,262,-161,'荔天餐厅','LITIAN DINING HALL','dining'],
  [231796623,232,-256,'荔山餐厅','LISHAN DINING HALL','dining'],
  [231214221,-193,343,'四海楼','SIHAI BUILDING','hall'],
  [677820638,259,-106,'聚翰斋','JUHAN RESIDENCE','dorm'],
  [231796344,327,-77,'校医院','CAMPUS CLINIC','clinic'],
  [319101979,501,179,'南区餐厅','SOUTH DINING HALL','dining'],
  [231086125,222,425,'致信楼','ZHIXIN BUILDING','lab'],
  [231086125,239,452,'致信楼','ZHIXIN BUILDING','lab'],
  [629940891,475,433,'致理楼','ZHILI BUILDING','lab'],
  [319101983,71,615,'致工楼','ZHIGONG BUILDING','lab'],
];

// A cut here is a pedestrian crossing in the source sheet. Its upper
// storeys can span the void, but the underlying road must remain open.
export const northLibrary = 230847105;
export const stadium = 3110985;
// Estimated outdoor lap basin between the ring road and the changing
// block. Its fenced edge is a fixture, not a fourth rideable shoreline.
export const poolSite = {x:339.33,z:-28.64,yaw:.87,w:27.7,depth:13.84};
export const gymnasium = 230956722;
export const huixing = 230847103;
export const southDorms = new Set([292598302,292598303,292598304,13233284,220880938]);
export const easternResidences = new Set([231214214,231214216,231796434,231796435,
  231796436,3108559,231796624,231572980,677820638,231796341,231796342,231796343]);
export const southwestResidences = new Set([629940893,629940894,629940895,1258216924,1258216925,
  230935209,230935214,230935221,230935722,230935723,230935725,231402252,3112064]);

/** Marked bays outside the travel lanes. Slots are measured from the
 * centre of each row, one bay every 2.68 m. Heading faces the access road.
 * @type {[number,number,number,number[]][]} */
export const parkingRows = [
  [-173.79,-226.21,-2.711,[-2,0,1]],
  [90.18,-267.39,2.87,[-1,2]],
  [-176.94,-390.55,-2.332,[-2,-1,1,2]],
  [21.64,702.71,1.766,[-2,0,2]],
  [170.65,742.65,3.133,[0,1]],
  [262.38,236.36,.775,[-1,0,2]],
];
