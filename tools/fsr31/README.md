# Windows、Android 与 iOS 的可选超分和帧生成

可选构建包含 FSR 3.1.4 时域超分和独立的单帧插值。客户端沿用现有 FSR 档位、输入尺寸和锐化设置，在画质设置中分别选择算法与档位。默认使用原有 FSR 1 偏好，档位关闭时两种算法都停用。普通构建不附带 AMD DLL 或定制 SDL。

## 独立帧生成

在画质设置中开启「FSR 帧生成」，或传 `--frame-generation`。默认关闭，`--no-frame-generation` 可临时关闭。原生、FSR 1、FSR 3.1 和原生抗锯齿均可搭配。旧画质配置不含 `frameGeneration` 时按关闭读取。建议先确认基础帧率稳定、显示器有刷新余量。帧生成可能增加输入延迟、重影、内存和功耗。

Windows 使用现有 AMD Vulkan DLL 的帧生成提供方 1.1.3，Android 和 Metal 适配同版 SDK 的光流与帧插值。SDL 依序提交中间帧、真实帧，界面分别绘制。每轮最多一张中间帧，不推进游戏。首帧和视图跳变只建立历史。暂停、编辑、分阶段 GPU 分析或设备不支持时输出真实帧。显示队列同步会影响基础帧率，未使用异步计算或代理交换链。

在下述独立样例通过后运行 `python -B -X utf8 tools/fsr31/smoke.py`。正式入口可用 `--headless --map=whut --quality=standard --fsr=quality --fsr-algorithm=fsr31 --frame-generation --capture-ticks=72,240 --exit-after-ticks=300`，另指定着色器、采图及存档目录。检查 `frameGenerationRequested`、末帧 `frameGeneration` 和累计 `generatedFrames`，核对 `fg-frame-*.bmp` 与对应的真实帧。基础帧率只计正常渲染，提交数不能推导实际显示帧率。

### 转弯与遮挡

Windows 冒烟检查另用第三人称、极致、车流 3 和 FSR 3.1 质量档，在粤海第 598 至 606 步每两步采一组。要求开关帧生成时真实帧和运动轨迹一致，并保留五张插帧供人工看膝盖、鞋面、后轮投影和刚露出的路面。`previous body=1` 表示当前有可选的上帧顶点流，`shadow motion=1` 表示已录制局部投影修正。仍需逐像素判断可见性。

用 `python -B -X utf8 tools/fsr31/smoke.py --midpoints` 复核粤海、武理的自行车及大潭笃的越野摩托。对照旧版可附加 `--reference-shaders <旧版兼容的SPIR-V目录>`，此时两组复用同一份客户端。命令、着色器摘要、原图、运动记录和 `midpoints.json` 位于本次 `build/scratch/fsr31-ride/smoke-*` 目录。

原生参照仅在带输入脚本和相机轨迹的离屏检查中使用 `--script-midpoints`，首帧推进一个物理步，此后每帧两个。插帧对应渲染步 598、600、602、604、606，分别与第 597、599、601、603、605 步的原生画面对齐。误差是固定区域内 RGB 各通道的平均绝对差，单位为 8 位色阶。小区域按粤海自行车构图选取，跨图主要看下部中央和远景。误差还包括超分、抗锯齿和镜头历史差异，需用相同参照与完整轨迹做版本对照。

近影图两个纹素覆盖的宽度小于 5 厘米时，局部速度修正从九个位置分别反推投射物，剔除可能来自坡面的深度差。更粗的近影图保留原来的中心点判断。用 `python -B -X utf8 tools/fsr31/android/verify.py --turn-only` 在增强版模拟器上检查极致档转弯，要求开关帧生成时五张真实帧相同，生成帧逐张不同。

转弯时还按车身朝向和光照方向计算投影可能覆盖的区域，与原有屏幕矩形取交集。边界包含九点采样半径、粗近影范围和一个像素的余量。比较这类客户端改动时须分别运行前后两个可执行文件，切换着色器目录无法覆盖绘制范围的变化。

### 独立超分计时

- Android 模拟器用 [Vulkan 时间戳样例](android/EXAMPLE.md#单独测超分各阶段-gpu-时间)。固定分辨率，关帧生成，用同一设备交替测两版。比较总时间与各阶段中位数，单列 P95。
- 在增强版离线源包根目录用 Apple Silicon 运行 `sh platform/ios/check-metal.sh --gpu-timing`。先跑普通回读，再由独立样例在计算编码器边界采集 GPU 计数器。输出在新建的 `build-metal-check/timing.*/fsr31-gpu.csv`。预热 8 帧，记录 80 帧的 600 个阶段耗时。按是否重置历史和锐化强度 0 或 0.35 分组。返回 77 表示硬件不支持所需采样，不能补记零耗时。
- 两端独立计时都会影响调度。仅作同一端、同一设置的版本对照。游戏的 CSV 不包含上述 GPU 时间。

## 从仓库根目录复建 Windows

需要 64 位 Windows、MSYS2 UCRT64、CMake、Ninja、GLSLang、glslc、Vulkan 导入库，Python 3.12 以上和 Pillow。先按[互操作说明](interop/README.md)备好对应版本 SDL 源码压缩包。首次准备会从 AMD 官方仓库下载固定提交的 4 份头文件和 1 个 DLL，逐个核对 SHA-256。已有且匹配的文件可离线复用。

```powershell
$python = (Get-Command python).Source
$env:Path = "D:\MSYS2\ucrt64\bin;" + $env:Path
& $python -B -X utf8 tools/fsr31/interop/build.py --check
& $python -B -X utf8 tools/fsr31/prepare.py --runtime app
& $python -B -X utf8 tools/fsr31/standalone.py
$dir = "build/scratch/fsr31"
$sdk = (Resolve-Path "$dir/sdk").Path.Replace('\','/')
$flags = @()
if (Test-Path build/local-gcc/cc1plus.exe) {
    $localGcc = (Resolve-Path build/local-gcc).Path.Replace('\','/')
    $flags = @("-DCMAKE_C_FLAGS=-B$localGcc/", "-DCMAKE_CXX_FLAGS=-B$localGcc/")
}
cmake -S . -B "$dir/app" -G Ninja -DCMAKE_BUILD_TYPE=Release -DFORZERO_REQUIRE_GAME=ON "-DFORZERO_FSR31_DIR=$sdk" @flags
cmake --build "$dir/app" --target forzero_app --parallel 6
& $python -B -X utf8 tools/fsr31/smoke.py
& $python -B -X utf8 tools/fsr31/ride.py --full
& $python -B -X utf8 tools/fsr31/ride.py --full --high-power
```

[独立检查](standalone.py)在仓库外构建两个一级库，运行 14 项 CTest。仅需速度图时，可单独配置 `src/gpu` 并传 `-DFORZERO_GPU_VELOCITY=ON`。运行 `python -B -X utf8 scripts/verify_gpu.py` 可验证不含 AMD 的独立样例及外部使用方。

[冒烟检查](smoke.py)用实际客户端检查未启用、缺 DLL、Native AA 和玩家样图。[实骑对照](ride.py)用相同客户端在子进程分别传 `--fsr-algorithm=fsr1` 和 `--fsr-algorithm=fsr31`，配合 `--fsr=quality`。默认每组 240 帧，`--full` 为 1,221 帧，采图与计时分次运行。结果在 `build/scratch/fsr31-ride/`。确认日志出现 `FSR provider 3.1.4` 和 `FSR 3.1 active`，只看到 `fsrActive=1` 无法区分 FSR 1 和 3.1。计时数据来自后台离屏，不能换算成真实窗口帧率。

## 选择和打包

- 在固定画质下使用 `--fsr-algorithm=fsr31 --fsr=custom --render-scale=100` 开启原生抗锯齿。自动画质会随帧耗调整自定义比例。检查退出日志的 `fsrAlgorithm`（请求）和 `fsrApplied`（实际）。切换算法时释放上一个算法的专用纹理并重置历史。
- Windows 在上述工具链就绪后运行 `python -B -X utf8 scripts/package_windows.py --fsr31`，生成带 `-FSR31` 后缀的独立 ZIP。解压测试会检查 3.1.4 提供方及历史帧复用。默认打包命令继续使用普通 SDL 和 FSR 1。
- 未安装 3.1 后端的构建共用回退逻辑。选择 3.1 时界面说明不可用，缩放时优先用 FSR 1，100% 时保留原生渲染。iOS 构建见[平台说明](../../platform/ios/README.md)。

## Android Vulkan 可选包

使用 Windows 上项目现有的 Android NDK r30、Android 36 打包工具和 SDL 3.4.18 开发包。另需上述 SDL 源码包、SPIRV-Cross、glslc、spirv-opt、spirv-val 和 Ninja。用 [Android 工具脚本](../../scripts/build_android.py)与 [Metal 源包脚本](../../scripts/ios_kit.py) 的准备流程可以获得相同版本工具。首次构建从 AMD 仓库拉取固定版本的源文件，按 [SHA-256 清单](android/sdk.sha256) 逐项校验。下载缓存位于 `build/scratch/fsr31-mobile/source`。

```powershell
python -B -X utf8 tools/fsr31/android/standalone.py
python -B -X utf8 tools/fsr31/android/package.py --abi arm64-v8a
python -B -X utf8 tools/fsr31/android/package.py --abi x86_64 --reuse-sdk
python -B -X utf8 tools/fsr31/android/verify.py
```

[独立验证](android/EXAMPLE.md)和客户端检查需要项目的 Android 模拟器工具链与 Pillow。先以隔离样例回读计算结果，再核对客户端日志中的实际提供方、质量档和原生分辨率。默认 APK 不带此扩展。

输出在 `build/scratch/fsr31-mobile/<ABI>/`，只用 x86_64 包测试模拟器。默认 APK 仍通过原有脚本构建。可选包把 AMD 3.1.4 的超分源代码与 11 份超分、18 份光流和插帧计算着色器静态链接到游戏，私有 SDL 提供相同的设备和纹理交接接口。当前组合使用 FP32、反向深度、内部尺寸运动矢量和可选锐化。移植脚本修正亮度历史纹理格式、Vulkan 1.1 入口与内存对齐。切换尺寸或取消录制时旧上下文在下一次准备前释放。

运行时核对 Vulkan 存储图像、计算子组、工作组大小、原子操作和尺寸约束。硬件或驱动不满足要求时保留 FSR 1。模拟器使用宿主 GPU，不能推断手机的帧耗、功耗、热降频和稳定性。

## 接口与回退

- [速度图](../../src/gpu/include/gpu/velocity.hpp)使用深度和未抖动的相机变换得到 RG16F 像素位移。[物体通道](../../src/gpu/include/gpu/object_velocity.hpp)按物体代次、部件和网格来源匹配，在通过等深测试的像素覆盖相机速度。切换视图、场景、尺寸或提交失败时清除旧记录。
- [FSR 适配库](../../src/fsr31/include/fsr31/fsr31.hpp)为每个视图持有上下文。输入为色调映射后的 RGBA8、有限反向 D32、RG16F 位移和可选 R8 响应遮罩，输出为显示尺寸的 RGBA8。外部命令与资源由 SDL 管理。先销毁上下文，再关闭设备。
- [游戏渲染器](../../src/render/gpu_renderer.cpp)决定哪些对象参与，提交后才推进历史。使用 FSR 3.1 时旁路原时域合成、FXAA 和 FSR 1，HUD 在超分后按原生分辨率绘制。复用当前雨丝顶点和深度测试生成响应遮罩。
- 游戏保留原装骑手上次成功提交的顶点流。顶点数量、索引和部件身份匹配时，一级物体通道借用该流重投影踩踏形变。自定义皮肤和第一人称握把保留父坐标系运动。切镜或身份不匹配时不借用旧姿态。普通构建不分配额外的顶点流。
- 一级相机速度通道允许调用方提供可选的局部绘制和裁剪矩形，复用 RG16F 目标。第三人称日间干地时，游戏用地面深度和近影深度估算投影的遮挡物，限定在车和骑手附近，按前后位置与转向修正速度。物体通道随后按场景等深测试覆盖可见实体。软影边缘、相邻遮挡物、透明幽灵、风动植被与反射仍缺少完整的独立运动描述。
- 通过一级 `gpu::select_upscaler` 选择单一后端。分阶段 GPU 计时、街机画面暂时旁路。调度失败的当帧直接缩放，后续恢复原路径。配置增加可选的 `fsrAlgorithm`，缺失时按 FSR 1 读取。既有档位、锐化值、驾驶、作品、回放和联机规则不变。
- 私有 SDL 的 ABI 只面向当前固定版本。上游 Vulkan 亮度历史格式的[已知问题](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/issues/161)尚需验证层复查。请勿把私有运行库复制进正式客户端或系统目录。

## iOS Metal

GitHub Actions 使用 `-DFORZERO_IOS_FSR31_SHADERS=ON` 配置主机工程，再运行 `python3 -B -X utf8 scripts/ios_kit.py --prepare --fsr31 --build build/ios-host`。具体主机依赖、SDL 选项见[工作流](../../.github/workflows/ios.yml)。不启用 3.1 的工程省略这两个选项，仍可制作基础包。

[转换脚本](metal/shaders.py)与 Android 共用 SDK 1.1.4 源码摘要和 FSR 3.1.4 编译选项。脚本把 29 个计算着色器转换成 MSL 2.4，校验反射绑定，生成一次性编译检查用的独立源码与运行时内嵌头。重建深度和 SPD 计数使用原子缓冲。iOS 使用静态链接的 AMD 主机代码和项目自己的 [Metal 后端](../../src/fsr31/metal/ffx31_metal.mm)，要求设备支持读写纹理 Tier 2。SDL 3.4.18 的[私有接口补丁](metal/patch_sdl.py)只修改离线包中解压的副本。

两端的[移动着色器生成器](shader_options.py)在构建目录生成临时副本。两条累积路径、RCAS 和明暗变化金字塔在每个线程内复用一次 FP32 曝光读取，保留零值回退。明暗变化金字塔的组共享数组仅传递输出需要的两个分量。亮度金字塔保持原样。修改生成器后重新生成 SDK 和 Metal 头文件，首次重建 Android 时省略 `--reuse-sdk`。

Metal 后端在相邻光流或插值计算间复用串行编码器，遇到屏障、清除、拷贝或阶段结束时关闭。SDL 仍持有提交队列。增强版 iOS 的私有 `FZ_Presentation` 增加获取次数与等待合计，更新源包后须重新应用补丁并一起重建私有 SDL 和客户端。对照[真机性能报告](../../docs/VERIFY.md#ios-真机性能报告)与 GPU Capture，分别核对 CPU 等待和 GPU 分阶段时间。

按[平台说明](../../platform/ios/README.md)先执行独立回读，再在同一源包中验证客户端。回读覆盖奇数尺寸、历史重置、响应遮罩和锐化。Mac 后台与支持 Metal 要求的模拟器骑行须核对实际应用的算法、渲染尺寸和连续画面。设备包尚需签名和真机验收。
