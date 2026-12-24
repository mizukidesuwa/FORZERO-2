// @ts-check
/** @typedef {{via:string, allow:('stop'|'works')[], fraction:number}} StopSite
 * @typedef {{sites:StopSite[], trips:string[][], gates:string[][], leftHand?:boolean}} EncounterDistrict */
// Distances in metres, speeds in m/s, time in simulation seconds.
export const encounterRules = Object.freeze({
  clearLane:2.4,  separation:145, minHalf:4.5, junctionClear:38, gateClear:48,
  approach:42, recovery:25, sight:130, braking:3.8, reaction:1.25, maxRider:22.3,
  platoonGap:2.3, rushGap:1.85, turnSpeed:3.1, cornerRadius:9, yieldDistance:9,
  waiting:2.2, conflictWindow:2.6, queueSeconds:3, turnAdvance:12, mergeTime:3, wavePeriod:[130,86,63], stationJitter:.08,
  pilotSpeed:6, slowSpeed:4.75, fastSpeed:8.4, throughSpeed:5.6,
  inner:1.18, middle:2.55, curbInset:1.12, spacing:3.8, taper:.28,
  lightHz:1.35, minApproach:6, warningFade:1.2, laneShift:22, maxShift:3.2,
  headway:1.35, prioritySteps:5, queueGap:3.2, predictionStep:.5,
  avoidanceLook:32, avoidancePeriod:.15, avoidanceGap:1.45,
});
export const encounters = {
  wave:{id:'wave',area:'street',bands:[0,1,2,3,4,5,6],weight:3,advance:5.5,duration:9,cooldown:36,
    span:22,bypass:2.4,mutex:'junction',asset:'shared',contact:'vehicle'},
  stop:{id:'stop',area:'avenue',bands:[0,1,2,3,4,5,6],weight:5,advance:6,duration:9,cooldown:40,
    span:12,bypass:3.2,mutex:'kerb',asset:'shuttle',contact:'vehicle'},
  works:{id:'works',area:'avenue',bands:[0,1,2,3,4,5,6],weight:3,advance:7,duration:19,cooldown:60,
    span:21,bypass:3.6,mutex:'kerb',asset:'service',contact:'cones'},
};
