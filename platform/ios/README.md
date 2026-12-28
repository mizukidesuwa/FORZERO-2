# iPhone 与 iPad

从 `FORZERO-2-v<版本号>-iOS-source.zip` 完整解压后，在包根目录使用 macOS、Xcode 和 CMake。包里有 SDL 3 源码压缩包、八张地图、中文字体、两种车、公共内容与转换后的 Metal 着色器。Mac 上构建不依赖浏览器、Node 或 Vulkan SDK。

## 无签名构建

在 GitHub Actions 的「iOS Metal builds」里选择分支并手动运行。推送到 `codex/ios-fsr-*` 会自动运行，`main` 仅在改动 iOS 工作流或 `platform/ios/` 时自动运行。Linux 主机校验并打包 SDL 源码、转换 Metal 着色器、烘焙八图。macOS 校验源包摘要，再用同一个源包依次编译两个 arm64 应用，检查平台、架构、地图、FSR 1 着色器和每一项资源内容。源包保留一天，应用 ZIP 保留五天。工作流不需要签名证书和开发者账户。

在解压后的源包内运行 `sh platform/ios/build-unsigned.sh iphoneos` 或 `sh platform/ios/build-unsigned.sh iphonesimulator` 可复现。两种试包都以 iOS 16.3 为最低版本，以便使用 Apple libc++ 提供的浮点 `std::to_chars`。超分沿用 Metal 上的 FSR 1，未链接 Windows 的 AMD DLL。构建通过只表示编译、链接和资源检查成功。模拟器包面向 Apple Silicon Mac，真机包仍需签名后安装。

## 先验模拟器

启动一台已安装 iOS 16 或更高版本运行时的模拟器。运行 `sh platform/ios/check-simulator.sh`。有多个设备时在命令末尾传目标模拟器的 UDID。脚本在单独的 `build-ios-simulator` 配置和构建工程，使用独立标识 `org.forzero.ride.simcheck`，只替换该模拟器的测试应用。每次检查由客户端在自己的临时目录写出结束状态和原始截图。脚本检查该状态，随后关闭测试应用，把日志和画面复制到本次报告目录。

自动检查包括骑行、环境、存档、八图、场景、摩托车改装、伦敦自建路线、剧情、皮肤，以及自由发现、收藏、保速挑战和重试。存档与作品检查使用隔离目录，不经过“文件”应用。分别用 iPhone、iPad 运行，留意横竖屏切换、刘海和手势区域、骑行视野、返回后的声音与按键。

本批图形复验先检查应用内八张官方图均包含非空的 `scene.fztr`，再以标准画质和六个显式开关 `--sky-lighting --surface-response --transfer-lighting --motion-filter --temporal --place-dressing` 运行三图切换与设备恢复、武理连续骑行和八图巡回。报告中的 `check.log` 保存客户端检查结果、骑行位移和性能帧记录；`simulator.log` 与 `stderr.log` 保存各次进程的 GPU 日志，以核对缓存加载顺序及恢复后的重新加载。三项图形复验均须出现 `Temporal history active:`，以确认渲染时实际复用了上帧历史。缺失缓存、历史复用信号、相关图形功能不可用或实际位移不足会报错；请保留日志并查看该设备的 Metal 支持情况。结合 `visual-ride` 内沿途画面和 `exploration` 内收藏、保速结果截图检查实际显示。模拟器姿态需由开发者在 Simulator 中切换，脚本记录截图时的实际姿态。

## 再验实机

运行 `sh platform/ios/configure.sh -DFORZERO_BUNDLE_ID=你的开发标识`，打开 `build-ios/forzero2.xcodeproj`。选择 `forzero_app`，用自己的开发团队配置签名，选择设备并运行。首次编译使用随包的 SDL 归档，配置前检查其 SHA-256。真机配置与模拟器工程分开。

在“文件”应用的“我的 iPhone”或“我的 iPad”中打开 FORZERO 2。导出文件带唯一名称。要导入时把一份副本改成下表所示的固定文件名，回到游戏选择对应导入项。档案备份可在骑行设置的作品与存档页恢复成新档案，重启后使用。游戏的内部存档独立于可见的文稿目录。

| 内容 | 文件名 |
|---|---|
| 存档 | `FORZERO-backup.zip` |
| 剧情 | `FORZERO-story.json` |
| 地图布置 | `FORZERO-scene.fzscene` |
| 模型 | `FORZERO-model.glb` |
| 皮肤 | `FORZERO-skin.json` |
| 声音 | `FORZERO-sound.wav` |
| 个人音效包 | `FORZERO-sounds.zip` |
| 回放 | `FORZERO-ride.jsonl` |

关闭网络后首骑、掉头、切后台、重开、换图、运行半小时。恢复网络，在同一局域网内从不同地图加入 Windows 或 Android 的好友房。模拟器无法判断真机发热和手感。

合成图形长测可使用 Xcode 中 `forzero_app` 的 Run Scheme，选择 Release，在 Arguments Passed On Launch 中逐个添加以下参数，保持应用在前台运行至少 1801 秒。该入口自动沿大潭正式路线骑行，使用独立的验收目录。

```text
--endurance-seconds=1801
--map=tai-tam-tuk
--quality=standard
--sky-lighting
--surface-response
--transfer-lighting
--motion-filter
--temporal
--place-dressing
--sky=changing
--wind=2,0
--gusts
--day-minutes=6
--time=12:00
--no-audio
```

在 Xcode 控制台保留 `[RIDE]` 每分钟与末尾记录，核对 `second`、`metres`、`p95`、`p99`、`ws`、`peak`、`staticGPU`、`Temporal history active:` 和 `FORZERO client completed result=0`。记录设备型号、系统、画面、实际运行时间、发热或降频情况；在 Instruments 的 Metal System Trace 和内存工具中单独观察 GPU 与内存负载。长测结束后移除 Scheme 的启动参数。正常骑行、离线、触摸与系统前后台恢复仍按前文手动检查。

Windows 侧检查范围为内容、SPIR-V、Metal 源文件入口、资源绑定与包结构。没有运行 Xcode 构建、苹果签名或设备验证。
