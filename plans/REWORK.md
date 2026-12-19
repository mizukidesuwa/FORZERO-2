# 一代迁移审核意见

> 只记录和一代 `../FORZERO-6` 对照后发现的缺口，以及补上这些缺口需要做的事。二代自己的升级目标以 [PLAN.md](PLAN.md) 和 [DIRECTIONS.md](DIRECTIONS.md) 为准，不在本文范围内。

## 验收清单

以一代 6.x 生效功能为准，先自行车后摩托车，排除电动轮椅和电动车。保留二代已有内容，新增玩法暂缓。界面可以重排，原有操作、数据和能完成的事情逐项核对。下表跟踪交付顺序和验收入口，后文列出各项已知差异。只完成局部验证时保留未验项。

| 项目 | 验收时实际要做的事 | 进度 |
| --- | --- | --- |
| 骑行入口 | 启动即骑行，进入地图、车库和路线，暂停后逐层返回，计时从原处继续 | Windows 自动短测通过，待真人复核 |
| 触屏操控 | 轻点修方向，长按转弯，横滑微调和回正，反打，带刹入弯，滑行后冲刺。交换左右手，切回摇杆，重启检查设置。检查中断后无残留输入 | 输入对照和 Windows 自动短测通过，尺寸设置、移动真机和真人手感待验 |
| 路线工坊 | 在路网上选点、撤销、闭环，应用路线并骑完，保存后重开。保留实骑放门 | 伦敦两例离线生成、保存、回读、发车和实跑首门通过，待接游戏内路网编辑并验证完赛 |
| 摩托车骑手 | 对照一代实骑皮肤、车把握点、脚部姿势、刹车俯仰、阴影和影子 | 已替换早期骑手，转向与俯仰的 25 组手臂几何通过，影子缺少悬挂和脚部姿态记录 |
| 声音 | 骑入不同路面，滑行、侧滑、起跳落地、按车铃，完成计时，试听和覆盖音效 | 骑行与计时已移植，自动合成、输出与 WAV 覆盖通过，待真人听感和其他活动联调 |
| 车库和装车 | 点选整车侧视图的零件，预选、比较、装上，核对预算、配装保存与实骑表现 | 已有即时换件、调校、价格、预算拦截和每车上次配置。详见下方车库条目 |
| 计时与重试 | 用同一辆车跑自建路线，核对检查门、分段、完赛、历史最佳、影子、立即重试和退出，复验区间练习 | 基础流程已接入，待补赛前设置和赛后回顾 |
| 驾驶一致性 | 按下文驾驶清单逐步比对同一初态和输入，覆盖三种驾驶模式、两种车型与不同路况 | 大坝脚本局部对照，待补样本与真人输入 |
| 地图与画面 | 八张地图逐张核对路线可达性、路名、地标、赛道、奖牌和碰撞。按下文画面清单对照同机位静帧、运动与性能 | 大坝局部验证，待补其余场景 |
| 世界与玩法 | 按下文逐项复验交通、对手、音效、各活动、剧情、手机和自定义内容。核对作品和进度存取 | 待补齐 |
| 平台和存档 | Windows、iOS、Android 分开记录构建、实机骑行、切后台、反复换图和存档恢复。验证离线游玩、联机和同步 | Windows 已短测，移动端和长测待验 |

第一轮完整试玩用伦敦路网画一条路线，按预算改车，完赛后立即重试，再退出重开核对路线、车辆与成绩。香港大坝保留驾驶对照和实骑放门验收。其他地图和摩托车重复相应步骤。记录版本、设备、输入方式、复现命令和首次差异。最终验收由玩家确认。

### 车库

- [ ] 从菜单和赛前配装摘要进入，返回后保留路线预览。按一代 [整车图](../../FORZERO-6/src/ui/workshop-vehicle-view.js) 核对侧视车图、部件标注、点选高亮和外观恢复。
- [ ] 两车各五个槽逐一预选，核对换前、换后、差值、价格、余款和相对原厂表现，覆盖雨地、碎石和坡道。确认装上前实骑配置不变。参考 [比较逻辑](../../FORZERO-6/src/ui/workshop-layout.js)。
- [ ] 核对 400、700 和不限预算的边界、超额提示、拦截、保留选定件并尽量少退回其他件，以及成绩分榜。保留二代派对档。参考 [预算换件](../../FORZERO-6/src/ride/budget.js)。
- [ ] 按 [配装库](../../FORZERO-6/src/ui/workshop-loadouts.js) 核对每车四个命名槽的保存、覆盖、应用和恢复默认。换车和重开后核对零件、外观和可用涂装。
- [ ] 核对赛中锁定、各档最佳和影子、恢复最佳与可用对手配装、赛后建议跳转。重点复测超额换件后重开、赛中 F1 与 F5 到 F9、摩托车最佳配装估价。三处风险来自静态阅读，尚未实测确认。

### 路线工坊

一代支持栖霭湖、广工、郑大、武理、深大粤海和伦敦。香港与顺峰山未注册工坊。香港七条道路的 187 个控制点、路面和半宽已对照，未推测立交连通关系。香港路网编辑属于后续扩展。

先运行 `node tools/route-workshop/export.mjs` 和 `node tools/route-workshop/export.mjs --check`，再构建以注册 `workshop_routes`。伦敦 3703 个节点、8698 条有向边。开放路线 34 条边、8 道门，闭环 276 条边、69 道门。C++ 对照一代的边序和 R1 码一致，长度、预览点、正向门位与正反向发车位置及朝向误差为零。反向实赛未接入。

从仓库根目录运行下列命令，按 L 选伦敦街区短程或伦敦环线。试玩存档与正式存档分开。

```powershell
& .\build\forzero_workshop_check.exe build/route-workshop/bloomsbury.json --demo
& '.\build\FORZERO 2.exe' --map=bloomsbury --save-dir=build/route-workshop/play
```

自动复验用 `--map=bloomsbury --verify-route=build/route-workshop/play/routes/bloomsbury_example-2.json --capture-dir=build/verify-route-2`，短程把两处 2 换成 1。按一代 `trackBanner` 从地形还原门高，横坡用门心与两侧采样近似。77 道门检查网格中心净高，环线起点 4.967 米，最低 4.950 米。Windows 实跑首门前后分别检查计数，闭环起终点重合时只绘制一座门。旧路线从线上起步的规则保留。门牌上的编号和路名、全程实跑与移动真机待补。

## 画面

- **已改（大坝核心视觉对齐切片）**：
  - [world.frag.glsl](../shaders/world.frag.glsl) / [world.vert.glsl](../shaders/world.vert.glsl) 已按一代 `render/shaders.js`、`terrain-field.js`、`frontage-material.js`、`atmosphere.js` 逐段移植（去掉了自拟的路面抬亮底限、半球/太阳缩放系数与 `gl_FrontFacing` 法线翻转）；补齐 `groundNoise`（512² LCG `73041`）、`terrainFieldAt`、`frontageColor`（立面窗格/拱窗/幕墙/砖缝）、`pavement`（`matId=10` 砖缝铺装）、`foliage` 雕塑树冠与摆动（`sculptFoliageShape`）、`groundCover` 树荫与路肩土带（`FZMS v4` 导出）；同时修正 [fxaa.frag.glsl](../shaders/fxaa.frag.glsl) Vulkan Y 向下梯度方向与 [rain.vert.glsl](../shaders/rain.vert.glsl) 雨丝透明度。
  - 镜头 [camera.cpp](../src/render/camera.cpp) 已对齐一代 `render/ride-camera.js`（含 20+8 步防穿墙/防钻地、以及 `third`/`first`/`second`/`side` 四视角，`K` 键切换与 `--camera=`），`bend` 预设朝向对齐为 `0.638339`。`--verify-visual-parity` 8 张晴雨同机位静帧与一代基线 `maxRiderPosErr=4.27e-14 m`、`maxEyeErr=0.0000 m`。
  - 阴影与水面已升级为一代双级联硬件 PCF 阴影贴图（远级联 `1536²` 缓存 + 近级联 `2048²` 每帧，关闭背面剔除并对齐 `polygonOffset(1.8, 2.5)`）与半分辨率平面水面反射（`reflect_target_`，上限长边 `960`）+ 晴天漂移云影 + 骑手姿态 `heave/roll/pedal`。实测大坝路灯与骑手辐条阴影清晰平滑，弯心水库倒影远山与天空正常。
- 一代有、二代没有的：间接光（`radiance-*`、`lighting-field`）、云层和黄昏、夜晚时段（`cloud-texture`）、路牌文字和路边道具（`roadside-props`、`label-layers`、`sign-source`）、胎痕、水雾和尘土（`tire-*`、`wake-lines`）、远景层级（`distant-detail`、`hlod`）。→ 逐项迁入。
- 目前只在大潭水坝和一代 `baselines/hk-dam-r5/visuals/stills/` 做了逐帧同机位对照；伦敦 UCL 与深圳粤海已目视检查二代自身截图（立面窗格、树冠、铺装与阴影正常），但尚未与一代同机位静帧并排核对，其余 5 张图也待核对。
- 小差异留档：晴雨雨丝/湿地轮迹已对齐，仍缺轮胎水雾（`tire-effects`）；`frontageColor` 因 11-float 顶点无 alpha 通道，`wallSeed` 暂用世界坐标哈希近似；`rain-dam-start` 尚缺路边水洼与动态雨滴涟漪细节复核；Radeon 610M `1280×720` 雨天因双级联+雕塑树冠+水面反射从 `109–155 FPS` 降至 `79.5 FPS`（`p99=13.21ms`），后续可按需加可见水面裁剪与反射刷新节流。

## 界面

- 已接入中文主菜单、骑行设置、仪表、实时路网小地图、地点列表、车库调校和路线选择。大地图、路名、完整赛前选项、赛后回顾和车库整车图仍待迁入。
- 触屏默认双键和独立踏板，支持横滑、换手与摇杆切换。用 `node tools/touch-reference/capture.mjs` 只读运行一代事件处理，用 `build/forzero_touch_check.exe baselines/hk-dam-r5/params.json build/touch-reference.jsonl` 对照新输出。CTest 使用固定样本，48 个事件、300 个物理步，逐步和每帧六步两组输入误差均为零。尚缺触控尺寸设置和移动实测。
- 一代路线工坊在大地图路网上选点（`ui/workshop-*`、`race/route-*`）。二代可从列表载入生成的路线，也可以骑到位置后按 `C` 落门。待迁入路网选点。
- 界面绘制、菜单指针处理和界面回归已拆出。游戏主循环仍集中处理多项业务，后续按具体玩法拆分。

## 内容与玩法

- 一代 8 张图都有官方赛道和奖牌基准（`race/course-*`、`data/race.js`、`data/map-venues.js`）。二代每张图只有一条约 145 m 的测试冲刺。→ 迁入。
- 二代只有计时赛和区间练习。缺追逐、送货、生涯、预算挑战、剧情、游戏内手机和骑手皮肤，成绩回顾和回放也只有基础功能。→ 按需迁入。
- 地图只导出了几何和碰撞，没有细分铺装、地标和活动点。

## 世界活度

- 8 张图都是空城。缺车流、摆渡车（`world/traffic.js`、各图 `*-traffic` / `*-shuttle`）、AI 对手和尾流（`race/rivals*`、`ride/drafting.js`）。→ 迁入。
- 已按一代 `ui/audio.js` 和 `ride/ride-feedback.js` 移植实时骑行、分路面、侧滑、落地、车铃和计时声音。车铃用 Shift+B 或触屏按钮。车库声音页支持试听和 WAV 覆盖。运行 `node tools/audio-reference/check.mjs`，50 组输入各 14 项，首次差异为第 5 组风声增益，最大误差约 6.94e-18。CTest 验证混音、静音、暂停淡出与自定义音源。已通过 SDL 录取 48 kHz 双声道输出，未做波形逐点等同或真人听感验收。校园环境、尾流等需随对应玩法接入。

### 实骑骑手复验

运行 `node tools/export-vehicles.mjs` 更新本地车辆包，再以 `--check` 校验。摩托车使用一代自行车同款实骑骑手和摩托姿势，保留原有摩托车架与车轮。以 `--verify-p5-trail --capture-dir=build/trail-check` 运行游戏，再执行 `node tools/verify-trail-arms.mjs build/trail-check`。首处手臂偏差在零转角零俯仰的顶点 192，位置差约 1.49e-8 米，25 组位置最大误差约 1.20e-7 米，来自浮点运算。

## 驾驶

- 只和大坝柏油路上的脚本输入逐步对拍过。草地、砾石、水洼、刮墙、摔车、腾空、冲刺、`pro` 模式都没有对照轨迹，也没有真人输入记录。→ 从一代补采这些情况的轨迹，到二代对拍。

## 平台

- iOS 和 Android 都没构建过（一代流程见 `mobile/`）。Windows 只有自动短测。三张图往返后内存上涨的原因还没查清。
- 联机和存档同步（`online/*`、`ui/save-sync*`）没有迁。
