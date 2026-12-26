// @ts-check
// Outdoor game stops, estimates along the surveyed streets. The menus,
// prices, shuttle timings and June activities are for free riding only.
/** @typedef {import('./map-venues.js').MapVenueSpec} Venue */
/** @typedef {import('./map-venues.js').VenueItem} Item */

export const liyuan = {
  cruise: 7.6, lane: 1.85, platform: 4.05, radius: 10, wait: 3.4, dwell: 3,
  north: 222088986, circle: 222088984, gym: 222088985, east: 488453361, west: 231407864, ridge: 1434756580,
  // Metres from the start of each surveyed way, following the clockwise service.
  stops: [
    { id:'ligong', name:'立功门', enName:'Ligong Gate', way:222088986, at:68 },
    { id:'yuanping', name:'元平体育馆', enName:'Yuanping Gym', way:222088985, at:55 },
    { id:'clinic', name:'校医院', enName:'Campus Clinic', way:488453361, at:401 },
    { id:'sports', name:'南区运动广场', enName:'South Sports Plaza', way:488453361, at:550 },
    { id:'sihai', name:'四海楼', enName:'Sihai Hall', way:488453361, at:1107 },
    { id:'lide', name:'立德门', enName:'Lide Gate', way:231407864, at:548 },
    { id:'huixing', name:'汇星楼', enName:'Huixing Hall', way:1434756580, at:305 },
  ],
};

/** Each divided road uses its actual carriageway in survey order.
 * @type {{ways:number[], kind:import('./commute.js').VehicleKind, counts:[number,number,number], oneWay?:boolean,
 * lane:number, exitLane?:number}[]} */
export const yuehaiTraffic = [
  {ways:[488453361,231407864,1434756580],kind:'ebike',counts:[7,13,21],lane:3.25},
  {ways:[231530787],kind:'shared',counts:[2,4,7],lane:2.7},
  {ways:[231530782],kind:'bike',counts:[1,3,5],lane:2.5},
  {ways:[231664133],kind:'service',counts:[1,2,3],lane:1.75},
  {ways:[231530786],kind:'bike',counts:[2,4,6],lane:1.57},
  {ways:[231676385],kind:'ebike',counts:[2,4,7],lane:2.8},
  {ways:[220883468],kind:'ebike',counts:[4,7,12],lane:3.15},
  {ways:[231086120],kind:'shared',counts:[1,2,4],lane:2.65},
  // Nanhai Avenue, Shennan Avenue, Baishi / Xuefu and Gaoxin South 10th.
  {ways:[25482634,633620698,231067700,679999332,231067709],kind:'car',counts:[4,7,11],oneWay:true,lane:1.6},
  {ways:[69570022,633620770,231067704,679999336,633620768,633620769],kind:'car',counts:[4,7,11],oneWay:true,lane:1.6},
  {ways:[1050921384,633620766,1463427748,633620767,1578094737],kind:'car',counts:[4,8,11],oneWay:true,lane:1.4},
  {ways:[1578094746,633620701,1049950455,633620700,1050921382],kind:'car',counts:[4,8,12],oneWay:true,lane:1.4},
  // Baishi has a through lane on the centreline. The last westbound
  // turn leaves the divided three-lane section for two-lane Xuefu.
  {ways:[28240194,1466225963,987583389],kind:'car',counts:[5,8,12],oneWay:true,lane:0,exitLane:1.45},
  {ways:[328900405,1463853522,1463853523],kind:'car',counts:[4,7,11],oneWay:true,lane:0},
  {ways:[96327307],kind:'car',counts:[3,5,8],oneWay:true,lane:1.6},
  {ways:[689220808],kind:'car',counts:[3,5,8],oneWay:true,lane:1.6},
  {ways:[1051817800,26922965,69347634,1463622133,1466141381],kind:'car',counts:[4,7,10],oneWay:true,lane:1.5},
];

/** @param {string} id @param {string} name @param {string} enName @param {number} price
 * @param {string} reply @param {string} enReply @returns {Item} */
function item(id,name,enName,price,reply,enReply) {
  return {id,name,enName,price,timeCost:5,reply,enReply};
}

/** @param {string} id @param {Venue['kind']} kind @param {string} name @param {string} enName
 * @param {string} district @param {string} enDistrict @param {Venue['entry']} entry
 * @param {string} summary @param {string} enSummary @param {...Item} items
 * @returns {Omit<Venue,'radius'>} */
function stop(id,kind,name,enName,district,enDistrict,entry,summary,enSummary,...items) {
  return {id,kind,name,enName,district,enDistrict,entry,summary,enSummary,
    mode:'card',landmarkId:id,approachNode:id,items};
}

export const yuehaiVenues = [
  stop('south-library','library','图书馆南馆','South Library','汇智楼','Huizhi Hall',[21.1,22.5],
    '把车停在石阶外，读一页馆藏校史。','Browse the campus archives outside the library steps.',
    item('archive','翻看旧校图','Open an old campus map',0,'旧图上两湖之间的弯道，今天骑起来还是一样长。','The bend between the lakes still looks familiar.')),
  stop('upper-lake','life','上湖观景点','Upper Lake Lookout','文山湖','Wenshan Lake',[-141,48.7],
    '沿北岸往西可以看见湖面上的倒影。','Follow the north shore west to see the reflections.',
    item('print','取湖景明信片','Pick a lake postcard',2,'明信片背面盖了一枚六月的邮戳。','There is a June postmark on the back.')),
  stop('wenshan-dining','dining','文山湖餐厅','Wenshan Canteen','文山湖','Wenshan Lake',[-230.4,308.7],
    '两湖之间的校道口，窗口有热饭和凉茶。','Hot meals and herbal tea by the road between the lakes.',
    item('rice','豉油鸡饭','Soy chicken rice',12,'饭盒里还多了一勺卤汁。','The rice comes with an extra spoonful of sauce.'),
    item('tea','菊花茶','Chrysanthemum tea',3,'冰块叮当作响。','Ice clinks in the cup.')),
  stop('memory','life','荔园纪念点','Liyuan Keepsakes','立德门','Lide Gate',[-343,-88],
    '校门边的纪念章刻着两座跨区桥。','A stamp by the gate shows both campus bridges.',
    item('stamp','盖双桥纪念章','Stamp the twin bridges',0,'翻开手账，两座桥留在了同一页。','Both bridges fit on the same page.')),
  stop('time-square','life','时光广场','Time Square','汇元楼','Huiyuan Hall',[-182.6,-100.2],
    '毕业寄语板上还空着一角。','There is room for one more message on the class board.',
    item('note','留下毕业寄语','Leave a message',0,'你写下了「下次还在西门等」。','You wrote “Meet at West Gate next time.”')),
  stop('north-library','library','北馆还书点','North Library Returns','汇典楼','Huidian Hall',[-34.9,-90.2],
    '毕业离校前来还书，也能交换旧书。','Return a loan or exchange a used book before graduation.',
    item('exchange','换一本旧书','Swap a book',0,'翻到最后，夹着一片压平的荔枝叶。','A pressed lychee leaf marks the last page.')),
  stop('huiwen','shop','汇文楼文印点','Huiwen Print Desk','教学区','Teaching District',[-111.9,-471],
    '路边自助文印机可以印一张环校图。','The roadside printer has a campus loop map.',
    item('map','打印环校图','Print a loop map',1,'汇星楼前面的弯道被红笔圈了起来。','The bend at Huixing is circled in red.')),
  stop('art','life','汇萃楼毕业展','Huicui Degree Show','北环路','North Loop',[131.1,-753.1],
    '展架上挂着今年毕业生画的荔园。','Student illustrations of Liyuan line the outdoor display.',
    item('book','取作品折页','Take a leaflet',0,'封面是杜鹃山的树影。','The cover shows the trees on Dujuan Hill.')),
  stop('loop','life','毕业环校跑','Graduation Run','北区田径场','North Track',[368.6,-500.7],
    '六月环校活动从田径场出发，经过汇萃楼和汇星楼。','The June run heads past Huicui and Huixing from the track.',
    item('bib','领取环校号码布','Pick up a running bib',0,'号码布背面印着一圈北区的线路。','The north loop is printed on the back.')),
  stop('graduation','shop','毕业季摊位','Graduation Booth','元平体育馆','Yuanping Gym',[370.3,-409.3],
    '体育馆外的摊位可以领花、挑毕业合影道具。','Pick a flower or a prop for the graduation photo.',
    item('bouquet','取一枝向日葵','Get a sunflower',6,'向日葵用深红色的丝带扎好了。','A crimson ribbon holds the stem.'),
    item('sign','借一块合影牌','Borrow a photo prop',0,'合影牌上写着「荔园见」。','The sign reads “See you in Liyuan.”')),
  stop('lychee','shop','六月荔枝补给站','June Lychee Stand','汇星楼','Huixing Hall',[41.8,-288.6],
    '冰盘里放着新鲜的荔枝，环校途中可以来歇脚。','Fresh lychees on ice for a break on the campus loop.',
    item('fruit','领一小串荔枝','Take a lychee cluster',0,'剥开青红的果皮，汁水沾到了手上。','Cool juice runs over your fingers.'),
    item('drink','荔枝冰茶','Lychee iced tea',5,'杯底还有几粒果肉。','A few pieces of fruit sit at the bottom.')),
  stop('alumni','life','校友广场','Alumni Plaza','深大北路','North Road',[209.9,-329.2],
    '骑行社的毕业合照在这里取景。','This is the cycling club graduation photo spot.',
    item('photo','翻看车协相册','Browse the club album',0,'同一个弯道，每届都有新的车队经过。','A new team rounds the same bend each year.')),
  stop('lishan','dining','荔山餐厅','Lishan Canteen','东部学生区','East Residence',[232.2,-256.3],
    '食堂门口设了外带窗口。','Takeaway counter by the residence halls.',
    item('rolls','鲜虾肠粉','Shrimp rice rolls',8,'热肠粉和甜酱油分开装好。','The soy sauce comes in a separate cup.')),
  stop('litian','dining','荔天餐厅','Litian Canteen','东部学生区','East Residence',[217.8,-175.9],
    '取餐架在宿舍之间的校道旁。','A pickup shelf faces the road between the dorms.',
    item('noodles','牛腩捞面','Beef brisket noodles',13,'面上铺满了炖软的牛腩。','Tender brisket covers the noodles.'),
    item('soup','绿豆沙','Mung bean dessert',4,'冰凉的绿豆沙带一点陈皮味。','Chilled mung beans with a hint of tangerine peel.')),
  stop('parcel','shop','东区自提柜','East Parcel Lockers','聚翰斋','Juhan Hall',[234.5,-119.4],
    '小件从路边柜取，大件要去服务台。','Pick up small parcels here. Larger boxes go to the desk.',
    item('parcel','取毕业包裹','Collect a parcel',0,'纸箱里装的是一叠冲印好的合照。','The parcel holds a stack of class photos.')),
  stop('south-sports','life','运动场饮水点','Sports Water Station','南区运动广场','South Sports Plaza',[321.7,-30.7],
    '沿场边校道向南可以接上召南桥。','Ride south along the field to reach Zhaonan Bridge.',
    item('refill','装满水壶','Refill bottle',0,'水壶外壁很快结了一层细小的水珠。','Condensation beads up on the bottle.')),
  stop('hill','life','杜鹃山路口','Dujuan Hill Trailhead','杜鹃山','Dujuan Hill',[-128.1,214.4],
    '在林下歇脚，沿坡向北可到图书馆南馆。','Rest in the shade or head north to South Library.',
    item('leaf','取植物导览卡','Take a field guide',0,'卡片上画着荔枝和榕树的叶片。','The card compares lychee and banyan leaves.')),
  stop('south-food','dining','南区餐厅','South Canteen','沧海校区','Canghai',[484.8,175.7],
    '周南桥南端，饭点有外带便当。','Lunch boxes near the south end of Zhounan Bridge.',
    item('box','叉烧双拼饭','Barbecue rice box',14,'盒边有两片清脆的青瓜。','Two slices of cucumber sit beside the rice.')),
  stop('south-dorm','shop','南区宿舍便利店','South Dorm Shop','沧海校区','Canghai',[584,224.7],
    '沿着餐厅外的弯道向东就能看到小店。','A small shop east of the canteen bend.',
    item('milk','冰牛奶','Cold milk',4,'拧开瓶盖，一口气喝完。','An ice-cold bottle of milk hits the spot.')),
  stop('zhixin','life','致信楼骑行驿站','Zhixin Cycle Stop','沧海校区','Canghai',[207.4,395.5],
    '跨桥后可以在这里看看南区的校园指引。','Check the south campus guide after crossing the bridge.',
    item('guide','领取南区导览','Take a guide',0,'背面标出了两座桥的引坡。','Bridge approaches are marked on the back.')),
  stop('park','life','荔香公园导览点','Lixiang Park Guide','荔香公园','Lixiang Park',[-773.1,-342.5],
    '园路导览标出了古荔林和阳光草坪。','Find the old lychee grove and lawn on the park guide.',
    item('walk','领取园路折页','Pick up a park map',0,'折页里夹着一张古荔树的线描。','The insert shows a drawing of an old lychee tree.')),
  stop('university','shop','园区咖啡车','Campus Coffee Cart','虚拟大学园','Virtual University Park',[754.2,259.3],
    '路边咖啡车供骑行的人短暂停靠。','Take a quick break at the roadside coffee cart.',
    item('coffee','冰美式','Iced americano',12,'纸杯套印着园区的天际线。','The sleeve shows the district skyline.')),
  stop('software','dining','街角简餐','Corner Kitchen','软件产业基地','Software Industry Base',[311.2,878.9],
    '沿街裙楼下的小店提供外带简餐。','Grab a takeaway meal under the office towers.',
    item('sandwich','鸡蛋三文治','Egg sandwich',10,'三文治用蜡纸仔细包了两层。','The sandwich comes wrapped in two layers of wax paper.')),
];
