# 构建、检查与本地交付

所有命令从二代源码根目录执行。构建依赖见 [README](../README.md)。运行、开发工具、制图和复验均使用本仓库的源码和资源。不要把私人存档、测试房间邀请、截图目录、调试包、缓存或签名材料纳入发行包。

## 本地 Beta 版本

版本与构建号只在根目录 [version.json](../version.json) 维护（产品名 `FORZERO 2`，包名前缀 `FORZERO-2-v<版本号>`）。升级 Android 时须保留原签名。

玩家能感受到的改动先写入[更新日志](../CHANGELOG.md)的「未发布」，简述改了什么、在哪里试。交付时对照实际包，把已包含的条目移到对应版本下，注明日期和构建号。在同一版本末尾用「交付与验证」简述实际打包范围、各平台实测结果和未测范围。开发版和旧构建的结果单独注明。

```powershell
python scripts/release_version.py
python scripts/release_version.py --next-beta --dry-run
```

仅在准备下一版时运行 `python scripts/release_version.py --next-beta`，重新构建后核对 `--version`、文件属性、菜单、APK 清单与文件名。

## 常用检查

当前验收从本版开始。存档、日记、地图索引和回放使用本版写入的样本，验证重开、交换、损坏拒绝与原件保护。早期版本迁移留待后续版本。

按专题复查时，可从[引擎边界](ENGINE.md)、[独立源码候选](ENGINE_KIT.md)、[动态世界](TRAFFIC.md#自由骑行的时段与场所)、[探索与好友挑战](EXPLORATION.md)、[渲染对照](RENDER_PROBES.md)、[离线参考](LIGHTING_REFERENCE.md)和[逐帧绘制准备](FRAME_PREPARE.md)进入。各页标注了代码入口、测试输入与已验证范围。

```powershell
python -X utf8 scripts/quick_check.py --ctest
python -X utf8 scripts/verify.py --build
python -X utf8 scripts/verify.py --full
python -X utf8 scripts/verify.py --suite launch maps garage
git config core.hooksPath .githooks
```

Windows 日常检查默认不弹窗。重建后仍运行同一个 `build/FORZERO 2.exe`。直接启动照常游玩。自动化 `--verify-*`、限时耐久与设置正数退出帧数或步数的任务默认在后台执行，交互式灯光试玩保留窗口。可用 `--headless` 强制后台，缺少退出条件、要求全屏或同时传入 `--visible` 时会报错。显式 `--fullscreen` 会开窗。

- 图形验证仍需要 Windows 桌面环境和 GPU。隐藏的 SDL 窗口提供尺寸和事件，渲染器复用离屏纹理输出场景和 HUD，按需采图。外部操作被隔离，音频设备检查用 dummy，离线采音仍可用。日志中的 `present=offscreen` 表示未向屏幕呈现，不能作为显示帧耗或真机体验结论。
- `--full` 运行所有后台组。查看同一报告目录下的 `summary.json` 和存在时的 `visible-required.json`，后者列出的项目未执行，不计通过。后台成功只代表已跑项目通过。仅在允许开窗时执行下列命令。第一条补测档案关窗、全屏和呈现，第二条运行全套有窗验收。

```powershell
python -X utf8 scripts/verify.py --suite launch garage performance --visible
python -X utf8 scripts/verify.py --full --visible
```

- `package_windows.py`、`deliver.py` 默认也将解压后的真实关窗单列，完整交付验收加 `--visible`。地图预览的全屏专项用 `verify_map_preview.py --visible`。联机脚本可显式给 `tools/friends/verify.ps1` 传 `-Visible`。系统选档单独验证。Android、iOS 和模拟器保留各自流程。
- 提交前可启用[版本化钩子](../.githooks/pre-commit)。按 [SUITES](../scripts/verify.py) 选组，摩托车自由组装见[专项复验](TRAIL_WORKSHOP.md#复验)。
- 报告位于 `build/acceptance/<UTC>/summary.json`，定位失败直接复用其中命令；复验自建路线时以日志里的 `Save root` 定位测试档案。`--simulate-cutout` 仅在界面检查生效；`--verify-controller` 核对恢复后按住 RT、LT 与左摇杆时的保护和松开后的响应，查看 `03a` 与 `04a` 两帧。SDL 虚拟手柄不能替代真实扳机行程与真人手感。

### 新档首骑

在 Windows 仓库根目录执行。复跑时用新的输出目录。`python -B -X utf8 scripts/verify.py --suite rides` 和 Windows 解压包都会运行此项。

```powershell
& '.\build\FORZERO 2.exe' --headless --no-audio --verify-first-ride --width=1280 --height=720 --save-dir=build/scratch/first-ride/profiles --capture-dir=build/scratch/first-ride/frames
```

[首骑检查](../src/app/verify_first_ride.hpp)在指定存档目录下创建独立的验证档，走正常输入和计时流程，不载入玩家档案。使用默认出生地、默认车和默认按键。不要同时指定脚本输入、限帧、其他验证项或预览地图。要核对窄屏，可另用 `--width=414 --height=896`。Windows 后台尺寸检查不代表触屏或真机验收。

1. 看 `01-start` 到 `06-parts`。直接起步，打开本地地图和旅行列表后返回原图，车库内换车并切到零件。此处只检查地图入口，实际旅行由切图专项覆盖。
2. 看 `07-list` 到 `10-short`。先按 L 进入列表，再从主菜单进入。第一次从菜单进入的路径另看 `--verify-ride-ui` 的 `03-menu` 和 `06-routes`。两条路径不强制选中同一项。
3. 看 `11-countdown` 到 `16-riding`。脚本按预览线用鼠标摇杆跑完带里程和预览线的最短计时路线，核对新发现、活动档和骑行记录。先用 F3 选段并取消，再点分段用时，实际接管、结束练习、返回原成绩，最后改选另一条路线发车。自动选短线仅用于控制复验时长。
4. 看 `17-place` 到 `23-pad`。退出第二趟后，从地图地标查闪送点、探索入口和对应方向的赛线。点「记下入口」，从硬盘核对路段和方向。中途测试 F4 进入好友房再退出、探索图层切全图、手柄返回。核对骑手未移动，预览未开赛，返回原地点、缩放和之前的路线选择。最后手动选中有成绩的路线。
5. `--suite rides` 在新进程运行 `--verify-return-ride=<首骑日志中 Save root 后面的验证档目录>`。此项复制首骑档案到新的隔离目录，检查主页与探索进度，含入口标记时从「查看标记」回到原路段，核对没有开始导航或比赛。再用正常输入提前减速，核对推荐分段、接管改善、原个人最佳和探索去重。点末列表头切到官方参考，再用鼠标切回赛前最佳，确认推荐段差值不变。再从练习结算进入车库，加两片飞轮并重跑。模拟触屏连续换两挡、键盘换回，核对仪表、实际齿比和车库保留挡位。触屏固定和取消、键盘重新固定，检查同一区间重跑保留第一次用时、识别飞轮变化并在退出时清空。CTest 的 `assembly_ride` 另查同价不同件、途中改装和手动摩托车挡位。直接复跑时另设新的 `--save-dir`、`--capture-dir`。

在正式客户端加 `--headless --no-audio` 和各自独立的 `--save-dir`、`--capture-dir`，从工程根目录复验下列场景。

- `--verify-nearby --map=gdut` 对比「附近」与「全部」的首项，标记、查看、取消后实际骑向选定入口。`--verify-nearby --map=tai-tam-tuk` 检查没有路网时仅显示直线距离。独立 `build/forzero_exploration_check.exe --nearby` 在每段中间采样，用独立导航会话核对最多六个候选和前三名。输出为道路估算，非实骑里程。
- `--verify-gate-recovery --map=bloomsbury` 使用自建折返门，直行反穿，刹停再倒车补过，随后正向完赛。核对正向误穿时未记成绩、补过后提示消失。独立 `exploration` 检查桥层、擦边、折返、提示过期和复位。
- 地图库验收 `draft-maps` 在六张玩家样例和一个编辑后的新修订上复用回放设门检查。该项使用测试轨迹，不要求任意玩家图都有 40 米直道。
- 单人计时回访切换分段回看，从丢时最多的上一门暂停，退出后切回练习，核对原成绩和物理历史仍可接管。
- `--verify-replay-route --map=bloomsbury` 录制自由骑行，按 R 在附近复位，检查不能跨断点设门，取消后在录制中间选起点和两道计时门，预览、撤回、另存，核对原文件和退出位置，再从赛事中心实骑过门取得首个成绩，分别回看起步段和末段。独立 `playback` 在八张官方图查断点、间距、拒绝未确认保存、写入受阻与重试，`workshop_routes` 查删除路线后仍按地图修订保留成绩编号。
- `--verify-team --map=bloomsbury` 从无成绩档选择个人最佳难度，检查精英基准与开赛、重试一致。核对最后两门名次，点最后一段并检查回放暂停在上一门。重试后检查旧名次清空。独立 `rivals` 另查已有快慢成绩、圈数和车型。
- `--verify-chase=tools/activities/pursuit-pass.json` 在玩家折返图依次点最后目击、锁定中断，核对逃跑者视角、回放暂停时刻和重试清空。另用 `--verify-chase --map=bloomsbury` 查官方路线。时间点只供本局结算使用。

`build/forzero_activities_check.exe --order-routes` 逐图列出默认目标的直线距离、沿路估算、各单中最短的沿路距离和原时限。无路网或有订单缺少道路路径时，沿路距离记为 -1，不纳入对比。此命令只做测量。常规 `activities` 测试检查优先单、顺路交单、清除选择和自动派单计时一致。`--verify-events` 在大地图点选另一订单，用键盘恢复自动指引，再次指定后实际骑行并退出。`scripts/verify_map_library.py` 用单站玩家图和 `--verify-delivery=<单站 JSON 路径>` 实骑，检查连续接单送达一次后，原地不能重复接单。

另用 `python -B -X utf8 scripts/verify.py --suite activities` 复验保速、车队、追捕、闪送和乘车。单独的 `--verify-delivery-road --map=bloomsbury` 从地图选择远处送达点，真实通过探索段，暂停保存并退出。检查未完成的订单不计送达，已骑的道路仍在。

未接触项目的玩家另按[首次试玩说明](../tools/playtest/README.md)观察，不向玩家展示这些步骤。观察表和汇总页可离线使用，不读取游戏存档。

### 采图与归档

- 新留档用 [write_keep](../scripts/storage_policy.py)，注明用途和期限。通常只留报告与小图，像素基线、待真机试包等必须保留原件时才设 `keep_blobs=True`。长期截图按项目相对路径无损打包为 ZIP，逐文件校验并记录恢复方法后再删原件。
- 用 `python -B scripts/storage_gc.py` 预览，核对路径和保留项再加 `--apply`。旧空标记只有确认可瘦身才加 `--slim-legacy-keep`，未登记目录须逐项核实后再考虑 `--prune-unknown`。旧轮换见 [capture_retention.py](../scripts/capture_retention.py)，发行包见[本地版本保留](#本地版本保留)。

## 赛局车流

武理「南湖赶早八」使用隔离存档，经 SDL 选择正式赛线、加速、转向、通过第二道门并重试。运行方法、不同走线和回放边界见[动态交通与驾驶策略](TRAFFIC.md)。

```powershell
python -B scripts/verify_race_traffic.py --repeat 3 --capture
python -B scripts/verify_race_traffic.py --cases station-right clear-right station-pass early-brake yield merge
python -B scripts/verify_race_traffic.py --cases draw turn turn-late cross-clear left-pass inbound inbound-left wide wide-right wide-brake meet meet-late
```

## 音效和音乐

「声音 → 音效包与地图」支持将当前范围的个人副本导出为 ZIP。也可把 WAV 直接放在 ZIP 根目录，每项最多 16 MiB 和 30 秒，合计最多 64 MiB。文件名见[声音槽位](../src/core/sound_slots.hpp)。过门兼容 `checkpoint.wav` 和 `gate.wav`，同一包只能有一个。导入时先验证所选内容，整包缺少的项保持原样。游戏在内存中转换播放副本，原始 WAV 随档案备份，原始 ZIP 不动。

用 `--verify-storage` 检查整包和单项导入、导出、逐车优先、移除、地图声音开关、恢复默认与档案还原。用 `music_stream` 检查内置曲目署名、环境声循环、手动选曲和切图。按[地图配乐与环境声](../tools/map-kit/FORMAT.md#地图配乐与环境声)配置玩家样例，在大潭水坝、玩家样例和无配乐的地图间切换，确认自动选曲、手动播放和环境音量。移动端还需实测系统选档、分享和外部音频共存。

```powershell
cmake --build build --target forzero_app forzero_audio_check forzero_music_check forzero_profile_check --parallel 6
ctest --test-dir build -R '^(ride_audio|profile|music_stream)$' --output-on-failure
$env:SDL_AUDIO_DRIVER = 'dummy'
& '.\build\FORZERO 2.exe' --verify-storage --width=480 --height=900 --simulate-cutout --low-power --present-mode=immediate --save-dir=build/scratch/audio-check/save --capture-dir=build/scratch/audio-check/frames
Remove-Item Env:SDL_AUDIO_DRIVER
```

在独立终端运行。`ride_audio` 同时读取 50 组固定输入，每组比对 14 个合成参数，误差须小于 `1e-12`。手机检查使用随游戏附带的 MP3 做导入夹具，覆盖触控、搜索、歌单、队列、迷你控制、WAV 与档案备份恢复。改为 1280×720 可复核横屏。dummy 验证设备队列和界面，不会从扬声器播放。需要听感时使用[脚本采集](../assets/ride-audio/README.md)，在 `--capture-ride` 基础上可选 `--capture-traffic` 和 `--capture-music=menu`、`--capture-music=ride`、`--capture-music=race` 之一。缺省采集仅音效。输出 `stereo.f32` 为 48 kHz 左右交错浮点，`ride.f32` 是单声道折叠，`sound.csv` 记录相机附近的声场输入。试听导出不额外放大。

外部音频共存需另测。先播放本地播客或音乐，再进游戏，检查自动配乐让行、车声可听、手动播放优先，切后台或全局静音后检查进度与恢复。Android 在打开输出前检查，iOS 使用系统混音类别，Windows 在开始与回到前台时检查。不要把注入标记的单元测试或模拟触控记为真机通过。

## 骑行物理

```powershell
python -X utf8 scripts/verify.py --build --suite core
.\build\forzero_drive_check.exe --self-test
python -B -X utf8 scripts/verify_ride_physics.py
python -X utf8 scripts/verify.py --suite launch rides
```

- `drive` 逐帧核对 10 组共 4,970 步，数值误差上限为 `1e-11`。唯一的现行记录为 `content/references.zip` 中的 `build/drive-physics.json`，包含来源、初态、控制输入和预期。执行 `python -B scripts/prepare_content.py` 可恢复缺失文件。这份记录使用二代车辆物理。官方路线由 `official_ride` 检查两种车的过门顺序、完赛、成绩和重试。
- `world_queries` 独立核对地图高度、坡度、路面、桥面和障碍。单跑用 `ctest --test-dir build -R '^world_queries$' --output-on-failure`。底层命令 `build/forzero_replay.exe --verify-queries --self-test` 使用正式 `assets/maps/tai-tam-tuk/world.fzwq` 和四份独立查询记录。旧 JSON 世界文件不能用于游戏或查询。
- `--self-test` 不依赖驾驶记录。自行车与摩托车分别测试正反坡、带速冲坡后回落、坡上制动、倒车、侧滑、转体、反打、落地与恢复。另测五种接触材质、台阶及斜撞冷却。大潭采石场的 `roadside` 从原中心线每隔 1 厘米查通道净空，同时检查 124.6% 横坡的低速侧滑和高速通过。
- 雨天对照使用游戏天气预设。自测在三档操控下分别以自行车 14 m/s、摩托车 20 m/s 进入平弯，保持四成转向、两成刹车半秒，比较晴天、小雨、大雨、大雨减速两成入弯和小雨经过积水的抓地负载峰值。动态晴雨另测雨停后恢复。车库的雨地抓地和刹停按小雨计算。
- Windows 实景脚本使用专业档。从大潭 `(-186, -62)` 同一处约 119% 的草坡分别朝上、朝下松开操作，在坝面检查摩托车带刹入弯后反打、甩过 90° 后仍能横滑。在 `--sky=clear|showers|rain` 下重复约 70 km/h 入弯，检查第 330 至 390 步的 `gripLoad` 和 `puddleDepth`。检查报告目录里的连续画面、`controls.jsonl` 和 `motion.jsonl`。复查时可用报告内的命令换到新采图目录。只有 `--script-inputs` 可以搭配 `--script-mode=standard|advanced|pro` 和 `--script-start=x,z,heading`，朝向用弧度。脚本不加载个人档案。

### 驾驶配装与自由探索

在 Windows 后台对照大潭连续弯的刹车时机、粤海同预算传动和武理同起终点的两条路线。配装检查每次使用新的输出目录。武理导航检查在同一 CMake 构建目录内构建导航工具和客户端，按客户端轨迹核对导航结果，不覆盖界面点选。

```powershell
python -B -X utf8 scripts/verify_ride_pairs.py --out build/scratch/ride-pairs/check-01
python -B -X utf8 scripts/verify_whut_exploration.py
ctest --test-dir build -R '^activities$' --output-on-failure
```

## 构建整套交付物

```powershell
python -X utf8 scripts/deliver.py --prepare --emulator
python -X utf8 scripts/deliver.py --check
```

- 默认要求 Git 工作区干净；确需在未提交状态下本地试打时显式传 `--allow-dirty`。首次 `--prepare` 需要网络、JDK、curl 和 tar，工具缓存于 `build/mobile-tools`（不改系统 SDK）。无 Android 模拟器环境时可省略 `--emulator`，交接须注明未测。
- `--check` 校验已有交付物并生成 `build/delivery/FORZERO-2-v<版本号>-SHA256SUMS.txt`；可按需追加 `--comparison` 或 `--unpack`。

### 本地版本保留

```powershell
python -X utf8 scripts/release_retention.py
python -X utf8 scripts/release_retention.py --apply
python -X utf8 scripts/release_retention.py --keep-latest 1
```

- `deliver.py` 全量通过后自动轮换旧发行包（`--check` 不触发），`build`、`build-emulator`、`build-android` 合计达 25 GB 时输出只提醒不阻断的容量提示。若 `version.json` 已提前升版但尚未打包，可用 `--keep-latest 1` 预览或清理旧版交付包与旧模拟器 APK。长期保留某版在 `build/delivery` 或 `build-emulator` 放同前缀空文件（如 `FORZERO-2-v0.1.0-beta.4.keep`）。临时复建用 `TemporaryDirectory`。
- 发布前确认源文件、脚本、资源索引与内容包已提交并推送，记录提交号或标签并另从干净目录复建；切勿把未提交改动、签名材料或本地存档视为已有云端备份。

### 分别构建

```powershell
python -X utf8 scripts/prepare_content.py --check
python -X utf8 scripts/package_windows.py
python -X utf8 scripts/build_android.py --prepare
python -X utf8 scripts/ios_kit.py --prepare
python -X utf8 scripts/source_kit.py --verify
```

- 发布新资源快照时用 `prepare_content.py --pack <新目录>`，只打包已有导出物，不重采基线；先说明差异并复验。
- Android 预览签名仅存于 `.cache/android`，不得用作公开发行签名。
- 苹果包需在 Mac 继续[模拟器与实机验证](../platform/ios/README.md)；改图标后在 Windows 运行 `pwsh -STA -File scripts/update_icons.ps1` 同步桌面与苹果图标。

## Android 独立模拟器

在独立模拟器运行[探索、跨端保速房与可选画面专项](MOBILE_CHECKS.md)，可用 `--apk` 指向隔离安装包。先核对 Windows 客户端和模拟器应用是否来自同一批源码。六个画面开关同时开启的长测使用 `--full --directions --endurance-seconds=1801`，不测手机实际功耗。苹果平台另见 [iPhone 与 iPad 复验入口](../platform/ios/README.md)。

覆盖升级专项使用同签名的新旧 x86_64 包。运行 `python -B scripts/verify_upgrade_android.py <旧模拟器APK> <新模拟器APK>`。脚本只在一次性模拟器中安装，保留旧地图源文件，检查武理启动、同大小损坏自动修复、设置内修复、档案与作品保护、安装失败重试和触控骑行重启。结果在 `build/acceptance`。打包时 `VerifyInstall.java` 另在临时目录模拟旧清单、中断和重复启动。

```powershell
python -X utf8 scripts/build_android.py --emulator
python -X utf8 scripts/emulator_suite.py --rides
python -X utf8 scripts/emulator_suite.py --prepare --full
python -X utf8 scripts/emulator_suite.py --endurance-seconds=1801
```

`--rides` 在独立模拟器中横屏首骑，再把该进程创建的独立档案交给竖屏回访检查。另测闪送、选点、路段探索、赛后复盘与[室外停靠](#校园街景与室外停靠)。室外组复用 Windows 用例，竖屏查看南二路公园的「下一站」、点选伦敦剧院并骑到智苑食堂，横屏从 Queen Square 南侧转进街角茶摊。检查实际采图方向。可用 `--apk` 指定刚构建的 x86_64 验证包。`--full` 包含这些检查。

先构建 Windows 客户端与 Android 工具链，需硬件虚拟化与 Vulkan。结果位于 `build-emulator/suite-*/summary.json`；手动指定已运行模拟器用 `scripts/verify_emulator.py`（`--port`、`--serial`）。跨进程联机经 ADB 反向端口，不衡量无线网络；系统文件选择器、ROM 限制、发热与听感须在真机复核。

## 设备专项检查

针对设备问题按需选用。已有的本机测试结果可直接沿用，以下项目不阻塞日常开发和合并。

- [iOS 构建](../platform/ios/README.md)使用 Xcode。移动设备可检查后台恢复、重启续骑、跨图加载和硬件输入到显示延迟。
- 实体局域网用两台设备检查同游与竞赛，和双客户端功能测试分开记录。
- **画面与性能**　在郑大高密度车流下检查[接驳车远近切换](TRAFFIC.md#专用车辆与动态效果)、轮毂闪烁和夜间灯面。在武理「佰港城夜归」骑近文治街口，检查[窗格、标牌和雨天倒影](#远处建筑闪烁)。采图与计时分开。
- **操作与声音**　从[联机入口](PLAY.txt)检查友人对战四档配装，复核切换地图页、安全区、多指操作、输入切换、系统选档与分享、驾驶手感、拱门远景和帧耗，以及[音效导入与本地音乐播放](#音效和音乐)。

按改动选测。仅在问题依赖持续运行且已有记录不足时补长测。持续骑行至少 30 分钟，在同画质下对比首尾帧耗、发热和降频。

## 性能与影像

### FSR 1 空间超分

[超分与帧生成复建及验证](../tools/fsr31/README.md)覆盖 Windows、Android 和 iOS 可选构建。先运行各端独立样例，再在同一正式客户端核对帧生成开关、计数、画面和位移。离屏提交次数不等于屏幕刷新次数。iOS 在离线源包根目录先运行 `sh platform/ios/check-metal.sh`，再运行 `sh platform/ios/check-fsr31.sh --mac-check` 验证正式客户端。构建模拟器应用后运行 `sh platform/ios/check-fsr31.sh`。三端共用画质菜单。用 `--fsr-algorithm=fsr1|fsr31` 指定偏好，对照结束日志中的 `fsrAlgorithm` 和 `fsrApplied`，后者反映实际生效的算法。

先运行独立样例，再用客户端。下列命令按 1600 × 900 输出，复测时更换报告名。计时组不采图。相同内部比例比较放大与锐化的开销，原生组用于观察降低内部比例的整体收益。

```powershell
python -B -X utf8 scripts/verify_gpu.py
cmake --build build --target forzero_app forzero_environment_check --parallel 6
ctest --test-dir build -R '^environment$' --output-on-failure
$ride = @('--cases','yuehai','--weather','heavy','--traffic-density','3','--time','20:00','--repeat','1')
python -B -X utf8 scripts/measure_performance.py --name fsr-native @ride
python -B -X utf8 scripts/measure_performance.py --name fsr-plain --render-scale 75 @ride
python -B -X utf8 scripts/measure_performance.py --name fsr-easu --render-scale 75 --fsr custom --fsr-sharpness 0 @ride
python -B -X utf8 scripts/measure_performance.py --name fsr-rcas --render-scale 75 --fsr custom --fsr-sharpness 25 @ride
python -B -X utf8 scripts/measure_performance.py --name fsr-motion --fsr quality --cases yuehai bloomsbury --traffic-density 3 --weather heavy --time 20:00 --temporal --motion-filter --repeat 1 --capture
python -B -X utf8 scripts/measure_performance.py --name fsr-dam --fsr quality --cases tai-tam-tuk --weather heavy --time 20:00 --temporal --motion-filter --repeat 1 --capture
```

客户端参数为 `--fsr=off|ultra-quality|quality|balanced|performance|custom` 和 `--fsr-sharpness=0..100`。自定义档可搭配 `--render-scale=75`。检查退出日志中的 `render`、`fsrActive`、`fsrSharpness`，连续帧检查路面、窗格、护栏与轮辐。核对同图轨迹、高速 P99 和峰值工作集。后台 `--verify-environment` 覆盖横竖屏菜单切档和设置读写，尺寸分别传 1280 × 720、414 × 896。另测真实窗口、全屏切换、移动真机持续负载及功耗。

### iOS 真机性能报告

在同一路段固定镜头、画质、渲染比例和帧率上限。先关帧生成骑 30 秒，开帧生成骑 30 秒，再关掉骑 30 秒。用同一台设备、同一次启动，尽量保持相近的速度、天气和视角。暂停进入「设置 → 显示与画质 → 基础画质」，点右上方「导出性能报告」。在「文件 → 浏览 → 我的 iPhone → FORZERO 2」取出 `FORZERO-performance-*.csv`。导出不清空记录，重启应用前先保存。设备只是样机，测试结果不作为硬件准入条件。

在仓库根目录运行 `python -B -X utf8 scripts/ride_report.py <报告路径> --full-only`，可用 `--first 153 --last 180` 限定首尾采样编号。脚本按连续编号、骑行段、画质细项、实际超分算法、帧生成请求和分辨率拆组。`--full-only` 排除短于一秒的组，起步预热需按实际编号另行排除。旧报告缺项用 `null` 表示。`applied` 为 `mixed` 时单独检查该组各算法实际帧数。

- 内存只保留最近 600 组。常规约每秒一组，暂停、切档和自动调节都会提前分组。菜单、加载和回放不计入骑行。按 `segment` 区分暂停前后，排除每段起步和结束的短组。档位改变时核对实际分辨率。
- `real_frames` 与 `generated_submits` 分别是完成渲染的原始帧和提交的中间帧。用原始帧合计除以 `elapsed_ms` 合计并乘 1000 得原始 FPS。检查 `fg_request`、`fg_available_frames` 和中间帧数，区分关闭、不可用和实际提交。菜单的 FPS 只算原始帧。
- 增强版 iOS 用呈现回调统计 `presented` 与时间戳为零的 `dropped`，`display_fps` 由同组首次和末次上屏时间差计算。回调尚未抵达、样本不足或不支持时，速率留空。分别看 `work_ms`、`swap_wait_ms`、`p95_ms` 与 `worst_ms`，前两项是每原始帧的主循环工作时间和其中等待可显示纹理的时间，后两项是帧间隔。
- 新报告在旧列后追加等待和画质信息。按真实帧数对 `first_acquire_ms` 和 `second_acquire_ms` 加权，二者之和应与 `swap_wait_ms` 相符（逐行允许 0.002 ms 舍入误差）。后者只在插帧提交后再次取显示纹理时累加，未发生的帧按零计入分母。这两项是 CPU 等待，无法直接分解成 GPU 光流和插值耗时。
- iOS 设备上的 `acquire_samples` 记录成功取显示纹理的次数。`fence_wait_sum_ms` 和 `drawable_wait_sum_ms` 分别累计 SDL 等队列栅栏和调用 `nextDrawable` 的 CPU 时间。两者覆盖首次与再次获取，已包含在上述总等待中，另有少量 SDL 管理开销。模拟器和未接入的平台留空。
- 每行用 `real_frames + generated_submits` 分别核对获取次数、GPU 样本数与呈现回调数（含丢帧）。分析脚本只在对应计数逐行完整时给出每真实帧耗时或上屏速率。跨行上屏速率以各行呈现间隔数总和除以行内呈现时长总和，时长由导出的速率反推，跨行间隙未知。
- 在 Xcode GPU Capture 中关闭帧生成，按 `FSR3-*` 编码器标签检查超分阶段，再开启帧生成观察 `FSR3 Interpolation Prepare`、`FSR3 Optical Flow` 与 `FSR3 Interpolation`。清除、拷贝和屏障会拆开编码器，需检查同阶段的全部调度。分别对照转弯时的骑手、轮影和遮挡边缘。CSV 不含这些阶段的 GPU 时间。
- Metal 上同时使用 FSR 3.1 超分和帧生成时，`fg_direct_submits` 记录直接复用超分颜色纹理的插帧提交数，稳定运行时应等于 `generated_submits`。切换到 FSR 1、关闭帧生成或未实际提交插帧时该项应为零。复查切图、切镜头、横竖屏变化和暂停恢复，确保真实画面与插帧顺序正确，HUD 不进入光流。
- 对照 `shadow_tier` 至 `place_dressing` 各列，区分自定义档位的细项。记录的是本帧档位和选项，部分效果会被其他算法取代，例如 FSR 3.1 接管抗锯齿。旧报告没有这些列时按未知处理，不能假设两段设置相同。
- `gpu_sum_ms` 累加这组带呈现请求的命令缓冲区 GPU 时间，结合 `gpu_samples` 判断采样是否完整。这个值不能当作整机 GPU 占用率。`thermal` 从 0 到 3 代表正常、略热、严重、危急。报告只记状态和数值，不含录音、轨迹或设备标识。
- 用静音拨片、游戏静音和车铃交叉检查。游戏未静音且媒体音量正常时，切换拨片应仍能听到车铃。开启游戏静音应无声。`audio_open`、`audio_running` 和 `audio_signal` 分别表示音频流打开、未暂停、该组曾成功送出有信号的音频，不能证明扬声器实际出声。
- 自由骑行暂停后点「返回赛道」，应回到附近路面。正在计时则保留当前尝试与检查门，增加 2 秒并中断保速。另测「重新开始」能重新发车。后台用 `--verify-ride-ui` 查看 `08-race-menu.bmp` 与 `08a-return.bmp`，用 `--verify-environment --sky=showers --time=20:00` 检查导出文件和自由骑行返回。

### 远处建筑闪烁

先运行 `build/forzero_frame_prepare_check.exe --projection` 验证通用深度排序和距离还原，再从游戏入口连续采集武理「佰港城夜归」。需要 Pillow。检查每扇窗与窗框的对比度及相邻帧变化，结果写入 `build/scratch/scene-depth-*/report.json`。两条命令按可用显卡选择，实际设备见各场景的 `capture.log`。定位与数据见[渲染对照](RENDER_PROBES.md#专题二远景与实骑)。

```powershell
python -B -X utf8 scripts/verify_scene_depth.py
python -B -X utf8 scripts/verify_scene_depth.py --low-power
```

### 地图与资源

- 玩家地图保留 JSON 原稿，重开时按当前规则编译。正式地图与玩家预览有独立的身份校验。手工指定的世界文件必须是携带规则声明的 FZWQ，旧比较网格 FZMS v1/v2 缺少地图身份，导入时会拒绝。
- 更新源码后运行 `python -B -X utf8 scripts/prepare_content.py`。只有旧 FZWQ 的完整几何、身份、铺装位和校验值都与当前发布内容相符时，才在 `build/scratch/world-upgrade-*/` 留存原文件并更新规则头。原件登记保留 30 天，其他本地改动保留，需自行核对来源。`--check` 只报告已有文件的差异，不升级它们。随后重建以更新配对的场景缓存。
- `drive` 和客户端读取 [正式运动配置](../assets/physics/ride.json)。离线采样的 [3,108 步输入](../tools/render/ride.jsonl) 只控制车辆，不提供预期位置。`--verify-framing` 使用固定机位核对晴雨八个画面，驾驶精度由 `drive` 和 `official_ride` 独立验证。
- 友人对战检查可用 `ctest --test-dir build -R '^(career|archive|playback)$' --output-on-failure` 和 `python -X utf8 scripts/verify.py --suite stories`。客户端 `--verify-budget --map=bloomsbury` 在同单先冲刺再延迟冲刺，跑两次，打开逐门对照，检查展开和返回。独立的 `career` 另查他人成绩、区间差与累计差、反超、无本人成绩和跨单隔离。旧版 `challenges/archive.json` 只用于核对骑手编号。第 2 版挑战单、成绩和 `archive-v2.json` 按 `forzero-2-competition-v1` 隔离，旧榜单不会进入当前排行。

**官方地图重建**　Windows 完成常规构建后，可在二代仓库独立复验八张官方图。日常制图直接用下方作者套件。工程重建使用 Node.js 22.15+。首次需要为路牌安装指定版本的画布库，Windows 对照环境使用微软雅黑，字体或栅格器不同会影响像素摘要。

```powershell
npm.cmd install --prefix build/roadside --no-audit --no-fund --no-save "@napi-rs/canvas@1.2.1"
cmake --build build --parallel 6
python -B -X utf8 scripts/map_production.py --checks
```

[重建脚本](../scripts/map_production.py)按[作者清单](../tools/map-kit/sources.txt)和[生产增量](../tools/map-kit/production.txt)把源码和导出工具复制到空目录，依次导出地图、标牌、交通、城市图、赛线、工坊和配套资源，最后统一烘焙并回读。对照 `content/index.json`、常规构建的八份场景缓存及仓库八份生成表，表文件统一换行后比对。报告见 `build/map-production/<本次目录>/outputs.json` 和各步骤日志。默认释放临时目录，调试或保留新结果可加 `--out build/maps-test-01`，只接受尚不存在的目录。以上命令不会更新正式资源包。

- 只验一张图的场景、物理和路旁实例可运行 `node tools/export-maps.mjs --map=whut --check-map`。去掉 `--check-map` 会写回工程。
- 完整重建可省略 `--checks` 跳过附加检查。附加项覆盖香港源图、地图注册和修订、路线、校园、几何、远景分级、装饰回读、原生资源探测及碰撞。重建后会对相同产物运行原生车辆、坡度、两车全变体、AI、复位与交通检查。工坊逐图构造并重载示例路线，活动检查使用同一份 `pursuit-pass.json` 验证追捕。帧时另见[性能测量](#复现长帧与切图)。
- [大潭笃装饰试骑](../tools/map-kit/lab/art/README.md)和[伦敦测绘处理](../tools/map-kit/src/world/maps/campus-plan/BLOOMSBURY-SURVEY.md)有独立入口。重建伦敦地图直接读取随库底图。只有重新提取该版底图才需要对应日期的原始 PBF。

#### 骑行画面对照

先在改动前的客户端留一组基线。更新正式内容并完成常规构建后，运行第二条命令比对。只看当前画面时运行第一条即可。每次使用新目录。

```powershell
python -B -X utf8 scripts/verify_scenery.py --out build/scratch/scenery-before
python -B -X utf8 scripts/verify_scenery.py --out build/scratch/scenery-after --compare build/scratch/scenery-before
```

[采图脚本](../scripts/verify_scenery.py)后台运行正式客户端。12 组实骑分别保留命令、原图、光照记录及运动轨迹。缺帧或运动记录不同会失败。查看 `comparison.json` 核对差异，再人工检查同机位画面。自动档使用本机选档，雨夜极致档开启六项独立效果，其余组使用清晰档，各组开关见 `command.json`。

对照旧解压包时，传 `--portable` 和同时含有 `FORZERO 2.exe` 与 `assets` 的目录。这会从包内读取场景，脚本输入仍来自检出目录。仅指定 `--build` 时只会换客户端，仍读取工作区的地图。先看两侧 `sources.json` 的程序哈希、运行目录与各图场景哈希，再判断画面差异。

- 大潭笃先看坝顶到弯心，核对栏杆、石铺、路灯和转向牌。用 `joints` 的 12 张连续第一人称画面检查接缝，`bank` 另从水边起步检查浅水过渡。
- 武理沿校道看树冠、车道上方净空和前方路口。伦敦先过同一处积水，再从书店外看橱窗与双门。
- `python -B -X utf8 scripts/map_production.py --checks` 含资产试建、坝顶通行边界和相邻水块接缝检查。计时另跑 `python -B -X utf8 scripts/measure_performance.py --name scenery-low --adapter low --cases tai-tam-tuk avenue bloomsbury --repeat 3 --time 12:00 --sky-lighting --surface-response --place-dressing`。换显卡时改用 `--adapter high` 和新的记录名。

加 `--riders` 切换到标准骑手和车辆对照。两次采图都要加此选项，分别使用改动前后的客户端和配套资源。

```powershell
python -B -X utf8 scripts/verify_scenery.py --riders --out build/scratch/riders-before
python -B -X utf8 scripts/verify_scenery.py --riders --out build/scratch/riders-after --compare build/scratch/riders-before
```

共 12 组、40 张图、5,690 个运动采样。自行车和越野摩托在大潭笃各拍第三人称、第一人称、侧视、第二人称和雨夜第三人称，核对背肩轮廓、握把、踩踏或落脚及车身接缝。另用自行车看武理清晨树荫（`shade`）和大潭笃黄昏逆光（`dusk`）。自定义皮肤另按[三维车库](#雨后跟车与三维车库)复验。

加 `--atlas` 做八张官方图的同机位对照。和 `--riders` 分开运行。先在基线版本采图，改动后在同一台机器上用相同设置再跑一次。

```powershell
python -B -X utf8 scripts/verify_scenery.py --atlas --out build/scratch/atlas-before
python -B -X utf8 scripts/verify_scenery.py --atlas --out build/scratch/atlas-after --compare build/scratch/atlas-before
```

每图在正午用跟车视角拍 4 张，傍晚从第一条官方路线的预览起点按首段朝向用第一人称拍 3 张。共 16 组、56 张图、5,520 个运动采样。跟车看道路走向和远景层次，第一人称看窗格、路缘、树冠遮挡与草地衔接。用 `comparison.json` 核对每组运动轨迹，另看原图判断美术效果。固定输入在弯道可能驶上草地，完赛和通行检查另跑 `python -B -X utf8 scripts/map_production.py --checks`。

沿岸、花径与街角另有 20 组局部机位，保留 71 张原图和 3,864 条运动采样。复拍前确认客户端与资源来自同一轮构建，尤其要避免用旧着色器检查新夜灯。

```powershell
python -B -X utf8 scripts/verify_scenery.py --landmarks --out build/scratch/landmarks-before
python -B -X utf8 scripts/verify_scenery.py --landmarks --out build/scratch/landmarks-after --compare build/scratch/landmarks-before
node --test tools/roadside/reservoir.test.mjs tools/roadside/shore.test.mjs tools/roadside/tai-tam-bay.test.mjs
./build/forzero_frame_prepare_check.exe --flights
```

- 大潭笃的 `sunrise` 看白鹭掠过坝顶时的振翅与滑翔，`harbour` 和 `harbour-night` 对照帆、灯塔和水中反光，`bridge` 检查树冠是否挡住坡顶。飞行只读取地图修订、天空、机位与场景时钟，跳转和暂停没有额外的历史状态。旧资源缺少飞行配置时不绘制。
- `lilies` 和 `boat-night` 核对荷叶、船舷和宫灯。小片花丛和弯心视线见 `--atlas` 的 `shunde2-day` 与 `shunde2-late`。武汉的 `stop` 看导览图与站牌是否重叠，`field` 看从行道树后露出的跑道护栏画。伦敦的 `gough-portrait` 和 `gough-night` 看穿过彩旗时的转角视线。
- `dragon` 和 `oar` 从两个方向看广工龙舟，核对船头、船舷和弯道。文山湖的 `swan` 和 `cygnet` 核对亲鸟与雏鸟的水线、轮廓和倒影。浮动网格的 UV 横坐标为 −25，纵坐标整数部分区分运动相位，小数部分给出权重，水纹的高度固定。
- 楼旁导航用 `build/forzero_city_map_check.exe --buildings` 核对接入路径和停车判定。客户端 `--verify-building --map=whut` 从路上打开地图、选择建筑、骑到标记、刹停并验证未确认提示。也跑 `gdut` 和 `zzu`，均用独立存档与采图目录。`--verify-building-scene --map=whut` 在隔离档案导入挡住停靠点的布景，启用后检查换点或取消。
- 大地图用 `--verify-pin --map=bloomsbury` 检查先导航去一个地名，再预览书店，确认后才改道，最后取消。按本节的后台运行要求配置独立存档和采图目录。CTest 的 `city_map` 核对位置和高度、横竖屏筛选、点选与取消，`exploration` 核对到达后能打开附近玩法及缺少路网时不显示失效入口。
- 夜间灯罩、舱窗和灯塔使用实体网格上相同三角面的固定 UV 标记。`nightGlass` 只写入新增表面的两个分量，横坐标为 −24，纵坐标是灯光强度，5 表示缓慢扫动的航标灯。复核日间原色、夜间亮度、雾和水中倒影。

#### 校园街景与室外停靠

在同一台电脑上分两次运行。先在改动前采图，更新客户端和地图资源后复跑。也可在第一条命令中加 `--portable <已解压的客户端目录>` 使用交付包内的程序、着色器和资源，目录下应直接包含 `FORZERO 2.exe` 和 `assets`。每次用新目录，`sources.json` 记录本次程序、着色器、场景与实例文件的摘要。

```powershell
python -B -X utf8 scripts/verify_scenery.py --campus-streets --out build/scratch/campus-before
python -B -X utf8 scripts/verify_scenery.py --campus-streets --out build/scratch/campus-after --compare build/scratch/campus-before
python -B -X utf8 scripts/verify_scenery.py --yuehai-streets --out build/scratch/yuehai-before
python -B -X utf8 scripts/verify_scenery.py --yuehai-streets --out build/scratch/yuehai-after --compare build/scratch/yuehai-before
python -B -X utf8 scripts/verify.py --suite maps venues activities
```

- 校园街景共 14 段，每段采晴天第一人称、雨夜第三人称各 5 张。看武理树冠与白漆树干、郑大钟楼前路缘、广工南门石刻和台阶，再沿南二路公园入口、花丛弯道、河岸、廊下和平台检查视线。对照脚本核对相机、天气、时间和全程轨迹，两次都须连续接地、走在铺装上并到达各自终点。画面仍需逐段查看。
- [深大粤海校区](../tools/map-kit/src/world/maps/campus-plan/YUEHAI.md)另有 8 段。南馆、上湖、文山湖短堤、餐厅步道、汇智楼步道、文山湖南侧和荔香公园执行同样的连续接地检查。杜鹃山脚 `hill-crest` 全速越坡，单独核对每一帧前后轮下方都有路面，间隙均在原车 `contactTravel` 内，不能换层。悬挂短暂卸载的帧也逐帧与基线比较。
- `maps` 组从大地图筛选地点，输入油门和刹车，停稳后打开「下一站」，预览路段、返回并确认新导航。核对预览与导航的距离、停靠位置和发现数。覆盖 11 个观景点、3 个楼旁地点和 10 个代表性服务点，包括竖屏下点选布卢姆斯伯里剧院。
- `python -B -X utf8 scripts/verify.py --suite venues` 单独检查武理 15 个、深大 23 个和伦敦 12 个服务点。用 E 打开并核对店铺，退出后继续检查「下一站」。与 `maps` 合跑时共用的 10 条用例只跑一次。`--full` 包括两组。起点、车型和屏幕尺寸见[实骑用例](../scripts/outdoor_cases.py)。
- 武理 11 个服务点的世界查询返回 `grass`，画面上包括草地和门前的装饰铺砖。实骑从 `paved` 出发，只能在原停靠半径内进入 `grass`，不能穿过后再回到 `paved`。另用 `city_map` 检查圈外草地、缩小半径、普通图钉和停靠圈内临时放置的墙体，均不得触发直达提示。
- `maps` 的 7 条长段覆盖广工中环入口至南二路公园、武理跑道日出和慧苑食堂、深大文山湖餐厅与杜鹃山路口双向，以及从 Queen Square 南北两侧转进 Cosmo Place 到茶摊。`venues` 还从茶摊出发，沿 Old Gloucester Street、Theobalds Road 和 Southampton Row 骑到罗素广场报亭。
- 长段只提供起点、朝向、目的地和预期里程，键盘输入跟随正式导航线。沿途检查路面、碰撞、连续位移和四分点采图。出发预告和实骑里程（含停车余距）与预期值的误差均须小于 2%，实骑与出发预告的误差也须小于 2%。
- `city_map` 用遮挡物验证换点、取消和在备用点重新开图，检查速度、高差和墙体。文山湖餐厅与杜鹃山路口双向检查近邻道路，放置障碍物后不得穿过遮挡，切回普通标记须重新选路。`exploration` 检查没有路网、没有启用对应功能的玩家图和已有导航的情况。客户端窄屏用模拟安全区和 SDL 事件，真机触控、实体手柄、真实窗口与全屏需另验。
- 广工地图回归按[实景调查](../tools/map-kit/src/world/maps/campus-plan/SURVEY.md#广工)复核。南二路公园步道在原 49 条路径后追加，原有 338 条有向边保留编号。临水平台每隔 0.5 米检查铺装、通行与水域，廊柱与花池的底座须落在水侧。
- `python -B -X utf8 scripts/map_production.py --checks` 在独立目录复建后校验工坊路网与复位点。`rejoin-reference.log` 记录 8 张图的复位文件与 104 组参考姿态的精确比对，`native-activities.log` 记录原生客户端逻辑的复位误差。已有资源可单跑 `node tools/activities/export.mjs --check`。

#### 伦敦大学区

```powershell
python -B -X utf8 scripts/verify_scenery.py --university --out build/scratch/university-review
python -B -X utf8 scripts/verify_scenery.py --london-streets --out build/scratch/london-streets-before
# 更新同一修订的美术资源后，保持客户端、输入和天气一致
python -B -X utf8 scripts/verify_scenery.py --london-streets --out build/scratch/london-streets-after --compare build/scratch/london-streets-before
```

每次选一个新目录。39 个起点各骑晴天第一人称和雨晚第三人称，另有 16 组近景和通行检查，包括教堂、广场、大学入口、IOE 东门和西侧两档骑速、Senate House 两条穿廊，共 94 组、286 帧。按[大学区说明](../tools/map-kit/src/world/maps/campus-plan/BLOOMSBURY-CAMPUS.md#大学区连续外景)沿街复看转角、门牌和树冠遮挡。脚本检查运动采样完整、两档骑速都到达高处平台、常速全程接地、两条穿廊都从对侧驶出。仅同地图修订且输入相同时用 `--compare`。p6 到 p7 改了 IOE 地面，p8 增加花园设施碰撞。跨修订的旧帧仅在相同起点、时间、视角和天气下做目视对照。

`--london-streets` 按 13 条走线各骑两次，晴天第一人称和雨晚跟车各采 5 帧，共 130 帧。每 1/60 秒检查铺装、接地与连续位移，末点距目标不超过 3 米。重点查看 Euston Road 站区地绘、Gower Street 过街提示、Torrington Place 自行车道，以及 Tottenham Court Road、Warren Street 和 Store Street 橱窗。沿 [Cosmo Place](../tools/map-kit/src/world/maps/campus-plan/BLOOMSBURY-CAMPUS.md#从-queen-square-拐进-cosmo-place) 往返核对茶杯挑牌的两面，另在地图组的 `outdoor-tea` 检查竖屏停靠和服务卡。比较时逐条核对运动和镜头记录，并确认两组采图时刻与光照设置相同。

`ctest --test-dir build -R "city_map|roadside|playback|workshop" --output-on-failure` 检查 27 个大学区地点的通行与高程、两侧入口高差、楼内封闭、园内设施和跨版本记录隔离。全图导出与赛线复查沿用 `scripts/map_production.py --checks`。后台画面不覆盖真实窗口、全屏切换或移动设备实机触控。

#### 本机地图

常规构建使用内置转换器，玩家导入 JSON 时不需要 Node。修改作者套件中的场景、编辑器或原始自行车网格后，在仓库根目录运行以下命令。首次在 `tools/map-kit` 安装 npm 依赖。仅复验时跳过第一行，专项会检查生成文件是否同步。

```powershell
node tools/map-kit/scripts/native/build-importer.mjs
node tools/map-kit/scripts/build-map-author-kit.mjs
cmake --build build --target forzero_app forzero_map_package_check forzero_friends_check --parallel 8
python -B -X utf8 scripts/verify_map_library.py
python -B -X utf8 scripts/verify_map_dialog.py --visible
python -B -X utf8 scripts/verify_map_dialog.py --visible --large
.\tools\friends\verify.ps1 -SharedMap
.\tools\friends\verify.ps1 -LargeMap -Speed -IsolatedBinary
python -B -X utf8 scripts/verify_library_android.py --friends --picker
```

**容量与迁移**　容量定义在 [作者工具](../tools/map-kit/src/data/map-authoring.js)，随内置转换器生成 [C++ 常量](../src/world/map_limits.hpp)。改动后重建转换器、作者 ZIP 和客户端。下列命令各自创建隔离目录，检查四张压力图的实际导入、赛线、交通和物理预览，再连续安装 1000 个不同修订，检查未使用的缓存释放和索引重开。最后一项耗时较长。索引打开时间不含游戏启动、首次切图与网格生成。各图分别考察不同上限，不代表各项上限可以同时用满。

```powershell
$case = "build/scratch/map-capacity/" + [Guid]::NewGuid().ToString('N')
node tools/map-kit/scripts/verify-capacity.mjs --suite "$case/suite"
build/forzero_map_package_check.exe --capacity "$case/suite" "$case/profile"
build/forzero_map_package_check.exe --catalog tools/map-kit/scripts/fixtures/cycle-crossing-ugc.json "$case/catalog"
ctest --test-dir build -R '^(archive|map_package|friends|story|story_standalone|traffic|package)$' --output-on-failure
```

只复核远坐标时，在项目根目录运行下列命令。样例位于 (63, −63) km，含 129 × 129 网格、约 600 m 标高、33 个落崖区和一条交通路线。检查 Windows 客户端安装、键盘通过两道门、逐字节导出、缩略图首点和重启。旧索引使用 0.1 m 单位，超出范围的路线以 `wide` 标记使用 0.2 m 单位，仅用于缩略图。

```powershell
python -B -X utf8 -c "import sys;sys.path.insert(0,'scripts');from verify_map_library import Report,verify_highland;r=Report();verify_highland(r);sys.exit(r.result())"
```

本机地图库 v2 使用 `maps.json` 索引和 `map-sources/` 原稿。第一次迁移 v1 时保留原字节副本 `maps-v1.json`。索引只存放修订、内容标识和预览等资料。原稿按长度与 CRC 校验，进入地图时再核对规范化内容标识。备份只收索引引用的原稿，恢复到新档案时逐图转换校验。旧客户端不支持 v2 地图库。原协议的玩家地图房不能与新版混用，访客退出后不会安装临时地图。

Windows 专项包含同修订冲突、容量、同版地图重装、备份恢复、地图与剧情、AI、上下层检查门，以及通过游戏菜单安装、导出、旅行、完赛、重启和删除。另用 Chrome 测试导出的编辑副本。地图库专项的文件交换使用测试目录，另测分段传输、不同修订、内容冲突、无效包、长标识、晚加入和退房。Windows 的 verify_map_dialog.py 在独立存档上驱动该游戏进程的系统打开与保存对话框，核对导出字节。-SharedMap 启动两个真实客户端，房主从内置图切换到本机图，访客临时收图、比赛中断线重连，退房回武理。证据在 `build/checks`。Android 专项需要上文模拟器环境，临时打包，在独立模拟器中验证两次启动。--friends 用 ADB 反向端口连接 Windows 房主，--picker 通过系统 DocumentsUI 导入再导出，证据在 `build/acceptance`。更换旧版作者包后先重建 ZIP。

**自制地图试骑**　Windows 源码版已恢复资源并安装 Node.js 22.15+ 后，运行以下命令。首次构建作者套件需在 `tools/map-kit` 运行 `npm ci`。命令行试骑可直接用源码，不需要 npm 依赖。

```powershell
cmake --build build --target forzero_app forzero_map_package_check --parallel 6
node tools/map-kit/scripts/build-map-author-kit.mjs
python -B -X utf8 scripts/verify_map_preview.py
```

验收解压作者包，用独立入口运行六张图，检查运动、桥层、复位、危险区、全屏、组合资产、长标识和错配拒绝。日志、运动轨迹和截图在 `build/acceptance` 的本轮目录。日常制作见[试骑说明](../tools/map-kit/README.md)。生成的 FZMS v5 与 FZWQ v4 用于本机预览和安装，以完整 ID、修订、边界和物理文件校验值配对。普通地图沿用原来的格式和打包清单。

```powershell
python -X utf8 scripts/prepare_content.py --check
python -X utf8 scripts/bake_content.py --map yuehai
python -X utf8 scripts/bake_content.py --check
ctest --test-dir build -R 'baked_scenes|map_package|style|font|paint' --output-on-failure
& .\build\forzero_asset_probe.exe font
& .\build\forzero_asset_probe.exe garage
& .\build\forzero_asset_probe.exe shunde2
```

修改地图或车漆源数据后须重烘并整包校验；需要直接读未烘焙旧场景时传 `--mesh=assets/maps/yuehai/scene.fzmesh --map=yuehai`。`forzero_asset_probe` 的显卡本地与非本地占用在统一内存设备上不可直接相加。

### 复现长帧与切图

先用只读摘要查看最新性能报告、运动测速与资产体积：

```powershell
python -X utf8 scripts/perf_summary.py
python -X utf8 scripts/perf_summary.py --limit 3 --run p1222-final
```

```powershell
python -X utf8 scripts/verify.py --suite performance
python -X utf8 scripts/measure_performance.py --name ride-low --adapter low --repeat 3 --cases ride maps yuehai bloomsbury
python -X utf8 scripts/measure_performance.py --name rush-night --adapter low --repeat 3 --cases yuehai zzu --traffic-density 3 --weather heavy --time 20:00
python -X utf8 scripts/measure_performance.py --name avenue-night --adapter low --repeat 3 --cases avenue --traffic-density 3 --weather heavy --time 20:00
python -X utf8 scripts/measure_performance.py --name revisit-high --adapter high --repeat 1 --loops 12 --cases maps
python -X utf8 scripts/measure_performance.py --build build/before --name old-low --adapter low --repeat 3 --cases ride maps
python -X utf8 scripts/compare_performance.py build/performance/old-low build/performance/ride-low --cases ride maps --out build/metrics.json
python -X utf8 scripts/measure_performance.py --build build/before --name old-day --adapter high --repeat 1 --capture --cases ride yuehai bloomsbury
python -X utf8 scripts/measure_performance.py --build build --name new-day --adapter high --repeat 1 --capture --cases ride yuehai bloomsbury
python -X utf8 scripts/compare_frames.py build/performance/old-day build/performance/new-day --out build/rgb.json --motion-out build/motion.json --exact
```

- 对照目录 `build/before` 须事先完整保存改动前的程序、动态库、着色器、`assets` 与 `baselines`，各批使用新名字。结果写入 `build/performance/<名称>/`。测速默认离屏，测真实呈现时给 `measure_performance.py` 或 `measure_motion.py` 加 `--visible`。前后两批必须使用相同呈现模式，旧客户端不支持后台参数时须单独留档。
- 截图、逐阶段 GPU 等待与正式计时分开跑。首访可能命中系统文件缓存，首帧提交不衡量面板显示延迟。`compare_frames.py` 需要 Pillow，无运动记录的截图去掉 `--motion-out`。
- 单图脚本沿用 `--weather rain` 表示小雨，大雨用 `--weather heavy`（客户端 `--sky=rain`）。`--traffic-density 0/1/2/3` 依次选择关闭、稀疏、标准、高密度。显式指定时，测速与 `--capture` 都使用相同的自由骑行种子，并核对实际密度和生成数量。生成数量包含镜头外的交通。省略时沿用原来的测速和采图默认设置，两者的车流可能不同。固定用例 `ride` 和 `maps` 不接受这些覆盖参数。
- `measure_performance.py` 去除前 120 帧，平均值、P95、P99 取逐帧间隔（ms）。每次的 1% Low 为 1000 除以最慢 1% 帧的平均间隔，帧数向上取整。正式对照同卡同设置交替运行三次，分别取中位数。报告分别记录客户端和着色器摘要，避免同一批混入另一套着色器。旧报告可由原始日志补算 1% Low。
- `--quality economy|standard|clear|ultra` 固定画质，省略时仍为清晰。极致档对照可分别用 `--quality ultra --cases avenue --time 12:00 --traffic-density 3` 与 `--quality ultra --cases yuehai --weather heavy --time 20:00 --traffic-density 3`。分段诊断的 `shadow_ms` 计阴影图生成，场景着色器内的阴影采样归主场景。
- `avenue` 从武理长直道的首段取起点和朝向，使用自由骑行输入，持续加速并请求冲刺，共 1,221 帧。可同时指定天气、时刻和车流。输入文件随日志保存。原有 `ride` 仍覆盖晴天骑行和手机操作。
- `fast` 单独统计水平速度达到 40 km/h 的样本。按相邻两帧的水平位移和相差的两个 120 Hz 模拟步计算速度，统计耗时仍用实测帧间隔。全程统计包含停车和暂停。先看 `fast.wall.count` 判断高速片段长度，没有高速样本时不输出这组指标。`over_60hz` 和 `over_30hz` 分别计数超过 16⅔ ms 和 33⅓ ms 的帧。对照脚本从原始日志重算，核对非换图场景的逐帧模拟步和水平轨迹，有差异就拒绝比较。

### 大潭黄昏与时域输出

首条命令在旧构建仍可用时运行。新版对照需要从同一份地图和输入开始，输出目录须不存在。正午单独采样，黄昏连续推进时间并另跑回望。检查混合水位样例的反射平面、平均风与阵风、雾天可见度及连续十帧亮度记录。

```powershell
python -B -X utf8 scripts/verify_dusk.py --build build --out build/scratch/dusk-before --legacy
python -B -X utf8 scripts/verify_dusk.py --build build --out build/scratch/dusk-after --reference build/scratch/dusk-before
python -B -X utf8 scripts/verify_gpu.py
python -B -X utf8 scripts/measure_performance.py --name temporal-check --build build --adapter low --repeat 1 --cases avenue yuehai --traffic-density 3 --weather heavy --time 20:00 --capture --temporal --motion-filter
```

迁移对照使用同一版光照、反射平面和路面材质，启用 `scripts/compare_frames.py` 的 `--exact`。更换美术后单列 RGB 差异，仍要求运动一致。玩家缓存另见[验证方法](LIGHTING_REFERENCE.md#v2-玩家地图渐进计算)。

转动视角时的水面倒影用以下命令复测，每次换一个输出目录。客户端和着色器须来自同一次构建。

```powershell
python -B -X utf8 scripts/verify_water_turn.py --build build --out build/scratch/water-turn
```

大潭笃港湾第一人称右转，清晰档 960 × 540，连续采集 26 帧。检查 `report.json` 的红帆和倒影横坐标，二者相邻帧横向位移的差值应不超过 4 像素。该容差仅用于此机位和画质，给波纹和岸边遮挡留出余量。样本须同时覆盖重画与复用，至少三分之一帧复用。另看粤海文山湖和广工龙舟附近转弯时的近岸、画面边缘与倒影，混合水位用上面的 `verify_dusk.py` 检查。

### Android 骑行报告与热状态

在画质设置中导出骑行 CSV，使用 `python -B -X utf8 scripts/ride_report.py <报告路径> --split-thermal`。Android 按每个采样区间结束时的系统热状态填入已有的 `thermal` 列，读不到时留空。此选项在热状态变化或缺失时拆组，默认仍按连续骑行段与画质设置汇总。`worst_ms` 是组内最长帧间隔，`max_sample_p95_ms` 是各采样区间 P95 的最大值，不能据此推算整段 P95。iOS 与 Android 的热等级定义不同，按平台分别解读。

### 极致雨夜持续负载

在独立存档目录中运行 Windows 离屏客户端，或使用已构建的增强版 x86_64 APK 在一次性模拟器中复测。

```powershell
& '.\build\FORZERO 2.exe' --headless --no-audio --map=yuehai --endurance-seconds=180 --quality=ultra --width=1600 --height=900 --render-scale=100 --fps-limit=120 --low-power --sky=rain --time=20:00 --sky-lighting --surface-response --motion-filter --temporal --place-dressing --transfer-lighting --fsr=off --no-frame-generation
python -B -X utf8 tools/fsr31/android/verify.py --ultra-soak 180
```

按分钟核对 `[RIDE]` 里的距离、跳帧、P50、P95、P99、最大帧间隔及内存。结束行确认生效的天气、画质和分辨率。耐久驾驶使用官方路线，不套用车流 3 的脚本基线。Android 另记 [PowerManager 热状态](https://developer.android.com/reference/android/os/PowerManager#getCurrentThermalStatus())，0 到 6 表示从无热限制到即将关机，`unknown` 表示无法读取。模拟器只能验采样和回归。真机需记录机型、供电、环境温度和刷新率，建议在相同路线延长至 30 分钟，结合热状态与帧间隔判断持续负载影响。热状态本身不能给出 GPU 频率。

若需定位慢帧，另跑一趟，追加 `--perf-frames --warmup-frames=120` 并保存完整日志。运行 `python -B -X utf8 scripts/render_hotspots.py <单趟日志路径>`。在 `all_speeds` 中先取预热后所有帧里最慢的 1%，再按远影、反射和光场是否刷新分组。`tail_shadow_reflection` 是最慢帧中同时刷新远影和反射的帧数。它只能说明两项刷新与长帧的重合情况。单独开启 `--profile-gpu=stages` 可检查包含同步等待的分段耗时，不能与普通计时直接混用。按现实时间运行的耐久路线每趟帧数可能不同，分别分析。

极致远影在反射刷新且缓存中心移出 9.5 米后，可在本帧最后一次读取后预绘静态物体，下个室外帧补齐其余投射物。两帧都记为有远影绘制，比较时同时看单帧阴影三角形峰值和 P99。缓存失效、光照变化或超出 10 米范围时，先完整重画。反射按水面四边形裁到视口后再加波纹和过滤余量。独立 GPU 样例 `gpu_shadow` 核对缓存边界和取消，`gpu_caster` 跨两次提交回读遮挡深度，`gpu_reflection` 核对视口边缘。客户端在同一路线连续采集预绘前后画面和运动轨迹，检查岸边、水面和远景。

### 伦敦雨夜与大潭连续骑行

大潭按游戏时间从 12:00 推进至 18:04，检查时间单调、接地、骑行距离、弯道速度和连续帧。伦敦核对铺装、雨水、制动、交通、转向和声音。首轮留档时运行同一脚本并去掉引用旧目录的参数，后续使用新目录。伦敦的 `--reference` 用同一尾灯设置加旧材质着色器，严格核对关闭效果、仅天空与干燥画面。`--lamp-reference` 使用旧客户端完整采样，单列尾灯红通道与后方路面差异。两组均核对运动、积水和声音。已有证据可用 `--analyze-only` 复核。

```powershell
python -B -X utf8 scripts/verify_dusk.py --cycle --build build --out build/scratch/dusk-cycle --reference build/scratch/r6-rain/day-before
python -B -X utf8 scripts/verify_rain.py --build build --out build/scratch/london-wet --reference build/scratch/r6-rain/isolated --lamp-reference build/scratch/r6-rain/london-before
python -B -X utf8 scripts/verify_transfer_revisit.py --build build --out build/scratch/transfer-revisit
```

### 雨后、跟车与三维车库

用未占用的输出目录。`verify_drying.py` 用地图内积水和铺装定位，停车后短按制动，防止长按触发倒车。检查完整雨锋的 16,320 个固定步和 15 张画面。可加 `--reference 旧版输出目录` 对照引入积水收缩之前的版本，要求运动与天气一致、满湿和干燥帧不变、排水阶段可见变化。跟车单独采样，起点参数来自交通路径，坐标和朝向只传给脚本。检查制动、速度、转弯、交通和碰撞。人工复核前车朝向和路线，声音记录的最近车辆可能切换。

```powershell
python -B -X utf8 scripts/verify_drying.py --build build --out build/scratch/london-drain
python -B -X utf8 scripts/verify_rain.py --build build --out build/scratch/london-follow --follow-start=140.909,211.346,0.973985
python -B -X utf8 scripts/verify_transfer_revisit.py --attached --build build --out build/scratch/light-copy
python -B -X utf8 scripts/verify.py --suite garage
```

车库后台验收检查自行车和越野摩托的横竖屏、换装、旋转、保存、取消、试穿和实骑。查看 `style` 和 `trail-assembly` 的换色及上路截图，复核轮缘、涂装、配件与按钮位置。`--verify-assembly --map=bloomsbury` 还在自由骑行切换 25 齿和 21 齿，检查 F3 练习和 Z 倒回后的齿比与退出状态。真实全屏、硬件手柄、触屏和移动设备内存另验。

### R6 综合验收

Windows 上可用 `python -B -X utf8 scripts/verify.py --suite renderer-window --visible` 集中补验窗口。仅在用户明确要求显示游戏时使用。测试会短暂占用桌面，使用独立存档，依次检查普通关闭及五种存档、最小化恢复、窗口骑行、SDL 虚拟手柄、全屏骑行与全屏摩托装配，以及实际呈现时的骑行、换图和检查门复用。虚拟手柄无法测量硬件延迟。实际窗口脚本从图形 API 取得的提交间隔也不能替代屏幕光学延迟。

```powershell
python -B -X utf8 scripts/verify_gpu.py
python -B -X utf8 scripts/verify.py --suite core
python -B -X utf8 scripts/verify_motion_filters.py --cross-map --name motion-cross-check
python -B -X utf8 scripts/verify_transfer_cut.py --build build --out build/scratch/light-cut-check
python -B -X utf8 scripts/verify_storefront.py --build build --out build/scratch/shop-check
```

V6 跨图检查在大潭静止和运动、伦敦雨夜、粤海及玩家图上运行。正常 FXAA 画面检查观感。额外两组 `--fxaa=off` 只隔离时域混合，用诊断画面的运动、重新露出和深度拒绝三种标记逐像素核对，拒绝区需与当前帧一致，允许区要有实际混合。四条运动路线都要达到 40 km/h，所有开关与基线逐步对齐。`--analyze-only` 可复核已有采集。橱窗对照可加 `--reference-build 旧客户端目录`，仅适用于新增陈列层之前的同材质版本。

长测沿用下方八图命令，把客户端设为 `--map-loops=20`，校验命令加 `--rounds 20`。默认仍严格要求 10 轮。`rounds_8_10` 始终表示第 8–10 轮，`last_three` 是实际末三轮。不同长度禁止直接传入同一个 `--baseline` 对比。

连续切图请分别保留两版的完整标准输出，再用 `scripts/verify_map_memory.py 新日志 --baseline 旧日志` 校验 90 站顺序、帧数、各图静态资源与 356 个阶段记录。`visits` 按轮列出每轮末次顺德的工作集和私有提交量。首轮包含预热，另比较第 2–4 轮和第 8–10 轮中位数。`peak_ws` 是进程工作集高水位，`peak_commit` 是阶段日志里的进程提交峰值，勿当作显存占用。

仓库外复建会检查实际通过的测试名，并单独构建[示例应用](ENGINE.md#独立-gpu-扩展)。先完成独立验证，再用正式客户端运行组合开关、切图和设备重建。GPU 计时与采图、模拟器、其他构建分开。脚本输入采样从本帧首个控制输入被读取时开始，到渲染返回为止。报告整段和高速的 P50、P95、P99。只有未采图、未启用分段等待的离屏数据适合观察提交延迟，硬件输入、屏幕呈现和触控延迟另验。旧版日志缺这一列时不补零。

```powershell
python -B -X utf8 scripts/verify_gpu.py
cmake --build build --parallel 6
python -B -X utf8 scripts/verify.py --suite core performance
& 'build/FORZERO 2.exe' --verify-three-maps --ride-frames=90 --low-power --headless --no-audio --save-dir=build/scratch/r6-recovery --width=960 --height=540 --sky-lighting --transfer-lighting --motion-filter --temporal --surface-response --place-dressing
& 'build/FORZERO 2.exe' --verify-eight-maps --map-loops=10 --low-power --ride-frames=90 --headless --no-audio --save-dir=build/scratch/r6-revisit --width=960 --height=540 --weather=rain --transfer-lighting --sky-lighting --surface-response > build/scratch/r6-revisit.log
python -B -X utf8 scripts/verify_map_memory.py build/scratch/r6-revisit.log
python -B -X utf8 scripts/measure_performance.py --name r6-speed --baseline-build build/scratch/r5/ship --build build --adapter low --repeat 3 --cases yuehai --traffic-density 3 --weather heavy --time 20:00
python -B -X utf8 scripts/compare_performance.py build/performance/r6-speed-baseline build/performance/r6-speed
```

十轮共 90 站。首图已载入，后续 89 次分别记录载入前、解码后、上传重叠和退役后四组数值。若跳站、缺帧、阶段缺项、重访静态资源量变化则失败。可传 `--baseline` 读取没有阶段数据的旧报告，基线也须完整。DXGI 显存数据缺失时标为不可用，不能与进程工作集相加。过程完整不代表内存增长已消除。

### 武理清晨实骑对照

在仓库根运行。输出目录须不存在。切换版本时一并保留对应的内容包、程序和着色器，按顺序采集。

```powershell
python -B -X utf8 scripts/verify_morning.py --build build --out build/scratch/morning-before
python -B -X utf8 scripts/verify_morning.py --build build --out build/scratch/morning-after --reference build/scratch/morning-before
```

同画面迁移在第二条末尾加 `--exact`。美术对照保留 RGB 差异，仍逐条核对运动。07:45 从智园宿舍出发，第三人称开启场所布景，第一人称使用默认布景设置。查看两组入口远近帧和第三人称第 770–800 步连续帧，核对树荫、车身与骑手，结合 `motion.jsonl` 复查停车、轮胎接触及悬架卸载。采图不计时。另开进程使用刚生成的同一份输入测耗时，按趟更换存档和日志路径。

```powershell
& 'build/FORZERO 2.exe' --headless --low-power --no-audio --map=whut --time=07:45 --place-dressing --script-start=-852,79.37,0.17 --script-inputs=build/scratch/morning-before/ride.jsonl --exit-after-frames=600 --quality=clear --render-scale=100 --width=1600 --height=900 --present-mode=immediate --perf-frames --warmup-frames=120 --save-dir=build/scratch/morning-time-1 *> build/scratch/morning-time-1.log
```

### 渲染器交替对照与分段诊断

先跑[独立扩展和设备重建](ENGINE.md#独立-gpu-扩展)。以下命令使用已保存的原版目录，复跑时换用新批次名称。以 R2 第一批为对照时将基线目录换成 `build/performance/renderer-r2b-client`。对比内存时先预热，再用同级目录和相同数据路径复核峰值、末帧工作集及私有提交。

~~~powershell
python -B -X utf8 scripts/measure_performance.py --name renderer-ab --baseline-build build/performance/renderer-r0/client --adapter low --repeat 3 --cases avenue yuehai --traffic-density 3 --weather heavy --time 20:00
python -B -X utf8 scripts/compare_performance.py build/performance/renderer-ab-baseline build/performance/renderer-ab --out build/performance/renderer-ab/comparison.json
python -B -X utf8 scripts/render_hotspots.py "build/performance/renderer-ab/yuehai-low-off-*.log"
python -B -X utf8 scripts/measure_performance.py --name renderer-ao --adapter low --repeat 1 --cases avenue --traffic-density 3 --weather heavy --time 20:00 --gpu stages-ao
python -B -X utf8 scripts/render_hotspots.py "build/performance/renderer-ao/avenue-low-stages-ao-*.log"
~~~

本机复测 R3b 第一批和第二批时，用同级目录分别保存两版可执行文件、动态库、着色器和清单，复用根目录的同一份内容。以下名称只用于新一轮复测，目录已有结果时换名。对照存档只在本机提供。

~~~powershell
$base = "build/scratch/r3-main/shared"
$client = "build/scratch/r3b-world/final"
python -B -X utf8 scripts/measure_performance.py --name check-r3-ride --baseline-build $base --build $client --adapter low --repeat 3 --cases avenue yuehai --traffic-density 3 --weather heavy --time 20:00
python -B -X utf8 scripts/compare_performance.py build/performance/check-r3-ride-baseline build/performance/check-r3-ride --out build/performance/check-r3-ride/comparison.json
python -B -X utf8 scripts/measure_performance.py --name check-r3-maps --baseline-build $base --build $client --adapter low --repeat 2 --cases maps --loops 24
python -B -X utf8 scripts/compare_performance.py build/performance/check-r3-maps-baseline build/performance/check-r3-maps --out build/performance/check-r3-maps/comparison.json
python -B -X utf8 scripts/measure_performance.py --name check-r3-long --build $client --adapter low --repeat 1 --cases maps --loops 60
python -B -X utf8 scripts/measure_performance.py --name check-r3-mirror --build $client --adapter low --repeat 2 --gpu stages --cases yuehai --traffic-density 3 --weather heavy --time 20:00
python -B -X utf8 scripts/render_hotspots.py "build/performance/check-r3-mirror/yuehai-low-stages-*.log"
~~~

- `--baseline-build` 用两份独立客户端逐用例成对运行，奇数轮原版先跑，偶数轮新版先跑。两侧分别写报告，`-baseline` 是原版。比较器核对逐帧轨迹、设备、阴影缓存和新报告的计划趟数，拒绝分段等待、采图报告和未跑完的用例。原版和新版要使用同一批地图及脚本输入。为平衡三轮对照的起跑顺序，可另取新名称，对调两份客户端再跑三轮。按报告的可执行文件摘要合并同一版数据，第二批的 `-baseline` 对应新版。
- `--gpu stages` 记录合并的 SSAO 等待，`--gpu stages-ao` 在原始生成与双边滤波之间额外提交并等待。分项包含提交、排队和同步，不能当作硬件时间戳。用同一轨迹的 `off`、`stages`、`stages-ao` 观察探针对整帧的影响，正式比较只用 `off`。
- [热点分析](../scripts/render_hotspots.py) 按单一设备、用例与测量模式汇总，列出高速最慢 1% 帧与远阴影、反射刷新的重合次数。`aligned_fast_tail` 按同一帧号汇集各趟间隔，按其中位数选出高速最慢 1% 并列出每趟原值。`refresh_runs` 按同一帧号统计各趟远影、光场、反射刷新次数，避免某一趟的偶发停顿掩盖反复出现的慢帧。`reflection_neighbor_delta_ms` 逐趟计算高速反射帧与前后两帧内高速非反射帧的间隔中位数之差，再取中位数。双方均排除光场和远影刷新。该排序和邻帧差只用于定位。
- R3b 新日志的 `reflect_draws` 与 `reflect_tris` 统计反射几何，含标牌、不含天空。`reflected_sign_faces` 只计反射中的标牌面数。普通计时下 `reflect_ms` 为零。分段诊断下 `reflect_ms` 的汇总包含未刷新的帧，`fast_refresh_reflect_ms` 只取高速且实际刷新的帧。旧日志仅有汇总时无法回推单帧提交量。分段探针对照时，分别指定 `--build $base` 和 `--build $client`，每次使用新名称。
- 连续切图将每次提交块数、上传推进次数和实际分配页数分别统计。页数用 `staging / page_bytes` 计算，同一个分配可重复提交。比较首访、中段、末段的安装后工作集和私有提交，并单列每趟峰值。无报告的历史日志无法核对客户端摘要和采图状态，只供排查。

### 大坝连续骑行

```powershell
python -X utf8 scripts/measure_motion.py --name after-low --adapter low --quality clear,standard
python -X utf8 scripts/measure_motion.py --name after-high --adapter high --quality clear
python -X utf8 scripts/measure_motion.py --name dusk-stage --time=18:00 --weather=day --gpu=stages --repeat 1
python -X utf8 scripts/measure_lighting.py --map shunde
& '.\build\FORZERO 2.exe' --endurance-seconds=1801 --present-mode=immediate --low-power --width=1600 --height=900 --quality=auto --sky=changing --wind=2,0 --gusts --day-minutes=6 --time=12:00 --map=tai-tam-tuk --no-audio
```

正式比较取同设备同档位三次运行中位数；改动前客户端另存于独立目录并传 `--build <目录>`（未分档旧版选 `--quality legacy`），严禁将当前程序标作旧版。`--gpu=stages` 会引入额外同步，仅用于定位开销。

```powershell
node tools/render/compare-edges.mjs
node tools/render/compare-edges.mjs --levels --name=fxaa-review
python -B -X utf8 scripts/measure_motion.py --name fxaa-time --fxaa all --quality clear --weather day --width 960 --height 540 --repeat 3
python -X utf8 scripts/record_ride.py
```

边缘对照需要 Node.js（可传 `--previous=<旧 fxaa.frag.spv>` 做同引擎对照），不依赖一代。`record_ride.py` 需要支持 H.264/AAC 的 FFmpeg（PATH 或 `--ffmpeg`），输出至 `build/ride-film`，录制速度不能作为实时性能。

抗锯齿分档对照用 `--fxaa=off|low|medium|high|ultra` 固定其他细项，和手动调档一样会切到自定义。脚本在固定骑行输入时加 `--isolate-script-input` 隔离外部按键、指针和手柄事件。核对退出日志的 `fxaaQuality`。`--levels` 在 `build/scratch/<名称>/` 保存六组场景的 100% 和 75% 画面、运动记录与误差报告。参照图按双倍宽高渲染并旁路最终滤波，逐帧检查同一路段的相机与骑手轨迹。边缘及帧间亮度均方根误差越低越接近参照，但也会受遮挡与光照影响。另看实际骑行的标线、轮辐、护栏与窗格，单独复测时域稳定和运动细节过滤。测速不采图，分阶段的 `fxaa` 计时还含仪表绘制与提交等待。

### 同步骑行画面对照

使用同一份二代客户端，分别以均衡档和清晰档运行同一组输入。逐帧核对位置、机位与朝向，在第 120、360、720 步保留两份原图。采集不依赖浏览器，检查离线画廊需要 Node.js 和 Chrome。

```powershell
python -B -X utf8 scripts/motion_report.py --capture --lighting --out build/scratch/native-scenes-01
node tools/render/check-report.mjs build/scratch/native-scenes-01
```

结果见本次目录的 `index.html` 和 `report.json`。采集使用新目录。可用 `--maps tai-tam-tuk bloomsbury` 缩小范围，省略 `--lighting` 只跑晴雨。已有采集时沿用 `--out`，去掉 `--capture` 即可重建离线画廊。可加 `--film` 附上已有实录，或 `--bundle` 生成归档。性能数据仍由独立的测速入口采集。

## 同游与作品实骑

以下命令在 Windows 后台运行。双客户端使用本机回环网络和隔离存档。先让房主与访客使用不同的本地车流设置，比较两端实际生成的车辆、路线和施工分配，再检查集合、断线重连和房主关闭车流。碰撞与留存由同一交通求解器的测试逐步对照。实体局域网仍需在两台设备分别验证同游与竞赛。

```powershell
./tools/friends/verify.ps1 -Cruise
./tools/friends/verify.ps1 -Cruise -SameMap
./build/forzero_free_traffic_check.exe --shared-map whut bloomsbury gdut shunde shunde2 tai-tam-tuk yuehai zzu
ctest --test-dir build -R '^(friends|free_traffic|traffic|traffic_objects|barrier|activities|package|story|story_standalone|story_economy)$' --output-on-failure
& './build/FORZERO 2.exe' --headless --no-audio --map=whut --verify-story-economy --save-dir=build/scratch/story-ride/saves --capture-dir=build/scratch/story-ride/shots
```

[驾驶与配装](RIDE_PAIRS.md)和[武理两条路线](EXPLORATION.md)分别保留实骑方法与测量结果。[作品经济与作者调试](CAREER_STORIES.md)共用骑行社示例，检查五笔收支、装车实骑、退出恢复、写入失败、进度隔离和分段重试。
