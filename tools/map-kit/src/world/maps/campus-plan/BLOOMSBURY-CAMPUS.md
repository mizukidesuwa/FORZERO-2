# 戈登街、戈登广场与 Chenies Mews

本组外景以 2026 年 9 月戈登街改造开放后的街道为参考。[地块参数](../../../data/bloomsbury-campus.js)登记接管整栋外观的 13 个轮廓、正立面所在边、檐高估计和街具点位。[场景模块](../bloomsbury-campus.js)沿[测绘底图](BLOOMSBURY-SURVEY.md)原有外环逐边封墙，屋面复用已剖分三角形。地图仍用原轮廓查询碰撞。各入口、车库门和玻璃面都保持封闭。

## 从戈登广场骑向学生中心

- [UCL 竣工报道](https://www.ucl.ac.uk/news/2026/sep/ucl-celebrates-gordon-street-and-gordon-square-west-transformation)和[校方街景照片](https://www.ucl.ac.uk/estates/news/2026/jun/gordon-street-and-gordon-square-west-new-place-pause-meet-and-connect)可核对橙色桌椅、花箱、车架、二百周年旗帜和 Christopher Ingold Building 的绿墙与雨棚。路面沿戈登广场西侧和戈登街两段测绘步行道铺设。旗杆参与碰撞，摆放前检查支路、建筑和既有树木。旗帜排版、家具组合和植物分布由游戏重新设计。
- [学生中心建筑资料](https://www.brick.org.uk/brick-bulletin/student-centre)和[伦敦建筑调查第 19 卷](https://discovery.ucl.ac.uk/id/eprint/10220500/1/University-College-London.pdf#page=310)说明临街两层玻璃基座、浅色砖墩、侧向百叶和花园面较小的窗。临街四开间分置在两段错开的楼面上。屋顶设备和窗间距按街景估配。
- [剧院外观及翻修说明](https://www.building.co.uk/buildings/projects-bloomsbury-theatre-london/5098224.article)和[剧院到访指南](https://www.bloomsburytheatre.com/sites/default/files/2026-01/Bloomsbury%20Theatre%20Visual%20Story.pdf)可核对混凝土拱列、外挑砖墙和雨棚上方的蓝色英文标识。拱数、高度、字形和海报图案为近似表现。
- [考古研究所](https://www.layersoflondon.org/map/records/ucl-institute-of-archaeology)在广场北侧。主楼用暖色砖带、连续排窗和平屋顶，在实测退进的短边设置封闭入口。

## 沿 Chenies Mews 骑向托灵顿街

[伦敦建筑调查第 19 卷第 404–407 页](https://discovery.ucl.ac.uk/id/eprint/10220500/1/University-College-London.pdf#page=423)记录了旧车库、研究楼和南段后建住宅。西侧 51–67 号的七个主要开间由两个地块共同表现，69–75 号 Roger Williams Building 用黄砖、灰色顶层和宽窗区分。路边保留局部石块和排水篦。东侧七座两层住宅沿实测街墙分布，木门、浅拱扇窗、壁灯和窗套是对街巷类型的取舍。没有逐户核实门色、拱型和地址边界。

## 复核

运行 `node scripts/build-bloomsbury.mjs` 后，使用 `node scripts/verify-all.mjs --module=bloomsbury --summary` 检查地图。以下坐标为游戏内东向、南向米制平面点，便于在同一机位复看日夜、雨天和第一人称遮挡。

| 观察点 | 朝向 | 核对内容 |
| --- | --- | --- |
| (128, 13) | (84, −51) | 戈登广场西侧花箱、桌椅与路面边带 |
| (69, −82) | (44, −95) | 学生中心四开间、门楣与斜百叶 |
| (59, −102) | (31, −118) | 剧院蓝色标识、拱腹和悬挑砖墙 |
| (−82, 101) | (−56, 145) | 西侧院系楼、排水篦和窄巷视距 |
| (−52, 145) | (−25, 176) | 住宅木门、浅拱、壁灯和后巷转角 |

## 大学区连续外景

二代原生客户端的 `bloomsbury-p8` 在上述戈登街外景之外，由[地块登记表](../../../data/bloomsbury-university.js)为 150 个测绘编号下的 154 个轮廓配置立面，另建[教堂](../bloomsbury-church.js)。一栋建筑可能占多个轮廓。原有 Wilkins、工程楼正门、学生中心等模型保留。登记表控制[立面构件](../bloomsbury-university.js)的开间、楼层、材质、檐线和入口选边。院内背墙沿用本栋窗距和层间线脚，短墙与排屋背面减少立体装饰。相邻普通街屋只省略完全重合且被邻楼遮住的墙面。

| 复看路段 | 观察内容 |
|---|---|
| Gower Street、Gower Place | 从 [Cruciform 东门](https://www.geograph.org.uk/photo/2028985)看红白砖的层间分隔、拱券和三组山墙。转到 [Lewis Building](https://discovery.ucl.ac.uk/id/eprint/10220500/1/University-College-London.pdf#page=186)看学生会门头和咖啡厅转角。 |
| Main Quad、Gower Street、Malet Place | 从 Wilkins 柱廊向外看，沿 Anatomy、Darwin 的石材窗套转入红砖院落。核对 [UCL 建筑调查](https://discovery.ucl.ac.uk/id/eprint/10220500/1/University-College-London.pdf#page=192)。 |
| Roberts、工程楼、Byng Place | 留意百叶、深色玻璃、转角门头和通往教堂的视线。工程楼参考[建筑调查](https://discovery.ucl.ac.uk/id/eprint/10220500/1/University-College-London.pdf#page=235)。 |
| Church of Christ the King、The Cloisters | [教堂名录](https://historicengland.org.uk/listing/the-list/list-entry/1113038/)记录了石质尖拱、玫瑰窗与未建成的中央尖塔。模型保留西侧砖墙、两翼坡屋顶、扶壁和 [Byng Place 电话亭](https://historicengland.org.uk/listing/the-list/list-entry/1244301)。 |
| Gordon Square、Woburn Square、Torrington Square | 看排屋门色、栏杆和 Warburg 临广场入口。该处共用一个测绘轮廓，参考[研究所改造记录](https://warburg.sas.ac.uk/sites/default/files/The%20Warburg%20Renaissance%20Rebuilding%20the%20Institute.pdf#page=22)近似表现入口一侧。 |
| Bedford Way、IOE 西平台 | [建筑名录](https://historicengland.org.uk/listing/the-list/list-entry/1246932)记载了 17、20、26 号连续建筑群。沿街看混凝土核心筒、褐色窗带、入口门牌和 IALS。按 [UCL 到访指南](https://www.ucl.ac.uk/ioe/about-ioe/contact-ioe/visitor-accessibility)区分东侧 Level 3 和西侧 Level 4。两门间楼内封闭。 |
| SOAS、Birkbeck、Malet Street | 看 SOAS 石材主楼和 [Philips Building 图书馆](https://www.soas.ac.uk/about/news/soas-library-unveils-transformed-reading-room-heart-brutalist-landmark)的混凝土横带与采光顶，沿广场骑向 Birkbeck 和 Student Central。图书馆与主楼共用原轮廓，分别绘制外墙与门头。Warburg 和 Slade 也按两段临街面处理。 |
| Senate House、Stewart House、Russell Square | 从两侧院落穿过门廊，检查门厅台阶、退台塔楼和沿街窗带。参考 [Senate House 名录](https://historicengland.org.uk/listing/the-list/list-entry/1113107)及[伦敦大学校园说明](https://www.london.ac.uk/about/estate)。 |

[广场布置](../bloomsbury-gardens.js)参考 [Gordon Square 花园](https://www.bloomsburylondon.com/tenants/gordon-square-gardens)与 [Russell Square 地喷泉](https://www.gardenvisit.com/landscape_architecture/london_landscape_architecture/visitors_guide/russell_square_gardens)。两座纪念胸像只表现简化的青铜轮廓，喷泉采用静态短水柱和平齐地面的喷头。长椅、花坛、导览牌、栏杆与胸像共用绘制和碰撞点位，沿原有开口进出。亭子采用游戏虚构店名。地图外围可另看 [Brunswick Square 药学院](https://www.ucl.ac.uk/estates/news/2026/sep/estates-tour-inside-school-pharmacy)、Passfield Hall、Ian Baker House 和 Ramsay Hall。

建筑高度、窗数、门位、字体、街具及约 3 米的层间高差按骑行视角估配。两轮共新增 24 个地名，只用于大地图定位和导航。原工程楼、学生中心及 Senate House 的标记移到室外，街道生成仍用旧中心点。门窗不作通行口。IOE 附近在原三角网内细分高程，保留其余区域原地形。原 12 条赛线和道路中心线未调整。

p8 因花园设施碰撞变化使用独立的计时、场景和回放文件名，原件留在 p6、p7 路径。原生回放、联机和带修订的路线须匹配版本。旧版 p6 `litchi-ghost` 只作展示，须匹配路线布局、圈数、方向和分段，所有采样须在改坡区域外，标题标出来源版本。复核命令见[伦敦大学区](../../../../../../docs/VERIFY.md#伦敦大学区)。

## 街道和沿街建筑

P9–P11 是美术与验收轮次。地图查询数据仍为 p8，树干和建筑轮廓、车道、车辆参数与计时记录保持一致。伦敦场景的静态三角面上限单独设为 840,000，保留旧测量值、网格单元预算及其他地图的增长限制。

- [地面标记](../bloomsbury-streets.js)沿已有路径分段贴合地形。20 段自行车道双向累计约 1.35 公里，路口转折处断开。Gower Street 三段有独立车道的路面停用原来压在车道上的双黄线。两处过街提示、六处公交站地绘和八条街的排水篦均无新增碰撞。图案、方向提示和颜色按游戏道路布置，未逐处实测。
- [沿街立面](../bloomsbury-facades.js)在 Store Street 部分地块参考底图所列业态，其他店铺按街景虚构。沿 Warren Street 和 Tottenham Court Road 看内退门洞、画框、书架、挑牌及条纹雨篷。白天检查挑檐净高和招牌可见性，雨晚看橱窗和门灯。
- 教堂三个入口增加橡木门与铰铁。IOE 门厅、Senate House 穿廊、工程楼街侧和 Wilkins 两翼增加照明与立面构件。花园使用不同高宽的树冠与分枝。室内照明是外立面效果，入口仍按原有碰撞通行。

### 从 Queen Square 拐进 Cosmo Place

[Camden 保护区调查的沿街店面表](https://www.camden.gov.uk/documents/d/guest/ld53-bloomsbury-conservation-area-appraisal-and-management-strategy-adopted-2011#page=148)列出 9 号、11 号和转角酒馆。按[米制底图](BLOOMSBURY-SURVEY.md)中的街巷和建筑轮廓，从西往东采用 800170195、800170196、800170197 面向 Cosmo Place 的首层墙面。

- 9 号参考 [Historic England 的建筑记录](https://historicengland.org.uk/listing/the-list/list-entry/1245252)，表现木框双橱窗、小格玻璃、门上亮窗和挑檐。
- 11 号的瓷器陈列参考[店方资料](https://www.cosmochina.co.uk/josiefirmin)，东端转角的酒馆位置见[店方地址](https://queenslarder.co.uk/)。招牌、配色、取茶服务和商品属于游戏设定。
- 茶摊沿用 `queens`，停靠点在 Cosmo Place 上，距 Queen Square 路口约 14 米。墙外挑牌有两面，巷内不设摊车或支柱。由两端骑进检查晴天的茶杯图案、雨夜橱窗和停靠卡片。场景沿用 p8 的建筑轮廓、碰撞和路网。
