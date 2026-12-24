// @ts-check
import { yuehaiVenues } from './yuehai-life.js';
import { londonVenues } from './bloomsbury-life.js';

/** @typedef {'arcade' | 'dining' | 'shop' | 'library' | 'life'} VenueCategory */
/** @typedef {'morning' | 'noon' | 'evening' | 'night'} VenuePeriod */
/**
 * @typedef {{
 *   id: string,
 *   name: string,
 *   enName: string,
 *   price: number,
 *   timeCost: number,
 *   reply: string,
 *   enReply: string,
 *   periods?: readonly VenuePeriod[],
 * }} VenueItem
 */
/**
 * @typedef {{
 *   id: string,
 *   kind: VenueCategory,
 *   name: string,
 *   enName: string,
 *   district: string,
 *   enDistrict: string,
 *   entry: readonly [number, number],
 *   radius: number,
 *   approachNode: string,
 *   landmarkId?: string,
 *   storyNodes?: readonly string[],
 *   mode: 'arcade' | 'card',
 *   summary: string,
 *   enSummary: string,
 *   items: readonly VenueItem[],
 * }} MapVenueSpec
 */
/**
 * @typedef {{
 *   venueId: string,
 *   venueName: string,
 *   enVenueName?: string,
 *   itemId: string,
 *   itemName: string,
 *   enItemName?: string,
 *   price: number,
 *   minute?: number,
 * }} VenuePurchase
 */
/** @typedef {{ purchases: VenuePurchase[] }} VenueLedger */

/** @type {Readonly<Record<VenueCategory, Readonly<{ color: string, zh: string, en: string, badge: string }>>>} */
export const VENUE_CATEGORY_META = Object.freeze({
  arcade: Object.freeze({ color: '#ff824f', zh: '电玩娱乐', en: 'Arcade', badge: 'DX' }),
  dining: Object.freeze({ color: '#f3b749', zh: '校园食堂', en: 'Canteen', badge: '餐' }),
  shop: Object.freeze({ color: '#78d2f4', zh: '商铺便民', en: 'Shops', badge: '店' }),
  library: Object.freeze({ color: '#59e4b4', zh: '图书馆', en: 'Library', badge: '书' }),
  life: Object.freeze({ color: '#9ee073', zh: '校园生活', en: 'Campus', badge: '点' }),
});

export const MAP_VENUE_RULES = Object.freeze({
  stopSpeed: 1.15,
  defaultRadius: 5.5,
  visibleRange: 260,
  arcadeRadius: 6.0,
});

/** @param {Readonly<VenueItem[]>} items @returns {readonly VenueItem[]} */
function freezeItems(items) {
  return Object.freeze(items.map(item => Object.freeze({
    ...item,
    periods: item.periods ? Object.freeze([...item.periods]) : undefined,
  })));
}

/** @param {Omit<MapVenueSpec, 'radius'> & { radius?: number }} spec @returns {MapVenueSpec} */
function venue(spec) {
  return Object.freeze({
    ...spec,
    radius: spec.radius ?? MAP_VENUE_RULES.defaultRadius,
    entry: Object.freeze(/** @type {readonly [number, number]} */ ([spec.entry[0], spec.entry[1]])),
    storyNodes: spec.storyNodes ? Object.freeze([...spec.storyNodes]) : undefined,
    items: freezeItems(spec.items),
  });
}

/** @type {Readonly<Record<string, readonly MapVenueSpec[]>>} */
export const MAP_VENUE_SPECS = Object.freeze({
  bloomsbury: Object.freeze(londonVenues.map(venue)),
  yuehai: Object.freeze(yuehaiVenues.map(venue)),
  whut: Object.freeze([
    venue({
      id: 'dila-dx',
      kind: 'arcade',
      name: '佰港城 · 滴蜡DX',
      enName: 'Baigang Dila DX',
      district: '维佳佰港城',
      enDistrict: 'Weijia Baigang City',
      entry: [-1260, 1119],
      radius: MAP_VENUE_RULES.arcadeRadius,
      approachNode: 'mall',
      landmarkId: 'mall',
      storyNodes: ['mall'],
      mode: 'arcade',
      summary: '停在路外广场边，投币开一局 3F 双人机台。',
      enSummary: 'Park on the forecourt edge and step in for a 3F cabinet set.',
      items: [
        {
          id: 'coin',
          name: '投币打一把滴蜡DX',
          enName: 'Insert coins for Dila DX',
          price: 4,
          timeCost: 39,
          reply: '刷完币上台，两台圆屏跟着拍点同时亮了起来。',
          enReply: 'Coins in. Both circular cabinets light up on the beat.',
        },
      ],
    }),
    venue({
      id: 'baigang-shops',
      kind: 'shop',
      name: '佰港城商业街',
      enName: 'Baigang Plaza Shops',
      district: '维佳佰港城',
      enDistrict: 'Weijia Baigang City',
      entry: [-1290, 1112],
      approachNode: 'mall',
      mode: 'card',
      summary: '一楼沿街铺面连着地下美食层，骑车路过也能顺手买点吃的。',
      enSummary: 'Ground-floor storefronts and B1 snacks just off the street.',
      items: [
        {
          id: 'fruit-tea',
          name: '现萃水果茶',
          enName: 'Fresh fruit tea',
          price: 14,
          timeCost: 5,
          reply: '冰块碰着杯壁清响，店员还多塞了两张吸管纸。',
          enReply: 'Ice clinks against the cup. They slip in an extra straw sleeve.',
        },
        {
          id: 'croissant',
          name: '芝士可颂',
          enName: 'Cheese croissant',
          price: 12,
          timeCost: 5,
          reply: '刚出炉的那盘还热着，纸袋拎在手里酥皮直掉渣。',
          enReply: 'Warm from the tray; the paper bag already smells like butter.',
        },
        {
          id: 'postcard',
          name: '独立书店明信片',
          enName: 'Bookshop postcard',
          price: 8,
          timeCost: 4,
          reply: '挑了一张武汉夜景插画，夹进书包前袋里不会折。',
          enReply: 'Picked a night skyline card and tucked it flat in your pack.',
        },
        {
          id: 'b1-noodles',
          name: 'B1 招牌拌面',
          enName: 'B1 house noodles',
          price: 18,
          timeCost: 15,
          reply: '面条筋道拌得匀，端着小碗顺便把电玩排队时间等过去了。',
          enReply: 'Springy noodles well tossed; an easy meal while waiting for a cab.',
        },
      ],
    }),
    venue({
      id: 'zhiyuan-canteen',
      kind: 'dining',
      name: '智苑食堂',
      enName: 'Zhiyuan Canteen',
      district: '南湖南院',
      enDistrict: 'Nanhu South',
      entry: [-774, 85],
      approachNode: 'nh',
      landmarkId: 'canteen',
      storyNodes: ['canteen'],
      mode: 'card',
      summary: '智园楼下出门就到，早点热干面和豆皮窗口队伍最长。',
      enSummary: 'Steps from Zhiyuan halls, known for hot dry noodles and doupi.',
      items: [
        {
          id: 'reganmian',
          name: '招牌热干面',
          enName: 'House hot dry noodles',
          price: 6,
          timeCost: 15,
          reply: '芝麻酱拌开后香气冲上来，顺手多要了一勺脆萝卜丁。',
          enReply: 'Thick sesame paste coats every strand, topped with pickled radish.',
          periods: ['morning', 'noon'],
        },
        {
          id: 'doupi',
          name: '鲜肉三鲜豆皮',
          enName: 'Savory sanxian doupi',
          price: 7,
          timeCost: 15,
          reply: '金黄蛋皮裹着糯米香菇丁，现切出锅刚好不烫嘴。',
          enReply: 'Crisp egg crust around sticky rice, mushrooms, and diced pork.',
          periods: ['morning', 'noon'],
        },
        {
          id: 'lotus-soup',
          name: '排骨莲藕瓦罐汤',
          enName: 'Lotus root & rib soup',
          price: 12,
          timeCost: 20,
          reply: '粉糯拉丝的藕块配热汤下肚，骑车吹散的暖意全回来了。',
          enReply: 'Powdery lotus root in rich broth warms you right back up.',
        },
        {
          id: 'mung-bean',
          name: '冰镇绿豆汤',
          enName: 'Chilled mung bean soup',
          price: 3,
          timeCost: 5,
          reply: '大桶里舀出来带点冰沙感，喝完正好继续赶路。',
          enReply: 'Slushy and cool from the counter vat—easy fuel for the ride.',
        },
      ],
    }),
    venue({
      id: 'huiyuan-canteen',
      kind: 'dining',
      name: '慧苑食堂',
      enName: 'Huiyuan Canteen',
      district: '南湖南院',
      enDistrict: 'Nanhu South',
      entry: [-896, 300],
      approachNode: 'food',
      mode: 'card',
      summary: '慧园宿舍旁的老牌食堂，晚点来也有铁板和煎饺。',
      enSummary: 'Huiyuan neighborhood canteen with sizzling plates and dumplings.',
      items: [
        {
          id: 'crispy-chicken',
          name: '铁板脆皮鸡饭',
          enName: 'Crispy chicken rice',
          price: 14,
          timeCost: 20,
          reply: '浇汁滋滋响着端上盘，配菜的青菜也给得很足。',
          enReply: 'Sizzling glaze over crispy chicken with plenty of greens.',
        },
        {
          id: 'pan-dumplings',
          name: '现包手工煎饺',
          enName: 'Pan-fried dumplings',
          price: 8,
          timeCost: 15,
          reply: '底壳焦脆一咬有汁，窗口阿姨顺手又多夹了两个。',
          enReply: 'Golden crisp bottoms and juicy filling—plus two extra on the tray.',
        },
        {
          id: 'tomato-beef',
          name: '番茄牛腩粉',
          enName: 'Tomato beef noodle soup',
          price: 15,
          timeCost: 20,
          reply: '酸甜浓汤配软烂牛腩，吃得鼻尖直冒热气。',
          enReply: 'Rich tomato broth and tender brisket warm up the whole table.',
        },
        {
          id: 'hot-soymilk',
          name: '鲜磨热豆浆',
          enName: 'Fresh hot soy milk',
          price: 3,
          timeCost: 5,
          reply: '杯盖扣得严实，揣进水壶架里带走也不会洒。',
          enReply: 'Snug lid fits cleanly in a bottle cage without spilling.',
        },
      ],
    }),
    venue({
      id: 'yueyuan-canteen',
      kind: 'dining',
      name: '越苑食堂',
      enName: 'Yueyuan Canteen',
      district: '南湖东',
      enDistrict: 'Nanhu East',
      entry: [-157, 342],
      approachNode: 'eat',
      mode: 'card',
      summary: '靠近越园和新一楼，香锅与面点窗口下课后最热闹。',
      enSummary: 'Near Yueyuan dorms, popular after class for dry pot and noodles.',
      items: [
        {
          id: 'mala-pot',
          name: '麻辣香锅自选',
          enName: 'Sichuan dry-pot bowl',
          price: 18,
          timeCost: 20,
          reply: '藕片宽粉配脆丸子炒得干香，米饭直接续了一小碗。',
          enReply: 'Lotus slices, wide noodles, and crisp bites tossed in chili oil.',
        },
        {
          id: 'beef-lamian',
          name: '牛肉拉面',
          enName: 'Hand-pulled beef noodles',
          price: 13,
          timeCost: 15,
          reply: '拉面师傅现扯现煮，一勺辣油浮在清汤上正合适。',
          enReply: 'Freshly pulled noodles in clear beef broth with fragrant chili.',
        },
        {
          id: 'egg-pancake',
          name: '烤肠加鸡蛋灌饼',
          enName: 'Egg crepe & sausage',
          price: 7,
          timeCost: 8,
          reply: '刷上甜面酱卷起生菜，刚好单手拿着边走边吃。',
          enReply: 'Sweet bean sauce and crisp lettuce wrapped easy to carry.',
        },
        {
          id: 'plum-drink',
          name: '冰镇酸梅汤',
          enName: 'Chilled sour plum drink',
          price: 4,
          timeCost: 5,
          reply: '酸甜解腻，喝一口正好把热气散掉。',
          enReply: 'Tart, smoky-sweet plum drink cuts right through the heat.',
        },
      ],
    }),
    venue({
      id: 'yunyuan-canteen',
      kind: 'dining',
      name: '韵苑食堂',
      enName: 'Yunyuan Canteen',
      district: '南湖北院',
      enDistrict: 'Nanhu North',
      entry: [480, -177],
      approachNode: 'north',
      mode: 'card',
      summary: '鉴湖主楼东侧小食堂，赶完早八或从孵化楼出来最顺路。',
      enSummary: 'Compact north-court canteen right behind Jianhu Main Hall.',
      items: [
        {
          id: 'roast-duo',
          name: '广式烧腊双拼',
          enName: 'Cantonese roast combo',
          price: 16,
          timeCost: 20,
          reply: '叉烧带点焦糖边配油鸡，浇上葱姜汁一下子光盘。',
          enReply: 'Charred honey pork and poached chicken with scallion-ginger oil.',
        },
        {
          id: 'mushroom-chicken',
          name: '香菇滑鸡盖饭',
          enName: 'Mushroom chicken rice',
          price: 13,
          timeCost: 15,
          reply: '鸡肉嫩滑汤汁裹饭，是北院课间最稳的快餐选择。',
          enReply: 'Silky chicken and savory mushroom gravy—fast between lectures.',
        },
        {
          id: 'xiaolong-soup',
          name: '紫菜蛋花汤配小笼',
          enName: 'Soup & steamed buns',
          price: 9,
          timeCost: 15,
          reply: '小笼一屉八个，配清淡紫菜汤吃起来一点不赶。',
          enReply: 'Eight steamed buns paired with light seaweed egg-drop soup.',
        },
        {
          id: 'iced-lemon',
          name: '冰柠檬水',
          enName: 'Iced lemon water',
          price: 4,
          timeCost: 5,
          reply: '两片黄柠檬压出汁，清爽解渴不粘嗓子。',
          enReply: 'Crisp crushed lemon in cold water—light and refreshing.',
        },
      ],
    }),
    venue({
      id: 'tianyuan-canteen',
      kind: 'dining',
      name: '恬苑食堂',
      enName: 'Tianyuan Canteen',
      district: '西院',
      enDistrict: 'West Campus',
      entry: [734, -781],
      approachNode: 'rose',
      mode: 'card',
      summary: '西院运动场北侧，现炒小份菜和米酒汤圆很有口碑。',
      enSummary: 'North of West Campus track, known for wok dishes and sweet soup.',
      items: [
        {
          id: 'pork-pepper',
          name: '现炒青椒肉丝套饭',
          enName: 'Stir-fried pork & pepper rice',
          price: 15,
          timeCost: 20,
          reply: '锅气足得很，现炒上盘时青椒还保持着脆口。',
          enReply: 'Fresh out of the hot wok with crisp green peppers.',
        },
        {
          id: 'potato-noodles',
          name: '酸辣土豆丝拌面',
          enName: 'Hot & sour potato noodles',
          price: 9,
          timeCost: 15,
          reply: '醋香开胃，刚好把刚才西院绕圈的消耗补回来。',
          enReply: 'Tangy shredded potato and chili over springy noodles.',
        },
        {
          id: 'braised-duck',
          name: '卤蛋鸭腿加餐',
          enName: 'Braised duck leg & egg',
          price: 10,
          timeCost: 10,
          reply: '老卤入味得透，拆开打包带回宿舍当加餐也不错。',
          enReply: 'Richly braised duck leg and egg—great to pack back.',
        },
        {
          id: 'osmanthus-balls',
          name: '桂花米酒小汤圆',
          enName: 'Osmanthus rice-wine balls',
          price: 6,
          timeCost: 8,
          reply: '甜酒酿飘着桂花香，小汤圆软糯暖胃。',
          enReply: 'Sweet fermented rice wine topped with fragrant osmanthus.',
        },
      ],
    }),
    venue({
      id: 'shenziyuan-canteen',
      kind: 'dining',
      name: '莘子苑食堂',
      enName: 'Shenziyuan Canteen',
      district: '东院',
      enDistrict: 'East Campus',
      entry: [1129, -699],
      approachNode: 'eastLife',
      mode: 'card',
      summary: '东院核心食堂，煲仔饭锅巴和现削刀削面最受欢迎。',
      enSummary: 'East Campus main canteen with claypot rice and knife-cut noodles.',
      items: [
        {
          id: 'claypot-rice',
          name: '腊味双拼煲仔饭',
          enName: 'Cured meat claypot rice',
          price: 16,
          timeCost: 20,
          reply: '开盖浇进甜酱油嗤嗤冒响，锅底焦香锅巴铲得干干净净。',
          enReply: 'Sweet soy sizzles into the claypot; crisp rice crust scraped clean.',
        },
        {
          id: 'knife-noodles',
          name: '番茄鸡蛋刀削面',
          enName: 'Tomato egg knife-cut noodles',
          price: 11,
          timeCost: 15,
          reply: '厚薄均匀的面片挂满番茄汁，热乎又顶饱。',
          enReply: 'Chewy knife-shaved ribbons coated in bright tomato egg sauce.',
        },
        {
          id: 'crispy-potato',
          name: '脆皮锅巴土豆',
          enName: 'Crispy spiced potatoes',
          price: 7,
          timeCost: 8,
          reply: '外脆里绵撒了椒盐折耳根碎，拿小竹签边歇边吃。',
          enReply: 'Golden crust and fluffy centers dusted with savory spice.',
        },
        {
          id: 'mango-juice',
          name: '现打芒果汁',
          enName: 'Fresh mango juice',
          price: 8,
          timeCost: 5,
          reply: '果肉打得绵密，喝起来真有甜芒果香。',
          enReply: 'Thick, cold, and naturally sweet—proper East Campus treat.',
        },
      ],
    }),
    venue({
      id: 'zhiyuan-service',
      kind: 'shop',
      name: '智园服务站',
      enName: 'Zhiyuan Service Shop',
      district: '南湖南院',
      enDistrict: 'Nanhu South',
      entry: [-750, 106.5],
      approachNode: 'west',
      mode: 'card',
      summary: '智园路边的小卖部与便民角，补水、夜宵和取件都能在这儿解决。',
      enSummary: 'Roadside convenience shop on Zhiyuan Road for drinks, snacks, and parcels.',
      items: [
        {
          id: 'electrolyte',
          name: '冰镇电解质水',
          enName: 'Chilled electrolyte drink',
          price: 5,
          timeCost: 3,
          reply: '从冰柜最下层拿出一瓶，拧开瓶盖冒出一丝凉气。',
          enReply: 'Pulled from the cold bottom shelf—caps twist open with a crisp hiss.',
        },
        {
          id: 'oden-onigiri',
          name: '饭团加关东煮',
          enName: 'Onigiri & hot oden',
          price: 11,
          timeCost: 10,
          reply: '萝卜和甜不辣吸足了热高汤，夜里回来最解馋。',
          enReply: 'Radish and fishcake soaked in warm broth—ideal late-night snack.',
        },
        {
          id: 'patch-kit',
          name: '内胎补胎贴',
          enName: 'Spare tube patch kit',
          price: 8,
          timeCost: 5,
          reply: '往鞍座小包里塞一盒补胎贴和撬胎棒，长途绕校心里踏实。',
          enReply: 'Tucked a compact patch kit into your saddle bag just in case.',
        },
        {
          id: 'pickup-parcel',
          name: '取走门口快递件',
          enName: 'Pick up campus parcel',
          price: 0,
          timeCost: 5,
          reply: '扫完取件码打开柜门，原来是上星期买的防风手套到了。',
          enReply: 'Scanned the locker code—your windproof riding gloves finally arrived.',
        },
      ],
    }),
    venue({
      id: 'east-service',
      kind: 'shop',
      name: '东院生活服务点',
      enName: 'East Campus Shop',
      district: '东院',
      enDistrict: 'East Campus',
      entry: [1124, -630.5],
      approachNode: 'youth',
      mode: 'card',
      summary: '莘子苑食堂南侧的生活街铺面，思源路那家冰豆浆和文具都在这。',
      enSummary: 'East Campus corner store for Siyuan Road soy milk, snacks, and supplies.',
      items: [
        {
          id: 'siyuan-soymilk',
          name: '思源路冰豆浆',
          enName: 'Siyuan Road iced soy milk',
          price: 3,
          timeCost: 4,
          reply: '老板直接从冰桶里递出封口杯，豆香浓还带点碎冰。',
          enReply: 'Pulled straight from the ice tub—rich soy flavor with crushed ice.',
        },
        {
          id: 'cold-noodles',
          name: '烤冷面加肠',
          enName: 'Grilled cold noodle wrap',
          price: 9,
          timeCost: 10,
          reply: '刷上蒜蓉辣酱撒一把白芝麻，刚切好冒着热气。',
          enReply: 'Brushed with garlic chili sauce and toasted sesame straight off the plate.',
        },
        {
          id: 'notebook-pen',
          name: '笔记本与中性笔',
          enName: 'Notebook & gel pen',
          price: 7,
          timeCost: 4,
          reply: '临时发现少带本子，顺手在文具架挑了本最顺眼的牛皮纸面。',
          enReply: 'Grabbed a kraft-cover notebook and smooth gel pen off the rack.',
        },
        {
          id: 'rain-poncho',
          name: '便携透明雨衣',
          enName: 'Pocket rain poncho',
          price: 6,
          timeCost: 3,
          reply: '折成巴掌大的防水袋塞进口袋，遇到阵雨也不慌了。',
          enReply: 'Folds down palm-sized into your pocket for sudden showers.',
        },
      ],
    }),
    venue({
      id: 'nanhu-library',
      kind: 'library',
      name: '南湖图书馆',
      enName: 'Nanhu Library',
      district: '南湖博学广场',
      enDistrict: 'Nanhu Boxue Square',
      entry: [-478, 186],
      approachNode: 'library',
      landmarkId: 'library',
      mode: 'card',
      summary: '博学广场南侧的主馆，靠窗长桌看书、自助打印和咖啡角都很顺手。',
      enSummary: 'Main Nanhu library off Boxue Square with window desks, print kiosk, and coffee.',
      items: [
        {
          id: 'window-read',
          name: '找窗边位看会儿书',
          enName: 'Read by the window',
          price: 0,
          timeCost: 20,
          reply: '靠窗朝南晒着太阳翻完半章，博学广场上的风铃在玻璃外头轻轻晃。',
          enReply: 'Read half a chapter by the sunlit window overlooking Boxue Square.',
        },
        {
          id: 'bookmark',
          name: '馆内文创书签',
          enName: 'Library brass bookmark',
          price: 10,
          timeCost: 5,
          reply: '服务台旁的文创架上挑了枚校园线稿金属书签。',
          enReply: 'Picked a small etched campus-line metal bookmark by the desk.',
        },
        {
          id: 'print-notes',
          name: '自助打印讲义',
          enName: 'Self-serve printouts',
          price: 2,
          timeCost: 5,
          reply: '扫码两块钱打好六页复习提纲，热乎乎的纸边还带着机器余温。',
          enReply: 'Six review pages printed warm from the self-service kiosk.',
        },
        {
          id: 'library-coffee',
          name: '图书馆咖啡角美式',
          enName: 'Reading-corner americano',
          price: 12,
          timeCost: 8,
          reply: '热美式提神正好，端回座位继续把剩下的笔记整理完。',
          enReply: 'Hot americano wakes you up enough to finish sorting your notes.',
        },
      ],
    }),
    venue({
      id: 'west-library',
      kind: 'library',
      name: '西院图书馆',
      enName: 'West Campus Library',
      district: '西院',
      enDistrict: 'West Campus',
      entry: [744, -979],
      approachNode: 'hallW',
      mode: 'card',
      summary: '飞马广场西侧安静的阅览楼，适合翻旧期刊和胶装课程资料。',
      enSummary: 'Quiet west-side library near Pegasus Plaza for journals and binding.',
      items: [
        {
          id: 'old-journals',
          name: '翻阅旧期刊合订本',
          enName: 'Browse bound journals',
          price: 0,
          timeCost: 18,
          reply: '在三楼安静区翻到十年前的工程力学期刊，纸页泛黄却很工整。',
          enReply: 'Flipped through ten-year-old mechanics journals in the quiet third-floor bay.',
        },
        {
          id: 'borrow-ref',
          name: '借一本专业参考书',
          enName: 'Borrow reference book',
          price: 0,
          timeCost: 8,
          reply: '自助借书机滴的一声完成登记，放进车篮里正好不重。',
          enReply: 'Checked out at the kiosk with a crisp beep—light enough for the basket.',
        },
        {
          id: 'bind-report',
          name: '文印室胶装资料',
          enName: 'Bind course report',
          price: 5,
          timeCost: 10,
          reply: '蓝底封面压得整整齐齐，拿去见导师也不怕散页。',
          enReply: 'Clean blue cover pressed flat—no loose pages for the advisor meeting.',
        },
      ],
    }),
    venue({
      id: 'east-library',
      kind: 'library',
      name: '东院图书馆',
      enName: 'East Campus Library',
      district: '东院',
      enDistrict: 'East Campus',
      entry: [1243, -698],
      approachNode: 'eastBus',
      mode: 'card',
      summary: '东院教四楼南侧馆舍，下课顺路还书或坐一会儿最省心。',
      enSummary: 'East Campus library beside Teaching 4 for quick returns and quiet study.',
      items: [
        {
          id: 'east-study',
          name: '靠窗自习歇一歇',
          enName: 'Study at a window desk',
          price: 0,
          timeCost: 20,
          reply: '东院窗外能看到桂竹园树梢，静下来把待办事项划掉两项。',
          enReply: 'Overlooking Guizhu Garden treetops, you clear two tasks off your list.',
        },
        {
          id: 'card-holder',
          name: '换一张借书证卡套',
          enName: 'New campus card sleeve',
          price: 6,
          timeCost: 4,
          reply: '换上带挂绳的新卡套，以后进出刷校园卡再也不用满包翻了。',
          enReply: 'Slipped your campus ID into a lanyard sleeve so gates are faster.',
        },
        {
          id: 'hot-tea',
          name: '买杯热茶暖暖手',
          enName: 'Cup of hot tea',
          price: 5,
          timeCost: 5,
          reply: '茶包泡开带着淡淡茉莉香，捧在手里等风小点再出发。',
          enReply: 'Fragrant jasmine tea warms your hands before hopping back on the bike.',
        },
      ],
    }),
    venue({
      id: 'zhiyuan-dorm',
      kind: 'life',
      name: '智园宿舍',
      enName: 'Zhiyuan Halls',
      district: '南湖南院',
      enDistrict: 'Nanhu South',
      entry: [-853, 70],
      approachNode: 'dorm',
      landmarkId: 'dorm',
      mode: 'card',
      summary: '智园一舍北侧路边停稳，回楼下喝水、买罐可乐或放好随身物品。',
      enSummary: 'Pull up outside Zhiyuan Hall 1 to drop off bags or grab a cold drink.',
      items: [
        {
          id: 'dorm-water',
          name: '回楼下歇脚喝口水',
          enName: 'Catch your breath downstairs',
          price: 0,
          timeCost: 10,
          reply: '把车停在楼前树荫下，吹了会儿穿堂风再重新跨上车座。',
          enReply: 'Rested in the courtyard breeze by the bike racks before rolling out.',
        },
        {
          id: 'vending-cola',
          name: '楼下自动售货机可乐',
          enName: 'Vending machine cola',
          price: 4,
          timeCost: 3,
          reply: '“哐当”一声掉出冰可乐，拉开拉环气泡直接顶上来。',
          enReply: 'Clunks into the tray ice-cold; the tab snaps with bright fizz.',
        },
        {
          id: 'drop-items',
          name: '把买的东西放回寝室',
          enName: 'Drop bags in the dorm',
          price: 0,
          timeCost: 6,
          reply: '上楼把东西搁在书桌上，室友探出头问你等会儿去哪儿骑。',
          enReply: 'Dropped everything on your desk; your roommate asks where you’re riding next.',
        },
      ],
    }),
    venue({
      id: 'pegasus-plaza',
      kind: 'life',
      name: '飞马广场',
      enName: 'Pegasus Plaza',
      district: '西院',
      enDistrict: 'West Campus',
      entry: [798, -936],
      approachNode: 'horse',
      landmarkId: 'pegasus',
      mode: 'card',
      summary: '西院地标广场，雕塑前能歇脚拍照，傍晚常有社团摆台和移动餐车。',
      enSummary: 'West Campus landmark square for photos, club booths, and evening treats.',
      items: [
        {
          id: 'pegasus-photo',
          name: '在飞马雕塑前歇脚拍照',
          enName: 'Take a photo by Pegasus',
          price: 0,
          timeCost: 8,
          reply: '找好角度把车和飞马一起框进画面，阳光斜照在石座上正合适。',
          enReply: 'Framed your bike with the Pegasus statue in crisp afternoon light.',
        },
        {
          id: 'plaza-popsicle',
          name: '广场移动餐车冰棍',
          enName: 'Plaza cart popsicle',
          price: 4,
          timeCost: 5,
          reply: '坐在广场石阶边吃完一根老冰棍，正好看着车来车往放空两分钟。',
          enReply: 'Sat on the stone curb with a cold popsicle watching riders pass.',
        },
        {
          id: 'club-board',
          name: '看看社团展板活动',
          enName: 'Check club noticeboards',
          price: 0,
          timeCost: 6,
          reply: '车协和摄影社贴出了周末夜骑路线图，顺手拍下来当参考。',
          enReply: 'Cycling and photo clubs posted weekend route maps—snapped a quick photo.',
        },
      ],
    }),
  ]),
});

/** @param {string} mapId @returns {readonly MapVenueSpec[]} */
export function mapVenuesFor(mapId) {
  return MAP_VENUE_SPECS[mapId] ?? [];
}

/** @param {string} mapId @param {string} venueId @returns {MapVenueSpec | undefined} */
export function mapVenueById(mapId, venueId) {
  return mapVenuesFor(mapId).find(item => item.id === venueId);
}

/** @param {string} mapId @param {string} nodeId @returns {MapVenueSpec | undefined} */
export function mapVenueByStoryNode(mapId, nodeId) {
  return mapVenuesFor(mapId).find(item => item.storyNodes?.includes(nodeId));
}

/**
 * Find the closest enterable venue when the rider is stopped within its roadside trigger zone.
 * @param {string} mapId
 * @param {readonly number[]} position
 * @param {number} [speed]
 * @param {number} [maxSpeed]
 * @returns {MapVenueSpec | undefined}
 */
export function nearbyVenue(mapId, position, speed = 0, maxSpeed = MAP_VENUE_RULES.stopSpeed) {
  if (!position || Math.abs(speed) > maxSpeed) return undefined;
  let best;
  let bestDist = Infinity;
  for (const item of mapVenuesFor(mapId)) {
    const dist = Math.hypot(item.entry[0] - position[0], item.entry[1] - position[2]);
    if (dist <= item.radius && dist < bestDist) {
      best = item;
      bestDist = dist;
    }
  }
  return best;
}

/** @param {number} minute @returns {VenuePeriod} */
export function venuePeriod(minute) {
  if (minute < 630) return 'morning';
  if (minute < 870) return 'noon';
  if (minute < 1140) return 'evening';
  return 'night';
}

/** @param {readonly VenuePurchase[] | undefined} [saved] @returns {VenueLedger} */
export function createVenueLedger(saved) {
  const purchases = Array.isArray(saved)
    ? saved.filter(p => p && typeof p.venueId === 'string' && typeof p.itemId === 'string' && Number.isFinite(p.price))
      .map(p => ({ ...p }))
    : [];
  return { purchases };
}

/** @param {VenueLedger} ledger @param {VenuePurchase} entry @returns {VenueLedger} */
export function recordVenuePurchase(ledger, entry) {
  ledger.purchases.push({ ...entry });
  return ledger;
}

/** @param {string} mapId @param {number} amount */
export function venueAmount(mapId,amount){
  return mapId==='bloomsbury' ? '£'+amount.toFixed(2) : '¥'+amount;
}

/** @param {VenueLedger | undefined} ledger @param {boolean} en @param {string} [mapId] */
export function venueLedgerSummary(ledger, en, mapId='') {
  const purchases = ledger?.purchases ?? [];
  const total = purchases.reduce((sum, item) => sum + (Number(item.price) || 0), 0);
  const count = purchases.length;
  const text = !count
    ? ''
    : en
      ? `Spent ${venueAmount(mapId,total)} today (${count} item${count === 1 ? '' : 's'}).`
      : `今日消费 ${venueAmount(mapId,total)}（${count} 项）。`;
  return { count, total, text };
}
