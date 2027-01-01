# 独立引擎源码候选包

候选源码接口版本为 **0.2.1**，用于本地无窗口复建和复用评审。当前项目游戏版本、文件格式、网络及回放版本仍各自管理。候选包保留现行 `LICENSE` 全文和 Required Notice，尚未决定对外发行或新授权。

## 构建与调用

准备 CMake 3.20+、Ninja 和支持 C++20 的本机编译工具链。Windows 使用系统文件映射接口，其他构建环境使用 POSIX 文件接口或缓冲读取，工作线程使用工具链的系统线程库。无需预先构建游戏，源码包本身不要求 Python、Node.js、SDL、GPU 工具链或联网拉取依赖。

从候选 ZIP 解压后的目录运行：

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 2
ctest --test-dir build --output-on-failure --no-tests=error
```

示例 `examples/contact.cpp` 只链接 `forzero::core`，使用两个匿名物体、固定时间步和调用方拥有的快照，输出一次碰撞、动量守恒、分离和重跑结果。Windows 可以直接运行 `build/forzero_kit_example.exe`。`src/tools/engine_check.cpp` 还用程序生成的坡面演示双轴支撑与 96 步恢复一致性，`src/tools/motion_check.cpp` 演示实现 `RoadQuery`、提供合成平路和逐步控制的车辆积分。

扩展选择在构建时决定，至少保留 `forzero::core`。各配置使用不同的构建目录。

```powershell
cmake -S . -B build-terrain -G Ninja -DFORZERO_BUILD_MOTION=OFF
cmake -S . -B build-core -G Ninja -DFORZERO_BUILD_TERRAIN=OFF -DFORZERO_BUILD_MOTION=OFF
cmake --build build-terrain --parallel 2
cmake --build build-core --parallel 2
ctest --test-dir build-terrain --output-on-failure --no-tests=error
ctest --test-dir build-core --output-on-failure --no-tests=error
```

本候选包也可通过 `add_subdirectory` 纳入 CMake 消费方，链接 `forzero::core`、`forzero::terrain` 或 `forzero::motion`。后两个目标只在对应扩展启用时存在，motion 依赖 terrain，terrain 依赖 core。默认构建检查和示例，消费方可设 `BUILD_TESTING=OFF` 及 `FORZERO_KIT_BUILD_EXAMPLE=OFF`。C++ 端通过 `#include "engine/kit_version.hpp"` 和 `static_assert(forzero::engine_kit::compatible(0, 2, 1));` 检查期待的完整源码接口版本。候选阶段不承诺 C++ 二进制 ABI、跨版本快照、游戏存档或地图格式兼容，版本变动后需按新接口复建。

## 输入、输出与状态所有权

| 模块 | 入口、输入和输出 | 状态所有权与游戏接入 |
|---|---|---|
| core 基础 | `core/math.hpp`、`JsonValue`/`parse_json`、`ReadOnlyFile`、`StagedLoad<T>`，处理数值、文本、字节、加载请求 | 客户端持有值、视图和加载对象。分阶段切图输入构建回调和取消标志，返回可接管的候选。加载器按需创建一条线程，串行构建和释放旧输入，不积压待退役地图。调用方在关闭时用 `cancel_and_wait()` 等待退出，设备和当前场景仍由二级管理 |
| 文件提交与路径 | `core/atomic_file.hpp` 接收路径、打开模式和写入内容，`commit()` 关闭后重命名。`core/path_utf8.hpp` 提供 UTF-8 与本机路径转换、归档路径输出 | 每个目标由单个写入者操作，提交对象管理同目录临时文件，调用方决定覆盖和目录策略。无断电持久化保证 |
| 二进制读取 | `core/binary_reader.hpp` 在小端平台提供顺序与定点读取，返回值、数组、定长字符串或字节视图 | 读取器持有游标，调用方保证底层字节及错误文本有效。调整缓冲区后重新绑定。格式和版本由调用方校验 |
| 路段与事件 | `engine/segments.hpp`、`engine/world_events.hpp`，输入匿名空间路段、事件时序与查询条件，返回匹配或活动事件 | 二级提供空间和时序数据、持有发现记录及生成实例 |
| 表现计算 | `engine/view_history.hpp`、`engine/lighting.hpp`、`engine/transfer.hpp`，计算历史权重、环境参数和传递数据 | 渲染适配层提供画面输入及实际 GPU 资源 |
| 接触与轻物件 | `sim/planar_contact.hpp`、`sim/swept_box.hpp`、`sim/rigid_contact.hpp`、`sim/light_body.hpp`、`sim/breakable.hpp`，输入质量、惯量、形状、速度、接触点等，求解冲量和分离，处理可释放关节 | 调用者持有物体及更新次序，游戏交通和路侧物件接入；`light::marker()` 是源码中的程序化物理碰撞原语 |
| terrain | `TerrainContactStepInput`、`TerrainSettings` 接收支撑高度、材质回调和前一拍状态，`step_terrain_contact` 返回双轴接地及历史 | 调用者持有快照，游戏骑手和运动扩展使用 |
| motion | `integrate_rider` 接收 `RiderMotion`、`DriveInput`、`RoadQuery`、固定步长、参数、天气和可选 `MotionContacts`，就地推进运动并返回前一位置 | 调用者拥有运动快照、世界及接触回调，游戏在固定步入口安排接触次序、赛局、交通、回放 |

运动扩展在每个有轮胎支撑的物理步调用一次可选的 `MotionContacts::rolling_resistance(drive)`。输入为当前可用的驱动加速度，返回额外滚动阻力对应的非负减速度，单位均为米每二次方秒。默认返回零。调用方持有累计距离和接触历史，运动扩展负责将阻力并入当前物理步。游戏的 `RideContacts` 使用此接口处理沿人行道持续骑行。旧派生类无需实现新方法，接入方需重新编译。

骑行时由运动扩展的 `rider_sections` 根据车型和模拟姿态计算上部中心偏移与半径。调用方可以实现 `RoadQuery::section_normal`，输入前后两步的世界坐标、地面高度、半径及桥面标志，返回实体外法线。未提供高处碰撞数据时默认无命中。原有车轮、路面和障碍查询签名不变。游戏的地图查询、车流及对手接触复用同一姿态，皮肤和回放属于游戏层。更新后重新编译消费方。

**接口范围**　调用方可直接构造 `SimParams`，也可用 `load_sim_params` 读取符合 `forzero-motion-v1` 的参数文件。运动扩展接收单步 `DriveInput`。设备事件与脚本文件由游戏层转换，地图、赛局、网络、车库、官方配置和渲染资源均由使用方提供。使用 0.1.0 候选源码的调用方需移除对车型预设、固定地图起点和设备事件转换的依赖，重新编译。

## 来源与许可材料

`SOURCE_MANIFEST.json` 逐文件记录入选路径、模块、仓库来源、来源审核情况、适用的现行许可通知、直接本地包含依赖、字节数及 SHA-256，`LICENSE` 保存项目现行 PolyForm Noncommercial License 1.0.0 的完整文本及一代、二代署名与品牌通知。仓库代码按现行项目授权处理。项目 README 和迁移记录说明二代沿用一代 FORZERO: BUDGET 设计和实现，包括运动、接地和数值对照。一代逐文件来源、个人贡献与权利归属尚待查明，清单逐项标记这一待核范围，不据此另行授权。

`src/sim/ride_heading.hpp` 内有明确的 fdlibm（Sun Microsystems）和 V8 来源（Node.js v22.23.3 的 `deps/v8/src/base/ieee754.cc`）及各自许可通知，保留原始头注释并另附 `notices/fdlibm-v8.txt`。本包不包含 SDL、QuickJS、miniz、stb、cgltf、yyjson、Dear ImGui 等外部库或运行时，不含源项目素材、游戏 LOGO、官方地图、玩家作品或私人文件。

## 仓库内重建候选包

在原开发仓库根目录运行：

```powershell
python -B scripts/storage_gc.py
python -B -X utf8 scripts/engine_kit.py --verify --parallel 2
python -B scripts/storage_gc.py
```

脚本按显式白名单从工作区打包文本源码；每次写入新的 `build/scratch/engine-kit-*`，生成固定成员顺序与时间戳的 ZIP、SHA-256、逐文件清单及 `report.json`。构建声明沿用根 CMake 中无窗口目标的限定区段，发现区段、源码输入、静态目标或允许命令变化即要求复核候选范围。打包核对 ZIP 与白名单内容逐字节一致，并拒绝项目内符号链接或目录联接、未列出的本地包含和嵌入的原工程绝对路径。

`--verify` 在项目之外为全开、仅 terrain、全关分别解压同一 ZIP，检查编译单元仅来自解压目录，核对各配置 CTest 登记并运行全部测试及示例。最后从独立消费方通过 `add_subdirectory` 链入候选 core，确认关闭扩展和候选自身示例后仍能运行样例。各阶段日志和失败的配置、编译命令或测试摘要在原证据目录保留，临时复建目录随后释放。相同输入和工具环境应生成同一 ZIP 校验值。报告中的模式记录为空表示尚未独立复建完成，不能作为通过记录。此命令用于源码候选验证；实际游戏入口和各平台仍需各专题的独立回归证据。
