# 一代迁移审核意见

> 只记录和一代 `../FORZERO-6` 对照后发现的缺口，以及补上这些缺口需要做的事。二代自己的升级目标以 [PLAN.md](PLAN.md) 和 [DIRECTIONS.md](DIRECTIONS.md) 为准，不在本文范围内。

## 验收清单

以一代 6.x 生效功能为准，先自行车后摩托车，排除电动轮椅和电动车。保留二代已有内容，新增玩法暂缓。界面可以重排，原有操作、数据和能完成的事情逐项核对。下表跟踪交付顺序和验收入口，后文列出各项已知差异。只完成局部验证时保留未验项。

| 项目 | 验收时实际要做的事 | 进度 |
| --- | --- | --- |
| 骑行入口 | 启动即骑行，进入地图、车库和路线，暂停后逐层返回，计时从原处继续 | Windows 自动短测通过，待真人复核 |
| 触屏操控 | 轻点修方向，长按转弯，横滑微调和回正，反打，带刹入弯，滑行后冲刺。交换左右手，切回摇杆，重启检查设置。检查中断后无残留输入 | 输入对照和 Windows 自动短测通过，尺寸设置、移动真机和真人手感待验 |
| 路线工坊 | 在路网上选点、撤销、闭环，应用路线并骑完，保存后重开。保留实骑放门 | 六图共 13 例对照通过，六图已从界面发车。伦敦自建短程完赛、重试、重启通过，其他五图待全程实骑 |
| 摩托车骑手 | 对照一代实骑皮肤、车把握点、脚部姿势、刹车俯仰、阴影和影子 | 已替换早期骑手，转向与俯仰的 25 组手臂几何通过，影子缺少悬挂和脚部姿态记录 |
| 声音 | 骑入不同路面，滑行、侧滑、起跳落地、按车铃，完成计时，试听和覆盖音效 | 骑行、计时、尾流与活动反馈已接，自动合成、输出与 WAV 覆盖通过，待真人听感复核 |
| 车库和装车 | 点选整车侧视图的零件，预选、比较、装上，核对预算、配装保存与实骑表现 | 两车可预选零件、核算预算、保存配装。自行车外观、奖牌解锁和赛后建议已接入，待真人复核 |
| 计时与重试 | 用同一辆车跑自建路线，核对检查门、分段、完赛、历史最佳、影子、立即重试和退出，复验区间练习 | 自建短程已验分段、重试、恢复最佳和重启。两车跑完伦敦两例。正反向和多圈已接，官方与原创赛道见下文 |
| 驾驶一致性 | 按下文驾驶清单逐步比对同一初态和输入，覆盖三种驾驶模式、两种车型与不同路况 | 大坝脚本、香港跨线天桥与郑大眉湖双桥已局部对照，待补样本与真人输入 |
| 地图与画面 | 八张地图逐张核对路线可达性、路名、地标、赛道、奖牌和碰撞。按下文画面清单对照同机位静帧、运动与性能 | 八图已测切换、地标与赛道加载，七图有牌面。各图同机位动态与性能待验 |
| 世界与玩法 | 按下文逐项复验交通、对手、音效、各活动、剧情、手机和自定义内容。核对作品和进度存取 | 七图有车流。车队赛、尾流、追捕、闪送、场地导航及两校乘车已接入。已接入武理剧情、生涯进度、手机、场地消费和预算挑战。皮肤、回放及好友竞速见下文 |
| 平台和存档 | Windows、iOS、Android 分开记录构建、实机骑行、切后台、反复换图和存档恢复。验证离线游玩、联机和同步 | Windows 本机双进程、四客户端已测，跨设备、移动端和长测待验 |

第一轮完整试玩用伦敦路网画一条路线，按预算改车，完赛后立即重试，再退出重开核对路线、车辆与成绩。香港大坝保留驾驶对照和实骑放门验收。其他地图和摩托车重复相应步骤。记录版本、设备、输入方式、复现命令和首次差异。最终验收由玩家确认。

### 车库

- [x] 从菜单或赛前进入，按[一代整车图](../../FORZERO-6/src/ui/workshop-vehicle-view.js)用实骑模型显示侧视图，点选部件，返回原路线预览。
- [x] 两车各五个槽可预选，按[比较逻辑](../../FORZERO-6/src/ui/workshop-layout.js)显示换前、换后、差值、价格与余款。确认前不改实骑配置。雨地、碎石与坡道的实骑感受还需真人核对。
- [x] 按[预算换件](../../FORZERO-6/src/ride/budget.js)处理 400 元、700 元和不限预算，保留二代派对档。超额时拦截或预览保留选定件的回退方案。赛中锁定换车与预设，各预算独立记录成绩与影子。
- [x] 按[配装库](../../FORZERO-6/src/ui/workshop-loadouts.js)接入每车四个命名槽，支持保存、覆盖、应用、恢复原厂和找回个人最佳配装。用 `ctest --test-dir build -R garage -V` 复验预算组合、预选、八个槽和存档回读。
- [x] 自行车点外观与涂装。车身、轮组、胎壁、配饰和把带与坐垫均可预览，Q 和 E 转动，回车保存，Esc 取消。四个预设带各自外观，摩托车保留原厂配色。六条不同官方正向单圈赛道的金牌可解锁紫水晶，一枚作者奖牌可解锁两款特殊涂装。从二代本机计时成绩汇总。
- [x] 在预算挑战中选择同车型榜单成绩再进车库，或在好友房间有已准备或完赛的同车型对手时进车库，点对手配装预览，确认后才安装。单人计时结算按实骑碎石、上坡时间占比显示建议。点建议进入对应部位，沿用预算检查。
- [ ] 验收不同车身的把位、摩托车与自制皮肤组合、长坡和碎石实路换件建议，以及大量旧成绩下车库打开耗时。

### 骑手皮肤、回放和好友竞速

[试玩伦敦短程](../scripts/play-studio.cmd)在 `build/studio-play` 下创建独立存档，预选贝德福德短程。第二个窗口运行 `.\scripts\play-studio.cmd guest`，使用 `build/studio-guest`。清理构建目录也会清除试玩存档。正式存档和一代目录不参与试玩。

**皮肤**　自由骑行按 Shift+K 或在车库打开骑手皮肤。试穿示例、拖入模型文件或按 Ctrl+V 导入。应用后换装上路，可恢复标准骑手。支持部件锁定、原稿对照、精修导出与旧款升级。[制作和复验](../tools/skin/README.md)。覆盖自行车和摩托车，未迁移六视图联图、手动选角定格及第一人称专用手部。

**回放**　自由骑行或完赛时按 F2。每张图保留最近一场完整计时和一次定点闪送，存入当前存档的 playback 目录。空格暂停，左右键切分段，拖动进度条定位，V 切路边或跟车，M 看走线，Tab 切对比骑手，Esc 返回。八秒片段和车流快照只在本次运行保留。联机录制一名对手的本机可见轨迹。未覆盖一代友人档案导入及多人特殊赛制回放。

**好友竞速**　双方使用相同版本和地图。房主按 L 选线后按 F4，同一台电脑直接创建，跨设备先点房主地址切换到局域网网卡。复制邀请，客人复制完整邀请后按 F4 加入。全员准备后房主发车。可选单场、三局两胜、五轮积分赛。房间比赛与单人纪录分开。未适配一代网页协议、跨图自动加载、断线续赛、盲盒、四项全能、联机捉人、限时改车、骑手间碰撞和尾流、远端自制皮肤。

**Windows 复验**　车库导出从同级一代源码生成本地模型，首次用 `node tools/garage/export.mjs`，运行游戏不需要 Node。以下命令在二代根目录执行。

~~~powershell
node tools/garage/export.mjs --check
pwsh -File scripts/build.ps1 -LocalGcc
ctest --test-dir build --output-on-failure
& '.\build\FORZERO 2.exe' --verify-style --try-bedford --map=bloomsbury --capture-dir=build/style-check
& '.\build\FORZERO 2.exe' --verify-skin --map=bloomsbury --capture-dir=build/skin-check
& '.\build\FORZERO 2.exe' --verify-playback --map=bloomsbury --capture-dir=build/playback-check
pwsh -File tools/friends/verify.ps1 -Width 480 -Height 854
~~~

23 项 CTest 通过。11 份皮肤样本规范哈希、面数与再次导入一致。回放对照一代 1440 步中的 12 个时点和分段，最大绝对误差约 1.05e-12。车库测试检查七种涂装与四种预设组合、换件几何、确认前后和存档恢复。工坊短程 15.937 秒，重开进程恢复路线、预算、配装、个人最佳与影子。好友房间用本机四客户端检查规则与计分，另用两个独立游戏窗口跑通 1024×640 和 480×854 竞速，双方均显示 14.227 秒和 14.232 秒。全部使用自动输入，跨设备网络、移动真机、实体手柄与真人体验尚未验收。

### 路线工坊

一代支持栖霭湖、广工、郑大、武理、深大粤海和伦敦。香港与顺峰山未注册工坊。香港七条道路的 187 个控制点、路面和半宽已对照，未推测立交连通关系。香港路网编辑属于后续扩展。

从二代根目录运行 `node tools/route-workshop/export.mjs` 和 `node tools/route-workshop/export.mjs --check`，再用 `pwsh -File scripts/build.ps1 -LocalGcc` 构建。六图共 5671 个节点、13016 条有向边。13 条样例的边序、R1 码、长度、8900 个预览点与 228 道门的平面位置对照通过。栖霭湖网格与一代连续地形的首次高差在开放路线第 5 门，约 0.60 毫米，最大 5.59 毫米。广工、武理和粤海按道路方向与高度区分桥面和桥下。已按一代重算反向门位，13 例覆盖正反向及闭环两圈、三圈。广工开放路线反向第 15 门原高差约 1.36 毫米，改用源坡道曲线后通过对照。

双击 [独立试玩](../scripts/play-workshop.cmd) 进入伦敦，首次在 `build/route-workshop/play` 下生成样例，与正式存档分开。清理 build 会删除试玩存档。按 L 选伦敦街区短程或伦敦环线，也可在列表按 N 进入工坊。选点后可撤销、闭环、保存和改名。编辑副本改变走线后另存，保留原成绩。赛前进车库，按 Q 或 E 选预算，点零件预选并确认，保存配装后回到原路线。完赛核对分段，立即重试，退出再开核对路线与影子。

```powershell
ctest --test-dir build --output-on-failure
pwsh -File scripts/verify-workshop.ps1
pwsh -File scripts/verify-workshop.ps1 -Width 414 -Height 896
pwsh -File scripts/verify-workshop.ps1 -Fullscreen
```

Windows 自动输入覆盖 1280×720 窗口、414×896 竖屏和 2560×1600 全屏。三次从路网选点到骑完 170.533 米短程均为 15.937 秒，第二个进程回读路线、预算、配装、个人最佳和影子。截图和日志在 `build/verify-workshop-*`。六图均通过界面发车，其他五图全程和移动真机待验。

无画面固定步进用原厂自行车和摩托车分别跑完伦敦街区短程与 8.56 公里环线并重试。旧影子录到约 656 秒就停止，现按一代优先压缩直线样本，1018.78 秒慢速环线仍录到终点。伦敦 77 道门按地形采样，已验环线起点净高 4.967 米，最低 4.950 米。旧路线从线上起步的规则保留。

### 赛道与街景复验

按 L，在路线列表选择标有“官方”或“原创”的路线。按左方向键切换正反向，右方向键循环一至三圈。也可点预览下方按钮。工坊路线保留原始选点，反向按出弯位置重新布门。闭环每圈共用一座起终门。香港和顺峰山的官方赛道可以选方向，实骑手动放门仍用原规则。

八图一代原版 50 条赛道中有 16 条闭环，共 164 个变体、2396 道门。另有三条原创路线共 14 个变体。伦敦摄政街冲刺为单程，武理雄楚穿湖环赛和郑大钟楼与湖湾为闭环。由一代工坊路网计算 R1 路线码和基准，使用独立成绩编号。两车的正向单圈按紫、金、银、铜门槛结算，反向和多圈只计个人最佳。车流密度、天气、车辆、预算、圈数和方向分开存成绩。迁移前无车流的个人记录可在关闭车流后查看。

在二代根目录执行以下命令。先准备一代源码和本项目已有的场景与车辆资源。生成的地图资源和测试夹具均在二代，游戏运行不需要 Node.js。

```powershell
node tools/export-maps.mjs --map=bloomsbury
node tools/route-workshop/export.mjs
node tools/official-courses/export.mjs
node tools/traffic/export.mjs
npm install --prefix build/roadside --no-audit --no-fund --no-save @napi-rs/canvas@1.2.1
node tools/roadside/export.mjs
pwsh -File scripts/build.ps1 -LocalGcc
ctest --test-dir build --output-on-failure
node tools/official-courses/reference.mjs
& '.\build\forzero_official_ride_check.exe' --reference
& '.\build\FORZERO 2.exe' --verify-designed --map=whut --capture-dir=build/check-whut
& '.\build\FORZERO 2.exe' --verify-courses --map=tai-tam-tuk --capture-dir=build/check-hk
& '.\build\FORZERO 2.exe' --verify-street --map=whut
& '.\build\FORZERO 2.exe' --verify-street --map=shunde2
& '.\build\FORZERO 2.exe' --verify-eight-maps --capture-dir=build/content-maps
& '.\build\FORZERO 2.exe' --verify-three-maps --capture-dir=build/recovery
```

- Windows 主构建通过 11 项 CTest。八图从界面选赛道、进车库再返回、发车过首门并重试均通过。三图加载失败后重试恢复通过。八图连续切换 9 次的工作集峰值为 574.6 MiB，回到顺德时比首次高 125.3 MiB。需反复跑多轮核对是否持续增长。
- `official` 逐项模拟过门，覆盖全部原版变体、门序与奖牌边界。`official_ride` 用 120 Hz 真实控制输入，两车原厂、晴天、碰撞开启、无车流，跑完香港抽水站跨线天桥双向、郑大眉湖双桥正向两圈和反向三圈，以及三条原创的全部变体，含重试共 72 次。其余官方赛道全程及有车流的难度待验。
- 香港反向自行车同输入第 797 步首次出现超过 1e-9 米的位置差，约 4.43 微米，速度差约 0.000527 米每秒。桥坡浮点边界导致减速分支不同。最大位置差 3.00542 毫米，完赛差约 +0.0494 毫秒。其余七组最大约 1.24e-11 米。顺峰山和栖霭湖的地形网格导致官方门高最大偏差 4.87 和 18.06 毫米。
- 车流验证覆盖八图三档密度、七个时段、计时发车、校巴停站与碰撞回放等。597676 项自动对照最大绝对误差 4.44e-16。自动档在重置时按本地时间选密度，未做跨时段渐变。特殊脱困位置待逐图对照。
- 七图 1306 块牌面共 290 层纹理，香港原场景没有这类牌面。Windows 已看武理校巴运动和栖霭湖路牌，移动真机、镜面路牌和全图遮挡未验。伦敦 Bedford Place 移除坐标 (583.2,385.2) 的树，保留其余树的原始序号。伦敦树和灯柱碰撞坐标改为读取源对象的 x 与 z，原有数组读法写入了无效值。

### 车队赛、追捕、闪送与乘车

在 [独立试玩](../scripts/play-workshop.cmd) 按 J，也可在菜单选骑行活动。左右切换活动，上下选择路线或地点，Q 调整对手人数，E 调整难度，Enter 开始。屏幕上的选项可触摸。先按 L 设好正反向及圈数，再选更多玩法可沿用路线。比赛中按 Esc 打开菜单，R 重试。实骑手动放门继续用于计时，车队赛和追捕使用内置赛道及有路网数据的工坊路线。

车队赛默认三名对手和标准难度。跟紧前车蓄满尾流后向侧面切出。合规配装第一名计胜场，按赛道、方向、圈数、车种和难度分开，保存在本机 profile.json。人数不分组，不读写单人计时成绩与奖牌。个人最佳难度可用原有单人纪录配速。

追捕让目标先出发三秒。贴近并持续锁定，失去视线后保留最后目击位置 4.2 秒。按 F 回到安全道路并增加两秒用时。连续闪送同时接三单，按距离选目标，碰撞扣三秒，重颠簸扣 1.5 秒。指定地点为单笔任务。追捕和闪送纪录保存在同一存档目录的 activities.json，损坏文件拒绝覆盖。

按 Y 或点小地图进入大地图。Tab 筛选，翻页键选择地点，N 开始或取消导航。支持缩放、平移和双指操作。到入口附近减速停车。武理在站点按 E 选目的站，粤海要先候车，车停稳后再次按 E 上车。途中可暂停或跳过，粤海可在经停站下车。广工、郑大的校巴目前只作为环境车流。

在二代根目录准备好上一节场景、工坊与赛道资源后，按以下顺序生成数据。交通包这次增加了可乘校车、目的地浮标及各类场地标记，旧包需要重新导出。资产和自动验证的临时存档都写在二代。

```powershell
node tools/traffic/export.mjs
node tools/rivals/export.mjs
node tools/activities/export.mjs
node tools/city-map/export.mjs
node tools/activities/reference.mjs --check
pwsh -File scripts/build.ps1 -LocalGcc
ctest --test-dir build --output-on-failure
& '.\build\forzero_replay.exe' --verify-queries --self-test
& '.\build\forzero_rivals_check.exe' --reference
& '.\build\FORZERO 2.exe' --verify-events --map=whut --capture-dir=build/events-whut
& '.\build\FORZERO 2.exe' --verify-events --map=tai-tam-tuk --vehicle=trail --weather=rain --width=896 --height=414
& '.\build\FORZERO 2.exe' --verify-team --map=bloomsbury --capture-dir=build/team-race
& '.\build\FORZERO 2.exe' --verify-chase --map=bloomsbury --capture-dir=build/event-chase
& '.\build\FORZERO 2.exe' --verify-delivery --map=bloomsbury --width=414 --height=896 --capture-dir=build/event-delivery
& '.\build\FORZERO 2.exe' --verify-bus --map=yuehai --capture-dir=build/bus-yuehai
& '.\build\FORZERO 2.exe' --verify-bus --map=whut --capture-dir=build/bus-whut
```

Windows 已通过 14 项 CTest，驾驶重放 10930 步、229538 次世界查询通过。三名强劲对手的伦敦和香港两车共 65284 步对照，位置各轴误差最大约 2.84e-14 米。香港摩托初测第 23926 步开始分歧，测试观察者初始高度相差 8 米，按原版发车初态复核后消除，未改基线。伦敦跑完，香港每车 24000 步。八图 178 个变体共 356 组发车及基准检查，不代表全部完赛。

80 个追捕姿态、104 个安全复位点、32 段闪送及 404 次导航更新对照通过。位置最大误差约 1.11e-16 米，复位点误差为零，导航最大距离误差约 4.55e-13 米。郑大路网工坊两车两档正向单圈与反向两圈追捕对照 9600 步。武理四站和粤海七站共 54 个有向行程，对照 12006 项位置和朝向，最大绝对差约 1.18e-14。

八图均通过游戏内 SDL 自动操作，短程检查了大地图导航、车队赛、追捕和闪送。伦敦 170.533 米工坊短程车队赛第一名用时 14.228 秒，胜场写入并回读，个人成绩未改。单人配装短程仍为 15.937 秒。另验强力追捕目标逃脱、存档与重试，定点单从入口外 24 米加速送达。两张乘车图从真实站位开始，实测候车、乘车移动、暂停与跳过。自动测试的初始站位及短程路线由测试提供。真人追捕难度、长程跟车、全部车流组合、移动真机和实体手柄未验。后续批次已接武理乘车与剧情联动、进店消费。定点单回放及好友联机待接。

本批八图九次访问工作集峰值 575.3 MiB，回访顺德比首次多 113.3 MiB。三图加载失败后的回退与重试通过，内存仍需长测。开发期间两次遇到车队赛发车崩溃，统一重新编译后，伦敦 896×414 窗口连续五次从启动到发车、追捕和闪送都通过，未复现崩溃，根因尚未确定。

### 生涯、手机、消费和点选导航

[本批试玩](../scripts/play-journey.cmd) 直接进入武理，首次运行把[示例剧情](../tools/story/example.json)放入独立档案的 `stories` 文件夹。不改正常游戏、旧试玩和一代存档。可重复启动测试续玩。手机页按上下键选择，左右键或底部按钮翻页，Enter 确认，Esc 返回。

- 按 Y 或点小地图。轻点地图范围内的坐标、图标或实际显示的地名开始导航。等 310 毫秒以区分双击放大。按住 450 毫秒以上只查看，拖动和双指缩放不会发起导航。再次点选可换目的地。重新打开大地图按 N 或点取消导航。小地图实线沿路网，缺少可用路线时以虚线指示直线方向。地图标记按原坐标落点，水面和建筑内不保证可达。普通坐标到达半径 7.8 米，需减速到每秒 1.15 米以内。
- 按 I 或点手机按钮，选地点与消费。武理、粤海和伦敦共 50 个入口、92 个消费项目。自由骑行在当前地图内按本次游玩记账，伦敦使用英镑。停稳后按 E，车站优先。武理剧情使用独立的日记、时间和消费记录。消费不占车库配装预算。
- Shift+I 或菜单里的剧情与生涯可以开始或继续武理的一天。手机查看课表、回复消息、选择行程。夜间小结可继续骑行或跨日。正式进度和试演存入 `phone.json` 的不同档案。武理校车支持中途存读和跳过扣时。滴蜡 DX 两段演出按原拍点驱动圆屏，原三维人物和逐拍音效尚未移植。
- 工坊读取当前存档下 `stories` 的剧情 JSON。支持一代格式 1 和 2 的已登记节点。按作品 ID、修订与正式或试演分别存入 `stories/progress`，保留选择、消息、任务和章节奖励。生涯按一代实现负责推进剧情和任务结算。旅行、停稳到访、指定闪送、带预算计时均复用实骑。任务中途退出重开会重新开始该节点。外部作品暂用统一界面显示对话与消息，未复刻一代所有对话呈现方式。
- L 选择路线后按 Q 进入好友预算挑战。先在车库配车，再按 400 元或 700 元创建挑战。成绩独立排名，保留并列与配件对比。当前存档的 `challenges/inbox` 放入挑战单或成绩，切到对应地图后选择导入。导出到 `challenges/outbox`。只接受二代能复现的车型、路线、晴雨、碰撞与车流设置。随机种子赛道和其他风光条件待核对。

在二代根目录使用已准备好八图、路网和活动资源的 UCRT64 环境。导出工具只在开发时使用。日程、挑战布局与场地数据已随源码提交。

```powershell
node tools/career/export.mjs --check
node tools/venues/export.mjs --check
node tools/story/check.mjs
node tools/phone/export.mjs
pwsh -File scripts/build.ps1 -LocalGcc
ctest --test-dir build --output-on-failure
& '.\build\FORZERO 2.exe' --verify-pin --map=bloomsbury --capture-dir=build/pin-london
& '.\build\FORZERO 2.exe' --verify-phone --map=whut --width=414 --height=896 --capture-dir=build/journey-phone
& '.\build\FORZERO 2.exe' --verify-story --map=whut --width=414 --height=896 --capture-dir=build/journey-story
& '.\build\FORZERO 2.exe' --verify-budget --map=bloomsbury --capture-dir=build/journey-budget
```

Windows 19 项 CTest 通过。原生日程与一代 2000 天排程摘要一致，覆盖 54 个路上邀约、50 个次日回复和 12 个武理校车有向行程的中途存读。剧情文件 46 组校验与一代一致。预算挑战核对八图 178 个赛道变体，一代读取二代导出的四份挑战和四份成绩通过。

SDL 自动操作在伦敦、武理、粤海验证鼠标标记、触摸换点、地点名点选和取消，坐标和路线终点误差均小于 0.01 米。伦敦地名点选曾有一次超时，独立重跑及随后连续五轮通过，未确定当次原因。另验窗口失焦后清除待处理点选。武理从场地入口起步，检查购物、查账、手机地图返回、消息与课表、骑行、退出和读档。工坊在示例食堂附近开始，经过旅行、停稳到访、400 元计时发车、取消和章节奖励。伦敦贝德福德短程创建挑战、完赛、独立排名与重试通过。验证命令使用隔离存档与预置起点。未做移动真机、实体手柄、所有外部作品和真人跨日长测。

## 画面

- **已改（大坝核心视觉对齐切片）**：
  - [world.frag.glsl](../shaders/world.frag.glsl) / [world.vert.glsl](../shaders/world.vert.glsl) 已按一代 `render/shaders.js`、`terrain-field.js`、`frontage-material.js`、`atmosphere.js` 逐段移植（去掉了自拟的路面抬亮底限、半球/太阳缩放系数与 `gl_FrontFacing` 法线翻转）；补齐 `groundNoise`（512² LCG `73041`）、`terrainFieldAt`、`frontageColor`（立面窗格/拱窗/幕墙/砖缝）、`pavement`（`matId=10` 砖缝铺装）、`foliage` 雕塑树冠与摆动（`sculptFoliageShape`）、`groundCover` 树荫与路肩土带（`FZMS v4` 导出）；同时修正 [fxaa.frag.glsl](../shaders/fxaa.frag.glsl) Vulkan Y 向下梯度方向与 [rain.vert.glsl](../shaders/rain.vert.glsl) 雨丝透明度。
  - 镜头 [camera.cpp](../src/render/camera.cpp) 已对齐一代 `render/ride-camera.js`（含 20+8 步防穿墙/防钻地、以及 `third`/`first`/`second`/`side` 四视角，`K` 键切换与 `--camera=`），`bend` 预设朝向对齐为 `0.638339`。`--verify-visual-parity` 8 张晴雨同机位静帧与一代基线 `maxRiderPosErr=4.27e-14 m`、`maxEyeErr=0.0000 m`。
  - 阴影与水面已升级为一代双级联硬件 PCF 阴影贴图（远级联 `1536²` 缓存 + 近级联 `2048²` 每帧，关闭背面剔除并对齐 `polygonOffset(1.8, 2.5)`）与半分辨率平面水面反射（`reflect_target_`，上限长边 `960`）+ 晴天漂移云影 + 骑手姿态 `heave/roll/pedal`。实测大坝路灯与骑手辐条阴影清晰平滑，弯心水库倒影远山与天空正常。
- 当前已接间接光、天空、粒子、轮迹及云影等绘制管线。各地图云层、夜间、黄昏、水雾、尘土和远景切换仍需按一代同画质对照。路牌已接入，镜面反射未提交牌面，植被和其他路边道具仍待核对。
- 目前只在大潭水坝和一代 `baselines/hk-dam-r5/visuals/stills/` 做了逐帧同机位对照；伦敦 UCL 与深圳粤海已目视检查二代自身截图（立面窗格、树冠、铺装与阴影正常），但尚未与一代同机位静帧并排核对，其余 5 张图也待核对。
- 小差异留档：晴雨雨丝/湿地轮迹已对齐，轮胎水雾效果尚未作完整对照；`frontageColor` 因 11-float 顶点无 alpha 通道，`wallSeed` 暂用世界坐标哈希近似；`rain-dam-start` 尚缺路边水洼与动态雨滴涟漪细节复核；Radeon 610M `1280×720` 雨天因双级联+雕塑树冠+水面反射从 `109–155 FPS` 降至 `79.5 FPS`（`p99=13.21ms`），后续可按需加可见水面裁剪与反射刷新节流。

## 界面

- 已接入中文主菜单、骑行设置、仪表、实时路网小地图、地点列表、车库整车图与调校、赛前预览和赛后分段。大地图及路线活动入口见[本批复验](#车队赛追捕闪送与乘车)。
- 触屏默认双键和独立踏板，支持横滑、换手与摇杆切换。用 `node tools/touch-reference/capture.mjs` 只读运行一代事件处理，用 `build/forzero_touch_check.exe baselines/hk-dam-r5/params.json build/touch-reference.jsonl` 对照新输出。CTest 使用固定样本，48 个事件、300 个物理步，逐步和每帧六步两组输入误差均为零。尚缺触控尺寸设置和移动实测。
- 六图的路网选点见[路线工坊](#路线工坊)。保留骑到位置按 `C` 落门的方式。
- 界面绘制、菜单指针处理和界面回归已拆出。游戏主循环仍集中处理多项业务，后续按具体玩法拆分。

## 内容与玩法

- 八图 50 条官方赛道、3 条原创路线和两车奖牌基准已接。旧测试冲刺与玩家路线继续保留。
- 已接计时、区间练习、车队赛、影子追捕和闪送。生涯进度、好友预算挑战、武理剧情、外部剧情工坊和游戏内手机已接入。已接骑手皮肤、路边片段、整场计时和定点闪送回放。
- 八图收录 101 个闪送地标、50 个活动地点、24 个车站。路名按图去重共 766 个，香港和粤海没有逐路名称，保留原有地标。武理、粤海及伦敦已有 50 处场地交互，细分铺装待补。

## 世界活度

- 七图有环境交通和碰撞，武理、广工和郑大有定时校巴。可乘坐的线路在武理和粤海，和环境车流密度分开。香港按一代保持无环境车流。
- 已按一代 `ui/audio.js` 和 `ride/ride-feedback.js` 移植实时骑行、分路面、侧滑、落地、车铃和计时声音。车铃用 Shift+B 或触屏按钮。车库声音页支持试听和 WAV 覆盖。运行 `node tools/audio-reference/check.mjs`，50 组输入各 14 项，首次差异为第 5 组风声增益，最大误差约 6.94e-18。CTest 验证混音、静音、暂停淡出与自定义音源。已通过 SDL 录取 48 kHz 双声道输出，未做波形逐点等同或真人听感验收。跟车风声沿用一代尾流增益与滤波，已接活动音效。校园环境和剧情声音仍需随对应入口核对。

### 实骑骑手复验

运行 `node tools/export-vehicles.mjs` 更新本地车辆包，再以 `--check` 校验。摩托车使用一代自行车同款实骑骑手和摩托姿势，保留原有摩托车架与车轮。以 `--verify-p5-trail --capture-dir=build/trail-check` 运行游戏，再执行 `node tools/verify-trail-arms.mjs build/trail-check`。首处手臂偏差在零转角零俯仰的顶点 192，位置差约 1.49e-8 米，25 组位置最大误差约 1.20e-7 米，来自浮点运算。

## 驾驶

- 已对照大坝柏油脚本、香港跨线天桥与郑大眉湖双桥的部分实际驾驶输入。草地、砾石、水洼、刮墙、摔车、腾空、冲刺、`pro` 模式都没有对照轨迹，也没有真人输入记录。→ 从一代补采这些情况的轨迹，到二代对拍。

## 平台

- iOS 和 Android 都没构建过（一代流程见 `mobile/`）。Windows 已有界面短测和八图九次访问回归。回访工作集增长仍待长测定位。
- 二代原生好友房间支持同图本机和局域网竞速。跨设备联机未验，存档同步未迁移。
