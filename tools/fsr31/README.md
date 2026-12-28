# Windows Vulkan 超分实验

渲染范围是 FSR 3.1.4 时域超分。客户端沿用现有 FSR 档位、输入尺寸和锐化设置，在画质设置中分别选择算法与档位。默认使用原有 FSR 1 偏好，档位关闭时两种算法都停用。普通构建和移动端不附带 AMD DLL 或定制 SDL。没有接入帧生成。

## 从仓库根目录复建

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
- Android Vulkan 和 iOS Metal 共用设置和回退逻辑。移动端未接入 AMD 3.1 计算后端。选择 3.1 时界面说明不可用，缩放时优先用 FSR 1，100% 时保留原生渲染。iOS 构建见[平台说明](../../platform/ios/README.md)。

## 接口与回退

- [速度图](../../src/gpu/include/gpu/velocity.hpp)使用深度和未抖动的相机变换得到 RG16F 像素位移。[物体通道](../../src/gpu/include/gpu/object_velocity.hpp)按物体代次、部件和网格来源匹配，在通过等深测试的像素覆盖相机速度。切换视图、场景、尺寸或提交失败时清除旧记录。
- [FSR 适配库](../../src/fsr31/include/fsr31/fsr31.hpp)为每个视图持有上下文。输入为色调映射后的 RGBA8、有限反向 D32、RG16F 位移和可选 R8 响应遮罩，输出为显示尺寸的 RGBA8。外部命令与资源由 SDL 管理。先销毁上下文，再关闭设备。
- [游戏渲染器](../../src/render/gpu_renderer.cpp)决定哪些对象参与，提交后才推进历史。使用 FSR 3.1 时旁路原时域合成、FXAA 和 FSR 1，HUD 在超分后按原生分辨率绘制。复用当前雨丝顶点和深度测试生成响应遮罩。生成式身体和第一人称手把只跟踪父坐标系的整体位移，手把沿用原绘制的深度范围。局部关节形变、透明幽灵、风动植被与反射仍缺少完整的独立运动描述。
- 通过一级 `gpu::select_upscaler` 选择单一后端。分阶段 GPU 计时、街机画面暂时旁路。调度失败的当帧直接缩放，后续恢复原路径。配置增加可选的 `fsrAlgorithm`，缺失时按 FSR 1 读取。既有档位、锐化值、驾驶、作品、回放和联机规则不变。
- 私有 SDL 的 ABI 只面向当前固定版本。上游 Vulkan 亮度历史格式的[已知问题](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/issues/161)尚需验证层复查。请勿把私有运行库复制进正式客户端或系统目录。
