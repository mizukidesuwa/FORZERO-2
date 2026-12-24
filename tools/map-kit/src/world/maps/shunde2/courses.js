// @ts-check
import { ROAD_Y } from '../../../core/math.js';
import { shunde2Descriptions, shunde2Names as names } from '../../../data/shunde2-places.js';
import { joinTrack, makeCourse, travelTable } from '../../geometry.js';
import { park2BridgeRoad, park2Path, park2RoadDistance, park2RoutePts } from './layout.js';

/** @param {number} start @param {number} end */
const main = (start, end) => ({ path: park2Path, start: park2RoadDistance(start), end: park2RoadDistance(end) });

const archwayStart = 508;
/**
 * Keep legacy checkpoint stations aligned after local edits to the main road.
 * @param {[number, string, number][]} gates
 * @param {number} length
 * @param {{ courseFrom: number, start: number, end: number }[]} sections
 */
function routeGates(gates, length, sections) {
  return gates.map(([distance, label, half], index) => {
    if (index === gates.length - 1) return /** @type {[number, string, number]} */ ([length, label, half]);
    let adjusted = distance;
    for (const { courseFrom, start, end } of sections) {
      const reference = Math.max(start, Math.min(end, start + distance - courseFrom));
      adjusted += park2RoadDistance(reference) - park2RoadDistance(start) - (reference - start);
    }
    return /** @type {[number, string, number]} */ ([adjusted, label, half]);
  });
}

/**
 * @param {{ rows: { distance: number, p: [number, number, number] }[] }} path
 * @param {(x: number, z: number) => number} heightAt
 * @returns {{ profile: [number, number][], gain: number, loss: number }}
 */
function buildElevation(path, heightAt) {
  /** @type {[number, number][]} */
  const profile = [];
  let gain = 0, loss = 0, previous = null;
  for (const { distance, p: [x, , z] } of path.rows) {
    const h = heightAt(x, z);
    if (previous !== null) {
      gain += Math.max(0, h - previous);
      loss += Math.max(0, previous - h);
    }
    profile.push([distance, h]);
    previous = h;
  }
  return { profile, gain, loss };
}

/**
 * @typedef {{ index: number, startGate: number, finishGate: number, name: string, from: number, to: number, color: string }} CourseStage
 * @param {{ park2BridgePath: { rows: unknown[], length: number }, park2Height: (x: number, z: number) => number }} spec
 * @returns {{ lakeCourse: object, climbCourse: object, descentCourse: object, grandCourse: object, shunde2Courses: object[] }}
 */
export function createShunde2Courses({ park2BridgePath, park2Height }) {
  const bridgeRev = travelTable(
    park2BridgeRoad.slice().reverse().map(([x, z]) => [x, ROAD_Y, z]),
    3.5,
  );
  // 下山折返弯（row 717 [269.9, 413.8] 沿盘山路下行至 row 605 [366.8, 227.5]，长 334.0 m）
  const revClimb = travelTable(
    park2RoutePts.slice(605, 718).reverse().map(([x, z]) => [x, ROAD_Y, z]),
    4.0,
  );

  // 1. 栖霭湖环线（严格闭合环线）
  const lakePath = joinTrack([
    main(archwayStart, 1802.5),
    { path: bridgeRev, start: 0, end: bridgeRev.length },
    main(0, archwayStart),
  ]);
  const lakeCourse = Object.assign(
    makeCourse(
      'shunde2-lake',
      names.lakeLoop,
      shunde2Descriptions.lake,
      lakePath,
      routeGates([
        [0, names.gate, 4.0],
        [220, names.westBend, 4.0],
        [440, names.westShore, 4.0],
        [660, names.southBay, 4.0],
        [880, names.greenway, 4.0],
        [1100, names.eastShore, 4.0],
        [1294.5, names.climbFork, 4.2],
        [1435.7, names.bridge, 3.5],
        [1700, names.northernApproach, 4.0],
        [1873, names.towerFoot, 4.0],
        [lakePath.length, names.finish, 4.0],
      ], lakePath.length, [{ courseFrom: 0, start: archwayStart, end: 1802.5 }]),
      lakePath.length,
      { absolute: true, campus: 'shunde2', revision: 7, thresholds: [.96, 1.11, 1.29] },
    ),
    { elevation: buildElevation(lakePath, park2Height), hasPhysicalStartGate: true },
  );

  // 2. 叠岫岭登高赛（含半山碎石段）
  const climbPath = joinTrack([
    { path: park2BridgePath, start: 34.4, end: park2BridgePath.length },
    main(1802.5, 3331.7),
  ]);
  const climbCourse = Object.assign(
    makeCourse(
      'shunde2-climb',
      names.climbRace,
      shunde2Descriptions.climb,
      climbPath,
      [
        [0, names.bridge, 3.5],
        [145, names.climbFork, 4.2],
        [330, names.hairpin, 4.5],
        [488, names.midpoint, 4.5],
        [720, names.eastWood, 4.5],
        [960, names.overlook, 4.5],
        [1210, names.westClimb, 4.5],
        [1445, names.summitFork, 4.5],
        [climbPath.length, names.summitPlaza, 4.2],
      ],
      climbPath.length,
      { absolute: true, campus: 'shunde2', revision: 6, thresholds: [.96, 1.12, 1.32] },
    ),
    { elevation: buildElevation(climbPath, park2Height) },
  );

  // 3. 叠岫岭下行赛（1479.5 m，-45 m 高速下山）
  const descentPath = joinTrack([
    main(3331.7, 3630.1),
    main(2960, 3105),
    { path: revClimb, start: 0, end: revClimb.length },
    { path: bridgeRev, start: 0, end: bridgeRev.length },
    main(0, archwayStart),
  ]);
  const descentCourse = Object.assign(
    makeCourse(
      'shunde2-descent',
      names.descentRace,
      shunde2Descriptions.descent,
      descentPath,
      [
        [0, names.summitPlaza, 4.2],
        [185, names.westReturn, 4.2],
        [300, names.northReturn, 4.5],
        [445, names.descentFork, 4.5],
        [625, names.fastBend, 4.5],
        [780, names.climbFork, 4.2],
        [939, names.bridge, 3.5],
        [1150, names.northernApproach, 4.0],
        [1376, names.towerFoot, 4.0],
        [descentPath.length, names.finish, 4.0],
      ],
      descentPath.length,
      { absolute: true, campus: 'shunde2', thresholds: [.96, 1.11, 1.30] },
    ),
    { elevation: buildElevation(descentPath, park2Height) },
  );

  // 4. 栖霭湖脊耐力赛（严格闭合环线 + 2 分段隔离上下山 3D 箭头）
  const grandPath = joinTrack([
    main(archwayStart, 2145),
    main(3105, 3630.1),
    main(2960, 3105),
    { path: revClimb, start: 0, end: revClimb.length },
    { path: bridgeRev, start: 0, end: bridgeRev.length },
    main(0, archwayStart),
  ]);
  const grandCourse = Object.assign(
    makeCourse(
      'shunde2-grand',
      names.endurance,
      shunde2Descriptions.endurance,
      grandPath,
      routeGates([
        [0, names.gate, 4.0],
        [220, names.westBend, 4.0],
        [440, names.westShore, 4.0],
        [660, names.southBay, 4.0],
        [880, names.greenway, 4.0],
        [1100, names.eastShore, 4.0],
        [1294.5, names.climbFork, 4.2],
        [1475, names.hairpin, 4.5],
        [1637, names.middleFork, 4.5],
        [1864, names.summitPlaza, 4.2],
        [2048, names.westReturn, 4.2],
        [2164, names.northReturn, 4.5],
        [2309, names.descentFork, 4.5],
        [2488, names.fastBend, 4.5],
        [2643, names.lowerReturn, 4.2],
        [2802.5, names.bridge, 3.5],
        [3015, names.northernApproach, 4.0],
        [3240, names.towerFoot, 4.0],
        [grandPath.length, names.finish, 4.0],
      ], grandPath.length, [
        { courseFrom: 0, start: archwayStart, end: 2145 },
        { courseFrom: 2145 - archwayStart, start: 3105, end: 3630.1 },
      ]),
      grandPath.length,
      { absolute: true, campus: 'shunde2', revision: 7, thresholds: [.96, 1.12, 1.30] },
    ),
    { elevation: buildElevation(grandPath, park2Height), hasPhysicalStartGate: true },
  );
  /** @type {CourseStage[]} */
  const grandStages = [
    {
      index: 0,
      startGate: 0,
      finishGate: 9,
      name: names.ascentStage,
      from: grandCourse.gates[0].distance,
      to: grandCourse.gates[9].distance,
      color: '#dcec9f',
    },
    {
      index: 1,
      startGate: 9,
      finishGate: grandCourse.gates.length - 1,
      name: names.descentStage,
      from: grandCourse.gates[9].distance,
      to: grandCourse.gates.at(-1).distance,
      color: '#9fe2dc',
    },
  ];
  /** @type {typeof grandCourse & { stages: CourseStage[] }} */ (grandCourse).stages = grandStages;

  const shunde2Courses = [lakeCourse, climbCourse, descentCourse, grandCourse];
  return { lakeCourse, climbCourse, descentCourse, grandCourse, shunde2Courses };
}
