# iPhone 与 iPad

从 `FORZERO-2-v<版本号>-iOS-source.zip` 完整解压后，在包根目录使用 macOS、Xcode 和 CMake。包里有 SDL 3 源码压缩包、八张地图、中文字体、两种车、公共内容与转换后的 Metal 着色器。Mac 上构建不依赖浏览器、Node 或 Vulkan SDK。

## 先验模拟器

启动一台已安装 iOS 16 或更高版本运行时的模拟器。运行 `sh platform/ios/check-simulator.sh`。有多个设备时在命令末尾传目标模拟器的 UDID。脚本在单独的 `build-ios-simulator` 配置和构建工程，使用独立标识 `org.forzero.ride.simcheck`，只替换该模拟器的测试应用。每次检查由客户端在自己的临时目录写出结束状态和原始截图。脚本检查该状态，随后关闭测试应用，把日志和画面复制到本次报告目录。

自动检查包括骑行、环境、存档、八图、场景、摩托车改装、伦敦自建路线、剧情和皮肤。存档与作品检查使用隔离目录，不经过“文件”应用。分别用 iPhone、iPad 运行，留意横竖屏切换、刘海和手势区域、骑行视野、返回后的声音与按键。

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
| 回放 | `FORZERO-ride.jsonl` |

关闭网络后首骑、掉头、切后台、重开、换图、运行半小时。恢复网络，在同一局域网内从不同地图加入 Windows 或 Android 的好友房。模拟器无法判断真机发热和手感。

Windows 侧检查范围为内容、SPIR-V、Metal 源文件入口、资源绑定与包结构。没有运行 Xcode 构建、苹果签名或设备验证。
