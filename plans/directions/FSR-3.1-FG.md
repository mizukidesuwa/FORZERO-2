# FSR 3.1 帧生成

Windows、Android 和 iOS 的 FSR31 可选构建提供单帧插值，默认关闭。参见[运行与验收](../../tools/fsr31/README.md)。已选择 SDL 统一管理显示队列，依次提交中间帧与真实帧，每次单独叠加界面。不接管游戏时钟，不使用 AMD 代理交换链。移动端复用 SDK 1.1.4 的光流与插帧主机代码，各自适配 Vulkan 与 Metal。窗口实际显示节奏、输入延迟、持续功耗和移动真机画质仍需实测。

## 接入前研究记录

2026-12-28，基于 Beta 15 构建 19、[当前双算法实现](FSR-3.1.md)、SDL 3.4.18 和 AMD FidelityFX SDK 1.1.4。以下仅供取舍，未更改客户端和构建默认值。研究范围为每两个相邻真实帧间生成一帧，不包含多帧生成。

### 原建议顺序和预算

先做 Windows 高刷新率窗口原型。通过帧间隔、输入延迟、HUD 和高速画质检查后，再按 GPU 能力试高端移动设备。建议默认关闭并允许玩家单独开启。AMD 建议插帧前已有约 60 FPS，低基础帧率会放大伪影和延迟。[AMD 3.1 说明](https://gpuopen.com/learn/amd_fsr_3_1_release/)

基线为三端各自已经包含 3.1 超分的可选包，1 MB 为 1,000,000 字节。以下为工程预算，未生成带帧生成的游戏包。假定单 ABI、SDR、单组着色器选项、复用现有私有 SDL 和渲染器。人日按一位熟悉项目的图形开发者估算，含基本显示联调和回退，未含广泛机型覆盖、平台发布及后续专项优化。移动端估计以复用 Windows 阶段的共用代码为前提。

| 平台 | 包体增量估计 | 初步联调人日 | 主要风险 |
|---|---:|---:|---|
| Windows Vulkan | ZIP 0.05–0.30 MB | 8–15 | SDL 设备和交换链、队列同步、显示节奏 |
| Android Vulkan | arm64 APK 0.35–0.90 MB | 12–22 | 子组和格式支持、呈现调度、设备旋转与发热 |
| iOS Metal | 设备 ZIP 0.15–0.65 MB | 16–28 | 原子资源、光流、Metal 后端扩展、连续呈现与真机验证 |

- Windows 现有 9,332,432 字节的 `amd_fidelityfx_vk.dll` 已包含帧生成和 Vulkan 交换链提供方，枚举版本均为 1.1.3。3.1.4 是当前超分版本。新增 AMD DLL 为 0 字节，剩余预算给程序、SDL 改动及 UI 合成。升级其他 SDK 需重新算。
- Android 以 NDK r30、arm64、API 28、FP32 试编光流和插帧两个组件。18 个 SPIR-V 合计 226,452 字节。对同一超分静态库做剥离符号的对照链接，加入两个组件和全部着色器后，测试共享库由 1,096,736 增至 1,374,256 字节，差 277,520 字节。[APK 构建器](../../scripts/build_android.py)对原生库使用 ZIP_STORED。未包含调度层或移动交换链，仍须用最终 APK 比较。
- iOS 经 SPIRV-Cross 使用 MSL 2.4 及 `--msl-ios-use-simdgroup-functions` 转换 18 个内核，文本合计 258,026 字节，合并后 zlib 6 约 40,246 字节。该数字仅用于估算文本压缩规模。没有进行本轮 Apple 编译、链接、GPU 执行或真机打包，预算置信度最低。

## Windows 离屏实测

通过[现有 Vulkan 交接接口](../../tools/fsr31/interop/forzero_vk.h)和 AMD [帧生成 API](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/blob/v1.1.4/ffx-api/include/ffx_api/ffx_framegeneration.h)执行准备和插帧，关闭交换链通知和异步计算。使用 RGBA8、D32 反向深度、RG16F 像素位移。两块 GPU 的 512 × 256 单边界移动测试各 18 次回读均通过，含两次重置。相邻边界横坐标 128 和 136 时中间帧为 132。

下表每组 120 次回读，前 20 次预热。每组均有 120 次满足颜色与位置条件。GPU 时间戳只包围准备和生成命令。使用合成输入，逐帧等待并回读，不含游戏渲染、超分、HUD、上传、回读和真实呈现。质量档仅指输入与输出的尺寸关系。数值不可直接换算成游戏帧率。

| 输出与输入尺寸 | RTX 5070 Ti Laptop 中位 / P95，ms | Radeon 610M 中位 / P95，ms | 帧生成上下文，MB |
|---|---:|---:|---:|
| 720p，853 × 480 | 0.41 / 0.57 | 10.76 / 11.17 | 31.3–32.0 |
| 720p，原生 | 0.49 / 0.51 | 13.70 / 14.15 | 56.1 左右 |
| 1080p，1280 × 720 | 0.79 / 0.80 | 24.98 / 25.64 | 70.6–71.4 |
| 1080p，原生 | 0.99 / 1.01 | 31.29 / 32.39 | 127.1–128.3 |

用 AMD 的 `ffxQueryDescFrameGenerationGetGPUMemoryUsage` 查询每档独立创建上下文后的总量。1440p 质量档为 123.0–126.4 MB，4K 质量档为 273.4–274.6 MB。上下文以本档输入尺寸为上限，动态分辨率若预留更大的上限，需按上限核算。未扣除可别名资源，也未包含额外交换链和 HUD 缓冲。一张 1080p RGBA8 约 8.29 MB，额外 2–4 张即再加 16.6–33.2 MB。移动端不能直接套用桌面驱动分配结果。

## 接入边界

1. 一级可在 [GPU](../../src/gpu/device.cpp) 和 [FSR 扩展](../../src/fsr31/)之间增加独立可选的帧生成接口。输入为输出分辨率的无 HUD 颜色、渲染分辨率的深度和运动矢量、抖动、相机参数、连续帧号、真实帧间隔与重置信号。每个视图独占历史和光流状态。输出为一个中间颜色帧和对应的呈现顺序。设备层持有队列、交换链和同步。调度失败或历史不连续时显示真实帧。
2. 二级[游戏渲染器](../../src/render/gpu_renderer.cpp)目前在最终后处理的同一渲染通道内画 HUD。需在画 HUD 前保留完整画面，分别给插值帧和真实帧合成原生 UI。游戏只在真实帧采集输入、推进物理、写入回放和联机状态。先复用 3.1 超分与原生抗锯齿路径。FSR 1 或关闭超分时若也开放插帧，须解开当前绑定在 3.1 超分上的速度图和历史调度。
3. 当前私有 SDL Vulkan 后端只申请一个队列。[AMD 的实现](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/blob/v1.1.4/sdk/src/backends/vk/FrameInterpolationSwapchain/FrameInterpolationSwapchainVK.cpp#L1502-L1510)要求游戏、异步计算、呈现、取图四个队列句柄互不相同，并使用时间线信号量。两块本机 GPU 的首个队列族分别提供 16 和 8 个队列，尚未验证窗口表面和呈现能力。Windows 需改造设备创建、取图、提交、缩放与销毁流程，或自行实现帧调度。[AMD 交换链说明](https://gpuopen.com/manuals/fidelityfx_sdk/techniques/frame-interpolation-swap-chain/)
4. Android 可复用编译路径。18 个 Vulkan 1.1 内核已通过 spirv-val。需检查子组算术、四通道交换及存储图像特性。原始修补内核要求无格式读取，当前 Android 设备设置没有请求此能力。试编固定 RGBA8 输出后，11 个插帧内核均不再依赖此项。仍需实机验证。[AMD Vulkan 交换链头](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/blob/v1.1.4/sdk/src/backends/vk/FrameInterpolationSwapchain/FrameInterpolationSwapchainVK.h#L40-L44)依赖 Win32，需移植或另接 [Android 帧调度](https://developer.android.com/games/sdk/frame-pacing/)。
5. iOS 可以复用 SDL 纹理交接与现有 Metal 调度框架。现有后端只接受超分效果，需扩展光流与帧插值效果、资源绑定、原子图像及同步。6 个转换结果含图像原子寻址辅助函数，需验证额外缓冲和行距。需要管理多个 drawable 的寿命并按[显示时间](https://developer.apple.com/documentation/metal/mtlcommandbuffer/present%28_%3Aafterminimumduration%3A%29)安排提交。上次 GitHub iOS 模拟器仅支持读写纹理 Tier 0，不能用于当前 Metal 后端的实骑验收。

## 下一步与复现

优先验证 120 Hz Windows 窗口，比较同一路线的真实渲染帧率、显示间隔分布及输入到显示的延迟。覆盖骑手、车轮、横穿车辆、栅栏、雨丝、小地图文字、切镜、暂停、切图和设备恢复。原生帧不足时单纯增加显示帧数不能改善操控采样。手机需补高刷真机、前后台、热降频和持续功耗。

本机探针和首轮日志保存在 `build/scratch/fsr31-fg-research/` 及其 `first/` 子目录，按临时证据策略留存 30 天。保留已有三端 FSR 工具链、固定 SDL、SDK 和 NDK 时，在仓库根运行 `pwsh -NoProfile -File build/scratch/fsr31-fg-research/repro.ps1`。探针只在本机留档，未加入正式客户端或持续集成。
