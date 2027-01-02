// @ts-check
/** Outdoor interactions at the surveyed pavement or public square. The
 * small purchases are a local tab, never vehicle parts or unlocks.
 * @typedef {import('./map-venues.js').MapVenueSpec} Venue
 * @typedef {import('./map-venues.js').VenueItem} Item */

/** @param {string} id @param {string} name @param {string} enName
 * @param {Venue['kind']} kind @param {Venue['entry']} entry
 * @param {string} district @param {string} summary @param {string} enSummary
 * @param {string} item @param {string} enItem @param {number} price
 * @param {string} reply @param {string} enReply @returns {Omit<Venue,'radius'>} */
function spot(id,name,enName,kind,entry,district,summary,enSummary,item,enItem,price,reply,enReply){
  return {id,name,enName,kind,entry,district,enDistrict:district,mode:'card',
    landmarkId:id,approachNode:id,summary,enSummary,items:[{
      id:'counter',name:item,enName:enItem,price,timeCost:3,reply,enReply,
    }]};
}

export const londonVenues=[
  spot('malet-gate','工程学院正门','UCL Engineering','life',[74.1,119.6],'Malet Place',
    '黑色挑牌下是工程学院正门。沿街向北可以走到小博物馆。','The projecting sign marks Engineering. The Petrie Museum is up the lane.',
    '看校园路牌','Check the campus sign',0,'向南穿过铁门就到托灵顿街。','Head south through the iron gates for Torrington Place.'),
  spot('student-steps','学生中心咖啡摊','Student Centre coffee cart','dining',[57,-90],'Gordon Street',
    '咖啡摊在学生中心门外，旁边有橘色座椅。','The coffee cart stands beside the orange seats outside the Student Centre.',
    '燕麦拿铁','Oat latte',3.5,'杯盖已经扣紧。','The lid is on tight.'),
  spot('theatre-bill','布卢姆斯伯里剧院','Bloomsbury Theatre','life',[40,-119],'Gordon Street',
    '剧院门前的演出海报刚换过。','A fresh poster hangs outside the theatre.',
    '看演出单','Read the playbill',0,'今晚是学生喜剧专场。','Student comedy night is on this evening.'),
  spot('petrie','皮特里博物馆','Petrie Museum','library',[24,47],'Malet Place',
    '在路边读一段展品介绍。','Read an exhibition panel on the lane.',
    '查看说明','Read the panel',0,'图案在彩陶边缘绕了一圈。','A painted pattern runs around the rim of a pot.'),
  spot('torrington-books','街角书摊','Corner bookstall','shop',[70,146],'Torrington Place',
    '一筐旧书放在卷起的帆布篷旁。','A crate of second-hand books sits beside the folded awning.',
    '买一本平装书','Buy a paperback',4,'书页间夹着半张旧票。','Half a ticket is tucked between the pages.'),
  spot('huntley','亨特利街小馆','Huntley Street pub','dining',[-171,52],'Fitzrovia',
    '门外的黑板上写着今日特餐。','The daily special is on the pavement blackboard.',
    '外带蘑菇派','Take away a mushroom pie',5.5,'纸袋还是热的。','The paper bag is still warm.'),
  spot('senate','伦敦大学议事大楼','Senate House','library',[291,350],'University of London',
    '停在庭院里，抬头看层层收进的塔楼。','Look up from the courtyard at the stepped tower.',
    '翻阅借书目录','Check the lending list',0,'找到一本伦敦街道史。','There is a history of London streets on the list.'),
  spot('museum-court','大英博物馆前场','British Museum forecourt','life',[468,590],'Great Russell Street',
    '台阶前的广场很适合停车。','There is room to stop on the forecourt.',
    '看展览告示','Read the exhibition notice',0,'今天的主题是古代城市。','The theme today is ancient cities.'),
  spot('queens','街角茶摊','Square tea stand','dining',[728,317],'Queen Square',
    '在 Cosmo Place 的茶杯招牌下取茶。','Pick up your tea under the teacup sign on Cosmo Place.',
    '红茶','Breakfast tea',2,'纸杯旁放了一小包糖。','A packet of sugar comes with the tea.'),
  spot('library-yard','大英图书馆前场','British Library forecourt','library',[406,-618],'Euston Road',
    '在广场边的公告栏查阅阅览室信息。','Check reading room information at the noticeboard.',
    '看馆藏介绍','Read the collection notes',0,'旧地图上还看得出河道的弯。','An old map shows the curve of the river.'),
  spot('gordon-rest','戈登广场花园','Gordon Square Garden','life',[109,-14],'Bloomsbury',
    '在花园边的长椅旁歇一会儿。','Take a break by the garden benches.',
    '坐一会儿','Pause for a moment',0,'树影从石板上移过去。','The shadows move across the paving stones.'),
  spot('russell-stand','罗素广场报亭','Russell Square kiosk','shop',[448,356],'Bloomsbury',
    '路口的小摊还剩几份报纸。','There are a few papers left on the corner.',
    '买份晚报','Pick up a paper',1.5,'翻到城市新闻那页。','You turn to the city pages.'),
];
