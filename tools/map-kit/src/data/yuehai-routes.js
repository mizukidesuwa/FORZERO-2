// @ts-check
/** Way, start and end survey row. Negative rows count from the end.
 * Bridge ways -11 and -12 include the landings. On the east road and
 * Canghai Road three intermediate rows mark the ramp connections.
 * @typedef {[number,number,number]} Leg */
/** @typedef {{id:string,name:string,description:string,legs:Leg[],gates:string[],half:number,night?:boolean}} CourseSpec */
const east=488453361, west=231407864, north=1434756580, south=1266340893;
const slope=231530782, avenue=231530787, park=232097044;

/** @type {CourseSpec[]} */
export const courses=[
  {id:'shuttle-run',name:'南北通学',half:2.45,
    description:'立功门向南，绕北区环岛，经元平体育馆、深大东路上召南桥，落到南区沧海路。',
    legs:[[222088986,1,-1],[222088984,9,20],[222088985,0,1],[east,0,21],[-11,0,-1],[south,1,10]],
    gates:['立功门南','北区环岛','元平体育馆','东环弯','学生区','东路南段','南区运动场','召南桥北','跨白石路','南桥引道','沧海路','南区东侧']},
  {id:'hill-trail',name:'杜鹃山',half:1.48,
    description:'从南坡木步道进山，穿竹林后折向西，在南馆背后下坡。连续窄弯前提早收速。',
    legs:[[256680456,1,-1],[256680438,2,-1],[256680431,2,-1],[slope,3,1]],
    gates:['南坡入口','林间折线','竹径','杜鹃山脊','林下交汇','木道北口','汇智楼南','馆西下坡']},
  {id:'dorm-run',name:'宿舍区穿行',half:2.44,
    description:'从文山园往北，在西南生活区穿过宿舍支路，经立业门东侧回到起点。',
    legs:[[west,7,9],[231436808,0,1],[231530779,-1,3],[231530784,6,4],[231530781,1,0],[east,32,-1],[west,0,7]],
    gates:['文山园','生活区北','宿舍支路','林荫岔道','西南外环','宿舍南侧','绿道弯','立业门东','文山园']},
  {id:'park-loop',name:'荔香公园环线',half:2.49,
    description:'沿公园主径绕行一周。北侧的林间折弯和东侧湖岸最适合练习入弯与出弯。',
    legs:[[park,0,-1]],
    gates:['西园起点','古荔林','西北折弯','北园','棕榈路','荔香湖','东园','草坪南侧','西南弯','西园终点']},
  {id:'baishi',name:'白石路夜归',half:3.6,night:true,
    description:'从高新园向西南回程，沿白石路依次穿过周南桥和召南桥下方，抵达学府路一带。',
    legs:[[28240194,1,-1],[1466225963,0,14]],
    gates:['高新园','沿街长直道','粤海门','高新南路口','周南桥下','白石路中段','召南桥下','南区西侧','学府路口']},
  {id:'endurance',name:'荔园环城耐力赛',half:2.4,
    description:'从馆西向南出发，绕西南生活区穿越两座桥，沿北区山岗和西门长弯回到起点。',
    legs:[[slope,1,14],[231530784,0,-1],[east,35,21],[-11,0,-1],[south,1,13],
      [-12,-1,0],[east,12,0],[north,-1,15],[231676391,0,19],[231676383,0,-1],[237892845,0,-1],
      [231676802,-1,0],[west,-1,22],[avenue,-1,5],[slope,0,1]],
    gates:['馆西起点','山脚弯','西南宿舍','海滨环道','召南桥','南区沧海路','周南桥','学生区','元平体育馆','汇星楼北','文科楼西','西北坡','荔枝林','北山回转','汇文楼','西路下坡','立德门','上湖北岸','馆西终点']},
];

/** Extra prevalidated routes for weekly seeds. Both orientations use the
 * exact same road references as the route workshop.
 * @type {Leg[][]} */
export const seedLegs=[
  [[west,23,-1],[north,0,-1],[east,0,12]],
  [[avenue,2,5],[slope,0,11],[231436808,-1,0],[west,9,22],[avenue,-1,7]],
  [[north,9,15],[231676391,0,19],[231676383,0,16],[237892845,8,-1],[231676802,-1,0]],
  [[east,17,21],[-11,0,-1],[south,1,13],[-12,-1,0],[east,12,17]],
  [[231676383,16,-1],[237892845,0,8]],
  [[west,11,22],[avenue,-1,2]],
];
/** @type {Readonly<Record<number,string>>} */
export const roadNames={
  [east]:'深大东路',[west]:'深大西路',[north]:'深大北路',[south]:'沧海路',
  [slope]:'杜鹃山脚',[avenue]:'南馆前校道',[park]:'荔香公园主径',
  231436808:'文山湖南侧',231676383:'北区环道',231530784:'西南生活区',
  256680456:'南坡步道',256680438:'山脊步道',231676391:'汇星楼环道',
  28240194:'白石路',1466225963:'白石路',328900405:'白石路',633620700:'深南大道',1050921384:'深南大道',
  [-11]:'召南桥',[-12]:'周南桥',[-13]:'南海大道南行',[-14]:'南海大道北行',
};
