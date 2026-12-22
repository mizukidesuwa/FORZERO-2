# 构建、检查与本地交付

所有命令从二代源码根目录执行。构建依赖见 [README](../README.md)。一代工程只供离线导出工具与跨代对照使用。不要把私人存档、测试房间邀请、截图目录、调试包、缓存或签名材料纳入发行包。

## 本地 Beta 版本

版本和构建号只在根目录 [version.json](../version.json) 维护。产品名固定为 FORZERO 2，包名前缀为 `FORZERO-2-v<版本号>`。旧 Android 试玩包已经使用构建号 1 和 2。重新编号后的首版为 `0.1.0-beta.1`，构建 3。Windows 资源、客户端、Android 和打包脚本共用同一份数据。构建号递增，升级 Android 时需保留原签名。每次交付在 [Beta 记录](../plans/BETA.md) 中记录变动和测试条件。

```powershell
python scripts/release_version.py
python scripts/release_version.py --next-beta --dry-run
```

准备下一版时才运行 `python scripts/release_version.py --next-beta`。重新配置和构建后，核对解压程序的 `--version`、文件属性、菜单、APK 清单和文件名。单独构建 Windows 和 Android 的命令见 [Beta 记录](../plans/BETA.md)。

## 常用检查

```powershell
python -X utf8 scripts/verify.py --build
python -X utf8 scripts/verify.py --full
python -X utf8 scripts/verify.py --suite launch maps garage
```

第一条运行 Release 构建、内容检查、必需测试注册、CTest、v8 回放及窗口、全屏、触屏和虚拟手柄入口。第二条复用已构建的程序，覆盖下面所有组。第三条只复跑所选组。报告在 `build/acceptance/<UTC>/summary.json`，包含逐项命令、用时、状态和日志路径，界面用例另留原始 BMP。每次检查创建独立测试档案。

**截图保留规则**　Windows 验收、便携包检查、安卓模拟器套件和独立模拟器检查各保留最近两次成功且有截图的记录原图。完整验收与局部验收分别计数。需要长期对照时，在该轮报告目录新建空文件 `.keep`。脚本只清理成功结束时登记过、大小和修改时间未变的 BMP。失败记录、日志、摘要、测试档案、手动指定的截图和旧版未登记目录不自动清理。手动反复调试时，建议用固定的临时截图目录，需对比的轮次另存。

单次启动只选一项 `--verify-*`，也不能同时使用 `--version`、`--script-inputs` 或 `--endurance-seconds`。`client_launch` 会检查冲突参数的两种顺序、地图缺件和标识不符。启动和换图共同核对场景及世界文件，缺失的上次地图可以回到大潭水坝，显式指定的未知地图会报错。离线旧样本可用 `--mesh` 和 `--world` 指定。

`launch` 还会用五个隔离目录启动普通骑行窗口，等到开始渲染后正常关闭，检查新建、旧档续用和异常原件的哈希及修改时间。`maps` 的 `framing` 目录保存晴天、雨天各四张同机位 BMP，脚本核对本次日志路径和文件完整性。手动运行 `--verify-visual-parity` 时可用 `--capture-dir` 指定目录，省略时写入 `build/visual-parity`。

| 组 | 涉及的功能 |
|---|---|
| core | 离线内容、CTest 注册、规则与协议、原生世界查询和固定步进 |
| launch | 键鼠、全屏、模拟开孔横竖屏、手柄轴和断连、天气、画质、存档 |
| rides | 双车各自跑完所有变体并重试，官方与原创赛道选择、计时、区间练习、摩托车、回放 |
| maps | 外部模型碰撞、同机位、布置、街景、取消、损坏与上传失败恢复、雨天往返 |
| garage | 两车装车与实测、独立组装、外观和皮肤，含[摩托车动力、五挡、悬挂、试骑与计时重试](TRAIL_WORKSHOP.md#复验) |
| stories | 手机、游戏厅、剧情与预算挑战 |
| activities | 车队、追捕、闪送、选点导航和乘车 |
| workshops | 六张图从工坊选择路线到完赛和重试，再启进程检查路线、预算、配装、成绩与影子 |
| friends | 两个客户端跑常规、自定、捉人和街区捉人。四客户端规则另在 CTest 检查 |

定位失败可直接使用报告记录的命令。复验自建路线时用新一轮日志的 `Save root`，它指向测试档案。原生程序的 `--simulate-cutout` 只在界面检查时生效。手柄使用 SDL 虚拟设备，真实扳机行程和真人操控需另测。

## 构建整套交付物

```powershell
python -X utf8 scripts/deliver.py --prepare --emulator
python -X utf8 scripts/deliver.py --check
```

第一条构建和验证 Windows、ARM64 Android、模拟器测试版、苹果源码包与干净源码包。首次准备移动工具需要网络、JDK、curl 和 tar。按 SHA-256 校验版本固定的外部工具，缓存仅在 `build/mobile-tools`，不会修改系统 SDK。再次构建可以省略 `--prepare`。不具备 Android 模拟器环境时可以省略 `--emulator`，记录时注明未做该项。

第二条只检查已有交付物，比较三平台公共内容、Windows 文件清单、Android 架构、苹果工程资源和打包源码，生成相对路径的 `build/delivery/FORZERO-2-v<版本号>-SHA256SUMS.txt`。如已制作两代画面对照包，追加 `--comparison` 把对照包和随附视频一起纳入校验。追加 `--unpack` 可在交付目录新建 Windows 可玩文件夹，已存在的目录不会被合并或覆盖。

### 本地版本保留

完整运行 `scripts/deliver.py` 并通过全部交付校验后，只保留当前标准发行套件。清理前会核对旧版源码包中的构建号、四个旧包的 SHA-256 和解压文件。仅删除构建号更小且校验通过的发行文件。旧游戏的 `saves` 和额外文件留在原目录，修改过的安装、缺件版本与对照材料不会自动删除。单独运行 `--check` 不触发清理。该规则只针对本机，无自动上传或云端备份。

```powershell
python -X utf8 scripts/release_retention.py
python -X utf8 scripts/release_retention.py --apply
```

第一条预览，第二条执行。两条命令都会列出体积最大的六个构建目录。Windows 验收结束时，若 `build`、`build-emulator` 和 `build-android` 三处合计达到 25 GB，也会输出容量提醒。提醒不会删文件或改变测试结果。长期保留某版时，提前在 `build/delivery` 下创建同前缀的空文件，例如 `FORZERO-2-v0.1.0-beta.4.keep`。模拟器 APK 在 `build-emulator` 下独立轮换，新版成功打包后才清理上次登记且内容未改变的旧版，同样支持该目录内的版本 `.keep`。单独打包、测试快照和临时克隆不会全部进入轮换。临时复建请使用 `TemporaryDirectory`，结束后只保留日志和需要的成品。

发布前确认工作区中要保留的源文件已经进入版本控制，含新脚本、资源索引和内容包。要能从 GitHub 取回特定版本，需提交并推送相应源码，记录提交号或版本标签，另从干净目录复建。不能将未提交改动、签名材料或存档视为已有云端备份。

### 分别构建

```powershell
python -X utf8 scripts/prepare_content.py --check
python -X utf8 scripts/package_windows.py
python -X utf8 scripts/build_android.py --prepare
python -X utf8 scripts/ios_kit.py --prepare
python -X utf8 scripts/source_kit.py --verify
```

- `content/index.json` 列出每个包及文件摘要。普通恢复只补缺失项，`--check` 核对内容。确需发布新的资源快照时，`--pack <新目录>` 只打包已有导出物，不重采基线。先说明差异并复验。
- Windows 使用独立的 `build/portable-obj` 生成无控制台窗口的程序。压缩后解到带空格和中文的临时目录，移除检查进程 PATH 中的开发环境，复验启动参数和正常关闭窗口，再实跑八图、设置、骑行、手柄、存档、场景、改装、剧情、皮肤、工坊和重开。日志在 `build/portable-check/<UTC>`。
- Android 使用 NDK、SDL AAR 和 JDK。签名材料只保存在 `.cache/android`，预览签名不得用作公开发行签名。构建检查签名、对齐、资源哈希、再次启动和安装目录。内容与存档分别存放。
- 苹果包从已构建的着色器清单生成 Metal 源文件，检查入口和绑定，带有 Xcode 配置脚本、图标和 SDL 源码。需在 Mac 上继续[模拟器与实机验证](../platform/ios/README.md)。改图标后可在 Windows 执行 `pwsh -STA -File scripts/update_icons.ps1`，从 Android 矢量资源更新桌面与苹果图标。
- 源码包只收录源码、明确列出的内容、工具和回归依据。`--verify` 在新目录解压并清洁构建，检查注册、CTest、查询回放、骑行、存档和地图，日志在 `build/source-check/<UTC>`。

## Android 独立模拟器

```powershell
python -X utf8 scripts/build_android.py --emulator
python -X utf8 scripts/emulator_suite.py --prepare --full
python -X utf8 scripts/emulator_suite.py --endurance-seconds=1801
```

先构建 Windows 客户端及 Android 工具链。模拟器需要硬件虚拟化与 Vulkan。脚本获取项目内 Android 14 x86_64 镜像，以独立 ADB 端口和临时 AVD 运行。它只安装隔离的调试 APK，不连接 USB 真机。默认跑横竖屏、真实系统触控事件、HOME 后结束进程与重开、环境、存档、顶车、390、落水、山路、车库与手机。`--full` 增加跨图恢复、90 次访问、驾驶、工坊、创作、剧情及 Windows 房主对 Android 访客的跨进程比赛。该联机检查经 ADB 反向端口，不衡量无线网络。

结果在 `build-emulator/suite-*/summary.json`，各用例的证据保存在同轮目录内。`lifecycle/poses.json` 记录触控、切后台和重开的姿态。`protected-profile` 用包含截断内容和未知格式的两份人工样本检查原件，按 HOME 和重启后均以二进制读取逐字节核对。模拟器会在本次检查结束时关闭。手动指定已经运行的专用模拟器时可用 `scripts/verify_emulator.py` 加 `--port`、`--serial` 和客户端参数。系统文件选择器、ROM 限制、发热与听感仍应在目标设备复核。

## 性能与影像

### 地图与资源

在二代根目录构建。Windows 原生构建从地图源文件生成每图一份 `scene.fzmb`，并由标准车漆生成五份 `.fzpt`。Android 和 iOS 打包使用同一套主机工具。可独立检查或重烘一张图。

```powershell
python -X utf8 scripts/prepare_content.py --check
python -X utf8 scripts/bake_content.py --map yuehai
python -X utf8 scripts/bake_content.py --check
ctest --test-dir build -R 'baked_scenes|map_package|style|font|paint' --output-on-failure
& .\build\forzero_asset_probe.exe font
& .\build\forzero_asset_probe.exe garage
& .\build\forzero_asset_probe.exe shunde2
```

源文件保留在开发树与源码包中。运行包只带烘焙后的场景，路牌已嵌入其中，碰撞仍用原 `world.fzwq`。烘焙器先写临时文件，核对所有近景和远景三角形的 11 个浮点属性、分块边界、静态光照和路牌像素后再替换。没有烘焙文件时可读旧场景，也可以显式传 `--mesh=assets/maps/yuehai/scene.fzmesh --map=yuehai`。烘焙文件损坏或配套版本不符时拒绝切图，修复后再试。修改源数据后重烘，再做整包校验。

资源探针每次只测一种资源，八个地图标识测世界查询数据，`signs` 测开发树的粤海原始路牌。各起五个新进程取中位数。区分进程私有提交、工作集、进程峰值、逻辑缓冲字节及显卡驱动报告的本地与非本地占用，统一内存设备不可直接相加。

### 复现长帧与切图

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

对照目录 `build/before` 需事先保存带测量入口的程序、动态库、配套着色器、`assets` 和 `baselines`。各批使用新名字。结果在 `build/performance/<名称>/`，保留启动命令、程序摘要、逐帧日志与 `report.json`。脚本中的 `ride` 走武理大道，连续两次打开同一收件箱，再经过树冠刷新边界。`maps` 从伦敦往返粤海，沿用实骑地图切换和输入处理，记录后台准备、逐帧上传、旧图释放、油门步进与首帧提交。首访为新进程首次读取，系统文件缓存可能命中。首帧提交无法测量面板显示延迟。普通帧统计去掉前 120 帧，切图单独计算从请求到新图提交后四帧的最大间隔，包含首访。

`compare_performance.py` 用同一算法重读两批原始日志，检查显卡、画质、实际绘制尺寸、事件、访问次序和重复次数，分别取各次指标的中位数。`profile` 是切图时写档用时。截图、逐阶段 GPU 等待和正式计时分开跑。

单图可加 `--weather rain --time 20:00`，固定机位轨迹采图时关闭动态交通。`--exact` 在任何 RGB 像素或所选运动记录变化时失败。若只对照手机等没有运动记录的截图，去掉 `--motion-out`。图像比较工具需要 Python 的 Pillow 库，直接读取原生 BMP，截图单独检查树荫、边缘、标线、反射和路牌。驾驶对照仍运行 v8 和原始查询基线。

### 大坝连续骑行

```powershell
python -X utf8 scripts/measure_motion.py --name after-low --adapter low --quality clear,standard
python -X utf8 scripts/measure_motion.py --name after-high --adapter high --quality clear
python -X utf8 scripts/measure_motion.py --name dusk-stage --time=18:00 --weather=day --gpu=stages --repeat 1
python -X utf8 scripts/measure_lighting.py --map shunde
& '.\build\FORZERO 2.exe' --endurance-seconds=1801 --present-mode=immediate --low-power --width=1600 --height=900 --quality=auto --sky=changing --wind=2,0 --gusts --day-minutes=6 --time=12:00 --map=tai-tam-tuk --no-audio
```

大坝测速默认 1600×900，使用固定 v8 输入。每次运行 1,221 帧，前 120 帧用于预热。记录显卡、实际绘制尺寸、天气、物理步和帧时间。正式比较用相同设备的同档位三次运行中位数。改动前的客户端另存于独立目录，传 `--build <目录> --name before-low` 或 `before-high` 采样，未提供分档参数的旧版选 `--quality legacy`。不要将当前程序标作旧版。分阶段等待 GPU 会引入额外同步，只用于定位开销。限帧长骑每分钟打印帧时间分位数、最大值、工作集、距离、圈数、脱困和跳帧。

以下可选命令使用 Node.js。边缘对照不依赖一代。它用同一版本两倍宽高、不做最终抗锯齿的原生输出作为观测参考，比较六组场景的亮度均方根误差、边缘误差和相邻帧变化误差。可传 `--previous=<改动前的 fxaa.frag.spv>` 做同引擎对照。仅在报告目录构建临时着色器，不改游戏或回归基线。

```powershell
node tools/hk-dam-baseline/compare-edges.mjs
python -X utf8 scripts/record_ride.py
```

录制命令只需原生客户端和支持 H.264、AAC 的 FFmpeg。在 PATH 提供 ffmpeg，或通过 `--ffmpeg` 传入路径。每两步产生一张图和 800 个单声道混音样本，按 60 帧每秒编码。各段转场对音频做短淡入淡出，最终统一增益。所有画面来自实际渲染，不插帧。输出视频和场景清单在 `build/ride-film`，录制速度不能作为实时性能。FFmpeg 仅用于制作演示，不进游戏。

### 跨代对照

需要同级一代、Node.js 和支持硬件 WebGL 2 的 Chrome。用临时浏览器配置，不读玩家档案。只运行比较入口，已有基线不重采。

```powershell
node tools/hk-dam-baseline/compare-scenes.mjs --lighting
foreach ($pass in 1..3) {
    $env:FZ_RUN = "$pass"
    node tools/hk-dam-baseline/compare-motion.mjs
}
python -X utf8 scripts/motion_report.py --bundle --after final --film
node tools/hk-dam-baseline/check-report.mjs
```

`--lighting` 对照八图的日间、雨天、黄昏和夜间。每组在相同姿态流抽取 3 个时刻。浏览器运动测速见 `tools/hk-dam-baseline/compare-motion.mjs`。`--after final` 读取名为 `final-low` 和 `final-high` 的本次采样，使用上面示例的 `after-low`、`after-high` 时省略这个参数。已有实录时加 `--film`。打开 `build/scene-comparison/index.html` 滑动或并排检查结果。图表只在设备、尺寸和步数一致时计算二代同画质的前后变化。浏览器和原生呈现路径不同，分列观察。
