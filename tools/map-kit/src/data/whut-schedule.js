// @ts-check
import {attendancePhase,dailyRandom,drawWeighted,sessionEnds} from './story-calendar.js';

export const lessonHours=Object.freeze({start:480,deadline:485,end:540});
/** @param {import('./whut-day.js').SchoolSchedule} day
 * @param {import('./whut-events.js').Diary} diary @param {number} minute */
export function lessonPhase(day,diary,minute){
  return attendancePhase(minute,lessonHours,diary.done.class===day.day,day.cancelled);
}

/** @typedef {{id:string,subject:string,en:string,place:string,node:string,name:string,station:string,start:number,weight:number}} Course */
// Place is a registered map landmark. Node is the actual place to stop on the road.
/** @type {Course[]} */
export const courses=[
  {id:'math',subject:'高等数学',en:'Calculus',place:'hall',node:'main',name:'鉴湖主楼',station:'jh',start:476,weight:5},
  {id:'english',subject:'大学英语',en:'English',place:'bo',node:'bo',name:'博学楼',station:'nh',start:476,weight:4},
  {id:'physics',subject:'大学物理',en:'Physics',place:'hall',node:'main',name:'鉴湖主楼',station:'jh',start:476,weight:3},
  {id:'programming',subject:'程序设计',en:'Programming',place:'bo',node:'bo',name:'博学楼',station:'nh',start:476,weight:3},
  {id:'lab',subject:'材料实验',en:'Materials lab',place:'east',node:'teach4',name:'东院教四楼',station:'eastBus',start:467,weight:2},
  {id:'track',subject:'田径',en:'Athletics',place:'stadium',node:'trackE',name:'西院运动场',station:'westBus',start:469,weight:2},
  {id:'badminton',subject:'羽毛球',en:'Badminton',place:'gym',node:'eastGym',name:'东院体育馆',station:'eastBus',start:467,weight:1},
  {id:'design',subject:'创新实践',en:'Design workshop',place:'incubator',node:'parkN',name:'孵化楼',station:'jh',start:474,weight:2},
];
/** @param {number} day @param {number} seed @param {string} [savedId] */
export function courseFor(day,seed,savedId){
  if(day===0)return courses[0];
  return courses.find(c=>c.id===savedId)??drawWeighted(courses,dailyRandom(seed,day,55),c=>c.weight)??courses[0];
}

export const library={early:1110,opens:1150,end:1275,closes:1350,lengths:[30,60]};
/** @param {number} minute */
export function studyOptions(minute){
  const {early,opens,closes,lengths,end}=library;
  return minute<early?[]:sessionEnds(minute,opens,closes,lengths,end);
}
/** @param {number} minute @param {boolean} studied */
export function canStudy(minute,studied){
  return !studied&&studyOptions(minute).length>0;
}

/** @param {string} here @param {string} goal @param {readonly string[]} stops
 * @param {(station:string,target:string)=>number} distance @param {string} [required] */
export function usefulStop(here,goal,stops,distance,required){
  if(!goal)return '';
  if(required)return required===here?'':required;
  const best=stops.reduce((a,b)=>distance(a,goal)<=distance(b,goal)?a:b,here);
  return distance(best,goal)+60<distance(here,goal)?best:'';
}
