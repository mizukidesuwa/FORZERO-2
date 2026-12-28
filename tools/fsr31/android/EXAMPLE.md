# Android FSR 3.1.4 超分和帧生成独立离屏样例

在 Windows 项目根目录运行。依赖 Python 与 Pillow、Android NDK r30、Android 14 x86_64 模拟器、ADB、SPIRV-Cross 和 Vulkan SDK 的 glslc、spirv-opt、spirv-val。已有项目工具链时可跳过第一条准备命令。

```powershell
python -B -X utf8 -c "import sys; sys.path.insert(0,'scripts'); import build_android, emulator_suite, mobile_tools; build_android.prepare(); emulator_suite.prepare(); mobile_tools.prepare_cross(4)"
python -B -X utf8 tools/fsr31/android/standalone.py
```

[构建脚本](build.py)核验固定 AMD 源文件并生成 x86_64 静态库，已有对应库时可加 `--reuse-sdk`。[样例](example.cpp)只使用 `ffx31_android.h`、`libffx31.a` 和系统 Vulkan。脚本启动一次性后台模拟器和私有 ADB，不安装游戏。

样例将 320×192 的双色运动图案放大到 480×288，使用 D32 反向深度、RG16F 位移和 Halton 抖动。第 3 帧起传入清零的 R8 遮罩，第 5 帧重置历史并启用 RCAS。逐帧等待 GPU、读回 RGBA，核对每帧调度数、两侧颜色和每步 3 像素的边界位移，同时检查锐化前后的结果有差异。无效尺寸和缺失色彩输入均须返回错误。

独立的帧生成上下文接收每帧放大后的 RGBA8 图像、原始深度和运动矢量，使用 SDK 的光流与帧插值。两次重置用于建立历史，其余 6 次回读的运动边界须在两端帧中点 1 像素以内，且不能重复任一端帧。重置帧的帧生成计算调度数为 29，连续帧为 34。

`build/scratch/fsr31-mobile/x86_64/standalone-*/` 下的 `result.log` 记录设备与逐帧读回结果，可对照 `out0.png` 至 `out7.png` 和 `fg0.png` 至 `fg7.png`。所有检查通过后才生成 `verified.json`。结果仅代表宿主 GPU 加速的模拟器。真机兼容性与性能另测。

## 单独测超分各阶段 GPU 时间

```powershell
python -B -X utf8 tools/fsr31/android/standalone.py --gpu-timing
```

此模式只给独立样例加时间戳，关闭帧生成，固定 1592×1112 输入、2388×1668 输出、RCAS 0.35 和每帧 16.66 ms 的模拟时间。双色边界每帧移动 3 个输出像素。前 16 帧预热，后 64 帧计算中位数和 P95。核对 `out79.png`、`result.log` 和 `gpu-timing.json`。同一设备上先后运行两版时须分别重建对应的 SDK，避免用 `--reuse-sdk` 误读上次产物。

每行 `GPU_MS` 依次记录帧号、超分总时间，以及输入准备、亮度金字塔、明暗变化金字塔、明暗变化、响应准备、亮度不稳定性、累积和锐化的时间，单位为毫秒。总时间覆盖 SDK 清除和同步，排除主机上传及回读。各阶段前后用 Vulkan 时间戳和执行屏障分隔，沿用样例每帧一次的等待。时间戳不支持、采样缺失、阶段尺寸或数量不符时检查失败。诊断屏障会改变 GPU 调度，结果仅供同条件前后对照，不能据此估算 iPad 帧率。

## 正式客户端复核

打包后用 `python -B -X utf8 tools/fsr31/android/verify.py --generation-only` 从实际客户端检查三种情况，分别为质量档超分加帧生成、仅帧生成、原生抗锯齿并关闭帧生成。运行官方线路，检查实骑里程、最终状态、生成帧数和成对采图。省略 `--generation-only` 时还检查横竖屏、图形菜单和雨中骑行。
