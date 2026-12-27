# 伦敦 · UCL 重制

二代原生客户端目前使用 `bloomsbury-p8`。校园外景和通行范围见[大学区连续外景](BLOOMSBURY-CAMPUS.md#大学区连续外景)，后台采图见[验收说明](../../../../../../docs/VERIFY.md#伦敦大学区)。以下保留早期网页版本的制作记录。

2026-12-16，地图标识 `bloomsbury`，本地正式地图修订 `bloomsbury-p6`。按 FORZERO 6.0 的现行风格、驾驶和地图契约重建。常规版默认从香港开始，伦敦已内置。旧 `ucl` 仍退役，和新图的路线、记录、回放相互隔离。

## 先骑哪一段

- 在仓库根目录运行 `npm run build`，打开 `dist-v2/desktop/index.html` 从香港出发。站旁选「伦敦 UCL」，可选择主庭院或 13 个地面车站。返程记住上次出发站。按 M 看地图，按 V 切换视角。
- 运行 [独立伦敦版构建脚本](../../../../scripts/build-bloomsbury.mjs) `node scripts/build-bloomsbury.mjs` 后，打开 `dist-v2/bloomsbury/index.html` 从 UCL 主庭院出发，存储前缀为 `lab-6-bloomsbury-p6`。
- 去「菜单 → 赛事中心」选择单人计时。构建生成的 A/B 双线导览 `dist-v2/bloomsbury/guide.svg` 右下角放大了 Malet Place 街口。B 线经过 Chenies Mews，在 Torrington Place 左转进铁校门。工程部玻璃门在左手边，沿路直行。穿过铁门后只走室外。
- 车站和楼宇禁用室内穿行。初版 `mews` 穿楼赛线已经撤销。新路线使用独立 ID `malet`，旧路线码不会被解读为新赛线。路灯、门柱、站口围栏和树干有碰撞。下雨仍按全局天气渲染，雨棚下不承诺实现局部遮雨。

| 导览 | 路线 | 长度和门数 | 试骑码 |
| --- | --- | --- | --- |
| B | 后巷与工程学院正门 | 661 米，7 门 | `R1.bloomsbury.f.malet.forward.1` |
| A | 高尔街与戈登广场 | 937 米，9 门 | `R1.bloomsbury.f.quad.forward.1` |

## 设计树

```text
伦敦 · UCL 作为正式地图回归
├─ 值得反复自由骑行
│  ├─ 真实街区决定距离、方向和地标
│  ├─ 大街、后巷和露天庭院形成多条走法
│  └─ 地图从一开始就公开，玩家自己判断捷径
├─ 从车把高度看得出伦敦
│  ├─ 200 周年改造完成后的主校园
│  ├─ 整座城区使用同一套美术标准，街道和院校各有特征
│  └─ 以街面入口和立面辨认重点楼宇，封闭建筑内部
├─ 骑行中会遇到变化
│  ├─ 左行车流、390 路、临停和施工
│  ├─ 时间、天气和交通可分别设置
│  └─ 车站跨图，场所互动和闪送提供出行理由
├─ 熟悉地形带来竞速优势
│  ├─ 伦敦固定赛、工坊、追捕、AI 和好友房
│  └─ 全图通用自由竞速单独推进
└─ 开发方自行勘图、制作、实骑和验收
   └─ 独立试骑 → 示范区 → 整城 → 玩法 → 正式内置
```

### 范围、年代和路线选择

以 2026 年 UCL 二百周年改造完成后的主庭院、Wilkins 和 Gordon Street 为时间基准。约 1∶1，先覆盖 4–5 平方公里。以 Gower Street 和 Gordon Square 为核心，向北包括 Euston、St Pancras、King’s Cross 一带，西向 Fitzrovia 和 Great Portland Street，东向 Gray’s Inn Road，南向伦敦大学各学院、British Museum、Holborn 和 New Oxford Street。按骑行价值衔接边界，质量有保证时可扩展。目标可用道路约 45–60 公里或更多，统计时区分双幅车道、短接线、步道和重复段。

同一对起终点要能选择宽阔大街、连续后巷或露天庭院。大街有速度和视野，后巷需要提前选线。尽量保留现实中开放的通道、拱门、坡道和场地轮廓。为车辆净宽、视距和回转所作调整要有记录。

地图直接显示可通行街巷、庭院和互动点。常规导航只走普通道路，偏航后重算，捷径留给玩家自己选。取消发现解锁、迷雾、探索进度、打卡收集、永久轨迹和奖励清单。赛事回顾只保留比赛所需的数据。

### 美术和建筑

沿用 6.0 的清晰体块、克制配色、真实尺度和低多边形细节，参照香港图在晴天、湿地和夜间的辨识度。先程序生成建筑、地形、道路和基础立面，再由开发方逐街精修。伦敦共用石材、砖墙、窗套、铁栏、店面、街灯、路缘和铺装构件。院校、住宅、商业街和车站分别处理轮廓、入口、色调与天际线。公共地名和学校名保持辨识度，路牌以英文为主、少量必要文字，商业招牌使用虚构品牌，界面沿用游戏语言设置。

当前交付以室外为准。工程学院正门按[学院入口照片](https://www.ucl.ac.uk/engineering/sites/engineering/files/events/engineering-entrance.jpg)、[校方路线图](https://www.ee.ucl.ac.uk/mflanaga/directions.pdf#page=2)与[Torrington Place 街景](https://commons.wikimedia.org/wiki/File:UCL_Engineering_and_Torrington_Place.jpg)定位。铁门通向露天街道，挑牌下的玻璃门不通行。没有可靠布局和室内天气处理时不虚构室内。校园和后巷取材见[外景说明](BLOOMSBURY-CAMPUS.md)。

### 城市运行和旅行

- 采用靠左行驶的公交、出租车、普通车和配送骑手。390 路双层巴士会进站、停靠和驶离。玩家可调节车流密度或关闭车流。无行人系统、撞人玩法、罚款或可驾驶公交。
- [街面事件](../../../data/bloomsbury-traffic.js)使用同一场次的车流种子。六段街道按时段和净距安排临停、骑手绕行或临时施工。锥桶先提示七秒再启用碰撞。十五条转弯路线中，骑手会在路口停下并按主路来车情况让行。事件和临停车靠左，保留中间通道。班次、施工和转向均为游戏设计。
- 伦敦单人自由骑行选择动态晴雨时，默认一昼夜 48 分钟。设置中可选 6、24、48、96 分钟、伦敦当地时间或固定正午。其他固定天气仍使用原有控件。车辆运动时间独立于天色，计时赛和联机沿用共享环境时钟。
- [地铁站和火车站](BLOOMSBURY-STATIONS.md)在门外跨图旅行。首次抵达优先 UCL，返程可选多个站，记住上次所选站点。路上公交只参与交通。
- 咖啡店、图书馆、学生中心、酒吧等地点靠近后轻量互动，保留当地英镑金额表现。全局车辆预算沿用人民币。避免属性加成、经营或强制刷钱。闪送支持多处街边取送，伦敦不显示收集进度，也不优先派往未到访点。当前不接独立剧情。

### 伦敦赛事

[赛线数据](../../../data/bloomsbury-rides.js)和[校园双线](../../../data/bloomsbury.js)共 12 条固定赛，覆盖后巷、广场、主街和外围。Fitzroy、Russell、Museum、Fields 为四条闭环。支持正反赛、种子、工坊、影子、多人固定赛及街区追捕。工坊有 3,703 个路口，8,698 条有向边。常规导航使用普通道路的 5,304 条有向边，不推荐步道捷径。车队对手沿赛线每半米检查路宽、灯柱和墙面，按车型和地面湿度提前收窄入弯走线。配速、跟车和计分沿用共享规则。

### 并行项目 · 全图自由竞速

适用于所有正式地图。与伦敦固定赛分开实现、分开验证。

1. 从当前位置、安全随机点、地标或地图点选同图起终点。庭院等安全区域可选。没有中间门，玩家自行选路。
2. 同一可通行层、无墙隔断，任意方向进入终点约 5 米范围即可完赛。桥下、隔墙和不同楼层不能误判。常规导航随偏航重算，缺少导航图时单独处理提示和降级。
3. 失误恢复采用本场实际骑过的最近安全位置，冻结 2 秒且继续计时。禁用倒回和跳到前方道路。多人由共享规则判定起终点、位置和恢复。
4. 先做单人和 2–4 人好友赛，后续再做 AI、重赛、反向和多轮积分。赛后可比较实际路线、用时、距离和均速，不累计自由探索记录。

## 资料和改编边界

- [勘图记录](BLOOMSBURY-SURVEY.md)给出 OpenStreetMap 贡献者署名、ODbL、Geofabrik 来源、裁剪、误差、重建命令和净距。当前约 2330 × 1985 米，共 4,454 段线、6,222 块建筑轮廓。分块数量不等于独立建筑数，线段数量也不代表已验收的可骑里程。
- [地形网格](../../../data/bloomsbury-altitude.js)使用 [Mapzen Terrain Tiles](https://registry.opendata.aws/terrain-tiles/) 的 Terrarium 高程瓦片 [4092](https://s3.amazonaws.com/elevation-tiles-prod/terrarium/13/4092/2723.png) 和 [4093](https://s3.amazonaws.com/elevation-tiles-prod/terrarium/13/4093/2723.png)。按 50 米采样，对周边 5 × 5 个间隔 20 米的样点平滑，以 25 米为相对基准。试骑时将 (−24, 15) 周围 260 米设为同一标高，再用 170 米过渡到外围。门槛、路缘和细小起伏仍需单独建模。
- 主庭院参照 [UCL 改造项目](https://www.ucl.ac.uk/estates/our-work/capital-projects/main-quad-and-wilkins-building-upgrade)、[校方示意图](https://www.ucl.ac.uk/news/sites/news/files/2_0.png)、[施工方完工资料](https://neilcott.co.uk/project-completion-ucl-main-quad-wilkins/)和 [UCL 建筑史料](https://discovery.ucl.ac.uk/id/eprint/10220500/1/University-College-London.pdf#page=238)。门岗、观测亭、柱廊、花坛、铺地和纪念装置均用游戏几何制作。标高、立面节奏、植物和家具位置含估配。
- 工程学院以 Malet Place Engineering、Roberts、Engineering Front 的平面轮廓定位。[立面](../bloomsbury-engineering.js)使用陶土色遮阳百叶、深色门框、三组玻璃门、黑底白字橙边挑牌。门宽、遮阳板间距和高度为照片估配。游戏内通行不能用作现实出行依据。
- [390 路参考](https://tfl.gov.uk/bus/route/390/?Input=390&direction=inbound)只用于辨认线路和沿线关系。试骑采用 Euston Road 局部走廊。站点、班距和双向车道偏移按游戏估配，其他线路同样使用本地时刻表。

## 阶段和验收

开发方承担查资料、制作、截图对照、实骑、修复和复验。独立试骑版随时可玩，任何阶段都无需用户先看白模或签字。始终优先保证质量。

| 阶段 | 交付和通过条件 | 当前状态 |
| --- | --- | --- |
| P0 勘图 | 保留来源、米制范围、改编记录和可重建底图 | 首轮完成，重点入口持续校核 |
| P1 试骑 | 独立骑行与碰撞 | 早期样件保留作对照 |
| P2 示范区 | Wilkins 主庭、工程学院外立面、主门、主街和后巷 | 通过游戏截图和物理检查 |
| P3 大学街区 | 学生中心、剧院、考古研究所、戈登街、Chenies Mews | 已建重点外景，其余楼体含程序化估配 |
| P4 外围 | 车站和城市地标、广场、街区和边界 | 13 个地面站点，站房与落点分开处理 |
| P5 玩法 | 12 处路边互动与闪送、旅行、时间、交通、赛事、导航和联机 | 已接入，包含左行临停、施工、路口让行与车队走线 |
| P6 正式回归 | 正式目录、常规桌面与离线手机包、实机验收 | 已内置并做本机验证，手机真机、核显、外网异机待验，未公开发布 |

复用自研 WebGL2 和现有层次细节系统。优先测加载、内存、帧时间和切图回收。程序生成的体积不是主要瓶颈，是否分区流送由实测决定。低档先降远景、阴影和装饰密度，跨端保留相同可骑空间、碰撞和赛道规则。目标为桌面高画质 1080p 60 帧，核显 720p 争取 60 帧，手机争取 60 帧、低端 30 帧。真机数据单列，触屏模拟不计作真机成绩。

## 构建和复验

```powershell
npm run build -- --out=dist-v2/bloomsbury-standard
$env:FORZERO_BUILD_DIR = (Resolve-Path -LiteralPath 'dist-v2/bloomsbury-standard').Path
node scripts/build-bloomsbury.mjs
node scripts/verify-all.mjs --module=bloomsbury --skip-build --summary
node scripts/verify-bloomsbury-release.mjs --all-stations
node scripts/verify-bloomsbury-browser.mjs --measure
```

[独立构建](../../../../scripts/build-bloomsbury.mjs)同时生成 HTML 和 [SVG 导览](../../../../scripts/lib/bloomsbury-guide.mjs)。[路线验证](../../../../scripts/verify-bloomsbury.mjs)检查退役标识、路线修订、正反向 R1、地形、穿行和左行车辆停靠。按不超过一米的间距采样全图 4,454 段道路，共 156,992 个点。逐点核对路面、碰撞和地形网格。主庭院中轴、Malet Place、Roberts 横向步道另用骑行物理双向测试。采样不能代替全街区实骑。[浏览器验证](../../../../scripts/verify-bloomsbury-browser.mjs)在临时配置中打开离线文件，检查 WebGL、窗口和全屏、键盘和触屏、天气、跨图、路线码、完赛和存储隔离。截图和报告与试骑文件同目录。
