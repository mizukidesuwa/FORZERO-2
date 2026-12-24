// @ts-check
import { legacyShunde2CourierNames, shunde2Names as names } from './shunde2-places.js';
import { yuehaiVenues } from './yuehai-life.js';
import { londonVenues } from './bloomsbury-life.js';

/** @typedef {{ id: string, name: string, district: string, courseId: string, gateIndex: number, storyNode?: string }} CourierSite */
/** @typedef {CourierSite | { id:string, name:string, district:string, entry:readonly [number,number] }} DeliverySite */

/** @type {Readonly<Record<string, readonly DeliverySite[]>>} */
export const COURIER_SITE_SPECS = {
  bloomsbury: londonVenues.map(({id,name,district,entry})=>({id,name,district,entry})),
  yuehai: yuehaiVenues.map(({id,name,district,entry})=>({id,name,district,entry})),
  whut: [
    {id:'dorm',name:'智园',courseId:'morning',gateIndex:0,district:'南湖南院'},
    {id:'canteen',name:'智苑食堂',courseId:'morning',gateIndex:1,district:'南湖南院'},
    {id:'bo',name:'博学楼',courseId:'morning',gateIndex:2,district:'南湖南院'},
    {id:'jianhu',name:'鉴湖站',courseId:'morning',gateIndex:6,district:'南湖北院',storyNode:'jh'},
    {id:'hall',name:'鉴湖主楼',courseId:'lake-ring',gateIndex:0,district:'南湖北院'},
    {id:'incubator',name:'孵化楼',courseId:'campus-link',gateIndex:2,district:'南湖北院'},
    {id:'stadium',name:'西院运动场',courseId:'campus-link',gateIndex:4,district:'西院'},
    {id:'pegasus',name:'飞马广场',courseId:'campus-link',gateIndex:6,district:'西院'},
    {id:'east',name:'东院教四楼',courseId:'campus-link',gateIndex:9,district:'东院'},
    {id:'gym',name:'东院体育馆',courseId:'campus-link',gateIndex:11,district:'东院'},
    {id:'mall',name:'佰港城外街',courseId:'night-return',gateIndex:0,district:'文治街'},
    {id:'library',name:'南湖图书馆',courseId:'night-return',gateIndex:8,district:'南湖南院'},
  ],
  gdut: [
    { id:'gate', name:'大学城南门', courseId:'gongyi', gateIndex:0, district:'工大广场' },
    { id:'cs', name:'工学一号馆', courseId:'gongyi', gateIndex:2, district:'计算机学院' },
    { id:'lab', name:'工学三号馆', courseId:'gongyi', gateIndex:3, district:'工学馆东路' },
    { id:'east', name:'大学城东门', courseId:'gongyi', gateIndex:5, district:'建艺东路' },
    { id:'lake', name:'团结湖东岸', courseId:'tuanknot', gateIndex:0, district:'团结湖' },
    { id:'library', name:'广工图书馆', courseId:'tuanknot', gateIndex:1, district:'知行大道' },
    { id:'square', name:'勤奋广场', courseId:'tuanknot', gateIndex:2, district:'创新大道' },
    { id:'dorm', name:'生活东区', courseId:'dorm-express', gateIndex:1, district:'生活东区' },
    { id:'class', name:'教学六号楼', courseId:'dorm-express', gateIndex:4, district:'环教路' },
    { id:'culture', name:'文化活动中心', courseId:'dorm-express', gateIndex:5, district:'挑战路' },
    { id:'west', name:'第二饭堂', courseId:'cricket', gateIndex:0, district:'生活西区' },
    { id:'gym', name:'体育馆', courseId:'cricket', gateIndex:3, district:'体育北路' },
  ],
  zzu: [
    { id:'admin', name:'综合管理中心', courseId:'four-gardens', gateIndex:8, district:'五星广场' },
    { id:'engineering', name:'工科园', courseId:'yuanhe', gateIndex:1, district:'天健大道' },
    { id:'science', name:'理科园', courseId:'yuanhe', gateIndex:2, district:'天健大道' },
    { id:'clock', name:'元和广场', courseId:'yuanhe', gateIndex:3, district:'钟楼' },
    { id:'arts', name:'文科园', courseId:'yuanhe', gateIndex:4, district:'毓秀路' },
    { id:'east', name:'东门', courseId:'yuanhe', gateIndex:5, district:'启明广场' },
    { id:'lake', name:'凌波桥东', courseId:'meihu', gateIndex:1, district:'眉湖' },
    { id:'pine', name:'松园', courseId:'four-gardens', gateIndex:2, district:'秋实路' },
    { id:'mum', name:'菊园', courseId:'four-gardens', gateIndex:3, district:'亭云路' },
    { id:'sports', name:'本源体育场', courseId:'four-gardens', gateIndex:4, district:'厚德大道' },
    { id:'lotus', name:'荷园', courseId:'four-gardens', gateIndex:6, district:'荷园商业街' },
    { id:'willow', name:'柳园', courseId:'four-gardens', gateIndex:7, district:'泊月路' },
    { id:'library', name:'图书馆北侧', courseId:'heyuan', gateIndex:6, district:'毓秀路' },
    { id:'hill', name:'厚山', courseId:'houshan', gateIndex:4, district:'亭云路' },
  ],
  szu: [
    { id: 'huiwen-square', name: '汇文楼广场', courseId: 'endurance', gateIndex: 0, district: '北区书院' },
    { id: 'huidian-north', name: '汇典楼 · 北馆', courseId: 'libraries', gateIndex: 1, district: '图书馆群' },
    { id: 'huizhi-south', name: '汇智楼 · 南馆', courseId: 'libraries', gateIndex: 2, district: '图书馆群' },
    { id: 'conference-center', name: '演会中心', courseId: 'libraries', gateIndex: 8, district: '中央广场' },
    { id: 'yuanping-gym', name: '元平体育馆', courseId: 'canghai-tech', gateIndex: 11, district: '体育中心' },
    { id: 'wenshan-lakeside', name: '文山湖畔', courseId: 'lakes', gateIndex: 1, district: '双湖绿道' },
    { id: 'dujuan-ridge', name: '杜鹃山脊', courseId: 'dujuan-climb', gateIndex: 7, district: '山地坡道' },
    { id: 'lide-gate', name: '立德门', courseId: 'lixiang-park', gateIndex: 1, district: '西门大道' },
    { id: 'lixiang-park', name: '荔香公园 · 南山明珠', courseId: 'lixiang-park', gateIndex: 3, district: '市政公园' },
    { id: 'southizzahut', name: 'Southizzahut 大厦 · 深南大道', courseId: 'lixiang-park', gateIndex: 5, district: '科技大道' },
  ],
  ucl: [
    { id: 'main-quad', name: 'UCL · Main Quad', courseId: 'quad-sprint', gateIndex: 0, district: 'Gower St' },
    { id: 'cruciform', name: 'Cruciform Building', courseId: 'quad-sprint', gateIndex: 1, district: 'Gower St' },
    { id: 'student-centre', name: 'Student Centre', courseId: 'alleyway-slalom', gateIndex: 9, district: 'Gordon St' },
    { id: 'gordon-square', name: 'Gordon Square', courseId: 'square-circuit', gateIndex: 1, district: 'Bloomsbury' },
    { id: 'tavistock-square', name: 'Tavistock Square', courseId: 'st-pancras-squares', gateIndex: 7, district: 'Bloomsbury' },
    { id: 'russell-square', name: 'Russell Square', courseId: 'square-circuit', gateIndex: 3, district: 'Bloomsbury' },
    { id: 'senate-house', name: 'Senate House', courseId: 'store-museum-gp', gateIndex: 5, district: 'Malet St' },
    { id: 'ioe', name: 'IOE · Bedford Way', courseId: 'square-circuit', gateIndex: 2, district: 'Bedford Way' },
    { id: 'british-museum', name: 'British Museum · Montague', courseId: 'store-museum-gp', gateIndex: 6, district: 'Montague St' },
    { id: 'st-pancras-church', name: 'St Pancras Church', courseId: 'st-pancras-squares', gateIndex: 1, district: 'Euston Rd' },
  ],
  shunde: [
    { id: 'gate-plaza', name: '顺峰山牌坊广场', courseId: 'qingyun-lake', gateIndex: 0, district: '北门广场' },
    { id: 'flower-walk', name: '桂海芳丛', courseId: 'qingyun-lake', gateIndex: 1, district: '花海步道' },
    { id: 'west-shade', name: '西岸林荫', courseId: 'qingyun-lake', gateIndex: 2, district: '青云湖西' },
    { id: 'south-shore', name: '南岸开阔段', courseId: 'qingyun-lake', gateIndex: 3, district: '青云湖南' },
    { id: 'fubo-bridge', name: '九孔伏波桥', courseId: 'qingyun-lake', gateIndex: 4, district: '双湖交汇' },
    { id: 'qingyun-pagoda', name: '青云塔山脚', courseId: 'qingyun-lake', gateIndex: 5, district: '塔影湖岸' },
    { id: 'forest-slope', name: '林荫缓坡', courseId: 'shenbu-climb', gateIndex: 1, district: '神步山上山' },
    { id: 'terrace', name: '山腰短平台', courseId: 'shenbu-climb', gateIndex: 3, district: '神步山腰' },
    { id: 'shenbu-lookout', name: '神步山观景台', courseId: 'shenbu-climb', gateIndex: 6, district: '山顶观景' },
    { id: 'descent-foot', name: '坡脚减速线', courseId: 'shenbu-descent', gateIndex: 5, district: '神步山下坡' },
  ],
  shunde2: [
    { id: 'wuying-plaza', name: names.station, courseId: 'shunde2-lake', gateIndex: 0, district: names.neighborhood },
    { id: 'west-bank', name: names.westShore, courseId: 'shunde2-lake', gateIndex: 2, district: names.westDistrict },
    { id: 'south-bay', name: names.southBay, courseId: 'shunde2-lake', gateIndex: 3, district: names.southDistrict },
    { id: 'greenway', name: names.greenway, courseId: 'shunde2-lake', gateIndex: 4, district: names.foothillDistrict },
    { id: 'east-shore', name: names.eastShore, courseId: 'shunde2-lake', gateIndex: 5, district: names.eastDistrict },
    { id: 'weixi-bridge', name: names.bridge, courseId: 'shunde2-lake', gateIndex: 7, district: names.bridgeDistrict },
    { id: 'mistperch-tower-foot', name: names.towerFoot, courseId: 'shunde2-lake', gateIndex: 9, district: names.towerDistrict },
    { id: 'layercrag-hairpin', name: names.hairpin, courseId: 'shunde2-climb', gateIndex: 2, district: names.slopeDistrict },
    { id: 'overlook', name: names.overlook, courseId: 'shunde2-climb', gateIndex: 5, district: names.midDistrict },
    { id: 'summit-plaza', name: names.summitPlaza, courseId: 'shunde2-climb', gateIndex: 8, district: names.summitDistrict },
  ],
};

/** @param {string} mapId @param {string} value @param {readonly DeliverySite[]} [sites] */
export function courierProgressId(mapId, value, sites = COURIER_SITE_SPECS[mapId] ?? []) {
  const oldName = mapId === 'shunde2' && Object.hasOwn(legacyShunde2CourierNames, value)
    ? legacyShunde2CourierNames[/** @type {keyof typeof legacyShunde2CourierNames} */ (value)]
    : value;
  return sites.find(site => site.id === value || site.name === oldName)?.id ?? value;
}
export const courierRulesRevision = 'courier-delivery-v1';
export const courierMultiOrderRules = Object.freeze({
  maxActiveOrders: 3,
  collisionPenaltySec: 3,
  joltThreshold: .78,
  joltPenaltySec: 1.5,
  penaltyCooldownMs: 1800,
  streakBonusSec: 6,
});
