# 一代迁移审核意见

> 只记录和一代 `../FORZERO-6` 对照后发现的缺口，以及补上这些缺口需要做的事。二代自己的升级目标以 [PLAN.md](PLAN.md) 和 [DIRECTIONS.md](DIRECTIONS.md) 为准，不在本文范围内。

## 画面

- **已改（大坝核心视觉对齐切片）**：
  - [world.frag.glsl](../shaders/world.frag.glsl) / [world.vert.glsl](../shaders/world.vert.glsl) 已按一代 `render/shaders.js`、`terrain-field.js`、`frontage-material.js`、`atmosphere.js` 逐段移植（去掉了自拟的路面抬亮底限、半球/太阳缩放系数与 `gl_FrontFacing` 法线翻转）；补齐 `groundNoise`（512² LCG `73041`）、`terrainFieldAt`、`frontageColor`（立面窗格/拱窗/幕墙/砖缝）、`pavement`（`matId=10` 砖缝铺装）、`foliage` 雕塑树冠与摆动（`sculptFoliageShape`）、`groundCover` 树荫与路肩土带（`FZMS v4` 导出）；同时修正 [fxaa.frag.glsl](../shaders/fxaa.frag.glsl) Vulkan Y 向下梯度方向与 [rain.vert.glsl](../shaders/rain.vert.glsl) 雨丝透明度。
  - 镜头 [camera.cpp](../src/render/camera.cpp) 已对齐一代 `render/ride-camera.js`（含 20+8 步防穿墙/防钻地、以及 `third`/`first`/`second`/`side` 四视角，`K` 键切换与 `--camera=`），`bend` 预设朝向对齐为 `0.638339`。`--verify-visual-parity` 8 张晴雨同机位静帧与一代基线 `maxRiderPosErr=4.27e-14 m`、`maxEyeErr=0.0000 m`。
  - 阴影与水面已升级为一代双级联硬件 PCF 阴影贴图（远级联 `1536²` 缓存 + 近级联 `2048²` 每帧，关闭背面剔除并对齐 `polygonOffset(1.8, 2.5)`）与半分辨率平面水面反射（`reflect_target_`，上限长边 `960`）+ 晴天漂移云影 + 骑手姿态 `heave/roll/pedal`。实测大坝路灯与骑手辐条阴影清晰平滑，弯心水库倒影远山与天空正常。
- 一代有、二代没有的：间接光（`radiance-*`、`lighting-field`）、云层和黄昏、夜晚时段（`cloud-texture`）、路牌文字和路边道具（`roadside-props`、`label-layers`、`sign-source`）、胎痕、水雾和尘土（`tire-*`、`wake-lines`）、远景层级（`distant-detail`、`hlod`）。→ 逐项迁入。
- 目前只在大潭水坝和一代 `baselines/hk-dam-r5/visuals/stills/` 做了逐帧同机位对照；伦敦 UCL 与深圳粤海已目视检查二代自身截图（立面窗格、树冠、铺装与阴影正常），但尚未与一代同机位静帧并排核对，其余 5 张图也待核对。
- 小差异留档：晴雨雨丝/湿地轮迹已对齐，仍缺轮胎水雾（`tire-effects`）；`frontageColor` 因 11-float 顶点无 alpha 通道，`wallSeed` 暂用世界坐标哈希近似；`rain-dam-start` 尚缺路边水洼与动态雨滴涟漪细节复核；Radeon 610M `1280×720` 雨天因双级联+雕塑树冠+水面反射从 `109–155 FPS` 降至 `79.5 FPS`（`p99=13.21ms`），后续可按需加可见水面裁剪与反射刷新节流。

## 界面

- 一代 `src/ui/` 有完整的中文、可触屏界面。二代只有 [hud_overlay.cpp](../src/render/hud_overlay.cpp) 的 5×7 英文点阵字。缺主菜单、设置、小地图、路名、赛前选项、赛后回顾，以及车库里的 3D 车辆预览。→ 先定原生 UI 方案，再迁入。
- 一代路线工坊在大地图路网上选点（`ui/workshop-*`、`race/route-*`）。二代只能骑到位置后按 `C` 落门。→ 迁入路网选点。
- 菜单、HUD、玩法和自检全在 [app_main.cpp](../src/app/app_main.cpp) 一个文件里，约 2,800 行。→ 拆分。

## 内容与玩法

- 一代 8 张图都有官方赛道和奖牌基准（`race/course-*`、`data/race.js`、`data/map-venues.js`）。二代每张图只有一条约 145 m 的测试冲刺。→ 迁入。
- 二代只有计时赛和区间练习。缺追逐、送货、生涯、预算挑战、剧情、游戏内手机和骑手皮肤，成绩回顾和回放也只有基础功能。→ 按需迁入。
- 地图只导出了几何和碰撞，没有细分铺装、地标和活动点。

## 世界活度

- 8 张图都是空城。缺车流、摆渡车（`world/traffic.js`、各图 `*-traffic` / `*-shuttle`）、AI 对手和尾流（`race/rivals*`、`ride/drafting.js`）。→ 迁入。
- 音效只有极简合成。缺分路面声和侧滑声（`ui/audio.js`、`ride/ride-feedback.js`）。→ 迁入。

## 驾驶

- 只和大坝柏油路上的脚本输入逐步对拍过。草地、砾石、水洼、刮墙、摔车、腾空、冲刺、`pro` 模式都没有对照轨迹，也没有真人输入记录。→ 从一代补采这些情况的轨迹，到二代对拍。

## 平台

- iOS 和 Android 都没构建过（一代流程见 `mobile/`）。Windows 只有自动短测。三张图往返后内存上涨的原因还没查清。
- 联机和存档同步（`online/*`、`ui/save-sync*`）没有迁。
