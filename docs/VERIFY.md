# 构建、检查与本地交付

所有命令从二代源码根目录执行。构建依赖见 [README](../README.md)。部分非地图资产导出和跨代对照仍需一代工程。不要把私人存档、测试房间邀请、截图目录、调试包、缓存或签名材料纳入发行包。

## 本地 Beta 版本

版本与构建号只在根目录 [version.json](../version.json) 维护（产品名 `FORZERO 2`，包名前缀 `FORZERO-2-v<版本号>`）。升级 Android 时须保留原签名。

玩家能感受到的改动先写入[更新日志](../CHANGELOG.md)的「未发布」，简述改了什么、在哪里试。交付时对照实际包，把已包含的条目移到对应版本下，注明日期和构建号。各平台测试条件、结果与待验项写入 [Beta 记录](../plans/BETA.md)。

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

- `quick_check.py` 是秒级提交前护栏（版本化钩子见 `.githooks/pre-commit`）；`verify.py` 的全部验收组见 [scripts/verify.py](../scripts/verify.py) 的 `SUITES`（含[摩托车自由组装复验](TRAIL_WORKSHOP.md#复验)），自动优先 `pwsh` 并在缺失时回退系统 `powershell`。
- 报告位于 `build/acceptance/<UTC>/summary.json`，定位失败直接复用其中命令；复验自建路线时以日志里的 `Save root` 定位测试档案。`--simulate-cutout` 仅在界面检查生效；SDL 虚拟手柄不能替代真实扳机行程与真人手感。
- **采图与归档**：任务收尾运行 `python -B scripts/storage_gc.py` 预览分级回收（默认预算 4 GiB、先保报告清重型 `.bmp`/拷贝件、再按 LRU 淘汰，自动跳过 `.active.lock` 活跃锁与含 `saves/` 的目录），确认后加 `--apply`；`deliver.py` 全量打包成功后也会自动执行。未登记的顶层目录仅告警不静默删除，确需清理加 `--prune-unknown`。兼容轮换仍可运行 `python -B scripts/capture_retention.py`（加 `--apply` 执行）。临时实验统一写入 `build/scratch/<主题>/`；新 `.keep` 优先使用 JSON（`{"reason": "说明", "expires": "YYYY-MM-DD", "keep_blobs": false}`），`build/scratch/` 下 `keep_blobs: false` 会一并瘦身临时 `.apk`/`.zip`，`keep_blobs: true` 超 500 MiB 会告警；旧空 `.keep` 默认全保、需瘦身时显式传 `--slim-legacy-keep`。长期截图归档须按项目相对路径无损 ZIP 并逐文件校验、记录恢复方法后再删原件。

## 赛局车流

武理「南湖赶早八」使用隔离存档，经 SDL 选择正式赛线、加速、转向、通过第二道门并重试。运行方法、不同走线和回放边界见[动态交通与驾驶策略](TRAFFIC.md)。

```powershell
python -B scripts/verify_race_traffic.py --repeat 3 --capture
python -B scripts/verify_race_traffic.py --cases station-right clear-right station-pass early-brake yield merge
python -B scripts/verify_race_traffic.py --cases draw turn turn-late cross-clear left-pass inbound inbound-left wide wide-right wide-brake meet meet-late
```

## 音效和音乐

```powershell
cmake --build build --target forzero_app forzero_audio_check forzero_music_check forzero_profile_check --parallel 6
ctest --test-dir build -R '^(ride_audio|profile|music_stream)$' --output-on-failure
node tools/audio-reference/check.mjs
$env:SDL_AUDIO_DRIVER = 'dummy'
& '.\build\FORZERO 2.exe' --verify-storage --width=480 --height=900 --simulate-cutout --low-power --present-mode=immediate --save-dir=build/scratch/audio-check/save --capture-dir=build/scratch/audio-check/frames
Remove-Item Env:SDL_AUDIO_DRIVER
```

在独立终端运行。手机检查使用随游戏附带的 MP3 做导入夹具，覆盖触控、搜索、歌单、队列、迷你控制、WAV 与档案备份恢复。改为 1280×720 可复核横屏。dummy 验证设备队列和界面，不会从扬声器播放。需要听感时使用[脚本采集](../assets/ride-audio/README.md)，在 `--capture-ride` 基础上可选 `--capture-traffic` 和 `--capture-music=menu`、`--capture-music=ride`、`--capture-music=race` 之一。缺省采集仅音效。输出 `stereo.f32` 为 48 kHz 左右交错浮点，`ride.f32` 是单声道折叠，`sound.csv` 记录相机附近的声场输入。试听导出不额外放大。

外部音频共存需另测。先播放本地播客或音乐，再进游戏，检查自动配乐让行、车声可听、手动播放优先，切后台或全局静音后检查进度与恢复。Android 在打开输出前检查，iOS 使用系统混音类别，Windows 在开始与回到前台时检查。不要把注入标记的单元测试或模拟触控记为真机通过。

## 骑行物理

```powershell
python -X utf8 scripts/verify.py --build --suite core
.\build\forzero_drive_check.exe --self-test
python -B -X utf8 scripts/verify_ride_physics.py
python -X utf8 scripts/verify.py --suite launch rides
```

- `drive` 逐帧核对 10 组共 4,970 步，数值误差上限为 `1e-11`。唯一的现行记录为 `content/references.zip` 中的 `build/drive-physics.json`，包含来源、初态、控制输入和预期。执行 `python -B scripts/prepare_content.py` 可恢复缺失文件。这份记录使用二代车辆物理。官方路线由 `official_ride` 检查两种车的过门顺序、完赛、成绩和重试。
- `world_queries` 独立核对地图高度、坡度、路面、桥面和障碍。单跑用 `ctest --test-dir build -R '^world_queries$' --output-on-failure`。底层命令 `build/forzero_replay.exe --verify-queries --self-test` 只需要参数、地图和四份查询记录。一代驾驶输入和逐帧轨迹不参与验收。
- `--self-test` 不依赖驾驶记录。自行车与摩托车分别测试正反坡、带速冲坡后回落、坡上制动、倒车、侧滑、转体、反打、落地与恢复。另测五种接触材质、台阶及斜撞冷却。大潭采石场的 `roadside` 从原中心线每隔 1 厘米查通道净空，同时检查 124.6% 横坡的低速侧滑和高速通过。
- 雨天对照使用游戏天气预设。自测在三档操控下分别以自行车 14 m/s、摩托车 20 m/s 进入平弯，保持四成转向、两成刹车半秒，比较晴天、小雨、大雨、大雨减速两成入弯和小雨经过积水的抓地负载峰值。动态晴雨另测雨停后恢复。车库的雨地抓地和刹停按小雨计算。
- Windows 实景脚本使用专业档。从大潭 `(-186, -62)` 同一处约 119% 的草坡分别朝上、朝下松开操作，在坝面检查摩托车带刹入弯后反打、甩过 90° 后仍能横滑。在 `--sky=clear|showers|rain` 下重复约 70 km/h 入弯，检查第 330 至 390 步的 `gripLoad` 和 `puddleDepth`。检查报告目录里的连续画面、`controls.jsonl` 和 `motion.jsonl`。复查时可用报告内的命令换到新采图目录。只有 `--script-inputs` 可以搭配 `--script-mode=standard|advanced|pro` 和 `--script-start=x,z,heading`，朝向用弧度。脚本不加载个人档案。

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
python -X utf8 scripts/emulator_suite.py --prepare --full
python -X utf8 scripts/emulator_suite.py --endurance-seconds=1801
```

先构建 Windows 客户端与 Android 工具链，需硬件虚拟化与 Vulkan。结果位于 `build-emulator/suite-*/summary.json`；手动指定已运行模拟器用 `scripts/verify_emulator.py`（`--port`、`--serial`）。跨进程联机经 ADB 反向端口，不衡量无线网络；系统文件选择器、ROM 限制、发热与听感须在真机复核。

## 性能与影像

### 远处建筑闪烁

先运行 `build/forzero_frame_prepare_check.exe --projection` 验证通用深度排序和距离还原，再从游戏入口连续采集武理「佰港城夜归」。需要 Pillow。检查每扇窗与窗框的对比度及相邻帧变化，结果写入 `build/scratch/scene-depth-*/report.json`。两条命令按可用显卡选择，实际设备见各场景的 `capture.log`。定位与数据见[渲染对照](RENDER_PROBES.md#专题二远景与实骑)。

```powershell
python -B -X utf8 scripts/verify_scene_depth.py
python -B -X utf8 scripts/verify_scene_depth.py --low-power
```

### 地图与资源

**官方地图重建**　Windows 完成常规构建后，可在二代仓库独立复验八张官方图。日常制图直接用下方作者套件。工程重建使用 Node.js 22.15+。首次需要为路牌安装指定版本的画布库，Windows 对照环境使用微软雅黑，字体或栅格器不同会影响像素摘要。

```powershell
npm.cmd install --prefix build/roadside --no-audit --no-fund --no-save "@napi-rs/canvas@1.2.1"
cmake --build build --target forzero_bake forzero_asset_probe forzero_scenes --parallel 6
python -B -X utf8 scripts/map_production.py --checks
```

[重建脚本](../scripts/map_production.py)按[作者清单](../tools/map-kit/sources.txt)和[生产增量](../tools/map-kit/production.txt)把源码和导出工具复制到空目录，依次导出地图、标牌、交通、城市图、赛线、工坊和配套资源，最后统一烘焙并回读。对照 `content/index.json`、常规构建的八份场景缓存及仓库六份生成表，表文件统一换行后比对。报告见 `build/map-production/<本次目录>/outputs.json` 和各步骤日志。默认释放临时目录，调试或保留新结果可加 `--out build/maps-test-01`，只接受尚不存在的目录。以上命令不会更新正式资源包。

- 只验一张图的场景、物理和路旁实例可运行 `node tools/export-maps.mjs --map=whut --check-map`。去掉 `--check-map` 会写回工程。
- 完整重建可省略 `--checks` 跳过附加检查。附加项覆盖香港源图、地图注册和修订、路线、校园、几何、远景分级、装饰回读、原生资源探测及碰撞。旧版渲染预算用于回归，帧时另见[性能测量](#复现长帧与切图)。
- [大潭笃装饰试骑](../tools/map-kit/lab/art/README.md)和[伦敦测绘处理](../tools/map-kit/src/world/maps/campus-plan/BLOOMSBURY-SURVEY.md)有独立入口。重建伦敦地图直接读取随库底图。只有重新提取该版底图才需要对应日期的原始 PBF。

**本机地图**　常规构建使用内置转换器，玩家导入 JSON 时不需要 Node。修改作者套件中的场景、编辑器或原始自行车网格后，在仓库根目录运行以下命令。首次在 `tools/map-kit` 安装 npm 依赖。仅复验时跳过第一行，专项会检查生成文件是否同步。

```powershell
node tools/map-kit/scripts/native/build-importer.mjs
node tools/map-kit/scripts/build-map-author-kit.mjs
cmake --build build --target forzero_app forzero_map_package_check forzero_friends_check --parallel 8
python -B -X utf8 scripts/verify_map_library.py
python -B -X utf8 scripts/verify_map_dialog.py
python -B -X utf8 scripts/verify_map_dialog.py --large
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
python -X utf8 scripts/measure_performance.py --name revisit-high --adapter high --repeat 1 --loops 12 --cases maps
python -X utf8 scripts/measure_performance.py --build build/before --name old-low --adapter low --repeat 3 --cases ride maps
python -X utf8 scripts/compare_performance.py build/performance/old-low build/performance/ride-low --cases ride maps --out build/metrics.json
python -X utf8 scripts/measure_performance.py --build build/before --name old-day --adapter high --repeat 1 --capture --cases ride yuehai bloomsbury
python -X utf8 scripts/measure_performance.py --build build --name new-day --adapter high --repeat 1 --capture --cases ride yuehai bloomsbury
python -X utf8 scripts/compare_frames.py build/performance/old-day build/performance/new-day --out build/rgb.json --motion-out build/motion.json --exact
```

- 对照目录 `build/before` 须事先完整保存改动前的程序、动态库、着色器、`assets` 与 `baselines`，各批使用新名字；结果写入 `build/performance/<名称>/`。
- 截图、逐阶段 GPU 等待与正式计时分开跑；首访可能命中系统文件缓存，首帧提交不衡量面板显示延迟。单图可加 `--weather rain --time 20:00`；`compare_frames.py` 需要 Pillow，无运动记录的截图去掉 `--motion-out`。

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
node tools/hk-dam-baseline/compare-edges.mjs
python -X utf8 scripts/record_ride.py
```

边缘对照需要 Node.js（可传 `--previous=<旧 fxaa.frag.spv>` 做同引擎对照），不依赖一代。`record_ride.py` 需要支持 H.264/AAC 的 FFmpeg（PATH 或 `--ffmpeg`），输出至 `build/ride-film`，录制速度不能作为实时性能。

### 跨代对照

需要同级一代、Node.js 与硬件 WebGL 2 Chrome；只运行比较入口，不重采已有基线。

```powershell
node tools/hk-dam-baseline/compare-scenes.mjs --lighting
foreach ($pass in 1..3) {
    $env:FZ_RUN = "$pass"
    node tools/hk-dam-baseline/compare-motion.mjs
}
python -X utf8 scripts/motion_report.py --bundle --after final --film
node tools/hk-dam-baseline/check-report.mjs
```

结果见 `build/scene-comparison/index.html`（使用 `after-low`/`after-high` 时省略 `--after final`，已有实录时加 `--film`）。浏览器与原生呈现路径不同，须分列观察。
