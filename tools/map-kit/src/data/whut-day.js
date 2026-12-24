// @ts-check
import {dailyRandom} from './story-calendar.js';
import {courseFor,library,lessonHours} from './whut-schedule.js';
import { outing } from './whut-events.js';
import { venueLedgerSummary } from './map-venues.js';
import { navigationRules } from './navigation.js';
import { randomSource } from '../core/math.js';

/** Times are game minutes. Motion, waiting and arrival use simulated seconds. */
export const schoolDay=Object.freeze({
  lightsOut:23*60, morning:7*60+56, classStart:lessonHours.start, deadline:lessonHours.deadline, classEnd:lessonHours.end, limit:210,
  lunchEnd:810,meetingEnd:1020,changeAt:12*60, arrive:10, stop:1.15, stationRadius:22, cruise:16, accel:2.5, layover:1.6, saveEvery:4,
  nightStart:19*60,dayLength:7,...navigationRules,hold:.65,reminderAt:27,noticeCooldown:18,
  homePace:.25,dormTime:22*60+57,regular:0,extraChance:.42,closedChance:.18,
  times:{lunch:11*60+48,meeting:14*60+35,evening:library.opens,one:20*60+28,again:22*60+46,library:library.end},
  stops:{nh:'南湖智园站',jh:'鉴湖站',westBus:'西院站',eastBus:'东院站'},
  faces:{nh:'west',jh:'main',westBus:'horse',eastBus:'teach4'},
  links:['nh west boW bo boE ridge east circle portal mouth exit turn plaza bend jh jhWest jhN ballN inc parkN parking gate1 trackE rose dining pegW horse wut westBus luo eastDoor eastPlaza eastClass teach4 eastBus'],
  tasks:{roam:'',walk:'nh',lesson:'main',meet:'horse',move:'teach4',browse:'library',study:'library',mall:'mall',home:'dorm'},
  names:{roam:'自由骑行',walk:'智园站',lesson:'鉴湖主楼',meet:'飞马广场',move:'东院教四楼',browse:'南湖图书馆',study:'南湖图书馆',mall:'佰港城入口',home:'智园宿舍'},
});
/** @typedef {keyof typeof schoolDay.tasks} TaskId */
/** @typedef {ReturnType<typeof scheduleDay>} SchoolSchedule */
/** @typedef {import('../race/story-package.js').StoryNode} Node */
/** @param {unknown} id @returns {id is TaskId} */
export function schoolTask(id) {
  return typeof id==='string'&&Object.hasOwn(schoolDay.tasks,id);
}
/** @type {Record<string,import('../race/story-package.js').LocalAction>} */
export const schoolActions={'campus-ride':p=>p.mapId==='whut'&&p.mapRevision==='whut-1'&&schoolTask(p.task)};
/** The first day teaches the route. Each following week draws its own extra meetings.
 * @param {number} day @param {number} seed @param {string} [savedCourse] @param {import('./story-calendar.js').Decisions} [decisions] */
export function scheduleDay(day,seed,savedCourse,decisions={}) {
  // Avalanche adjacent days before the shared linear generator's first draw.
  let key=(seed+Math.imul(day,0x9e3779b9))>>>0;
  key=Math.imul(key^(key>>>16),0x85ebca6b);
  key=Math.imul(key^(key>>>13),0xc2b2ae35);
  const rng=randomSource((key^(key>>>16))>>>0);
  const weekday=day%schoolDay.dayLength;
  const regular=weekday===schoolDay.regular;
  const extra=!regular&&rng()<schoolDay.extraChance;
  const meeting=day===0?'meet':regular||extra?['meet','online','move','cancel'][Math.floor(rng()*4)]:'none';
  const cancelled=day>0&&rng()<schoolDay.closedChance;
  const notice=rng()<.5?'临时点名改成了按座位点。别坐到隔壁班！':'同桌发来定位，教室在台阶上面，车停楼下。';
  const yesterday=decisions['life-alarm'];
  const early=yesterday?.day===day-1&&yesterday.choice==='a';
  const course={...courseFor(day,seed,savedCourse)};
  if(early)course.start-=3;
  const moved=day>0&&!cancelled&&['hall','bo'].includes(course.place)&&dailyRandom(seed,day,511)()<.16;
  const previousRoom=moved?course.name:'';
  if(moved){
    const {place,node,name,station}=courseFor(day,seed,course.place==='hall'?'english':'math');
    Object.assign(course,{place,node,name,station});
  }
  return {day,seed,course,early,moved,previousRoom,weekday,regular,extra,meeting,cancelled,notice,rain:day>0&&rng()<outing.rainChance,hidden:rng()<outing.rare,
    label:'第 '+(Math.floor(day/7)+1)+' 周　周'+'一二三四五六日'[weekday]};
}

/** @param {TaskId} id @param {string} next @param {boolean} [cancelled] @returns {import('../race/story-package.js').StoryNode} */
function ride(id,next,cancelled=false) {
  const branches=/** @type {import('../race/story-package.js').StoryBranch[]} */([]);
  for(const [equals,to] of Object.entries({mall:'game',free:'roam',outing:'report',goLesson:'lesson',goMeet:'meet',goMove:'move',lunch:'lunch',
    notice:'notice',library:'library',goMall:'mall',goHome:'home',goStudy:'study',goLibrary:'browse',sleep:'summary'}))
    if(to!==next)branches.push({status:'completed',fact:'arrived',equals,next:to});
  if(id==='roam')branches.push({status:'completed',fact:'arrived',equals:'lesson',next:cancelled?'closed':'here'});
  branches.push({status:'completed',next});
  if(id==='lesson'||id==='roam')branches.push({status:'failed',next:'late'});
  const status=({roam:'lesson',lesson:'lesson',walk:'lesson',meet:'project',move:'project',browse:'study',study:'study',home:'home',mall:'mall'})[id];
  return {type:'activity',id,status,action:'campus-ride',parameters:{mapId:'whut',mapRevision:'whut-1',task:id},
    branches,fallback:id};
}
/** @param {string} id @param {string} speaker @param {string} text @param {string} next @returns {Node} */
const say=(id,speaker,text,next)=>({type:'dialogue',presentation:'dialogue',id,speaker,text,next});
/** @param {string} id @param {[string,string,string][]} choices @returns {import('../race/story-package.js').ChoiceNode} */
const choose=(id,choices)=>({type:'choice',id,options:choices.map(([optionId,text,next])=>({optionId,text,next}))});
/** @param {SchoolSchedule} schedule @returns {import('../race/story-package.js').StoryPackage} */
export function whutStory({meeting,cancelled,course}) {
  const join=meeting==='online'?'online':meeting==='move'?'move':'meet';
  const people=[{id:'room',name:'室友阿哲'},{id:'class',name:'班群'},{id:'project',name:'项目群'}];
  const place=(/** @type {string} */landmarkId)=>({mapId:'whut',mapRevision:'whut-1',landmarkId});
  /** @param {string} id @param {string} conversation @param {string} text @param {[string,string,string][]} options @returns {Node} */
  const chat=(id,conversation,text,options)=>({...choose(id,options),conversation,text,presentation:'phone'});
  return {format:'forzero-story',schemaVersion:2,id:'whut-day',version:'4',
    requires:['messages','map','schedule'],contacts:people,conversations:people.map(p=>({id:p.id,title:p.name,contact:p.id})),
    schedule:[{id:'lesson',time:'08:00',title:course.subject,place:place(course.place)},
      {id:'project',time:'14:35',title:'周会',place:place(meeting==='move'?'east':'pegasus')},
      {id:'home',time:'23:00',title:'智园宿舍',place:place('dorm')},
      {id:'mall',time:'19:10',title:'佰港城',place:place('mall')},
      {id:'food',time:'11:48',title:'帮带午饭',place:place('jianhu')},
      {id:'study',time:'19:10',title:'晚自习',place:place('library')}],
    chapters:[{
    id:'morning',entry:'roam',nodes:[
      ride('walk','lesson'),ride('lesson',cancelled?'closed':'here'),
      say('here','同桌','你到得正好！老师刚念到你前面那个名字。','roam'),
      say('closed','课代表','今天停课。消息发早了怕你没醒，特地等你到教室再发。','roam'),
      say('late','同桌','点完名了，靠窗那儿还给你留着。明天咱俩把闹钟搁床底下算了','roam'),
      ride('roam','roam',cancelled),say('report','校园消息','收到新回复。','roam'),
      chat('lunch','room','帮我带份午饭？',[['yes','帮带一份热干面','food'],['no','今天带不了啊','pass'],['open','先去别处逛逛','roam']]),
      {type:'activity',id:'food',status:'food',action:'courier',parameters:{mapId:'whut',mapRevision:'whut-1',landmarkId:'jianhu'},
        branches:[{status:'completed',next:'thanks'},{status:'failed',next:'cold'},
          {status:'cancelled',fact:'landmarkId',equals:'jianhu',next:'roam'}],fallback:'food'},
      say('thanks','室友','拿到了！你连筷子都带了，今天我帮你收衣服。','roam'),
      say('cold','室友','面已经坨成饼了。没事，我本来也在纠结吃面还是吃饼。','roam'),
      say('pass','室友','行，我下楼买。顺便帮你排上洗衣机。','roam'),
      chat('notice','project','周会的时间定了。',[['join',meeting==='online'?'点开会议链接':meeting==='move'?'改去东院教四楼':'赶去飞马广场',join],['decline','发请假消息','leave'],['open','先不回群消息','roam']]),
      ride('meet',meeting==='cancel'?'cancel':'minutes'),ride('move','minutes'),
      say('minutes','会议纪要','第一项，减少周会。第二项，下次开会聊聊怎么减少周会。','roam'),
      say('cancel','项目群','会不开了。来都来了，在飞马广场合个影吧','roam'),
      say('online','项目群','“听得到吗？”\n“听得到。”\n“好，那今天就到这里。”','roam'),
      say('leave','项目群','行。纪要就一行，我直接念给你听吧','roam'),
      chat('library','room','晚上一起去自习？',[['study','去图书馆自习','study'],['mall','绕去维佳佰港城','mall'],['open','今天没有安排','roam'],['back','现在就回去','home']]),
      ride('browse','roam'),ride('study','quiet'),ride('mall','roam'),
      say('quiet','自习室','合上电脑，拔掉充电器。旁边趴着睡觉的同学抬头看了一眼，又趴下了。','roam'),
      choose('game',[['one','就打一把','show'],['learn','今天要学习','study'],['open','先去别处逛逛','roam']]),
      say('show','滴蜡DX','就打一把','unread'),
      say('encore','滴蜡DX','真是最后一把','last'),
      say('unread','宿舍群　7 条未读','室友问你在哪儿。你把“刚到”改成“快到了”，又把手机放回了口袋。','again'),
      choose('again',[['last','真是最后一把','encore'],['back','现在就回去','home'],['study','去补晚自习','study'],['open','先去别处逛逛','roam']]),
      say('last','宿舍群　23 条未读','一把变成了三把。手机还剩 6%，室友发来一张充电宝的照片，配文“我留着呢”。','home'),
      ride('home','summary'),
      choose('summary',[['next','进入明天','finish'],['ride','继续骑行','roam']]),
      {type:'end',id:'finish'},
    ],
  }]};
}

/** Old saves referred to three chapters. Stable node IDs now live together so
 * that branch jumps can happen in either direction without a second engine.
 * @param {ReturnType<typeof whutStory>} story @param {string} [fromVersion] */
export function schoolMigration(story,fromVersion='1') {
  const nodes=Object.fromEntries(story.chapters[0].nodes.map(n=>[n.id,n.id]));
  if(fromVersion==='3')return {fromVersion,nodes};
  return {fromVersion,nodes:{...nodes,roll:'roam',noon:'roam',evening:'roam',lunch:'roam',notice:'roam',library:'roam'}};
}

/** @param {SchoolSchedule} schedule @param {Record<string,string>} choices @param {Record<string,unknown>} facts */
export function daySummary(schedule,choices,facts) {
  const log=/** @type {import('./whut-events.js').Diary|undefined} */(facts.diary);
  const morning=schedule.cancelled?'早八停课了。':log&&log.done.class!==schedule.day?
    (log.done.missed0===schedule.day?'早八缺勤，同桌把笔记发来了。':'早八缺勤。'):facts.late?'早八迟到了，进门时全班都抬了头。':'早八点名，答了声“到”。';
  const meeting=schedule.meeting==='none'||!choices.notice?'':choices.notice==='decline'?'周会请了假。':
    schedule.meeting==='online'?'线上周会只说了三个字。':schedule.meeting==='cancel'?'白跑了一趟飞马广场。':'开了一次关于减少周会的周会。';
  const fun=choices.again==='last'?'打了三次“最后一把”。':choices.game==='one'?'这次真的只打了一把。':'';
  const spent=log?.purchases?.length?venueLedgerSummary({purchases:log.purchases},false).text:'';
  const evening=fun+(log?.studied?(log.studyMinutes?'在图书馆学了 '+log.studyMinutes+' 分钟。':'上了晚自习。'):'')+(log?.done.favour===schedule.day?'室友把你的衣服收好了。':choices.lunch==='no'?'下楼的室友给你留了杯豆浆。':'')+spent;
  return [morning+meeting,evening].filter(Boolean).join('\n');
}
