# FORZERO 二代开发计划

**当前进度**　Windows 已能从自由骑行进入工坊或选择内置赛道，按预算装车，完成计时并带影子重试。按 L 选路线，左右方向键切换方向和圈数，Tab 进车库，J 选活动，Y 打开当前地图，M 换图，E 在车站乘车，Esc 打开菜单。骑行设置里可调整道路车流和来车提示。当前保留自行车和摩托车。自行车先做出可重复的改装和试骑流程，一代遗留单独验收。

**本批优先试玩**　双击[自行车改装](../scripts/play-bike-lab.cmd)打开伦敦车库，独立存档在 `build/bike-lab-play`。点车上的轮胎选越野胎，把后轮单独换回原厂。把制动力改成前轮 60%，再调低一格齿比。对照左边的起步时间和干湿刹停距离，点确认装上。进配装库另存当前整车。按 Tab 回到街上，骑过一个弯后再按 Tab，选另一套方案，点试骑刚才路段。接管后按 Tab 换车，重试相同路段。详见[自行车改装与复验](REWORK.md#自行车改装与复验)。

**交付边界**　单人自行车已支持自由组装工作台。车架、前后轮、前后刹、冲刺、牙盘、链条和最多十二片飞轮都可独立安装、拆下、另存草稿与恢复。缺轮可保存草稿，缺链条可滑行，前后刹可混装，逗号和句号或触屏按钮可在上路后换挡。六项性能来自原生驾驶模拟。好友赛和旧预算挑战仍使用五件兼容规则。

在工程根目录使用 UCRT64 环境运行 `pwsh -File scripts/build.ps1 -LocalGcc`。游戏入口为 `& '.\build\FORZERO 2.exe'`，使用 `--verify-ride-ui --capture-dir=build/ride-check` 复验。旧记录中的程序名和快捷键仅供追溯。窗口、全屏和窄屏用 SDL 事件自动验证，未验移动真机、实体手柄和真人手感。大坝静帧检查只自动比较骑手与镜头位置。

**一代迁移验收**　按 [验收清单](REWORK.md#验收清单) 逐项交付，分别记录实现、自动检查和实际游玩结果。触屏默认左手双键转向与横滑微调，右手加速、刹车和冲刺。骑行设置可换手或切回摇杆，随本机配置保存。用 `ctest --test-dir build -V` 复验输入，用上面的游戏入口复验触屏界面。

**首个可玩目标**　自由骑行时发现喜欢的弯，自己画条路线，按预算装车，跑计时，换个走线立即再来。先用一辆自行车把这段体验做完整。

**本批可试玩**　[伦敦短程](../scripts/play-studio.cmd)使用独立存档。Tab 打开车库，点外观与涂装，或选骑手皮肤。自由骑行时 Shift+K 直接试穿，F2 查看最近八秒、计时全程或定点闪送，F4 打开好友房间。按 L 选贝德福德短程后发车，完赛后可以重试并比较走线。好友房间支持二至四人直连，加入时跟随房主切图，短暂掉线可在原进程恢复。[双窗口试玩](../scripts/play-friends.cmd) 同时开伦敦和武理，分别使用独立存档。在伦敦选路线建房，在武理用邀请加入。房主可选盲盒、多人捉人、双人街区捉人、自定预算和限时改车。皮肤可连车定格选角、导出六视图。F2 支持计时、捉人分轮回放和一代 R1 工坊友人影子。[本批验收与差异](REWORK.md#骑手皮肤回放和好友竞速)。

**剧情与手机**　[武理试玩](../scripts/play-journey.cmd) 从武理出发，存档在 `build/journey-play`。自由骑行时按 I 打开手机，Shift+I 进入剧情与生涯，E 进入附近场地或乘车，Q 进入好友预算挑战。Y 打开大地图，点坐标或地名开始导航，长按查看详情。内置武理的一天、外部剧情工坊、正式和试演进度、三图消费账单和独立挑战排名已接入。已测武理跨日、外部剧情地点预览和到访续玩。[街机试玩](../scripts/play-arcade.cmd) 直达维佳佰港城，按 E 进入，选择滴蜡 DX 可看双人三维演出并听逐拍音效。[操作与复验](REWORK.md#生涯手机消费和点选导航)。

**竞赛与城市**　车队赛支持一至三名同车型对手、四档难度、尾流、弹弓和独立胜场。影子追捕有标准和强力两档，闪送可连续接单或选定地标。八图大地图可选点导航，武理校车和粤海小巴可以乘坐。按 J 直接选活动，也可按 L 选好路线后打开更多玩法。[操作、生成数据与复验](REWORK.md#车队赛追捕闪送与乘车)。

**赛道与街景**　八图 50 条官方赛道、3 条原创赛道及工坊路网的正反向和闭环多圈已接通。仅正向单圈内置赛道发奖。七图接入环境车流和路牌，八图小地图可见地标。伦敦贝德福德短程发车门左侧树已在场景导出时移除。[独立试玩](../scripts/play-workshop.cmd) 在伦敦按 L 选摄政街冲刺，武理和郑大各有一条原创环线。数据生成、测试覆盖和已知偏差见[本批验收](REWORK.md#赛道与街景复验)。

**下一步**　先真人复核改装后的操控差异、区间接管和车库信息可读性。原厂手感继续用一代 v8 对照。上一批跨图好友赛、街区捉人、皮肤和武理剧情仍待玩家验收。尚缺跨设备和真实弱网、街区真人撤离、任意种子赛道、玩家真实旧档、更多官方赛道全程和真人驾驶。山路高度仍有毫米级网格偏差。画面待补同机同画质的一代运动对照、连续 30 分钟实骑及移动真机。最近构建和复验命令见[迁移验收清单](REWORK.md#验收清单)。

[阶段安排](#分阶段迁移) · [技术选择](#纯-c-的范围) · [真机验收](#真机验收记录) · [玩法与内容](#玩法与内容) · [待定项](#留待开工后决定) · **[本轮拓展方向与原问题索引](DIRECTIONS.md)**

## 从哪里开工

下方各阶段保留当时的命令、观察和性能数据。接手时以本文开头、[阶段表](#分阶段迁移)和[验收清单](REWORK.md#验收清单)为准。

选香港修订 5 的大潭花岗岩坝、一个弯和原厂自行车。参考[香港路段表](../../FORZERO-6/lab/hong-kong.js)、[独立模拟](../../FORZERO-6/src/simulation/ride.js)和[晴雨对照](../../FORZERO-6/FORZERO-WORK-GUIDE.md#60-开发台与晴雨对照)。

- [x] 复用一代现成参数与装车结果，记录源码版本、地图修订、起点、驾驶模式和环境。优先取已有的完整输入，缺哪段补哪段，覆盖起步、转弯、刹停和掉头。
- [x] 按物理步记录位置、速度、朝向和接地状态。用同一初态重放，能定位首次差异。计时影子只存姿态，不能替代输入记录。
- [x] 留下晴雨同机位静帧和过弯片段，注明绘制尺寸与画质。收尾时补上样本位置、复现命令和未验证项。

三项可以分次做。按[一代手感迁移](DRIVING.md)定位偏差。脚本输入和真人操作分别标注，缺真人记录不阻塞已有数据的迁移。先复现原有表现，改变手感另立任务。

> [!WARNING]
> **历史记录说明**：以下「收尾记录」中的自动化结果与 AI 目视笔记均来自开发版阶段检查，尚未对照一代 `FORZERO-6` 完成成品标准验收；当前全部阶段状态以文首与「分阶段迁移」表中的 **【需要验证】** 为准。

**收尾记录（2026-12-18）**

- **样本与工具位置**：数据位于 `baselines/hk-dam-r5/`（`manifest.json`、`params.json`、`device_events*.json`、`drive_inputs*.jsonl`、`trace-{standard,advanced}-{day,rain}.jsonl`、`queries-{standard,advanced}-{day,rain}.jsonl`、`visuals/stills/`、`visuals/motion/`、`visuals/visual-manifest.json`）；采集与校验工具位于 `tools/hk-dam-baseline/`。
- **复现命令**（在二代根目录执行）：
  - `node tools/hk-dam-baseline/capture-physics.mjs`
  - `node tools/hk-dam-baseline/replay-check.mjs --self-test`
  - `node tools/hk-dam-baseline/capture-visuals.mjs`
- **画面采集口径**（`visuals/visual-manifest.json`）：视口 `1280×720`、实际绘制缓冲 `1600×900`（DPR 1、`resolution: sharp`）、`graphicsQuality: standard`、`aa: fxaa`、`cameraView: third`、`cameraMotion: false`；采集环境 `Chrome/159.0.8154.59` + `ANGLE (NVIDIA GeForce RTX 5070 Ti Laptop GPU, D3D11)`（非软件渲染）。8 张晴雨同机位静帧与 2 张 4×3 过弯联系表均已完成 AI 目视检查，浏览器实骑与 Node 模拟位置最大误差 `2.22e-13 m`。
- **未验证项**：当前输入为确定性脚本（Layer-A 键盘事件），尚未采集真人实操大坝输入；4 组大坝轨迹未经过草地/砾石、水洼、刮墙、摔车恢复、腾空、冲刺姿态或 `pro` 模式分支（这些 C++ 路径目前为代码审阅与单元测试覆盖，尚未有独立实骑基线轨迹）；真人骑行手感待人工判断；Windows 原生、iOS 与 Android 图形渲染与真机实骑均待 P1+ 验证。
- **P0 原生核心构建与校验**（2026-12-18，MSYS2 UCRT64 `CMake 4.4.4` + `Ninja 1.13.2` + `g++ 16.2.0 -std=c++20`，CMake Release 为 `-O3 -DNDEBUG`，回退直编脚本为 `-O2`，零警告）：
  - 导出地图查询包：`node tools/hk-dam-baseline/export-map-world.mjs`（生成 `baselines/hk-dam-r5/world-tai-tam-tuk-r5.json`）
  - 构建：`powershell -ExecutionPolicy Bypass -File scripts/build.ps1 -Clean`（通过 `CMakeLists.txt` + `CMakePresets.json` 生成 `build/forzero_replay.exe`，干净构建 `4.17s`；也支持 `cmake --preset ucrt64-release && cmake --build --preset ucrt64-release`）
  - 双模式重放、23 万次查询审计与自检：`.\build\forzero_replay.exe --baseline-dir=baselines/hk-dam-r5 --mode=both --verify-queries --emit-dir=build/cpp-traces-native --self-test`
    - 记录预言机模式：10,930 步 `66.07 ms`，`maxPosErr <= 3.47e-13 m`、`maxSpdErr = 0 m/s`
    - 原生 `MapWorldQuery` 模式（无回灌）：加载地图 `2.67 ms`，10,930 步 `39.60 ms`（均摊 `3.62 us/tick`，2200–2649 倍实时），`maxPosErr <= 3.47e-13 m`、`maxSpdErr <= 1.72e-14 m/s`、`maxHdgErr <= 7.11e-15 rad`
    - 历史查询审计：229,538 次 FORZERO-6 查询逐条比对零偏差（最大数值误差 `6.22e-15`）；4 份原生导出轨迹均通过 `replay-check.mjs --compare` 独立校验
- **P1 Windows 原生可骑切片（2026-12-18）**：
  - 依赖与着色器：MSYS2 UCRT64 `mingw-w64-ucrt-x86_64-sdl3` (`3.4.18-1` + `vulkan-loader 1.4.363`) 与 `mingw-w64-ucrt-x86_64-shaderc` (`2026.4-1` / `glslc`)；GLSL 450 着色器位于 `shaders/{sky,world}.{vert,frag}.glsl`，构建期离线编译至 `build/shaders/*.spv`；`forzero_sim` 与 `forzero_replay` 保持零 SDL3 依赖。
  - 复现命令（在二代根目录执行）：
    - 导出大坝场景与原厂车静态网格：`node tools/hk-dam-baseline/export-scene-meshes.mjs`（生成 `assets/hk-dam-r5/scene.fzmesh`，`17.27 MiB`，10 个子网格，`assets/**/*.fzmesh` 已 gitignore）
    - 构建：`powershell -ExecutionPolicy Bypass -File scripts/build.ps1 -Clean`（干净构建 `5.55s`，零警告，产出 `forzero_replay.exe`、`forzero_app.exe` 与 4 个 `.spv`）
    - 交互运行：`.\build\forzero_app.exe`（`WASD`/方向键/`Shift` 骑行、`R` 回大坝起点、`B` 切弯前入弯位、`T` 切换晴雨、`M` 切换驾驶模式、`P`/`Esc` 暂停与失焦自动暂停、`F11`/`Alt+Enter` 切换全屏；支持 `SDL_Gamepad` 热插拔与指针/触控虚拟摇杆）
  - 自动化验证与 AI 画面检查（NVIDIA GeForce RTX 5070 Ti Laptop GPU，`SDL_GPU` Vulkan 驱动）：
    - P0 回归：`.\build\forzero_replay.exe --baseline-dir=baselines/hk-dam-r5 --mode=both --verify-queries --self-test` 全通过（10,930 步原生 `47.23 ms`，`maxPosErr <= 3.47e-13 m`，229,538 次查询 `max err 6.22e-15`）
    - 窗口晴天（`1280×720`，2000 步 / 1000 帧）：`avgFps=1236.1`；窗口雨天（`1280×720`，2000 步 / 1000 帧）：`avgFps=1104.3`；全屏晴天（`2560×1600`，400 步 / 200 帧）：`avgFps=779.6`
    - AI 目视检查 5 张实机截屏（晴/雨大坝起点与弯心 + 全屏起点）：大潭花岗岩坝、石栏、路灯、棕榈、山体、海湾、弯道标识、路面标线、青色原厂车、蓝衣戴盔车手及地面接触阴影渲染正常，晴雨氛围与湿路反光区分清晰，全屏无拉伸或深度翻转；已知当前尚未接入车手动态四肢（`limbs.bicycle`），完整阴影贴图、雨丝与湿路平面反射属 P2。
  - **P1 切片 2（2026-12-18，实时阴影 + 动态四肢 + 外部 glTF `.glb` 材质/阴影/碰撞）**：
    - 新增 `shaders/shadow.{vert,frag}.glsl` 与 `world.{vert,frag}.glsl` 方向阴影通道（`2048×2048` `D32_FLOAT` 深度图、3×3 tent PCF、光照空间 texel 吸附防抖、晴/雨阴影强度区分）及外部模型 PBR 金属/粗糙度响应；新增 `src/render/rider_limbs.{hpp,cpp}`（继承一代 `models.js` 踏频/屈膝/握把动力学与 `trailKit` 配色，动态顶点缓冲零每帧分配）；新增零第三方依赖 C++20 glTF 2.0 `.glb` 加载器 `src/render/gltf_loader.{hpp,cpp}`、`MapWorldQuery::add_obstacle_footprint` / `clear_dynamic_obstacles` 与多材质测试模型生成脚本 `tools/hk-dam-baseline/make-test-glb.mjs`（产出 `assets/external/dam-roadblock.glb`，4 个 PBR 子网格：`2.18×1.28×0.86 m`）。
    - 复现与验证命令：
      - 生成测试 `.glb`：`node tools/hk-dam-baseline/make-test-glb.mjs`
      - 干净构建：`powershell -ExecutionPolicy Bypass -File scripts/build.ps1 -Clean`（零警告，产出 6 个 `.spv` 与 `forzero_replay.exe` / `forzero_app.exe`）
      - P0 + 动态障碍回归：`.\build\forzero_replay.exe --baseline-dir=baselines/hk-dam-r5 --mode=both --verify-queries --self-test`（全通过，10,930 步原生 `53.09 ms`，`maxPosErr <= 3.47e-13 m`，229,538 次查询 `max err 6.22e-15`）
      - 外部模型碰撞自检：`.\build\forzero_app.exe --external-model=assets/external/dam-roadblock.glb --verify-collision`（通过：`submeshes=4`、`peakSpeed=9.13 m/s`、`minDist=0.68 m`、`penetrated=false`）
      - 实机运行（含按 `X` 在车前 12 m 切换测试路障）：`.\build\forzero_app.exe --external-model=assets/external/dam-roadblock.glb`
    - 自动化与 AI 画面检查（`1280×720`，`SDL_GPU` Vulkan，RTX 5070 Ti Laptop GPU）：带实时阴影 + 动态四肢 + 外部 `.glb` 晴天 `881.1 FPS` / 雨天 `845.4 FPS`，完整弯道晴天 `954.2 FPS`；AI 目视检查 5 张 PNG（`build/p1-verify-s2/`）：骑手四肢与车体/脚踏/车把衔接自然，骑手与车体阴影正确投射在路障混凝土面上，大坝石栏、路灯与左侧树木阴影方向准确且无阴影痤疮或 Y 轴翻转，路障 4 种材质（哑光橙白条纹/拉丝金属/橡胶底座/琥珀警示灯）与晴雨光照区分清晰，骑手撞击后被物理拦停在路障前未穿透。
  - **P1 仍待验证项**：Windows 真人键鼠/手柄/触控连续试玩手感；iOS 离线构建、摇杆与切后台续骑（需 macOS/Xcode 与 iPhone 真机）；Android 真机图形与输入（本机未安装 Android SDK/NDK）。
- **P2 找回一代画面 · 切片 1（2026-12-18，P1 已提交至 `5da0f58`）**：
  - 渲染管线升级：主场景切换至线性 HDR 离屏目标（`R16G16B16A16_FLOAT`），新增 1/4 分辨率湿路场景捕获（`wet_scene_`，对齐一代 `wet-view.js`：雨天先画天空与除路面外的静态景物 → 线性下采样至 `wet_scene_` → 恢复深度/颜色通道绘制湿路、车手/自行车/外部模型与 900 条 3D 雨丝）、新增 `shaders/rain.{vert,frag}.glsl` 与 `shaders/post.{vert,frag}.glsl`（完整移植一代 `post-process.js` 的 AgX 色调映射、中调润色与 FXAA 抗锯齿），并同步移植一代 `atmosphere.js` 晴雨标定色板、`shaders.js` GGX 高光、高度大气雾、植被透光/顶面暖光、椭圆轮胎接触阴影与路面轮迹/标线。
  - 复现与验证命令（注意：本次构建期间检测到已有 `build/forzero_app.exe` 进程在运行，故未中断该进程，改用独立构建目录 `build-p2` 验证；关闭正在运行的旧窗口后常规 `scripts/build.ps1 -Clean` 同样生效）：
    - 构建：`cmake -S . -B build-p2 -G Ninja -DCMAKE_BUILD_TYPE=Release; cmake --build build-p2`（零警告，产出 10 个 `.spv` 着色器与 `forzero_replay.exe` / `forzero_app.exe`）
    - P0 与外部碰撞回归：`.\build-p2\forzero_replay.exe --baseline-dir=baselines/hk-dam-r5 --mode=both --verify-queries --self-test` 与 `.\build-p2\forzero_app.exe --external-model=assets/external/dam-roadblock.glb --verify-collision`（全通过，10,930 步原生 `45.50 ms`，`maxPosErr <= 3.47e-13 m`）
    - 同口径 `1600×900` 晴雨运行：`.\build-p2\forzero_app.exe --width=1600 --height=900 --weather=rain`（或 `day`）
  - 自动化与 AI 画面对照（NVIDIA GeForce RTX 5070 Ti Laptop GPU，`SDL_GPU` Vulkan，`1600×900`）：
    - 晴天 2000 步 / 1000 帧：`avgFps=1083.3`；雨天 2000 步 / 1000 帧：`avgFps=982.6`（校准二次测 `1565.1`）；含外部 `.glb` 晴天 `1280×720`：`avgFps=1103.7`。
    - AI 逐帧比对 `build-p2/p2-verify/` 截图与一代 `baselines/hk-dam-r5/visuals/stills/`：晴天蓝天渐变、太阳光晕、植被顶面暖光、FXAA 平滑标线与阴影方向均已贴近一代；雨天暖色地平线霞光、湿路 1/4 分辨率倒影（`wet-view` 经 `min(env, 1.0)` 校准后与一代深蓝灰湿路接近）、3D 雨丝与椭圆车体接触遮蔽表现清晰无上下翻转。
  - **P2 切片 2（2026-12-18，P2 切片 1 已提交至 `bfb4bc0`）**：
    - 远山与路灯数据：`tools/hk-dam-baseline/export-scene-meshes.mjs` 升级至 `FZMS` v2，导出香港远山剪影 `ridgelines`（4,224 顶点 / 1,408 三角，`materialId=7`，跳过阴影投射）与全部 41 个路灯位 `lampSites`；`src/render/mesh_pack.cpp` 向下兼容 v1/v2；`RideCamera` 远裁剪面扩展至 `4200 m`。
    - 局部光源、光晕与 SSAO：新增 `shaders/glow.{vert,frag}.glsl`（移植一代 `local-lights.js` 相机朝向 HDR 叠加光晕：4 盏最近路灯 + 车前灯 + 红色刹车尾灯）与 `world.frag.glsl` 路面路灯照明/湿路竖直灯影拉丝；新增 `shaders/ssao.frag.glsl` 与 `shaders/ssao_blur.frag.glsl`（严格按 `SDL_GPU` `[0, 1]` 深度与 Y 向下 UV 线性化推导，半分辨率 8 采样防路缘黑边 SSAO + 3×3 深度双边滤波），在 `post.frag.glsl` 经 `aoMix` 融进 HDR 后执行 AgX + FXAA；`app_main.cpp` 新增 `--preset=dam|bend|ridge`（`G` 键随时切柏架山鹰嘴弯）与 `--low-power` 参数。
    - 复现与验证命令：
      - 导出 v2 网格包：`node tools/hk-dam-baseline/export-scene-meshes.mjs`
      - 干净构建：`powershell -ExecutionPolicy Bypass -File scripts/build.ps1 -Clean`（`3.91s` 零警告，产出 14 个 `.spv` 与 `forzero_replay.exe` / `forzero_app.exe`）
      - P0 + 碰撞回归：`.\build\forzero_replay.exe --baseline-dir=baselines/hk-dam-r5 --mode=both --verify-queries --self-test`（10,930 步原生 `40.94 ms`，`maxPosErr <= 3.47e-13 m`）与 `.\build\forzero_app.exe --external-model=assets/external/dam-roadblock.glb --verify-collision`（通过）
      - 启动实骑（`G` 切柏架山鹰嘴弯、`R` 回大坝、`B` 切弯心、`T` 切晴雨、`X` 开关路障）：`.\build\forzero_app.exe --width=1600 --height=900 --preset=ridge --weather=rain`
    - 双 GPU 实测与 AI 画面检查（`SDL_GPU` Vulkan）：
      - RTX 5070 Ti Laptop GPU（`1600×900`）：大潭水坝晴 `1547.3 FPS` / 雨 `1363.3 FPS`；柏架山鹰嘴弯晴 `1368.0 FPS` / 雨 `1686.8 FPS`。
      - AMD Radeon(TM) 610M（`VK_LOADER_DRIVERS_SELECT="*amd*"`，`1280×720`）：大潭水坝晴 `109.2 FPS` / 雨 `100.1 FPS`，零驱动报错。
      - AI 目视检查 `build/p2-s2-verify/` 4 张 `1600×900` 实机截屏（大坝晴/雨 + 柏架山鹰嘴弯晴/雨）：层叠远山完整铺满天际线；雨天每盏路灯亮起暖金光晕并在湿路上拉出竖直反光带，自行车座管下红色尾灯清晰可见；柏架山雨天湿路清晰倒映路侧高大树冠与暖色地平线霞光；SSAO 柔化了石栏底脚与树根交界且无路缘黑边或深度翻转。
  - **P2 GPU 性能审查与零画质损失优化（2026-12-18，AMD Radeon 610M `1280×720` 雨天）**：
    - 有效帧统计与分阶段剖析：修复 `GpuRenderer::render_frame()` 返回 `FrameGpuStats`（仅成功获取并提交交换链纹理时 `rendered=true`，`app_main.cpp` 分别统计 `validFrames` 与 `skippedFrames`，独立输出真实帧间隔 `mean/p50/p95/p99`、`wallFps` 与 GPU 分阶段耗时 + 空命令缓冲 `fenceOverhead`）；新增 `--present-mode=vsync|immediate|mailbox`、`--profile-gpu=off|frame|stages`、`--warmup-frames=N`、`--exit-after-frames=N`、`--shadow-cache=on|off`。
    - 5 项零画质损失优化：
      1. 拆分 `post.frag.glsl` 为 `shaders/tone.frag.glsl`（每像素 1 次 AgX + AO，`.a` 打包感知亮度）与 `shaders/fxaa.frag.glsl`（直接读取 `.a` 与 `.rgb` 做边缘抗锯齿，消除 5–9× 重复色调映射）。
      2. `fxaa_swapchain_pipeline_` 非截屏帧直接渲染到交换链格式纹理（末级 Blit `0.355 ms → 0.000 ms`）；`hdr_target_` 与 `wet_scene_` 查询支持后改用 32 位 `R11G11B10_UFLOAT`（较 `RGBA16F` 减半带宽，保留 `RGBA16F` 回退）。
      3. 全网格绕序与法线审计后，对 100% CCW 子网格（`terrain`/`scenery`/`water`/`ridgelines`/车架车把车体/外部 GLB）启用 `SDL_GPU_CULLMODE_BACK`，保留 `road`（99.996% CW）、`foliage`（双面棕榈叶）、`bike_wheel`（辐条）与动态 `limbs` 为 `CULLMODE_NONE`。
      4. 加载期按 `48 m × 48 m` XZ 空间分块重组大静态网格索引（单 VB/IB、相邻可见块合并提交），主相机与阴影通道均执行 6 平面 `[0, 1]` Z 视锥剔除（主通道三角 `-52%`～`-72%`）。
      5. `2048²` 静态阴影贴图缓存（`±42 m`，骑手位移 `> 8 m` 或天气/外部模型变化时刷新，其余帧 GPU 拷贝静态深度图 + `LOADOP_LOAD` 叠加动态车手/自行车阴影），实测 `shadowCache=on` 较 `off` 在 610M 运动弯道再提 `+15.8 FPS`（默认开启，可 `--shadow-cache=off` 对比）。
    - 同设备对照（AMD Radeon(TM) 610M，`VK_LOADER_DRIVERS_SELECT="*amd*"`，`1280×720` 雨天，`present=immediate`，`skippedFrames=0`）：
      - 运动弯道 300 帧（预热 40 帧）：`103.2 FPS`（`9.69 ms`, P99 `10.25 ms`）→ `155.7 FPS`（`6.42 ms`, P99 `7.62 ms`，**+50.9%**；`shadowCache=off` 为 `139.9 FPS`）
      - 完整 980 帧 / 1960 步雨天弯道：`113.2 FPS`（`8.83 ms`, P99 `12.67 ms`）→ `166.9 FPS`（`5.99 ms`, P99 `7.17 ms`，**+47.4%**，P99 `-43.4%`）
      - 固定大坝分阶段 GPU 耗时（ms，100 帧均值）：`shadow 1.767 → 1.043`、`preWet 3.560 → 2.756`、`wetCap 0.191 → 0.139`、`postWet 1.112 → 0.994`、`rain 0.080 → 0.083`、`ssao 0.823 → 0.821`、`post(tone+fxaa) 2.037 → 0.418+0.471=0.889`、`blit 0.355 → 0.000`；合计 **`10.052 ms → 6.838 ms`（-32.0%）**（单 Fence 整帧 `9.410 ms → 6.543 ms`；`shadowCache=off` 单 Fence `6.360 ms`）。
      - 复现命令（PowerShell）：`$env:VK_LOADER_DRIVERS_SELECT='*amd*'; .\build\forzero_app.exe --width=1280 --height=720 --weather=rain --present-mode=immediate --profile-gpu=stages --warmup-frames=30 --exit-after-frames=100`
      - 回归与画质：AI 目视检查 `build/perf-audit/opt/frame-01-tick20.png` 与 `frame-02-tick1950.png` 与优化前 P2 切片 2 画面一致，无背面漏面、视锥误剔除或阴影断层；RTX 5070 Ti `1600×900` 雨天 `1872.3 FPS`；P0 与外部 `.glb` 碰撞自检全通过。
  - **P2 未测/后置项**：Windows 真人实骑观感与 30 分钟长测；iOS / Android 真机渲染验证；微弱 Bloom 与动态车流/路牌文字贴图留待后续按需补齐。
- **P3 跑通三张完整地图 · 切片 1（2026-12-18，P2 性能优化已提交至 `b80226a`）**：
  - **统一原生二进制地图包**：新增 `src/core/crc32.hpp` 与 `tools/export-maps.mjs`（只读复用 `../FORZERO-6/`），生成带 IEEE CRC32、地图 ID/修订、包围盒与逐子网格绕序审计 `FLAG_BACK_CULL` 的 `FZMS v3` 网格包与 `FZWQ v1` 世界查询包（输出至 `assets/maps/<id>/`，已 gitignore）：
    - `tai-tam-tuk`（rev `5`）：`scene.fzmesh` `17.46 MiB`（11 子网格，41 路灯）+ `world.fzwq` `120.7 KiB`（3 出生点）。
    - `bloomsbury`（rev `bloomsbury-p6`）：`scene.fzmesh` `69.09 MiB`（10 子网格，535 路灯）+ `world.fzwq` `1548.7 KiB`（3 出生点，6,222 多边形建筑，2,428 树干）。
    - `yuehai`（rev `yuehai-p6`）：`scene.fzmesh` `123.12 MiB`（12 子网格，1,280 路灯）+ `world.fzwq` `1298.4 KiB`（2 出生点，563 多边形建筑，4,416 树干，桥面与一代 `flyoverAt` 抽样 144 点对拍最大误差 `1.776e-14 m`）。
  - **查询核心与加载/回收**：`src/world/map_world_query.{hpp,cpp}` 向下兼容 P0 JSON 并新增 `FZWQ v1`（双线性/NW-SE 对角高程、折线道路、草地/湖泊/岛屿多边形、广场三角网格、粤海立交桥面/护栏、多边形建筑外轮廓+内庭院孔洞、树干碰撞与命名出生点）；`src/render/mesh_pack.{hpp,cpp}` 支持 `FZMS v1/v2/v3`、取消标志与后台 `48 m` 空间分块排序（保持 `forzero_sim`/`forzero_replay` 零 SDL3 依赖）；新增 `src/world/map_manager.{hpp,cpp}` 后台异步加载/取消与 `src/platform/memory_stats.{hpp,cpp}`；`GpuRenderer::upload_mesh_buffers` 将 CPU 暂存缓冲上限锁为 `16 MiB` 分片上传，新增 `replace_map_meshes()` 原子切换与部分上传失败自动回滚；`app_main.cpp` 新增 `1`/`2`/`3` 异步切图、`Backspace` 取消加载与 `--verify-three-maps` 全矩阵自检。
  - **复现命令**：
    - 导出三图：`node tools/export-maps.mjs --map=all`
    - 构建：`powershell -ExecutionPolicy Bypass -File scripts/build.ps1 -Clean`（`6.62s`，零警告）
    - P0 与 `.glb` 回归：`.\build\forzero_replay.exe --baseline-dir=baselines/hk-dam-r5 --mode=both --verify-queries --self-test`（`maxPosErr <= 3.47e-13 m`，229,538 次查询 `max err 6.22e-15`）；`.\build\forzero_app.exe --external-model=assets/external/dam-roadblock.glb --verify-collision`（通过，`minDist=0.68 m`）
    - 三图六跳 + 异常恢复自检：`.\build\forzero_app.exe --verify-three-maps --width=1600 --height=900 --weather=rain --present-mode=immediate --ride-frames=90 --capture-dir=build/p3-verify/rtx-rain`（Radeon 610M 前置 `$env:VK_LOADER_DRIVERS_SELECT='*amd*'` 并将宽高改为 `1280×720`）
  - **双 GPU 六跳与异常恢复实测（`present=immediate`，`hdr=R11G11B10F`，`shadowCache=on`）**：
    - **RTX 5070 Ti `1600×900` 晴**：HK `1958.3` / 伦敦 `1743.3`（`ff=201.8 ms`）/ 回 HK `1909.3` / 粤海 `1135.2`（`ff=314.7 ms`）/ 回伦敦 `1341.3` / 伦敦直达粤海 `1581.1 FPS`（`ff=326.3 ms`）；`ws` 首/复访稳定（粤海 `262.4 → 265.4 MiB`），`gpuStatic` 为 `17.2 / 68.8 / 122.8 MiB`。
    - **RTX 5070 Ti `1600×900` 雨**：HK `1848.5` / 伦敦 `1651.9` / 回 HK `1795.3` / 粤海 `1476.9` / 回伦敦 `1612.3` / 伦敦直达粤海 `1475.1 FPS`（P99 `0.89–1.07 ms`）。
    - **AMD Radeon(TM) 610M `1280×720` 雨**：HK `140.4 FPS`（P99 `9.13 ms`）/ 伦敦 `132.6 FPS`（`ff=203.4 ms`, P99 `8.58 ms`）/ 回 HK `134.8 FPS`（`ff=80.0 ms`）/ 粤海 `97.1 FPS`（`ff=375.6 ms`, P99 `13.89 ms`）/ 回伦敦 `113.2 FPS`（`ff=233.1 ms`）/ 伦敦直达粤海 `101.4 FPS`（`ff=356.0 ms`, P99 `14.68 ms`）。
    - **3 项恢复自检**：两张显卡上均通过——途中取消（保持粤海可骑）、坏 `.fzmesh` CRC32 与截断 `.fzwq`（捕获报错并保持粤海可骑）、注入 GPU 部分上传失败回滚（`gpuStatic` 不变、保持粤海可骑）及随后重试切入伦敦成功。
  - **AI 画面目视检查与横条纹修复**：查看 `build/p3-verify/{rtx-day,rtx-rain,610m-rain}/` 的 8 张 PNG（HK、伦敦 UCL、深圳粤海晴/雨）：建筑立面、树冠、棕榈、远塔、湿路倒影、雨丝、路灯与车尾灯光晕正常，无背面漏面、悬空或下陷。针对用户反馈与初版检查发现的三图平坦路面周期性横条纹，定位为半分辨率 SSAO 采样全分辨率深度缓冲时的 texel 边界浮点舍入抖动（法线从朝上翻为朝镜头导致约 4%–5% 自遮蔽条纹）；已将 `shaders/ssao.frag.glsl` 与 `shaders/ssao_blur.frag.glsl` 全部深度采样改为整数 `texelFetch`，增量重建（`0.30s`）并重跑 `--verify-three-maps`（`1600×900` 晴/雨）通过。像素列采样与 `build/p3-verify/ssao-fix-{day,rain}/` 4 张 PNG 目视检查确认周期性跌落与横条纹已彻底消除（伦敦 `y=640..860` 平稳 `130–132`，粤海 `72–74`），墙脚/路缘/树根处 SSAO 阴影完整保留。另观察到 `priv`（RTX `624.9 → 816.3 → 755.6 MiB`）与 610M UMA `ws`（`309.5 → 439.7 MiB`）在多轮大缓冲切换后存在升高（`gpuStatic` 准确释放，疑为 Vulkan 驱动/SDL_GPU 分配池缓存），暂记为后续压测观察项。
  - **未测项**：连续 30 分钟三图实骑压测、Windows 真人操作体验与 iOS/Android 真机跨图内存；粤海 `onLibraryPaving`/`onCityPaving`/`onLakePaving` 细分铺装查询及车流/路牌文本尚未迁入。
- **P4 第一个可反复玩的版本 · 切片 1（2026-12-18，P3 切片 1 + SSAO 修复已提交至 `591667a`）**：
  - **纯 C++ 核心（零 SDL3 依赖，归入 `forzero_sim`）**：
    - `src/sim/bike_build.{hpp,cpp}`：完整移植一代 `parts.js` / `tuning-190.cjs` / `vehicles.js` 自行车 5 槽位配件表、价格、违禁件标记、预算分组（`Cap400` / `Cap700` / `Open` / `Party`）、5 套预设（`campus` ¥0 / `budget400` ¥400 / `gravel` ¥680 / `climb` ¥890 / `aero` ¥1120）与 `build_bike()` 计算。
    - `src/race/time_trial.{hpp,cpp}`：移植 `crossesGate` 平面穿越判定、80 ms 影子采样与二分插值、三图内置已校验起步路线（`HK DAM SPRINT` / `UCL QUAD DASH` / `WENSHAN SPRINT`）、`TimeTrialSession` 状态机（自由骑行 / 工坊落门与撤销 / 3 秒倒计时 / 计时与分段差值 / 个人最佳保存 / 零重载一键重试）及 `saves/` JSON 读写（`saves/` 已加入 `.gitignore`）。
    - `src/render/hud_overlay.{hpp,cpp}`：内建 5×7 点阵字体的纯 C++ 2D HUD 生成器（左上角地图/天气/配装/快捷键、顶部工坊/倒计时/计时/分段差/完赛面板、右下角时速表与冲刺耐力条、`Tab` 预算车库抽屉）。
  - **渲染与音频接入**：
    - 新增 `shaders/hud.{vert,frag}.glsl`（`CMakeLists.txt` 现离线编译 17 个 `.spv`）；`shaders/world.frag.glsl` 新增 `matId=8`（半透明青色全息影子车手）与 `matId=9`（3D 路线检查门拱门）；`GpuRenderer` 复用 FXAA 呈现通道直接绘制 HUD（零额外 RenderPass），并在 HDR 透明阶段叠加影子与检查门。
    - 新增 `src/platform/audio_engine.{hpp,cpp}`（SDL3 `SDL_OpenAudioDeviceStream`：风噪/滚阻/雨声/花鼓低音量程序合成 + 倒计时/过门/完赛/PB 音效，自动检测 `assets/audio/{countdown,go,gate,finish,pb}.wav` 自定义覆盖，无声卡或 `--no-audio` 静默降级）。
  - **交互按键**：`C` 落门（`Shift+C` 撤销）、`Enter` 开始自定或默认路线计时、`R` 计时中一键重试（自由骑行回起点）、`Tab` 开关预算车库（`↑/↓` 选槽位、`←/→` 换配件、`Q/E` 切预算组、`F5–F9` 预设）、`H` 显隐 HUD、`V` 静音、`1/2/3` 异步切图、`Esc` 关闭车库/退出计时/暂停。
  - **复现命令与结果**：
    - 干净构建：`powershell -ExecutionPolicy Bypass -File scripts/build.ps1 -Clean`（17 `.spv` + `forzero_replay.exe` + `forzero_app.exe`，零警告；修复左上角状态栏宽度后增量重建 `1.19s`）。
    - P0 与 `.glb` 回归：`.\build\forzero_replay.exe --baseline-dir=baselines/hk-dam-r5 --mode=both --verify-queries --self-test`（`maxPosErr <= 3.47e-13 m`，229,538 次查询 `max err 6.22e-15`）；`.\build\forzero_app.exe --external-model=assets/external/dam-roadblock.glb --verify-collision`（通过，`minDist=0.68 m`）。
    - P4 全链路自检：
      - RTX 5070 Ti `1600×900` 晴：`.\build\forzero_app.exe --verify-p4 --width=1600 --height=900 --weather=day --no-audio --save-dir=build/p4-verify/saves-day --capture-dir=build/p4-verify/day`（通过：`stock_bike` 误差 `< 1e-12`、`budget400=Y400 OK`、`aero` 超预算拒装、`glue` 违禁拒装；平路 `launch300t stock=55.26 vs climb=58.24 km/h`、`cruise1800t stock=42.66 vs aero=47.24 km/h`；Run 1 `00:09.422` → Run 2 带影子一键重试 `00:07.375` `-2.047S NEW PB!`；磁盘往返 `3 gates / 94 samples`）。
      - AMD Radeon 610M `1280×720` 雨：`$env:VK_LOADER_DRIVERS_SELECT='*amd*'; .\build\forzero_app.exe --verify-p4 --width=1280 --height=720 --weather=rain --no-audio --save-dir=build/p4-verify/saves-rain --capture-dir=build/p4-verify/rain`（通过：Run 1 `00:09.424` → Run 2 `00:07.386` `-2.039S NEW PB!`）；紧接 `--verify-three-maps` 回归通过（HK `153.7` / 伦敦 `113.6–129.3` / 粤海 `95.4–110.4 FPS`，全部 3 项恢复自检通过）。
  - **AI 画面检查**：检查 `build/p4-verify/day/{01-workshop-gates,02-timetrial-ghost,03-garage-hud}.png` 与 `rain/02-timetrial-ghost.png`：工坊绿/金检查门、计时青/红检查门、顶部计时与 PB/差值、右下角时速/耐力条与左侧预算车库抽屉文字清晰正立（已修复初版左上角超预算文案右溢并复验通过）。
  - **未测项**：SDL3 真实扬声器听感（自动验证使用 `--no-audio`）、真人连续手搓自制弯道路线及 `3-2-1-GO!` 倒计时体验、中文字体渲染（当前内置 HUD 为 5×7 ASCII 英文点阵）；以及 `02-timetrial-ghost.png` 拍摄时慢车影子在快车镜头后方未同框（待真人或慢速跟跑场景复核影子半透明观感）。
- **P5 深化驾驶 · 切片 1（2026-12-18，P4 已提交至 `1b77362`）**：
  - **纯 C++ 输入回溯与区间单练核心（零 SDL3 依赖，归入 `forzero_sim`）**：新增 `src/race/practice_session.{hpp,cpp}`，维护滚动 3,600 步（30 s @ 120 Hz）`DriveInput` 环形队列与每 30 步（0.25 s）`RiderSnapshot` 快照，上下文键（`campus|weather|mode|parts|tuning`）变化或切图自动清空；支持 `LeadInReplay`（0.8 s 原输入导引回放后比特级接管）、`Active` 与 `SectionFinished` 状态机，复用 `time_trial.hpp` 拱门穿越与影子插值，严格调用 `time_trial.enter_free_ride()` 隔离正式 `records/` PB。
  - **HUD 与交互入口**：`src/render/hud_overlay.{hpp,cpp}` 新增顶部 `UNOFFICIAL` 单练导引/计时/结算横幅并更新左上角提示；`src/app/app_main.cpp` 接入 `Z`（快速回退 3.0 s / 0.8 s 导引回放后回自由骑行）、`F3`（锚定 4.0 s 入弯区间单练）、`F4`/`F2`（入弯点提前/延后 1.0 s）、`R`/`Y`（一键重练）、`Esc`/`B`（退出单练）及手柄 `L3`/`R3`（`LEFT_STICK`/`RIGHT_STICK`），同时新增 `--verify-p5-practice` 端到端校验（香港大坝柏油弯道 `make_starter_route` 路线、660 步 / 5.5 s 含循迹刹车）。
  - **复现与验证结果**：
    - 干净构建 `scripts/build.ps1 -Clean`（零警告，增量重建 `4.56s`）；`src/sim/*.{hpp,cpp}`、`src/race/*.{hpp,cpp}`、`src/render/hud_overlay.{hpp,cpp}` 零 SDL3 头文件检查通过。
    - P0 回归：`.\build\forzero_replay.exe --baseline-dir=baselines/hk-dam-r5 --mode=both --verify-queries --self-test`（10,930 步原生 `40.46 ms`，`maxPosErr <= 3.47e-13 m`，229,538 次查询 `max err=6.22e-15`）；`--verify-p4`（`1600×900` 晴）在仅调整 `run_p5_practice_verify` 脚本路径前已通过。
    - `--verify-p5-practice` 双 GPU 实测（RTX 5070 Ti `1600×900` 雨天 & AMD Radeon(TM) 610M `1280×720` 雨天，均通过）：大坝沥青路面（`paved=true`）记录 660 步含真实倾角/刹车/避震状态；比特级接管 `tick=299 posErr=0.00e+00 spdErr=0.00e+00 leanErr=0.00e+00 suspErr=0.00e+00 | replayErr=0.000ms`；更优走线与 PB 隔离 `00:01.998 vs orig 00:03.000 (-1.002S) | official records untouched=true`；前移入弯点 `span 3.00s -> 3.50s (tick 299 -> 239)`；快速回退 `replayed 96 ticks -> seamless FreeRide (speed=40.74 km/h)`。
  - **AI 画面目视检查**：查看 `build/p5-s1/rtx-rain/{01-practice-leadin,02-practice-active,03-practice-summary}.png`（`1600×900`）与 `build/p5-s1/610m-rain/02-practice-active.png`（`1280×720`）：车手与出口拱门均位于香港大坝柏油路面及石栏之间，`UNOFFICIAL` 顶部横幅、底部提示条与左上角状态卡在两种分辨率下均无重叠或裁切。已记录两项细微视觉现象：`01-practice-leadin` 近零倾角时显示 `LEAN -0 DEG`（`%+.0f` 负零格式），以及 `02-practice-active` 截图瞬间影子车手在快车后方 `+4.6M` 处未入画。
  - **未测项**：真人体验 0.8 s 导引到接管的瞬时手感、真实手柄 `L3`/`R3` 操作、真实扬声器听感与 iOS/Android 真机验证。
- **P5 深化驾驶 · 切片 2（2026-12-18，P5 切片 1 已提交至 `13e392b`）**：
  - **越野小摩托（`trail`）网格导出**：新增 [export-vehicles.mjs](../tools/export-vehicles.mjs)（只读导入 `../FORZERO-6/src/ride/models.js` `makeTrailBike()`），输出 `FZMS v3` 包 `assets/vehicles/trail.fzmesh`（`368.9 KiB`，CRC32 `0x38af0bfa`，6 个子网格，`trail_frame`/`steering`/`fork_lower`/`swing`/`body` 全部 100% CCW 可背面剔除，`trail_wheel` 双面渲染；已由 `assets/**/*.fzmesh` gitignore）。
  - **纯 C++ 参数、配装与物理核心（零 SDL3 依赖）**：扩展 `src/sim/{params,bike_build,rider,dynamics,terrain_contact,wheel_contact}.*`，引入 `VehicleId { Bike, Trail }`、`trail` 5 槽位配件与价格表、5 套预设（`STOCK`/`CLIMB 400`/`CAP700 650`/`OFFROAD`/`CIRCUIT`）、5 挡自动变速箱与换挡扭矩落差、`update_vehicle_skill`（降档增压 / 火箭助推 / 侧滑 `powerSlip`）、`soft`/`stiff` 避震行程及 `trail` 轴距/碎石/湿路摩擦圆逻辑；修正 `hud_overlay.cpp` 近零倾角 `LEAN -0 DEG` 显示为 `LEAN 0 DEG`。
  - **3D 渲染、引擎音效、PB 隔离与交互**：`GpuRenderer` 新增 `load_vehicle_pack` 与 `suspensionPose` 前叉/后摇臂随动渲染（含阴影、湿路、头灯/尾灯光晕及按车型渲染的 3D 青色影子）；`AudioEngine` 按一代 `motorAudio.trail` 增加低通锯齿波引擎声（停用花鼓棘轮）；`TimeTrialSession` 将摩托成绩存为 `*_trail_<class>_<weather>.json` 与自行车 PB 严格隔离；`PlayerProfile` 持久化 `vehicle` 与 `trailParts`；新增 `F1` 快捷切车、`--vehicle=bike|trail`、`Tab` 车库 `PARTS` 顶部 `VEHICLE` 切换行与右下角 `G#/RPM/BOOST/LOCK` 仪表。
  - **复现与验证结果**：
    - 导出与对拍：`node tools/export-vehicles.mjs`、`node tools/verify-trail-parity.mjs`（6 套配装 + 2 条 600 步 JS 参考轨迹）。
    - 干净构建 `scripts/build.ps1 -Clean`（`8.35s`，零警告）；`src/sim/`、`src/race/`、`src/render/hud_overlay.*` 零 SDL3 头文件检查通过。
    - `forzero_replay --verify-trail=build/p5-s2/trail-parity-ref.json --self-test --verify-queries`：P0 自行车回归 `maxPosErr <= 3.47e-13 m`（229,538 次查询 `max err=6.22e-15`）；`trail` 6 套配装 `maxErr=0.000e+00`；Trace A（`stock`/`advanced`/`day`, `maxG=4`）`pos=2.842e-14 spd=5.329e-15 susp=0.000e+00`；Trace B（`circuit`/`pro`/`rain`, `maxG=4`, `peakPowerSlip=0.2376`）`pos=6.217e-14 spd=5.507e-14 susp=2.688e-14`。
    - `--verify-p5-trail` 双 GPU 实测（RTX 5070 Ti `1600×900` 雨天 & AMD Radeon(TM) 610M `1280×720` 雨天均通过）：`CLIMB=Y400 OK`、超预算/违禁拒装；Run 1 `00:08.276 peak=83.0 km/h maxG=5 boost=1 | bike PB untouched=true`；Run 2 追击 `CIRCUIT` 摩托影子 `t=227 gap=-3.5m (vehicle=trail)`；单练比特级接管 `tick=119 G1 posErr=0.00e+00 spdErr=0.00e+00 leanErr=0.00e+00 rpmErr=0.00e+00 boostErr=0.00e+00 suspErr=0.00e+00`。
    - 回归：`--verify-p4`（`1600×900` 晴）与 `--verify-p5-practice`（`1600×900` 雨）均通过，`saves/records/` 未被改动。
  - **AI 画面目视检查**：查看 `build/p5-s2/rtx-rain/01..04.png`（`1600×900`）、`610m-rain/01..03.png`（`1280×720`）、`prac-rain/01-practice-leadin.png` 与 `p4-day/03-garage-paint-yellow.png`：越野摩托车身/花纹胎/排气管/挡泥板/车手握把姿态完整无漏面穿模；`03-trail-ghost-race` 中青色半透明摩托影子清晰位于前方；车库 `VEHICLE` 行、挡位/RPM/BOOST 仪表、倒计时与单练横幅在两种分辨率下均无重叠裁切；`LEAN -0 DEG` 已修正为 `LEAN 0 DEG`。
  - **未测项**：真人骑行手感（降档增压、湿地动力滑移与长行程避震）、真实扬声器低通锯齿波引擎声听感、真实手柄操作与 iOS/Android 真机验收。

## 分阶段迁移

顺序可交错。每次选一个能独立验证、能回退的小目标。阶段名称用于安排工作，候选技术和玩法设想可随实测调整，不自动变成断言。

| 阶段 | 这一步要拿到的结果 | 当前状态 |
|---|---|---|
| P0 工程起步 | 独立仓库中能构建原生程序，无画面核心能重放大坝样本，输出差异与耗时。 | 已能构建，重放 10930 步并审计 229538 次世界查询。新增十组复杂路况共 4970 步通过。香港反向桥坡误差已收敛，香港与郑大八组同输入对照已纳入回归。真人输入待补。 |
| P1 骑过一个弯 | Windows 窗口和全屏可骑。iPhone 离线启动，用触屏转弯、刹停、掉头，切后台再回来能续骑。尽早在 Android 真机验证图形和输入。导入一个外部模型检查材质、阴影和碰撞。 | Windows 窗口、全屏、键鼠、模拟触屏和外部模型碰撞已测。默认触屏为双键加横滑，也可切回摇杆。iOS、Android 和实体手柄待验。 |
| P2 找回一代画面 | 从 P1 就对照光照和稳定性。再用柏架山树冠、大坝湿路、远山和路牌复核晴雨静帧与运动画面。 | 已接双级联阴影、水面反射、间接光与粒子管线、七图牌面。八图恢复一代街景实例，路牌参加水面反射。大坝晴雨八个机位和武理街景已局部复核，各图动态画面和同画质性能待测。 |
| P3 跑通三张完整地图 | 香港、伦敦 UCL、深圳粤海能首访、重访、取消和失败恢复。对照同画质的加载、内存与持续骑行。 | 八图可切换，已跑完 90 次雨天和 36 次晴天地图访问，覆盖每图运动中的画面。已接入场景路牌、地标、车流和大地图。回访内存、长时间运行和真机恢复待验。 |
| P4 第一个可反复玩的版本 | 从自由骑行进入路线工坊，自定路线、预算装车、计时、看个人最佳和影子、一键重试。有基础音效和驾驶调校。路线与计时可在三图压测期间先做。 | Windows 已跑通选点、保存、预算车库、影子重试和重启恢复。自行车外观、奖牌涂装、对手配装预览和赛后换件建议已接入。六张工坊地图均已从窗口走完自建路线、完赛、重试与重开恢复。新增自行车混胎、制动分配、齿比、独立方案、整车实测和换车重试原路段。真人验收待补。 |
| P5 深化驾驶 | 用真实入弯状态单练，按一代数据接入摩托车。轮胎、制动、姿态和配装的新方案留待单独评估。 | 已替换摩托骑手，接入一代声音。区间练习、倒回、交通接触回放、尾流与对手碰撞已自动测试。已修复失去抓地时悬挂残留，影子记录前后悬挂、脚部和骑行姿态，兼容旧纪录。真人手感待验。 |
| P6 扩展内容 | 补齐栖霭湖、顺峰山、广工、郑大、武理。按实际需要接入皮肤、剧情、工坊和好友联机。 | 八图 50 条官方赛道和 3 条原创路线可选。已接车队赛、影子追捕、定点与连续闪送、场地导航和两校乘车。生涯进度、预算挑战、武理剧情、剧情工坊、手机、三图消费及点选导航已接通。皮肤预览与导出、第一人称手部、多人计时回放、旧友人档案导入已接。好友房间已接盲盒、捉人、限时改车、皮肤、尾流和碰撞。已在本机验证跨图加载、短时断线续赛和街区捉人。跨设备待验。 |

完整编辑器、高级遥测界面、公共服务器和云同步都可以后置。Web 保留同一核心编译 WebAssembly 的可能，Linux 优先级更低。

## 纯 C++ 的范围

回看取舍可查[工程与迁移](directions/工程与迁移.md)和[渲染与运行时](directions/渲染与运行时.md)。

二代独立开发，核心平台为 Windows、iOS、Android。[一代 6.x](../../FORZERO-6/src/runtime/PLAN.md) 保留 JS、WebGL2、制作工具、验证记录和玩家原档，待二代接替后停止功能开发。

原生游戏的模拟、世界、资源、渲染调度、界面和玩法用 C++，运行时无需 Node.js 或网页进程。平台入口和 GPU 着色器单独管理。成熟的 C/C++ 基础库、已有 JS 离线制作工具和对照脚本都可以复用。

| 领域 | 先试什么 | 如何判断是否保留 |
|---|---|---|
| 工程与平台 | C++20、CMake、SDL3。键鼠、触屏、手柄映射到同一组游戏动作。 | 在三端实际构建、调试和操作。平台细节留在接入层。 |
| 模拟 | 先用 120 Hz 固定步长，显示独立刷新。主线程管理世界状态，后台读取、解压和批量计算。 | 对照实骑与无画面运行，检查输入延迟、状态恢复及异步取消。 |
| 图形 | 继承[自研渲染器](../../FORZERO-6/src/render/README.md#60-原生光照)的算法、材质与镜头。先试 SDL_GPU，备选 bgfx。优先从一份着色器源码离线生成多端版本。 | 复测湿路、体积光照、阴影与密集街区。WebGL 专用优化逐项复查。Apple GPU 专项优化看带宽、功耗和实测收益。 |
| 地图 | 静态网格及索引提前生成。包内标明地图 ID、修订、坐标系、材质、分区边界和校验值。按区读取与回收近景。 | 保持完整尺度、地标和自由走线。碰撞和赛道判定独立于视觉细节。高速、掉头和传送时检查空洞与近景迟到。参见[分区试验](../../FORZERO-6/src/render/ios-performance-6.0.1.md#p2-a-与-p2-b)。 |

### 开发与验证

- **减少重复工作**　共享规则只维护一份。按代码、资源和玩法依赖找受影响入口并选测。例如皮肤预算同时供提示词、导入校验和编辑器使用。
- **少读日志**　常规检查只返回摘要，失败再给复现步骤和相关记录。日常改动争取两分钟内得到反馈，长测独立运行，标明对应版本与未测平台。
- **实际试玩**　自动化覆盖规则、连续操作和异常恢复。AI 从玩家入口操作，检查最终画面，区分已截图、已检查和待真人判断。开发版逐步支持一键保存近期输入、状态、镜头和帧时间，供回放和故障复现。

## 真机验收记录

**同画质再谈提效。** 同设备、地图修订、路线、天气、机位、实际绘制尺寸和相当视觉质量下比较。降档结果单列。按[性能对照方法](../../FORZERO-6/FORZERO-WORK-GUIDE.md#性能对照)保留系统、构建、帧率上限、原始报告和画面。

| 场景 | 观察什么 | 进度 |
|---|---|---|
| 大坝与柏架山晴雨 | 弯道预读、标线、骑手接地、摇杆响应。横竖屏、暂停、前后台及离线重启。 | 待测 |
| 香港 → 伦敦 → 香港 → 粤海，另测伦敦直达粤海 | 分记读取、解码、上传、首帧可见和首次可控。查进程峰值、临时副本、回收后驻留与多轮增长。中途取消、包损坏、上传失败后能恢复骑行。 | 待测 |
| 连续实骑至少 30 分钟 | 分看主线程和 GPU，比较开头与末段的帧时间 P95/P99、最长停顿、发热与降频。 | 待测 |
| 后续八图往返 | 核对位置、车流、任务与存档，另测进程被终止后的重启续骑。 | 待测 |

### 为什么另做一代

[iPhone 13 Pro 香港到伦敦曾白屏](../../FORZERO-6/src/render/memory-6.0.1.md)，原因未定。优先用该机复测并对齐系统诊断，补测 iPhone 12 Pro、iPad Pro M1 和 Android 代表机。

[6.0.5 受限测试](../../FORZERO-6/CHANGELOG.md#2026-12-18--605--限制主线程和核显实骑对照)中，关闭 JIT 后首次进粤海等待约 17–22 秒。短边降到 720 像素时粤海约 60 FPS，伦敦仍为 38–47 FPS。这是 Windows Chrome 与 Radeon 610M 短测，只用来选取建图、可见性和绘制的排查场景。原生收益和各设备内存余量以实测为准。

## 玩法与内容

以下是当前偏好，做到相关功能时再细化。[本轮拓展方向](DIRECTIONS.md)保留讨论过程、取舍和备选方案，按需翻阅，不作为断言。

### 驾驶与计时

详见[驾驶、手感与真实区间练习](directions/驾驶与计时.md)和[车辆、总成与预算](directions/车辆与改装.md)。

- **骑车与改装**　先自行车，后摩托车。轮椅和电动车暂不迁移。两类车各有动力学，共用基础物理。驾驶辅助让新手容易上手，极限过弯靠倾斜、重心、前后轮抓地与反打。严重失控可摔车，也能快速重来。
- **预算**　原厂配置免费，按已装总成计价，保留开放组。少量有效选择组合出不同车型。默认调校能直接骑，专业调校可选。明显改装反映在模型与声音上，配装可保存、比较和分享。
- **练习**　从真实比赛中选一段，恢复入弯前的速度、走线、载荷和侧滑，短暂重演后接管。练习与正式成绩分开。遥测按需查看。

### 旅行与交互

详见[旅行、地图与工坊](directions/地图与创作.md)和[界面、输入与自定义音效](directions/界面与声音.md)。

- **世界与旅行**　同地区可无缝扩展，远处分层模拟。自由骑行中随时跨图，无需先到车站。世界地图配目的地列表，虚构世界无需真实坐标。每个地区记住上次位置，图内快传倾向只到地标。跨图可短暂加载，赛事、生涯和联机各自管理权限。
- **界面与声音**　桌面和触屏共用逻辑，分别安排布局。游戏手机轻量承载消息、邀约和剧情。提供默认音效，玩家可替换、试听和恢复默认。程序合成按需使用。开发时优先支持界面、灯光与调校参数即时重载。

### 作品与玩家数据

详见[联机、档案与跨代迁移](directions/联机与存档.md)。

- **创作**　按价值继承可编辑的道路、地形和生成器，一次性资产可直接导出。官方与玩家尽量共用[地图](../../FORZERO-6/src/world/maps/README.md)和[剧情](../../FORZERO-6/src/world/maps/UGC.md#制作配套剧情)工具。保留[AI 皮肤](../../FORZERO-6/FORZERO-ROUTE-SKIN-DESIGN.md#qss-2-骑手皮肤)，逐步开放模型与组件。桌面优先重型制作，移动端保留轻量编辑。地图可独立安装和更新。
- **档案**　离线可玩，二代独立存档，支持备份与导入导出。优先迁移玩家作品，旧成绩和影子按价值留存。主游戏暂不靠养成解锁性能。生涯可有独立经济与多份进度，试演单独保存。
- **联机**　先做房主主持的跨平台自由骑行，保留局域网和直连。服务端判定、客户端预测。房间可选碰撞、发起比赛、临时获取作品。自定义规则与标准成绩分开。保留独立部署空间，近期不运营官方服务。

## 留待开工后决定

- 首段原型验证工具链、图形后端、着色器语言和原生 UI 库。Android 最低支持范围看目标设备与驱动。
- 三图和长骑结果决定各设备的画质、帧率及内存预算。稳定并有余量后，按实际瓶颈继续优化。
- 正式名称、发行时间、移动端签名、网页离线交付、旧档转换与跨代联机范围另议。
