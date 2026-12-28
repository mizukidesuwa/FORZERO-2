# FSR 3.1 与运动矢量

2026-12-28 已完成 [Windows、Android 和 iOS 可选构建](../../tools/fsr31/README.md)，支持时域超分与原生抗锯齿，另有独立的[帧生成开关](FSR-3.1-FG.md)。AMD 3.1.4 已在独立离屏样例和正式客户端调用。普通构建保持不变，正式发布未排期。iOS 的 [Metal 路径](../../platform/ios/README.md)保留 FSR 1，另用相同版本的 AMD SDK 和单独的 Metal 后端执行 3.1。文末保留原型前的预算和人日估算。

**Windows 的 SDL 和 Vulkan 已能共用同一条命令缓冲。** 当前实现依赖私有 SDL 3.4.18 构建。后续取舍取决于低功耗设备的帧耗、动态物体的残影和升级 SDL 的维护成本。运动矢量可以脱离 AMD 运行库独立使用。

## Android 可选包实测

使用 AMD SDK 1.1.4 的超分源码，静态链接 3.1.4。ARM64 的 `libmain.so` 增加 481,480 字节，另有 6,788 字节的四个着色器及 1,115 字节许可文本。对照 APK 为 175,883,000 字节，可选包为 166,589,610 字节。差异主要来自私有 SDL 剥离了调试符号，不能归因于超分算法。

[独立样例](../../tools/fsr31/android/EXAMPLE.md)在 Android x86_64 模拟器上执行 8 帧计算与回读。游戏内横屏 853 × 480 放大至 1280 × 720，竖屏 480 × 853 放大至 720 × 1280，并验证两个方向的原生抗锯齿及切回 FSR 1。模拟器使用宿主机 RTX 5070 Ti Laptop GPU。ARM64 仅做编译、打包与文件检查，手机驱动、持续帧耗和发热未测。

## Windows 原型实测

2026-12-28 使用同一份客户端，后台离屏输出 1600 × 900，清晰画质，质量档，锐化 25，预热 120 帧。下表记录每帧平均墙钟耗时，单位毫秒。采图与计时分开运行。结果只比较两条完整渲染路径，不能当作单个超分通道的 GPU 耗时或真实窗口帧率。

| GPU | 地图 | 每种模式采样帧数 | FSR 1 | FSR 3.1.4 | 增加 |
|---|---|---:|---:|---:|---:|
| RTX 5070 Ti Laptop | yuehai | 1,221 | 0.713 | 1.203 | 0.490 |
| RTX 5070 Ti Laptop | tai-tam-tuk | 1,221 | 0.691 | 1.037 | 0.346 |
| Radeon 610M | yuehai | 240 | 10.214 | 17.573 | 7.359 |
| Radeon 610M | tai-tam-tuk | 240 | 9.723 | 18.691 | 8.968 |

两张官方图共 2,922 个运动采样，加上玩家图第一人称的 30 个采样，逐项一致。关闭实验和缺少 DLL 时均已检查回退。核显代价较高，保留 FSR 1 并由玩家选择算法。下一步先用 Vulkan 验证层检查亮度历史格式，再分解运动矢量、遮罩和超分的开销，并检查透明物体和局部形变的残影。

原型的 AMD 运行库、替换 SDL 的差额和四个新增着色器合计净增 10,629,543 字节，按 DEFLATE 6 压缩后净增 2,874,085 字节。未计主程序差额和 ZIP 目录开销，未生成正式发布包。

## Windows 包体研究

基准为 12 月 28 日沿途风景预览，ZIP 161,663,636 字节，解压文件合计 346,246,409 字节。取 AMD 两个固定版本的 Vulkan 文件，按 Git 树核对大小及 blob ID，使用[项目打包参数](../../scripts/package_windows.py)单独压缩。下表以 1 MB = 1,000,000 字节计，未计适配代码、附加着色器及可能重建的 SDL。

| 官方运行库 | 解压增量 | ZIP 增量 | 预览包加库后约 | 增幅 |
|---|---:|---:|---:|---:|
| [SDK 1.1.4](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/tree/v1.1.4/PrebuiltSignedDLL) · FSR 3.1.4 单库 | 9.33 MB | 2.60 MB | 164.27 MB | 1.61% |
| [SDK 2.4.0](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/tree/v2.4.0/Kits/FidelityFX/signedbin) · 含 3.1 系列的加载器和超分库 | 36.17 MB | 32.59 MB | 194.25 MB | 20.16% |

旧版 `amd_fidelityfx_vk.dll` 为 9,332,432 字节，DEFLATE 6 后数据为 2,604,140 字节。新版 `amd_fidelityfx_loader_vk.dll` 和 `amd_fidelityfx_upscaler_vk.dll` 分别为 39,184 和 36,135,696 字节，压缩数据合计 32,585,345 字节。复核时用 Python `ZipFile` 的 `ZIP_DEFLATED, compresslevel=6`，累加各文件的 `compress_size` 即可。ZIP 目录开销不足 1 KB。

新版超分库包含多代实现，无需另带帧生成库。对照实验应[枚举并显式选择 3.1 版本](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/blob/v2.4.0/Kits/FidelityFX/docs/getting-started/ffx-api.md)，记录实际提供方。旧版公开源码的亮度历史纹理在 GLSL 声明为 RGBA8，主机端创建为 RGBA16F，与 [AMD 仓库问题 #161](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/issues/161) 一致。签名库是否触发该问题要开 Vulkan 验证层确认。不可单凭体积选旧版。

## 纹理内存预算

质量档按输出宽高各除以 1.5，单视图，固定最大尺寸。下表后两列比较同尺寸且锐化开启的 FSR 1，假设切换后释放原方案专用纹理。每格为两块 GPU 的估算范围，单位 MB，四舍五入到一位小数。

| 输出 | 内部尺寸 | 3.1.4 相关纹理合计 | 相对 FSR 1 增量 | 相对 FSR 1 加原时域合成增量 |
|---|---|---:|---:|---:|
| 1600×900 | 1067×600 | 67.2–70.4 | 57.9–60.6 | 47.0–48.7 |
| 1920×1080 | 1280×720 | 91.9–92.9 | 79.1–80.1 | 63.3–64.3 |
| 2560×1440 | 1707×960 | 165.3–165.4 | 142.2–142.6 | 114.5–114.6 |
| 3840×2160 | 2560×1440 | 359.9–360.7 | 310.5–311.6 | 248.7–249.9 |

**测量边界**　在 Radeon 610M 和 RTX 5070 Ti Laptop 上后台创建 Vulkan 设备。按 [3.1.4 内部纹理表](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/blob/v1.1.4/sdk/src/components/fsr3upscaler/ffx_fsr3upscaler.cpp#L555-L619)、[超分接口分配的三张共享纹理](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/blob/v1.1.4/ffx-api/src/ffx_provider_fsr3upscale.cpp)和 [Vulkan 后端](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/blob/v1.1.4/sdk/src/backends/vk/ffx_vk.cpp)构造图像。逐张调用 `vkGetImageMemoryRequirements` 后销毁，未绑定内存。按独立分配求和，未计复用、驱动缓存、在途副本、分配器开销及切档峰值。核显使用共享内存。结果不能当作实际驻留量或新版 DLL 测量值。

以 610M、1080p 为例，19 张内部纹理约 66.28 MB，3 张共享纹理 11.85 MB，再加场景尺寸的 RG16F 运动矢量 3.96 MB、R8 响应遮罩 0.99 MB、输出尺寸的 RGBA8 可写纹理 8.85 MB。假设复用已有颜色、深度并启用自动曝光。减去[现有后处理](../../src/gpu/post.cpp)两张 RGBA8 纹理 12.85 MB，若原时域合成已开，再减两张 RGBA16F 历史纹理 15.80 MB。若改用 HDR 输出或按更高的最大分辨率创建上下文，要重算。

[AMD 参考表](https://gpuopen.com/manuals/fidelityfx_sdk/techniques/super-resolution-upscaler/#memory-requirements)给出 RX 6700 XT、DX12 下 1080p、1440p、4K 质量档工作集约 61、106、218 MB。它与本机资源清单的统计范围和后端不同，两套数字不能相加。

## 原型前的接入难点与工作量

| 平台 | 判断 | 主要约束 |
|---|---|---|
| Windows x64 / Vulkan | 可做原型，难度高 | 解决 SDL 原生资源交接和同步后才可使用 AMD DLL |
| Android arm64 / Vulkan | 难度很高 | Windows DLL 无法复用。需移植源码或计算通道，验证存储图像格式、带宽、功耗和持续帧耗 |
| iOS / Metal | 难度很高 | 当前使用 MSL，AMD 这套接口没有现成 Metal 后端。需自行适配计算着色器、资源绑定及同步 |

按一名熟悉本项目和 Vulkan 的开发者估算，以下是阶段增量，未纳入正式计划。

1. **原生接口验证，3–5 人日。** [当前设备层](../../src/gpu/device.cpp)使用 SDL GPU 3.4.18。[设备属性](https://wiki.libsdl.org/SDL3/SDL_GetGPUDeviceProperties)与 [Vulkan 创建选项](https://wiki.libsdl.org/SDL3/SDL_GPUVulkanOptions)没有提供 [AMD 接口](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/blob/v1.1.4/ffx-api/include/ffx_api/vk/ffx_api_vk.h)所需的全部原生设备、图像及命令缓冲。先在独立离屏样例中验证最小 SDL 后端扩展，借用同一设备、活动图像和命令缓冲，完成计算写入、屏障、恢复布局、SDL 采样与回读。核对设备实际启用的特性、纹理轮换、取消提交、缩放和销毁。避免读取私有结构布局、整帧往返 CPU 或逐帧等待 GPU 空闲。
2. **静态场景原型，4–7 人日。** [现有着色器](../../shaders/temporal.frag.glsl)已计算静态像素到上一帧的位移，但只在内部使用。新增独立矢量输出和投影抖动，矢量剔除抖动。沿用[有限远反向深度](../../src/render/scene_depth.h)，传正确的近远平面、视场、帧间隔及重置标志。先用色调映射后的场景验证，跳过旧时域合成、FXAA 和 FSR 1，保留原生分辨率 HUD 与截图。测试切图、切视角、暂停恢复及设备重建。
3. **动态画面，8–15 人日。** [运动接口](../../src/gpu/include/gpu/motion.hpp)已有对象代次、部件、网格来源和顶点对应检查。[绘制端](../../src/render/gpu_renderer.cpp)只传当前变换，32×20 格遮罩只拒绝历史。由二级渲染端按视图保存上次成功提交的矩阵，先测横穿车辆，再测踩踏、轮辐和第一人称车把。对无法逐顶点匹配的[动态生成网格](../../src/render/rider_pose_builder.cpp)、雨滴、植被和湿路反射分别检查历史剔除、响应遮罩和残影。驾驶、玩家皮肤格式、回放与联机规则不变。
4. **整合与对照，5–10 人日。** 保留 FSR 1 和普通缩放。库缺失、版本不可用、设备特性不足或分配失败时可恢复原路径。单独记录实际生效版本、降级原因、切档峰值、整帧耗时和高速 P99。先跑独立 GPU 样例，再由正式游戏入口复用同一实现。

合计约 20–37 人日，仅限 Windows，前提是小范围 SDL 扩展能稳定工作。若需要另写跨平台计算后端或大规模维护 SDL 分支，以上估算失效。

## 如何判断收益

本地已有 `build/performance/fsr1-ride-{native,quality,performance}-b/report.json`。Radeon 610M、Vulkan 离屏、粤海雨夜、1600×900、车流密度 3，同一轨迹每组统计 1,101 帧，其中高速 312 帧。原生、FSR 1 质量、FSR 1 性能的平均帧间隔依次为 10.91、9.36、7.80 ms，高速 P99 为 13.71、11.03、9.06 ms。质量档相对原生只省约 1.55 ms，若换方案后净增超过这个数，该次平均耗时优势就消失。该记录只用于提出对照问题，不能预测 FSR 3.1 的帧率。

同构建、同一轨迹复跑原生、普通缩放、FSR 1 和 3.1。先同内部尺寸比较窗格、护栏、标线闪烁与轮辐、车把、横穿车辆拖影，再看较低档位能否达到同等画质，比较含运动矢量的整帧成本。若不能在可接受的帧耗下改善连续画面，保留现有路径。
