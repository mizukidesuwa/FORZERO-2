# SDL GPU 与 Vulkan 离屏互操作实验

Windows x64 与 Android 可选构建共用 Vulkan 接口。[Android 构建](../README.md)使用独立的 NDK 工程。项目正常构建继续使用原有 SDL。以下命令需要 MSYS2 UCRT64 的 GCC、CMake、Ninja、GLSLang、Vulkan 导入库以及项目缓存的官方 `build/mobile-tools/SDL3-3.4.18.tar.gz`。解压使用 Python 3.12 或更高版本的 `tarfile` 数据过滤器。

```powershell
$env:Path = "D:\MSYS2\ucrt64\bin;" + $env:Path
python -B -X utf8 tools/fsr31/interop/build.py --check
```

脚本核对压缩包 SHA-256，在 `build/scratch/fsr31-interop/` 里构建私有 SDL 副本。只在这个副本的 Vulkan 后端保留图像所属设备、创建描述并编入两个函数。输出位于 `out/SDL3.dll`。省略 `--check` 可只构建 DLL。不要将此库替换到系统目录或普通游戏包。

## 调用约定

- 用 [forzero_vk.h](forzero_vk.h) 的 `FZ_ConfigureVulkan` 设置创建参数。原型要求 Vulkan 1.3、FP16、存储图像读写、子组大小控制和同步特性，并显式启用 AMD 后端使用的 KHR 内存查询扩展。此组合是本次测试配置。能力不够时，调用方可用常规参数重建设备并停用扩展。
- `FZ_GetVulkanDevice` 只借出当前 SDL Vulkan 设备、物理设备和函数查询入口。调用方应在释放 SDL 设备前销毁其上创建的外部资源。
- `FZ_DispatchVulkan` 接收同一设备的命令缓冲、1 至 8 张可采样输入和一张可采样且允许存储写入的输出。只传单层、单级、单采样、互不相同的二维应用纹理。在命令缓冲所属线程上、SDL 通道之间调用。调试设备会额外检查通道状态。
- 后端追踪本次实际使用的活动纹理。同步回调内可以录制原生计算命令，回调结束时输入布局须为 `SHADER_READ_ONLY_OPTIMAL`，输出须为 `GENERAL`。失败返回也须满足此约定。后端在回调结束后恢复 SDL 采样布局。图像可能因轮换或整理显存改变，每次都要读取当次回调提供的句柄。
- 回调内不提交、不调用 SDL GPU、不跨 C 边界抛异常。提交与取消由 SDL 持有。外部描述符和图像视图应至少存活到相应 GPU 工作结束。此扩展使用保守屏障，本身不等待 GPU 空闲。

## 独立检查范围

[离屏样例](check.cpp) 按低功耗、高性能分别请求设备，输出实际 GPU 名称。每台设备各测 17×11 与 64×48。先让 SDL 轮换输入纹理，拒绝读写同图与缺失存储写入用途的输出，检查回调返回失败、取消录制和重试。随后用[计算着色器](check.comp.glsl)交换颜色通道，经 SDL 采样再逐像素核对。测试为了回读在提交后等待围栏。

本样例不调用 AMD 运行库，不打开真实窗口。SDL 调试模式不代表机器已装 Vulkan 验证层。游戏层仍需从正式客户端单独验证。
