# Android 集成验证

Windows 主机上的一次性 Android 14 x86_64 模拟器使用独立 AVD、ADB 服务和测试档案。验证程序不会选择 USB 真机或其他 AVD。好友房经 ADB 反向端口走真实游戏 TCP 协议。

## 运行

先构建同一份源码的 Windows 客户端与 x86_64 模拟器 APK，工具准备见 [构建与验证](VERIFY.md#android-独立模拟器)。普通模拟器 APK 使用默认路径，也可以将本轮独立试包传给 `--apk`。

~~~powershell
python -B scripts/emulator_suite.py --rides
python -B scripts/emulator_suite.py --directions
python -B scripts/emulator_suite.py --full
$apk = 'build/scratch/directions-integration/mobile-r7-x86.apk'
python -B scripts/emulator_suite.py --directions --apk $apk
python -B scripts/emulator_suite.py --full --apk $apk
python -B scripts/emulator_suite.py --full --directions --endurance-seconds=1801 --apk $apk
~~~

`--rides` 检查首骑、回访、闪送、选点和路段探索，并在广工选入口、反穿补门、自由骑行回放设门另存后实骑、摩托车队赛分段回看和折返追捕回看时核对截图方向。追捕样例单独写入一次性模拟器的测试目录，不随游戏分发。

室外停靠复用[同一批实骑用例](../scripts/outdoor_cases.py)。竖屏检查南二路公园的「下一站」、布卢姆斯伯里剧院的地图名称和智苑食堂的门前入口。横屏从 Queen Square 南侧转进 Cosmo Place，停稳后核对茶摊服务卡。各自目录中的 `outdoor.txt` 保存地点或起点参数，`01-stop.bmp`、`02-approach.bmp` 和 `05-choices.bmp` 可复看选点、靠近和下一站。模拟器通过仍需手机复验。

Windows 模拟器在启动时若返回 `0xC0000135`，脚本会在一次性目录里复制模拟器，把随包的库放到 QEMU 旁边，再启动一次。重试会记在 `boot.log`。不改 SDK 或系统搜索路径。

`--directions` 单独运行以下六项，`--full` 在原有回归项目基础上也运行这六项。每轮启动独立模拟器，报告位于 `build-emulator/suite-*/`，由 `inputs.json` 记下两端程序的 SHA256，`summary.json` 记录各项结果。Windows 房主和 Android 访客保存文件互相独立，邀请与采图的交换只发生在测试目录。

额外指定 `--endurance-seconds=1801` 时运行大潭持续骑行。显式传入 `--directions` 会为持续骑行启用同样的固定标准画质及六项视觉功能，并检查传输缓存载入和逐分钟记录的完整性；仅传入 `--full` 与持续骑行时仍采用基础画质设置。全部视觉组合及长用例的 PID 过滤 logcat 持续写入 `android.log`，运行中可直接读该文件，避免最终一次读取时早期日志被设备环缓冲覆盖。日志采集异常见 `logcat.err`。

| 专项 | 验证 |
|---|---|
| exploration-portrait | 720×1280，伦敦自由发现、收藏、挑战、成绩、重试，检查实际采图方向 |
| friends-speed | 内置伦敦图，Windows 房主、Android 访客，专用 `FZ2-C4` 邀请、断线续赛及双方同一结算 |
| friends-speed-map | 临时玩家图 cycle-crossing，另检查访客退房回武理且地图库没有新增作品 |
| visual-street | 武理路边视角、交通与六项新视觉功能组合 |
| visual-ride | 武理 1800 帧实骑和手机页面，检查大道上的实际移动距离 |
| visual-recovery | 大潭、伦敦、粤海往返、取消、损坏、上传失败与重试、GPU 重建，检查缓存载入顺序 |

好友保速证据含 `speed-results.json` 和双方 `*-activities.json`。检查房主和骑手 2 各自的总时间、胜场、积分、冠军标记完全一致，双方活动档案保留相同的路线与作品标识，首门后计时为正且不大于对应全程时间。临时地图在游戏中退房时卸载，同时验证访客没有持久地图库文件。

视觉组合使用固定标准画质启用天光、路面响应、传输间接光、运动滤波、时间抗锯齿及场所布景。避免自动画质下降到关闭间接光的节能档。日志中的 `Transfer cache ready: 地图ID` 表明该图 FZTR 校验通过且 GPU 可见度纹理建立成功；`Temporal history active: 宽x高` 表明非探针帧成功提交并使用上帧历史。四个视觉用例都必须出现该正向信号。传输缓存不可用、失配或未激活、GPU 纹理或采样暂存失败，以及时域滤波或历史纹理不可用均使测试失败。`transfer-cache.json` 保留每次成功加载的地图顺序、历史复用分辨率和异常回退日志标记。三图检查使用独立的加载与恢复验证路径，实际场所布景与完整游戏循环由武理骑行项覆盖。

Windows 同机双进程对照命令如下。

~~~powershell
pwsh -NoProfile -File tools/friends/verify.ps1 -Speed
pwsh -NoProfile -File tools/friends/verify.ps1 -Speed -SharedMap
~~~

## 2026-12-25 集成阶段证据

早期 Windows EXE SHA256 为 `245356ccc5bd41aca12ad9e78e4b8139cd964370000fb9d2fc1b238361c67fd1`，Android 试包为 `build/scratch/directions-integration/mobile-final-x86.apk`，SHA256 为 `5b3762e47a95edebe38b9a5f2c319ae0053d8b3769c4c86e31a05a44d5b5ebb7`。包名 `org.forzero.ride`，构建号 14，x86_64，含八图传输缓存，APK v3 签名及安装升级修复测试通过。此包尚未产生后续加入的时域历史复用正向信号，其视觉结果只覆盖当时的启用请求、成功加载和画面检查。

首次运行 `build-emulator/suite-20261225-095353-864845` 通过探索和内置保速，第三项前 ADB 身份探测失败并结束。保留该次 boot.log、成绩与复现日志。对只读模拟器身份探测增加短时重试，并将准备失败也写入摘要后，`build-emulator/suite-20261225-095653-579618` 五项均通过。此时视觉组合为固定点交通和三图恢复；持续踏骑及长日志流的后续短测见下文。

| 场景 | 同一房间双方成绩与证据 |
|---|---|
| Android 竖屏探索 | 720×1280，Gough Street 发现、收藏页和保速结果均逐图检查；14.228 秒、最低 31 km/h |
| Windows 房主与 Android 访客，内置伦敦 | 房主 14.145 秒、骑手 2 为 14.149 秒，各端同样排名与奖励。活动的首门后计时分别 12737.60 与 12741.58 ms |
| Windows 房主与 Android 访客，临时玩家图 | 均 5.974 秒，1 胜、2 分、冠军，首门后均 4555.21 ms；访客退房回武理，地图库没有写入作品 |
| Windows 双进程，内置伦敦 | 同版 EXE 两端均为 14.227 和 14.232 秒，首门后 12817.14 和 12821.75 ms |
| Windows 双进程，临时玩家图 | 两端均为 5.967 秒，首门后均 4546.48 ms；访客返程并无地图库文件 |
| Android 固定点武理交通 | 368 个交通可见帧，1280×720 标准画质，日志记录 `Transfer cache ready: whut` |
| Android 三图与重建 | 13 段成功移动，FZTR 成功顺序为大潭、伦敦、大潭、粤海、伦敦、粤海、伦敦、粤海、GPU 重建后粤海。逐图查看三张实景采图通过 |

Windows 对照证据在 `build/scratch/directions-integration/mobile-control-speed/` 和 `mobile-control-speed-map/`，双方游戏内结算与活动档案键均核对。Android 跨端沿用房主 18:30、2 m/s 西风与阵风，Windows 对照为 12:00 晴天。两种条件分别核对同场双方的一致性，各场秒数按其实际环境记录。

同一 APK 的追加短测证据在 `build/scratch/directions-integration/mobile-short-validation/`。

- 武理六项全开实骑 1800 帧，沿大道移动 263.366 m。逐图查看踏骑运动与手机页面，日志保留全部 1800 条逐帧记录，场所布景 19 实例、7 场所，传输缓存成功。模拟器标准画质 1280×720，平均 59.9 FPS，P95 18.84 ms。
- 大潭六项全开持续骑行 61 秒，638.35 m、7321 个定步、3654 帧，无跳帧、无卡死复位，60 秒与 61 秒样本、开场缓存载入和完成标记全部由持续 logcat 收齐，两个用例的 `logcat.err` 均为空。该图无配置场所布景，报告 0 实例。一次性 AVD 中仅武理测试生成了独立测试档案，非互动 endurance 未额外生成 profile.json，检查见 `visual-endurance/private-layout.txt`。

以上测试只能证明 Windows 与模拟器跨端行为。移动真机、iOS 运行、实际无线网络、手机发热及功耗需另行实测。

### 时域复用与连续骑行

增加时域历史复用信号后，`build-emulator/suite-20261225-102420-372160/` 的 r3 集成复验为 34/34。四项视觉用例均有 1280×720 的历史复用信号，未触发回退。武理有 7 个场所、19 个实例，大潭没有布景数据。切图和图形设备重建后重新读到了粤海的缓存，见对应目录的 `transfer-cache.json`。

大潭标准画质、六项开启，持续 1801 秒，骑行 18,892.05 m，216,092 个物理步。30 份整分钟采样及一份末尾采样完整，跳帧计数和卡死复位均为 0。前五分钟和最后五分钟 P95 的中位数分别为 18.71 和 18.69 ms，工作集的中位数分别为 161.61 和 163.82 MiB。分钟记录中最慢单帧 206.85 ms，发生在第 9 分钟。此结果保留单帧停顿，不能仅凭平均帧率判断流畅度。模拟器使用 Windows 宿主显卡，`priv=0` 代表本环境未提供该指标。

## 真机离线持续骑行专用 QA 包

普通 ARM64 客户端的启动参数入口不对外开放。持续骑行试包复用已编译的原生客户端、SDL 和官方资源安装流程，应用 ID 固定为 `org.forzero.ride.soakcheck`，与玩家包的数据及安装路径独立。试包的包名、图标文字和私有文件夹均可辨认，去掉网络权限，不读取 Intent 参数、URI 或外部存储。只允许应用私有目录中的 `qa/scenario.txt` 指定 `baseline` 或 `visual`，其他值会记录拒绝原因后退出。没有文件时默认为 `baseline`，有效文件使用一次后即移除。

先按[构建与验证](VERIFY.md)准备 Android 工具链及与本轮源码一致的 `build-android/libmain.so` 和正式构建后的运行时资源。以下工具只打包已有原生库，读取本机资源，不触发原生重编、安装或发行轮换。输出到新的 `build/scratch/soakcheck/<时间戳>/`。

~~~powershell
python -B -X utf8 scripts/build_soakcheck.py
# 仅供一次性 x86_64 模拟器验证专用启动入口，固定 61 秒。
python -B -X utf8 scripts/build_soakcheck.py --emulator-smoke
~~~

ARM64 试包固定大潭 1801 秒、标准画质、100% 绘制比例、60 FPS 上限，变化天气、2 m/s 西风、阵风、6 分钟日照周期，起始 12:00。两场景采用同一配置，`visual` 另启用全部六项视觉功能。x86_64 smoke 包入口独立，仅在一次性模拟器中验证 61 秒行为，不计真机验收。

构建完成后，用同一源码的两份普通 APK 和两份独立 QA APK 路径执行核验。

~~~powershell
python -B -X utf8 scripts/verify_soakcheck.py `
  --arm-reference '<同版普通 ARM64 APK>' --arm-qa '<soakcheck-arm64.apk>' `
  --x86-reference '<同版普通 x86_64 APK>' --x86-qa '<soakcheck-smoke-x86_64.apk>'
~~~

脚本先检查同架构普通包与 QA 包的应用 ID、ABI、版本、独立入口、权限、原生库及八张地图的缓存字节。随后创建项目独享的临时 AVD，仅安装专用 x86_64 QA 包，运行默认基准与六开各 61 秒，拒绝非法选择并核对私有参数、日志与存档边界。报告位于 `build/scratch/soakcheck/verify-<时间戳>/`。加 `--package-only` 则只做本地 APK 对照，适合模拟器忙于另一轮验收时使用。脚本不提供设备序列号或已有 AVD 参数。

### 有指定测试真机时的复现步骤

以下命令供后续在测试人员明确选择且授权的手机上使用。先手工确认序列号和试包 ABI，不安装至日常玩家包。

~~~powershell
$adb = '.\build\mobile-tools\platform-tools\adb.exe'
$serial = '<指定的测试机序列号>'
$package = 'org.forzero.ride.soakcheck'
$apk = '<本次 soakcheck-arm64.apk 路径>'
& $adb -s $serial install $apk
& $adb -s $serial shell am force-stop $package
& $adb -s $serial shell "run-as $package mkdir -p files/qa"
# 基准填 baseline，视觉组合填 visual。
'visual' | & $adb -s $serial shell -T "run-as $package sh -c 'cat > files/qa/scenario.txt'"
& $adb -s $serial shell am start -n "$package/org.forzero.ride.SoakActivity"
~~~

在启动后立即按该包 PID 采集日志，保持有线 ADB 连接，避免设备 logcat 环缓冲覆盖早期数据。日志从当前 PID 已有记录开始，持续追加至主机。看到 `FORZERO client completed result=0` 后结束采集；保留所有 `[RIDE]` 分钟样本、缓存日志和最后一次统计。

~~~powershell
$qaPid = (& $adb -s $serial shell "pidof -s $package").Trim()
& $adb -s $serial logcat -v brief --pid $qaPid | Tee-Object -FilePath '<本轮新日志路径>'
~~~

若启动尚无 PID，待 QA 进程出现后再采集。使用不同设备、画质或运行顺序时分别存档；每次执行前结束上一场专用 QA 进程。私有目录可通过该包的 `run-as` 只读核对固定参数文件。

~~~powershell
& $adb -s $serial shell "run-as $package ls files/qa"
$qaRun = '<本次 run-* 目录名>'
& $adb -s $serial exec-out run-as $package cat "files/qa/$qaRun/args.txt"
& $adb -s $serial shell getprop ro.product.model
& $adb -s $serial shell getprop ro.build.version.release
& $adb -s $serial shell getprop ro.kernel.qemu
& $adb -s $serial shell dumpsys thermalservice
& $adb -s $serial shell dumpsys battery
& $adb -s $serial shell dumpsys meminfo $qaPid
~~~

基准和视觉组合都应保留 60 秒间隔样本、1801 秒结束样本、累计距离、帧时分位与内存。视觉组合另要求 FZTR 和时域历史复用正向日志，并检查无回退。实际设备可根据系统支持情况记录运行前、中、后的温度、充电状态和内存采样。ADB 有线供电、环境温度和系统温控会影响结果，设备的功耗、GPU 带宽及降频结论需要相应设备级测量。当前项目没有可用物理设备，本轮不执行这些手机步骤。

### 2026-12-25 r3 试包与入口验证

ARM64 专用试包位于 `build/scratch/soakcheck/20261225-101554-050461/soakcheck-arm64.apk`，SHA256 为 `81169fe3c06356ae17f7bc157841ae95c287fdee1674f1bb54e944f1dae7f840`。x86_64 smoke 包位于 `build/scratch/soakcheck/20261225-101554-050118/soakcheck-smoke-x86_64.apk`，SHA256 为 `f52482cdd5ac4185d2538f083fd9d36b35e32fe6761e12c3868953dba2e433e2`。两份包的原生库和八图 FZTR 分别与同架构 r3 普通 APK 逐字节一致，签名及安装修复验证通过。AAPT2 核对了应用 ID、独立入口、ABI、无网络权限及原构建号 14。字节核对见 `build/scratch/directions-integration/soak-bytes.log`。

一次性 x86_64 AVD 仅安装独立 QA ID，于 1280×720 标准画质执行两个固定 61 秒场景。私有参数记录与日志见 x86_64 包旁的 `smoke/` 目录。

| 场景 | 结果 |
|---|---|
| 默认基准 | 638.35 m、7321 定步，60/61 秒样本完整、无跳帧或卡死复位、退出值 0 |
| 六项全开 | 638.26 m、7320 定步，大潭 FZTR 成功，真实时域上帧复用 1280×720，60/61 秒样本完整、无跳帧或卡死复位、退出值 0 |
| 非法场景值 | 私有选择文件写入 `--map=whut` 后，应用拒绝运行，保留错误日志 |

两场均未生成 profile.json，有效场景文件仅消费一次。以上为专用入口和资源加载的功能验证，未进行正式性能计时。ARM64 包仅已打包核验，1801 秒实体手机运行待设备可用时验证。
