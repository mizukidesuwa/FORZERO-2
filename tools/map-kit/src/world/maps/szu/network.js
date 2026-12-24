// @ts-check
import { ROAD_Y } from '../../../core/math.js';
import { courseFrame, joinTrack, offsetVertex, pointDistance, section, street, travelTable } from '../../geometry.js';
import { seedRoadNetwork } from '../../road-network.js';
import {
  betweenLakes, campusGates, cityLinks, eastTeachingCrossing,
  hillReturn, hospitalCrossing, lakeRim, learningLink, lectureCross,
  libraryEastConnector, librarySouth, northSpine, northToSouth, openStreets, parkWalks,
  researchConnector, roads, southConnector, southToLake, sportsConnector, teachingConnector,
  throughCenter, westReturn, westToNorth,
} from './layout.js';

export function shenzhenSeedRoads() {
  const [nanhai, shennan, baishi, cityEast] = openStreets.map(s => s.path);
  const [lideNorth, , lizhi, , liyan, , lixin] = cityLinks.map(s => s.path);
  /** @param {import('../../road-network.js').RoadPath} road @param {number} offset */
  const lane = (road, offset) => travelTable(road.rows.map(
    (/** @type {{distance:number}} */ row) => offsetVertex(courseFrame(road, row.distance), offset, ROAD_Y)));
  const nanhaiNorth = lane(nanhai, -5.7), shennanEast = lane(shennan, 11.0);
  const baishiEast = lane(baishi, 4.20), eastNorth = lane(cityEast, -3.65);

  const lideCurve = joinTrack([section(lideNorth, [-92.35, 22.3], [-113, 22]),
    section(street([[-113, 22], [-116, 18], [-117, 11], [-117, 2]]))]);
  const parkEntry = joinTrack([section(street([[-125, -112], [-126, -119], [-128, -123], [-131, -124]])),
    section(parkWalks[1], [-131, -124], [-167, -125])]);
  const dIn = pointDistance(parkWalks[0], [-167, -125]), dOut = pointDistance(parkWalks[0], [-234, -192]);
  const parkSouth = joinTrack([{ path: parkWalks[0], start: dIn, end: dOut }]);
  const parkNorth = joinTrack([section(parkWalks[2], [-234, -192], [-227.5, -223]),
    section(street([[-227.5, -223], [-226.5, -228.5], [-222.5, -231.2], [-216, -232], [-206, -232]]))]);
  const lizhiCurve = joinTrack([section(street([[30, -233], [36.5, -232.2], [39.5, -229], [40, -224]])),
    section(lizhi, [40, -224], campusGates[1].xy), section(roads[9], campusGates[1].xy, [11, -149])]);

  const liyanCurve = joinTrack([section(roads[10], [107, 151], campusGates[3].xy),
    section(liyan, campusGates[3].xy, [99.1, 186.8]), section(street([[99.1, 186.8], [105, 191], [114, 191.5], [124, 189.2]]))]);
  const baishiTurn = joinTrack([section(baishiEast, [124, 189.2], [178, 175.5]),
    section(street([[178, 175.5], [184, 171], [188.5, 162], [190.4, 145]]))]);
  const lixinCurve = joinTrack([section(street([[281.5, -124], [283, -130], [282.14, -134.8]])),
    section(lixin, [282.14, -134.8], campusGates[5].xy), section(roads[12], campusGates[5].xy, [247, -142])]);

  /** @param {readonly number[]} point */
  const xy = point => [point[0], point[2]];
  const points = {
    west: [-92, 39], westCentre: [-92, 25], westTeach: [-103, -7], northLecture: [-33, -78],
    research: [86, -134], sports: [130, -171], northeast: [149, -185], eastLixin: [247, -142], eastSport: [192, -56], eastTeach: [153, -20],
    eastHosp: [143, 0], eastCentre: [142, 30], eastLibrary: [138, 60], south: [107, 151], southFork: [8, 176],
    lakeSouth: [-62, 188], southwest: [-114, 203], southGate: [-166, 222], westNorth: [-91, -158], north: [-52, -161],
    lecture: [11, -149], spine: [-46, -20], eastSpine: [90, -21], centralLake: [-52, 15], centralSouth: [24, 18],
    hospital: [84, 12], hillWest: [-64, 44], hillEast: [1, 72], lakeWest: [-66, 103], lakeEast: [-2, 91],
    southLibrary: [-3, 107], libraryCorner: [77, 75], library: [102, 33],
    nanhaiLide: xy(lideCurve.rows.at(-1).p), nanhaiPark: xy(parkEntry.rows[0].p),
    parkEast: [-167, -125], parkWest: [-234, -192], shennanPark: xy(parkNorth.rows.at(-1).p),
    tencent: [-12, -234], shennanLizhi: xy(lizhiCurve.rows[0].p),
    baishiLiyan: xy(liyanCurve.rows.at(-1).p), eastCorner: xy(baishiTurn.rows.at(-1).p),
    vup: [252, -70], eastCityLixin: xy(lixinCurve.rows[0].p),
  };
  const network = seedRoadNetwork(points, [
    [westToNorth, '北区环道', 'west', 'westCentre', 'westTeach', 'northLecture', 'research', 'sports', 'northeast'],
    [northToSouth, '东侧环道', 'northeast', 'eastLixin', 'eastSport', 'eastTeach', 'eastHosp', 'eastCentre', 'eastLibrary', 'south'],
    [southToLake, '南侧环道', 'south', 'southFork', 'lakeSouth', 'southwest', 'southGate'],
    [westReturn, '西岸林荫道', 'southwest', 'west'],
    [teachingConnector, '北区教学道', 'westTeach', 'westNorth', 'north', 'lecture'],
    [lectureCross, '汇文楼联络道', 'lecture', 'northLecture'],
    [learningLink, '教学区联络道', 'northLecture', 'spine'],
    [northSpine, '东侧横街', 'westTeach', 'spine', 'eastSpine', 'eastTeach'],
    [sportsConnector, '体育馆外侧', 'sports', 'eastSport'],
    [researchConnector, '研究区联络道', 'research', 'eastSpine'],
    [eastTeachingCrossing, '教学楼外道', 'eastSpine', 'hospital'],
    [hospitalCrossing, '校医院联络道', 'hospital', 'eastHosp'],
    [throughCenter, '中央联络道', 'westCentre', 'centralLake', 'centralSouth', 'hospital', 'eastCentre'],
    [betweenLakes, '双湖之间', 'centralLake', 'hillWest', 'lakeWest', 'lakeSouth'],
    [hillReturn, '杜鹃山坡脚', 'hillWest', 'hillEast'],
    [southConnector, '南馆外道', 'centralSouth', 'hillEast', 'lakeEast', 'southLibrary', 'southFork'],
    [lakeRim, '文山湖畔', 'lakeEast', 'lakeWest'],
    [librarySouth, '南馆外环', 'southLibrary', 'libraryCorner', 'library'],
    [libraryEastConnector, '东侧联络道', 'libraryCorner', 'eastLibrary'],
    [lideCurve, '立德门通道', 'westCentre', 'nanhaiLide'],
    [nanhaiNorth, '南海大道', 'nanhaiLide', 'nanhaiPark'],
    [parkEntry, '荔香公园东口', 'nanhaiPark', 'parkEast'],
    [parkSouth, '荔香公园步道', 'parkEast', 'parkWest'],
    [parkNorth, '荔香公园北口', 'parkWest', 'shennanPark'],
    [shennanEast, '深南大道', 'shennanPark', 'tencent', 'shennanLizhi'],
    [lizhiCurve, '立志门通道', 'shennanLizhi', 'lecture'],
    [liyanCurve, '立言门通道', 'south', 'baishiLiyan'],
    [baishiTurn, '白石路', 'baishiLiyan', 'eastCorner'],
    [eastNorth, '东侧联络路', 'eastCorner', 'vup', 'eastCityLixin'],
    [lixinCurve, '立心门通道', 'eastCityLixin', 'eastLixin'],
  ], {
    north: '北区教学楼', sports: '体育馆北侧', eastCentre: '东侧教学区', lakeWest: '文山湖',
    southGate: '南侧环道', library: '南图书馆',
    parkWest: '荔香公园', tencent: 'Southizzahut 大厦 · 深南大道', vup: '深圳虚拟大学园',
  }, 320, 1080, [[librarySouth, '南馆外环', 'library', 'eastCentre']]);
  return { ...network, cityAccess: true };
}
