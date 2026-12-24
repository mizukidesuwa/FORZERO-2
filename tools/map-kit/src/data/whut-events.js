// @ts-check
import {lessonHours,lessonPhase} from './whut-schedule.js';
import {journal} from '../race/story-mail.js';
/** @typedef {'ride'|'sprint'|'slow'|'shuttle'|'stay'|'via'|'rain'|'night'|'rare'|'friend'|'missed'} Mode */
/** @typedef {[string,string,string,string,string,string,string,string,Mode?,string?]} Scene */
/** @typedef {{id:string,prev:string,origin:string,target:string,title:string,text:string,end:string,en:string,enText:string,finish:string,mode:Mode,via:string}} CampusEvent */
/** @typedef {{id:string,at:number,minute:number,draw:number,meters:number,next:number,ready:number,seen:string[],answered:boolean}} Inbox */
/** @typedef {{mail:import('../race/story-mail.js').Journal,inbox:Inbox,done:Record<string,number>,skipped:Record<string,number>,active:string,started:number,via:boolean,over:boolean,boarded:boolean,last:string,miss:boolean,studied:boolean,studyMinutes:number,decisions:import('./story-calendar.js').Decisions,history:Record<string,number>,purchases?:import('./map-venues.js').VenuePurchase[],plan?:{id:string,at:number,until:number}[],roadLimit?:number}} Diary */
export const outing={radius:190,period:2,chainDays:5,rare:.075,clockRate:.47,lateRate:.12,speed:6.5,wait:4,
  pace:6.2,grace:14,advance:[lessonHours.end,708,720,875,1030,1150,1260,1377,1380],sunset:1020,
  rainChance:.32,gameMinutes:[39,74]};
/** Episodes are played on existing network nodes. Entries supply
 * a short invitation, a request and a separate reply only shown on arrival. A chain can span several days.
 * @type {Record<string,Scene[]>} */
const threads={
  keys:[
    ['dorm','nh','钥匙在我这儿','我在智园站等你，出门了就过来拿吧。','你掏出钥匙才发现，室友给的是宿舍门钥匙。','I have your key','Meet me at Zhiyuan stop to pick it up.','A dorm key. So whose bike did you unlock?'],
    ['nh','canteen','食堂见一面？','丢钥匙的在食堂等着呢，帮我带过去行吗？','失主是你。钥匙上写的学号看着真眼熟。','Meet at the canteen?','The person who lost the key is at the canteen. Can you drop it off?','Your student number is engraved on the tag.'],
    ['canteen','dorm','回来试试钥匙','回智园帮我试试这把钥匙呗，路上慢点。','门开了。宿舍四个人一共配了七把钥匙。','Try the key','Take it back to the dorm and try the lock.','Four roommates, seven keys and one open door.','slow'],
  ],
  roll:[
    ['nh','main','比谁先到？','我先出发啦，鉴湖主楼门口见！','同桌晚了一步，在签到表上给你画了个小皇冠。','Race you to class?','Meet me outside Jianhu Main Hall. First one there wins!','You beat your classmate to the register.','sprint'],
    ['main','bo','上回那节课','帮我去博学楼拿下上次的签到表，老师催我了','第一行就签错了。姓名那一栏写的“到”。','Last class','Pick up last week’s attendance sheet at Boxue Hall.','The first name on it is Present.'],
    ['bo','bo','能进会议吗？','改线上了。你到博学楼停一下，试试链接能不能打开','全组都在等主持人入会。你切回群里，链接是自己发的。','Can you join the call?','Group discussion online. Stop at Boxue Hall and try the link.','Everyone is waiting for the host. That would be you.','stay'],
  ],
  bus:[
    ['nh','jh','帮我留个座','你坐校车去鉴湖站的话，帮我留个靠窗的位子呗。','你留了一路的座位，室友刚发来共享单车的账单。','Save me a seat','Take the shuttle to Jianhu and save me a window seat.','Your roommate went by bike.','shuttle'],
    ['jh','eastBus','到站叫我一声','我想在车上眯会儿。一起坐到东院站吧。','手机振了。睡眠软件祝贺你深睡了整整零分钟。','Wake me at my stop','I could use a nap. Ride with me to East Campus stop.','Zero minutes of deep sleep. Congratulations.','shuttle'],
    ['eastBus','eastLife','带杯豆浆回来','思源路那家还有冰豆浆，帮我带一杯吧。','冰豆浆一口没喝，手先醒了。','Bring back soy milk','Pick up an iced soy milk on Siyuan Road.','Your fingers woke up first.','slow'],
  ],
  parcel:[
    ['dorm','food','帮我取个件呗','我这会儿走不开。东西在慧园，取件码发你了。','你把取件码递过去。店员指了指墙角。你以为那是个衣柜。\n室友这才回消息：“就一把伞啊。他们没给我折起来？”','Pick up a parcel?','I am tied up. I sent you the pickup code for Huiyuan.','One umbrella, shipped fully open.'],
    ['food','dormS','能帮我带回来吗？','把箱子带到智园南路吧，路上慢点。','箱子里响了一声。室友的手机还在里面。','Bring it back?','Take the box to Zhiyuan South. Go easy on the way.','A phone buzzed in the box. Your roommate left it in there.','slow'],
    ['dormS','sports','箱子还在吗？','体育场那边正好用得上，能送过去吗？','纸箱往跑道边一放，大家就开始往里塞外套了。','Still got the box?','The crew at the stadium could use it. Can you drop it off?','As soon as you set the box down, people started putting their jackets in it.'],
  ],
  lunch:[
    ['main','jh','一起去吃面？','鉴湖站那边快开饭了，咱俩比比谁先到。','你跑赢了人群。窗口刚翻牌，第一锅是洗锅水。','Noodles for lunch?','Race me to Jianhu stop before lunch.','First to arrive, just in time for cleaning.','sprint'],
    ['jh','inc','帮忙捎双筷子','去孵化楼的路上，能绕到北教一路拿双筷子吗？','你把筷子递过去。同学夹了一下，整碗面就起来了。','Bring chopsticks','Pick up chopsticks at North Court on your way to the incubator.','The noodles are now one solid piece.','via','court'],
    ['inc','parkN','酱包先别扔','酱包留一下，地库口有人来拿。别洒了啊','来拿的是食堂师傅。他问你从哪儿拿的这么多酱包。','Keep the sauce','Someone is waiting for it at the garage. Try not to spill it.','The cook came to pick them up. He asked where you got so many packets.','slow'],
  ],
  paper:[
    ['inc','court','落了一张纸','有人在北教一路捡到一张纸，说上面有你的名字。','你拿回了一张写着“本页有意留白”的白纸。','Found a page','Someone found a page with your name on it at North Court.','This page intentionally left blank.'],
    ['court','main','稿子印好了','帮我把打印好的稿子带回鉴湖主楼吧。','翻过来一看，背面也是封面。','Copies are ready','Could you bring the printout to Jianhu Main Hall?','You flip it over. Another front cover.'],
    ['main','jhN','帮我看眼打印机','学海路那台打印机一直在响，停下来看看屏幕上写的什么。','显示屏上写着“缺纸”。你低头一看，手里正好捏着刚才那张白纸。','Check the printer','Stop on Xuehai Road to check the printer display.','The printer replied. Out of paper.','stay'],
  ],
  peak:[
    ['boE','boleE','去爬个坡？','从山脊入口上去，沿林道骑到博学东路的山脚。','骑完这个坡，手机记成了爬楼。','Up for a climb?','Take the ridge to the foot of the hill on Boxue East.','Your tracker thinks you took the stairs.','via','ridge'],
    ['boleE','ridge','你那儿有信号吗？','回山脊口停一会儿，看看消息能不能发出去。','信号满格。收到了昨天的验证码。','Any reception?','Stop on the ridge and check your signal.','Five bars. Yesterday’s verification code arrived.','stay'],
    ['ridge','bankE','下山慢点','我在龙韵湖东岸等你，下坡别骑太快。','同学问你山上的风大不大。你一抬手，袖子鼓得像两只气球。','Take it easy downhill','Meet me at the east bank. Take the descent slowly.','It all got caught in your sleeves.','slow'],
  ],
  lake:[
    ['bankW','bank','帮拍张照片','龙韵湖边找个好角度，停稳拍一张水面。','拍的是湖，发群里都以为我在拍天。','Take a photo?','Stop by the lake and take a picture of the water.','You took a picture of the lake. Everyone in the chat thought it was the sky.','stay'],
    ['bank','library','社长想看看','从博学西楼绕一下呗，照片给社长，他在图书馆','社长决定倒过来参赛。作品名《朝下生长的树》。','Show the club','Pass Boxue West and take the photo to the club president at the library.','The photo looks even better upside down.','via','boW'],
    ['library','bookE','摄影社来消息了','社长在图书馆东路等你，过去听听他说啥','社长把手机横过来，又竖了回去。','Photo club update','Stop on Library East to hear the news.','The club president turned the phone sideways, then back again.','stay'],
  ],
  meeting:[
    ['horse','gongda','有空碰个头吗？','我们在工大楼南路，过来聊几分钟？','说好就几分钟，散会时已经过了四十分钟。','Quick meeting?','We’re on Gongda South. Got a few minutes?','A few minutes turned into forty.'],
    ['gongda','westBus','纪要发你了','他在西院站，趁他还没上车把纪要给他吧','文件名长到手机只能显示“真的最终版之”。','Got the minutes?','Get the minutes to West stop before your classmate boards.','Final draft FINAL for real this time.','sprint'],
    ['westBus','westDorm','有份通知要签收','帮忙把这份通知带到西院生活区，等人签个字。','你刚签完，群里又通知明天研究无纸化。','Sign for a notice','Take the notice to West halls for a signature.','Tomorrow’s topic is a paperless campus.'],
  ],
  horse:[
    ['rose','horse','帮忙找个东西','刚在飞马广场画完速写，收拾东西时发现少了一样。','同学拿着画板比划了半天。你以为他在指飞马，原来是让你捡马蹄底下那块橡皮。','Lost something','I left something behind after sketching in Pegasus Plaza.','The horse is fine. The eraser is gone.'],
    ['horse','horseN','换个角度拍一张','去飞马广场北侧，停稳帮我拍张正面照。','照片发到群里，大家都在问后面那个人是谁。','Try another angle','Stop on the north side of Pegasus Plaza for a photo.','Everyone in the chat wants to know who’s in the background.','stay'],
    ['horseN','trackE','去田径场吗？','从礼堂西侧绕到田径场，咱们在入口见。','你先到了，在田径场门口等了会儿。','Heading to the track?','Go past the west side of the hall and meet me at the track.','You got there first and waited by the entrance.','via','hallW'],
  ],
  east:[
    ['eastBus','teach4','你能来接我吗？','我在教四楼门口等你，穿白衣服的那个。','教四楼门口站了八个穿白衣服的。你问他在哪儿，他说：“树旁边。”','Come find me?','Look for a white shirt outside Teaching 4.','They said to meet by a tree. Which tree?'],
    ['teach4','eastLib','帮我还本书','这书今天到期，帮我还到东院图书馆呗','书里掉出一张三年前的便签，上面写着“明天还”。','Return a book','The book is due at East Library today.','A three-year-old note says return tomorrow.'],
    ['eastLib','garden','有人找这张卡','失主在桂竹园等你，沿桂竹园路慢慢送过去吧。','送到了。卡是书签，打印得过于逼真。','Found a card','Take the card to Guizhu Garden. Ride carefully.','It was a very convincing bookmark.','slow'],
  ],
  study:[
    ['library','library','到图书馆了吗？','你在馆前停一下，给我拍张照片呗。','发完才发现玻璃里反射着你头上的头盔。','At the library yet?','Stop outside the library for a photo for your roommate.','Your helmet gave it away.','stay'],
    ['library','libS','哪儿能充电？','沿理工大道找找看，还有没有空插座。','还有个空插座，旁边贴着“请勿占座”。','Any sockets free?','Check Ligong Avenue for a free outlet.','The last outlet is labelled no reservations.'],
    ['libS','bookW','笔记带了吗？','把笔记带给图书馆西路的同学。','同学翻开第一页就还给你了。笔记本一直是空的。','Got the notes?','Meet your classmate on Library West with the notes.','A perfectly blank notebook.'],
  ],
  sport:[
    ['sports','poolN','体育课集合了','在体育馆北路集合，停稳等老师点名。','你刚停好车，老师就念到了你的名字。','PE is starting','Stop on Gym North for roll call.','They called your name just as you parked.','stay'],
    ['poolN','arena','接我这一棒','接力棒帮忙送到体育馆啊，下一棒等着呢','交棒成功。室友说接下来是自由活动。','Take the baton','Get the baton to the arena before the next leg starts.','The baton made it. Class dismissed.','sprint'],
    ['arena','culture','来领个奖','把奖牌带到文化大厦，路上小心。','奖牌送到了。几条带子缠在一起，解了半天。','Pick up the prize','Take the medal to Culture Tower. Ride carefully.','You spent a while untangling the medal ribbons.','slow'],
  ],
  friend:[
    ['dorm','canteen','早饭给你留了','昨天谢谢你帮我带饭，今天换我请。食堂见！','豆浆是热的。他还在杯套上画了你骑车的样子。','Saved you breakfast','Thanks for lunch yesterday. Meet me at the canteen for breakfast.','Hot soy milk and a little drawing of your bike.','friend'],
    ['canteen','nh','杯套别丢','把杯套带到智园站，有人等着收。','杯套换了一次叫醒服务。室友把自己的闹钟挪到了你枕头旁。','Keep the sleeve','Someone at Zhiyuan stop needs that cup sleeve.','Your roommate moved the alarm to your pillow.'],
    ['nh','dorm','回来一趟呗','宿舍里一直有声音，你回来听听。','床头一个闹钟，枕头底下还有一个。','Come back a minute?','Something in the dorm keeps making a noise. Come listen.','One alarm by the bed, another under the pillow.'],
  ],
  drizzle:[
    ['canteen','west','能送把伞吗？','下雨了，能把我的折叠伞送到博学西路吗？','伞送到了。接伞的人穿着一件连体雨衣。','Bring an umbrella?','It is raining. Could you bring my umbrella to Boxue West?','Your friend is in a full rain suit.','rain'],
    ['west','boW','等雨小点吧','到博学西楼找个屋檐，停一会儿。','伞干了，裤脚湿了。','Wait out the rain','Stop under the eaves at Boxue West Hall.','Dry umbrella, wet trousers.','stay'],
    ['boW','dorm','衣服收了吗？','宿舍群有人问阳台上还有谁的衣服，快回去看看。','衣服都收进来了，就剩室友的袜子还挂在外面。','Laundry still out?','Get back to the dorm and check the balcony before it rains.','You got the laundry in. Your roommate’s socks are still outside.','sprint'],
  ],
  missed:[
    ['dorm','zhiyuan','早上怎么没来？','点完名了。我在理工北路，要来拍下笔记吗？','同桌把笔记发来了。最后一页写着“此处没听懂，等你来了问你”。','Missed you in class','Want the notes? Meet me on Ligong North.','Lin sent the notes. The last page says “Ask you about this part.”','missed'],
    ['zhiyuan','boW','上课拍照了吗？','去博学西楼拿课堂照片，补一下笔记。','拍得最清楚的是同桌后脑勺上的两个旋。','Any lecture photos?','Pick up the lecture photos at Boxue West.','The clearest part of the photo is the back of your classmate’s head.'],
    ['boW','boE','课件发你了','你从博学楼前路过来吧，顺便把课件带到东楼','解压以后只有一个快捷方式。','Here are the slides','Take the slides to Boxue East.','The archive contained a shortcut.'],
  ],
  night:[
    ['mall','shop','顺路带杯喝的？','我在佰港城外街多点了一杯，你能来拿吗？','是杯热水。你看了眼小票，没拿错。','Grab a drink?','Your friend ordered an extra drink on Mall Street. Pick it up.','Hot water. You checked the receipt. Right order.','night'],
    ['shop','mallGate','末班车还在吗？','去外街西口帮忙看末班车开走没有。','末班车还在，司机也在等他点的那杯茶。','Last bus still there?','Check the last bus at the mall gate.','The driver is waiting for the same tea.'],
    ['mallGate','culture','到家报个平安','你走文治街口去文化大厦的话，帮我看看路灯亮没','你发了句一路有灯。室友秒回，宿舍的除外。','Check in on the way','Go past Wenzhi Junction on the way to Culture Tower. Are the streetlights on?','Light all the way, except in the dorm.','via','junction'],
  ],
  secret:[
    ['bank','bankW','往湖西边看看','你来龙韵湖西岸看看，我是不是眼花了？','湖里有两个月亮。你一转车把，其中一个也跟着转了。','Look west','Meet me at the west bank of the lake.','One was your own headlight.','rare'],
    ['bankW','bankE','去对岸看看？','从湖西岸骑到湖东岸，换个方向看看。','骑到对岸一看，那两个月亮也跟过来了。','Try the other bank?','Ride to the east bank for another look.','Both moons followed you across the lake.'],
    ['bankE','portal','再陪我骑一段','沿湖边骑到雄楚门，到那儿就回去。','到雄楚门时，月亮刚好被云挡住了。','One more stretch?','Follow the lakeside to Xiongchu Gate.','A cloud covered the moon just as you reached Xiongchu Gate.'],
  ],
};
/** @type {CampusEvent[]} */
export const campusEvents=Object.entries(threads).flatMap(([key,rows])=>rows.map(
  ([origin,target,title,text,end,en,enText,finish,mode='ride',via=''],i)=>({
    id:key+i,prev:i?key+(i-1):'',origin,target,title,text,end,en,enText,finish,mode,via,
  })));
/** @param {Partial<Diary>} [old] @param {boolean} [resume] @returns {Diary} */
export function newDiary(old={},resume=false) {
  const inbox={id:'',at:0,minute:0,draw:0,meters:0,next:0,ready:0,seen:[],answered:false};
  return {mail:journal(),done:{...old.done},skipped:{...old.skipped},active:'',started:0,via:false,over:false,boarded:false,last:'',miss:false,studied:false,studyMinutes:0,decisions:structuredClone(old.decisions??{}),history:{...old.history},
    ...(resume?structuredClone(old):{}),purchases:resume&&Array.isArray(old.purchases)?structuredClone(old.purchases):[],inbox:resume&&old.inbox?structuredClone(old.inbox):inbox};
}
/** @param {CampusEvent} e @param {import('./whut-day.js').SchoolSchedule} date
 * @param {Diary} diary @param {number} time */
export function availableEvent(e,date,diary,time) {
  const {day}=date,{done,skipped}=diary;
  if(diary.active||time>=1380||skipped[e.id]===day||
     day-done[e.id]<outing.period)return false;
  if(e.prev&&(done[e.prev]==null||day-done[e.prev]>outing.chainDays||done[e.prev]<=done[e.id]))return false;
  if(!e.prev&&campusEvents.some(n=>n.prev===e.id&&done[e.id]!=null&&day-done[e.id]<=outing.chainDays&&!(done[n.id]>=done[e.id])))return false;
  if(e.mode==='rare')return date.hidden&&time>=1140;
  if(e.mode==='rain')return date.rain;
  if(e.mode==='friend')return time<690&&done.favour!=null&&day>done.favour&&day-done.favour<=outing.chainDays;
  if(e.mode==='night')return time>=1140;
  if(e.mode==='missed')return lessonPhase(date,diary,time)==='absent';
  if(e.id==='roll0')return time<lessonHours.deadline&&done.class!==day&&!(date.cancelled&&time>=lessonHours.start);
  if(e.id==='bus0')return time<1130;
  if(e.id==='sport0'||e.id==='peak0')return time<1170;
  if(e.id==='paper0')return time<1080;
  if(e.id==='study0')return time>=810;
  if(e.id==='lunch0')return time>=660&&time<810;
  if(e.id==='meeting0')return time>=810&&time<1140&&date.meeting!=='none';
  return true;
}
/** @param {import('./whut-day.js').SchoolSchedule} date @param {Diary} diary @param {number} time
 * @param {(node:string)=>number} distance */
export function nearbyEvents(date,diary,time,distance) {
  return campusEvents.filter(e=>distance(e.origin)<=outing.radius&&availableEvent(e,date,diary,time))
    .sort((a,b)=>Number(!!b.prev)-Number(!!a.prev)||distance(a.origin)-distance(b.origin));
}
/** @param {CampusEvent} event @param {number} distance */
export const sprintLimit=(event,distance)=>event.mode==='sprint'?Math.ceil(distance/outing.pace+outing.grace):0;
/** @param {CampusEvent} event @param {boolean} en */
export function ruleText(event,en) {
  /** @type {Record<string, readonly [string, string]>} */
  const conditions={
    slow:['全程不超过 '+outing.speed*3.6+' km/h，不能坐校车','Limit '+outing.speed*3.6+' km/h. No shuttle.'],
    sprint:['倒计时结束前停稳，不能坐校车','Stop before time runs out. No shuttle.'],
    via:['经过中途标记，再到终点','Pass the waypoint first'],
    stay:['停稳 '+outing.wait+' 秒','Hold still for '+outing.wait+' seconds'],
    shuttle:['必须搭校车到站','Arrive by shuttle'],
  };
  return (conditions[event.mode]??['到标记处停稳','Stop at the marker'])[en?1:0];
}
/** @param {CampusEvent} event @param {boolean} miss @param {boolean} en */
export function reply(event,miss,en) {
  if(!miss)return en?event.finish:event.end;
  return (en?'Missed. ':'未完成。')+ruleText(event,en);
}

/** @param {Diary} diary @param {CampusEvent} event @param {number} day @param {boolean} success */
export function recordEvent(diary,event,day,success) {
  if(diary.active!==event.id||diary.done[event.id]===day||diary.skipped[event.id]===day)return false;
  (success?diary.done:diary.skipped)[event.id]=day;
  diary.active='';
  diary.last=event.id;
  diary.miss=!success;
  return true;
}
