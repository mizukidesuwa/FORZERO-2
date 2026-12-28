# 引擎静态构建与切图检查

## 无窗口复建

在仓库根目录运行。只启用 C++20 和 CTest，不读取游戏版本、地图、存档、SDL、着色器或脚本引擎。

~~~powershell
cmake -S . -B build/scratch/engine-alone -G Ninja -DFORZERO_ENGINE_ONLY=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/scratch/engine-alone --parallel 4
ctest --test-dir build/scratch/engine-alone --output-on-failure
~~~

[模块接口与状态归属](ENGINE_KIT.md#输入输出与状态所有权)列出内核和扩展的输入输出。只复建内核可加 `-DFORZERO_BUILD_TERRAIN=OFF`，保留地形而关闭骑手积分用 `-DFORZERO_BUILD_MOTION=OFF`。游戏层持有骑手与交通快照，`forzero_app` 负责设备与显示。

## 独立 GPU 扩展

[GPU 静态库](../src/gpu/CMakeLists.txt) 单独使用 C++20 和 SDL3。可把整个 `src/gpu` 目录复制到消费项目中，调用 `add_subdirectory(gpu)` 后链接 `forzero::gpu`。独立桌面测试还需 Ninja、glslc、可用的桌面 GPU 和 SDL3 运行库。无窗口内核和现有 0.2.0 源码候选包均不引入 SDL。

~~~powershell
python -B -X utf8 scripts/verify_gpu.py
cmake --build build --target forzero_app --parallel 4
& "build/FORZERO 2.exe" --verify-three-maps --headless --no-audio --ride-frames=90 --save-dir=build/scratch/gpu-check/profiles
~~~

[仓库外验证](../scripts/verify_gpu.py) 只复制扩展和样例到临时目录，构建静态库并运行十一项无窗口 GPU 测试（含静态与动态运动矢量）和索引绘制、运动输入两项纯数据测试，再从[外部应用](../src/gpu/example/consumer/CMakeLists.txt)重新构建并链接同一目标。消费工程独立编译自己的着色器，不读取测试工程的编译产物。日志写入 `build/scratch/gpu-<UTC>/`，失败时保留复建目录。首帧样例回读两种尺寸的中心与背景像素。上传样例验证分页顶点与双层 RGBA 数据、行回调、阻塞和非阻塞提交。候选上传中断或解码失败后回读原资源，安装新场景后回读新数据，再以空场景清退。索引样例核对近远切换、间断区间、不同基顶点、空网格和两遍回放。[材质样例](../src/gpu/example/surface.cpp)以两个透视面片检查遮挡、重绑纹理、深度预写和续画后的等深着色，回读并检查前景、背景墙和空白处的像素。[阴影样例](../src/gpu/example/shadow.cpp)记录无投射物的远近深度通道，检查选择性重建、锚点边界、光照版本、关闭缓存和中止恢复。[投射物样例](../src/gpu/example/caster.cpp) 回读真实 D32 深度，验证实例偏移、16/32 位索引、遮挡和基顶点。[反射样例](../src/gpu/example/reflection.cpp) 验证剪裁方向与边界、视角移动、光照变更、重建、停用与中止。[光场样例](../src/gpu/example/light_field.cpp) 验证采集、上传、双目标注入、两次传播、关闭与重建，回读 RGBA。[动态样例](../src/gpu/example/dynamic.cpp)回读顶点、索引、实例和局部字形更新。[运动输入样例](../src/gpu/example/motion.cpp)检查重排、换代和历史失效。[后处理样例](../src/gpu/example/post.cpp)实测时域首帧、跨帧混合、取消后重新播种、缩放、最终输出和离屏截图回读。正式客户端另验投射物、湿路与水面、切图回滚、重试和设备重建。

[外部应用的完整一帧](../src/gpu/example/consumer/main.cpp)使用静态背景和带透视的移动面板。应用持有几何、镜头、采样器与着色器，一级场景管理静态缓冲和贴图，动态上传更新面板，主场景按深度遮挡，后处理管理历史。连续三次回读核对前后物体、跨帧混合、改变尺寸时历史清空和二倍输出。独立项目可直接构建，依赖 SDL3、C++20 和 glslc。正式游戏仍通过 GpuRenderer 选择材质、光源和后处理参数。

```powershell
cmake -S src/gpu/example/consumer -B build/scratch/gpu-consumer -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/scratch/gpu-consumer
& build/scratch/gpu-consumer/consumer.exe build/scratch/gpu-consumer
```

连续同页长的阻塞加载可复用一个已完成的上传页。场景拥有暂存页，第二次同容量串行上传完成后最多保留一页，上限 8 MiB。换页长或进入交互式上传后释放，未完成的上传按栅栏退役。一级库内部布局有变化，依赖方需重新编译。接口调用方式、内容包和回放格式不变。


| 接口 | 输入、输出与寿命 | 游戏使用方 |
|---|---|---|
| [gpu::Device](../src/gpu/include/gpu/device.hpp) | 调用方初始化 SDL，传入可借用的窗口、呈现偏好和设备偏好。设备持有窗口绑定和可复用的离屏目标，离屏模式可传空窗口。传入着色器路径与绑定数量，返回由调用方释放的着色器。调用方先释放资源，再关闭设备和销毁窗口 | [GpuRenderer](../src/render/gpu_renderer.cpp) 持有设备，决定 HDR、管线、材质、画质和平台诊断。Windows 与 Android 使用 SPIR-V，iOS 使用相应的 MSL 和 `main0` |
| [gpu::Upload](../src/gpu/include/gpu/upload.hpp) | 输入互不依赖的目标缓冲、纹理、源字节或逐行写入回调。上传对象按需持有至多三页暂存和栅栏。非阻塞提交先查询已有页的栅栏，完成的页可在同一次推进内复用，无空页时延后。每次非阻塞推进可指定 1 至 3 页的并发上限，限制新分配和复用范围，已有页保留到释放。源及回调上下文须存活至最后提交。首次推进后封批，`advance(false)` 返回真表示已全部提交，同线程可以接着绘制。需要等 GPU 完成时用 `finish()`，首次提交就用 `finish_serial()` 可把暂存限制到一页。无退役队列时析构等待尚未完成的上传。场景托管队列至多保留六个栅栏，回收前核对完成状态，溢出时等待最早一项。失败时丢弃候选资源 | [MeshUpload](../src/render/mesh_upload.hpp) 规划地图页大小，模型按包合并。阻塞模型和地图加载分别复用一张至多 1 MiB、8 MiB 的页。小地图按估算字节数向上对齐 64 KiB，交互切图最多三块时按需申请，超过三块时同时最多使用两页，按偶数块估算页长并向上对齐 64 KiB。每次推进至多提交三块，纹理整行和栅栏仍会影响总轮数 |
| [gpu::Scene](../src/gpu/include/gpu/scene.hpp) | 在一个设备上持有当前缓冲和纹理。候选接收源字节、二维或数组纹理描述和可选的逐行回调，输出借用句柄。全部提交后才可在同一队列安装，旧句柄用到替换为止。放弃候选即可取消。设备、场景、候选按创建逆序销毁 | [StagedMap](../src/render/gpu_renderer.hpp) 保留生成索引和绘制元数据，适配标牌解码。二级负责源数据、校验与取消决策，先结束切图请求再关闭设备 |
| [gpu::IndexedDrawList](../src/gpu/include/gpu/indexed_draw.hpp) | 输入按网格顺序排列的索引、分块与可见性和远景判定，输出合并后的起点、长度和基顶点。连续八块可预建保守包围盒，粗筛后仍逐块细筛。几何变动后须重建。返回的区间在下一次修改前有效 | 主相机每帧构建一次，深度与颜色两遍复用。反射和阴影通过独立视锥即时提交，视距和材质策略仍归二级 |
| [gpu::SurfacePipeline 与 SurfacePass](../src/gpu/include/gpu/surface.hpp) | 管线持有由调用方的着色器、顶点布局、颜色与深度格式、剔除及深度模式创建的对象，重建失败保留旧对象。通道借用命令、目标、采样器和网格，清空或续画两附件，支持 16/32 位索引、实例、非索引三角形与线段、透明叠加和加色，返回绘制与三角形计数。原生绘制后须重绑，结束通道后再提交 | GpuRenderer 决定预写顺序、着色器、材质参数和湿路采集时机。主视角静态网格与实例复用同一套接口，基础与扩展光照共享深度管线 |
| [gpu::DynamicUpload 与 DynamicBuffer](../src/gpu/include/gpu/dynamic.hpp) | 借用一批顶点、可选索引、追加段和 R8 脏矩形，每个缓冲目标只写一次。上传器持有循环暂存，目标持有按需增长的设备缓冲。返回含对齐的字节数，不提交或等待。设备释放前重置 | GpuRenderer 负责骑手、幽灵、实例、特效与 HUD 数据，保留关卡和字形的更新判定。放弃命令时须重传未生效的数据 |
| [gpu::MotionPart 与 motion_input](../src/gpu/include/gpu/motion.hpp) | 按域、对象、代次、部件、网格来源和顶点对应关系检查可选前帧变换。调用方定义视角历史有效性并持有数据，接口不缓存 | 二级区分本车、其他骑手、幽灵和车流。普通路径只传递标识及当前数据。实验路径另由 ObjectVelocity 持有上一帧状态，无新增协议字段 |
| [gpu::PostProcess](../src/gpu/include/gpu/post.hpp) | 接收借用的全屏三角形着色器、HDR 与显示格式、尺寸、AO 步长和泛光档位。持有管线、场景颜色、深度、湿路、AO、泛光、色调和按需创建的双 RGBA16F 历史。重建成功后替换。录制阶段借用采样器、纹理及一个片元参数块 | GpuRenderer 提供材质参数、视角连续性、运动遮罩与当前投影，成功提交才调用 `finish(true)` 推进矩阵和历史槽位。中断时失效，禁用时释放。保留原有分段诊断，不新增正常帧等待 |
| [gpu::Device::acquire_output](../src/gpu/include/gpu/device.hpp) 与 [gpu::Capture](../src/gpu/include/gpu/post.hpp) | 借用窗口或复用离屏目标，返回命令与输出尺寸。已取得窗口图像时须提交。输出保留开放通道供叠加，之后由调用方结束。截图对象持有临时目标、下载缓冲和映射，等栅栏成功再读取 RGBA8，销毁前用完 | 游戏在原生尺寸画 HUD、安排提交并保存 BMP 和光照元数据。窗口截图先画 RGBA8 再回送显示目标。离屏直接下载 |
| [gpu::ShadowMaps](../src/gpu/include/gpu/shadow.hpp) | 持有近远两张可采样 D32 纹理、远影锚点与版本。按尺寸单独替换，失败保留原件。借用命令，接收锚点、阈值、光照版本、缓存开关和强制刷新位，返回刷新判定与深度通道。单次绘制仍用 `begin_far()`。可在最后一次读取后用 `prepare_far()` 预绘，`end()` 后半成品仍需更新。仅当 `can_resume_far()` 通过才可用 `resume_far()` 加载并补齐，否则重新清空绘制。中止通道用 `abort()`，放弃提交或提交失败须 `invalidate()`。关闭设备前重置 | GpuRenderer 传入画质预算和光照变化，决定投射物与矩阵，缓存命中或续绘时复用原远影矩阵，换场主动失效 |
| [gpu::CasterPipeline 与 CasterPass](../src/gpu/include/gpu/caster.hpp) | 输入借用的着色器、布局、深度偏移与剔除参数，创建 D32 深度管线。编码器借用已打开的深度通道、命令、网格、变换参数与实例范围，复用管线和缓冲绑定并返回计数。由调用方结束通道，设备关闭前重置管线 | GpuRenderer 决定远近视锥、模型、车辆、骑手、外部模型及实例是否投影，静态和动态投射物共用同一绘制接口 |
| [gpu::PlanarReflection、ReflectionRegion 与 ReflectionClip](../src/gpu/include/gpu/reflection.hpp) | 输入格式、尺寸、视点、朝向、时刻、光照版本和刷新阈值，持有反射颜色、D32 深度与上次录制视图，返回借用纹理和通道。接收面四边形经列主序矩阵变换，在反向深度近裁面与视口四边裁剪后加采样余量，输出像素矩形。镜像矩阵、该矩形和位移余量生成保守剔除边界。失败提交须失效，中止调用 `abort()` | GpuRenderer 根据水面可见性延迟分配，无水图释放。二级给出镜像矩阵、风动余量、天气光照版本与材质选择，保留既有刷新间隔和视距 |
| [gpu::LightField](../src/gpu/include/gpu/light_field.hpp) | 持有 RGBA8 与 D16 遮蔽、底面及采集资源和按需分配的辐照图集。输入场景、光照版本、图集原点和开关，`plan()` 返回更新范围。借用管线、采样器、参数与几何及数据写入回调，`record()` 录制采集、注入和两次传播，输出可采样纹理。可见性纹理更换时自动更新，同一纹理内容变化或销毁前用 `invalidate_volume()`，换图或提交失败用 `invalidate()` | GpuRenderer 决定投影区域、天气、画质、重定位、投射物与可见性数据。二级区分未开启、数据缺失和版本不支持，保留原有可选传输数据与回退逻辑 |

接口只涉及绘制资源。游戏仍负责官方图与玩家图校验，保留原有存档、作品、回放和联机协议。光照策略、投射物选择、动态对象、特效、界面和后处理仍由客户端组织。

### 可选 FSR 1 输出

[PostProcess](../src/gpu/include/gpu/post.hpp) 的宿主可提供两个额外的片元着色器 [EASU](../src/gpu/fsr1/easu.frag.glsl) 和 [RCAS](../src/gpu/fsr1/rcas.frag.glsl)。两者使用 [AMD 官方源码](https://github.com/GPUOpen-Effects/FidelityFX-FSR/tree/a21ffb8f6c13233ba336352bdff293894c706575/ffx-fsr) 的 FP32 路径。每个着色器接收一个采样器和一个常量块。未提供时保留普通输出。

场景尺寸由 `resize` 指定。用 `prepare_fsr` 传入目标宽高和 0 到 1 的线性锐化强度。输入是覆盖完整场景的色调映射颜色或时域结果，采样器须钳制到边缘。调用 `fsr_output` 时关闭原有缩放过滤，先在场景尺寸完成抗锯齿，再放大，返回可继续绘制原生界面的渲染通道。每个视图独占场景尺寸的 RGBA8 抗锯齿纹理，只有开启锐化时才申请输出尺寸的 RGBA8 中间纹理。尺寸改变、关闭或释放时由模块回收。二级 [GpuRenderer](../src/render/gpu_renderer.cpp) 管理档位、回退和 HUD。扩展不读取游戏设置、地图或运动矢量。

### 运动矢量与可选 FSR 3.1

一级 `FrameGeneration` 与超分上下文分开，每个视图管理自己的光流、插值上下文和输出纹理。输入为全尺寸无界面 RGBA8、渲染尺寸反向 D32 深度、RG16F 像素运动、抖动、视锥与帧间隔。`record` 返回借用的全尺寸颜色，重置帧仅建立历史，`finish` 接收提交结果。二级负责视图跳变、暂停、提交时序及分别绘制 HUD。新增的中间帧不更新物理、输入、回放或超分历史。

[静态速度](../src/gpu/include/gpu/velocity.hpp)与[物体速度](../src/gpu/include/gpu/object_velocity.hpp)属于一级 GPU 扩展，单独开启 `FORZERO_GPU_VELOCITY` 即可使用。前者根据有限反向深度和相机变换输出不含投影抖动的 RG16F 位移，单位为内部像素，方向由当前指向上一帧。后者按视图持有上次成功提交的对象变换，按可见深度补写刚体速度。动态生成的几何可以只跟踪父坐标系，不假定前后帧顶点序号一致。

独立的 [forzero::fsr31](../src/fsr31/include/fsr31/fsr31.hpp) 依赖 GPU 扩展，在 Windows 和 Android 通过私有 SDL 接口借用原生 Vulkan 资源。Windows 加载 AMD 签名库，Android 使用独立编译的静态超分库。iOS 的 [Metal 适配器](../src/fsr31/metal/fsr31_metal.mm)借用 SDL 当前的命令缓冲与纹理，输入颜色、反向深度、运动矢量和可选响应遮罩，输出全尺寸颜色。SDL 负责提交和资源跟踪。每个视图拥有一个超分上下文，管理时域历史和抖动相位。取消提交、尺寸变更或设备重建后不能沿用原历史。二级渲染器提供相机、车流与骑手绘制列表、雨丝遮罩、视图连续性及提交结果，接收超分后的颜色纹理并绘制 HUD。作品、回放与联机协议不变。玩家画质设置可选读取布尔字段 `frameGeneration`，缺失时关闭。[独立验证与游戏入口](../tools/fsr31/README.md)列出复建方法和未覆盖的动态效果。

## 游戏接入

游戏从 [ride.json](../assets/physics/ride.json) 读取运动参数。一级运动扩展只推进调用方持有的运动状态，按 [RoadQuery](../src/sim/road_query.hpp) 取样。客户端把设备事件或 [测试输入](../src/app/script_inputs.hpp) 转换成单步控制。二级 [ride_step.cpp](../src/race/ride_step.cpp) 使用车库配装和指定的起点创建骑手，未指定时采用当前地图首个出生点。旧整局参数文件不能当作运动配置使用。

官方和玩家地图各自校验，均通过 FZWQ 提供地图能力。每份地图声明桥面、路肩、树干、坡度、导航和活动所需的规则。求解器只读已验证的 [MapFeatures](../src/world/map_features.hpp)。功能关闭、缺少声明、版本不支持和冲突组合分别检查。场景与世界文件须匹配编号、修订和对应的校验值。

[AtomicFile](../src/core/atomic_file.hpp) 接收目标路径和打开模式，持有同目录的临时文件和输出流。调用方创建目录、确定能否覆盖并序列化内容，最后调用 `commit()`。关闭成功后才重命名，写入失败或放弃时清理本次打开的临时文件。每个目标只允许一个写入者，无跨进程锁和断电持久化保证。档案、路线与成绩、活动、生涯、手机、档案选择、骑行记录、皮肤、剧情工坊和场景沿用各自的文本模式与报错。回放的超长降级、自定义音效备份仍由原流程处理。

档案和路线的手写 JSON 通过 `json_escape` 获取不含外层引号的字符串内容，与核心序列化器共用转义规则。系统文件路径用 [path_utf8](../src/core/path_utf8.hpp)，ZIP 条目用 `generic_path_utf8` 保持正斜杠。两者只做编码和分隔符转换，归档路径和成员资格仍由档案模块校验。

[BinaryReader](../src/core/binary_reader.hpp) 在小端平台上读取调用方持有的只读字节。按绝对偏移读取不移动游标，顺序读取成功才推进游标。`take` 借用原数据，缓冲区调整大小后须重新绑定。FZMS、FZPR、FZSG、FZMB、FZWQ 和 GLB 的块头读取共用边界检查，各加载器保留格式版本、校验、大小限制与映射生命周期。GLB 属性查找及组件计数和大小使用 cgltf，保留内嵌数据限制、四元数归一化和整数颜色与纹理坐标转换。

计时赛和分段练习共用 [make_ghost_sample](../src/race/time_trial.cpp)。用未量化的坐标求相对地面高度，朝向保留四位小数，时间、位置、速度、里程和转向保留三位。两种模式仍各自决定采样时机与动作数据，计时赛按原规则去重和压缩。未变更存档、成绩或回放格式。

[固定步入口](../src/race/ride_step.cpp)负责绑定交通代次、跟骑效果、接触顺序和落地反馈。先解交通，位置和冲击计数均未变时才允许好友或车手赛接触。危险状态只推进环境物件。保持原有文件格式、查询次序、驾驶参数和回放数据。道路层通过 [RoadQuery](../src/sim/road_query.hpp) 提供，交通按隧道和车道朝向区分上下层。缺少邻近道路数据时不触发道路救援。

[分阶段加载](../src/core/staged_load.hpp) 只发布当前请求。二级在工作线程读取并校验地图，主线程分帧提交上传，检查联机地图修订后再安装。取消或失败不会替换当前场景。只读诊断返回状态、代次、推进次数、目标和错误，客户端切图恢复检查输出 `[LOAD]`。静态网格和标牌视图共同持有不可变源，完成最后一次拷贝后才能交后台释放。

## 对照命令

从项目根目录使用独立进程比较直接映射和整文件缓冲。每轮交换读取顺序，同一解码器检查场景、世界、标牌、物件校验字段及网格数量。耗时包含打开文件、CRC 和解码；不包含运行期安装或整图上传。实验不会替换 JSON 解析器或改写资源。

~~~powershell
cmake --build build --target forzero_asset_probe forzero_map_package_check forzero_app --parallel 8
python -B -X utf8 scripts/compare_scene_reads.py --repeat 6
ctest --test-dir build -R '^(drive|grades|map_package|playback|traffic|friends)$' --output-on-failure
~~~

分开运行核显切图计时和恢复测试。计时使用新名称，已存在的结果会拒绝覆盖。每次分别经过伦敦与粤海各 12 次，每次换图后驻留 90 帧。日志中 `staging` 表示实际分配的上传暂存字节，`ctrl` 是接受首次油门输入的耗时，`first_submit` 是首个可控帧提交耗时。DXGI 和进程内存分别报告，进程峰值会延续至后续访问。

~~~powershell
python -B scripts/capture_retention.py
python -B -X utf8 scripts/measure_performance.py --name j3-recheck --adapter low --repeat 1 --cases maps --loops 12
& "build/FORZERO 2.exe" --verify-three-maps --no-audio --ride-frames=90 --save-dir=build/scratch/engine-recovery/profiles
python -B scripts/capture_retention.py
~~~

## Windows 开发记录（2026-12-25）

- 无窗口程序在两个全新临时目录中仅复制依赖闭包、测试和根构建文件，未复制游戏层、内容包、版本文件或 SDL。启用扩展 9/9，禁用地形和骑手 7/7。原始记录见 `build/scratch/engine-alone/isolated-final.log`。正式游戏和工具重链通过，日志 `game-retry.log`。同次选测中驾驶、坡面、回放、地图包、交通、好友和 6 个独立模块通过，探索测试报 `skipped gates accepted`，其后修复另验。
- 双轴材质同一测例各 12,000 步，先预热再统计普通堆分配。旧逻辑 24,000 次，复用容器后 0 次，均执行 24,000 次有序查询，最终容量均为 2。覆盖不完整前值、单轮悬空和干湿交替。原始记录 `wheel_before.log` 和 `wheel_after.log`，限该测例和本机标准库。
- FZMB 两种来源各运行 6 次，报告 `build/scratch/engine-alone/reads.json`。下表为进程中位数。两图的配对信息、源校验字段、部件和标牌组数一致，截断和不支持的版本均被拒绝。映射减少私有提交，未证明更快。保留原有映射优先、映射不可用时缓冲的路径。本次不涉及大型 JSON 直接解码到领域对象或 ImGui 诊断面板。

| 地图与来源 | 打开并解码 ms | 峰值工作集 MiB | 峰值提交 MiB |
|---|---:|---:|---:|
| 伦敦映射 | 19.29 | 41.43 | 5.62 |
| 伦敦缓冲 | 19.08 | 41.49 | 35.64 |
| 粤海映射 | 37.38 | 69.79 | 6.81 |
| 粤海缓冲 | 31.70 | 69.85 | 64.06 |

### 第一轮切图对照（已移除两页实验开关）

AMD Radeon 610M，1600×900、Clear、100%、立即呈现。相同 EXE 的 SHA-256 为 `d49e58b8498015f77727d26f0d356cbfc22626384ddde66d71409d89fb2fa355`。先三页再两页，各一进程 12 轮往返，未经冷缓存控制。见 `build/performance/j3-engine-3/report.json`、`build/performance/j3-engine-2/report.json` 与 `build/scratch/engine-alone/j3.json`。除最慢帧外为各图 12 次的中位数。

| 目标与页数 | 暂存 MiB | 旧图释放 ms | 可控 ms | 首次提交 ms | 最慢切换帧 ms | 重叠私有提交 MiB | 重叠工作集 MiB | DXGI 本地重叠 MiB |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| 粤海 3 | 24 | 186.27 | 188.61 | 202.17 | 33.06 | 528.36 | 410.06 | 357.92 |
| 粤海 2 | 16 | 275.94 | 278.55 | 294.18 | 31.38 | 620.22 | 657.75 | 349.42 |
| 伦敦 3 | 24 | 140.52 | 145.02 | 155.50 | 25.91 | 540.73 | 402.97 | 357.92 |
| 伦敦 2 | 16 | 169.20 | 172.59 | 184.35 | 24.43 | 557.48 | 566.29 | 349.42 |

两页组与三页组的 DXGI 非本地占用均为零，地图静态资源字节重复访问一致。三页与两页进程峰值工作集分别为 481.24 和 674.34 MiB，峰值提交分别为 666.41 和 728.36 MiB。两页组的首次可控帧更晚，且整体峰值未降，保留三页默认。单次顺序实验不能归因于泄漏。旧图释放时点指调用方交回所有权，GPU 在途资源仍受驱动管理。后续可单独对照末页和安装错帧，另验独显、移动设备、真机长时热稳态和真实局域网。

同一 EXE 在 `--verify-three-maps --ride-frames=90` 通过中途取消保留原图、上传失败、已就绪取消、被新请求替代和重试。日志见 `build/scratch/directions-integration/recovery-1/recovery.log`。第二轮继续检验安装时机和资源占用。

### 第二轮切图对照（保留按需分配和数组移交）

同一台核显机器和显示设置，各组独立进程往返 12 轮，共 168 次切换。测试版 SHA-256 为 `f0f5071847a79f4229e5cd8b1b415d3186516743f83bc96cd8a3859d27f127a8`。每组仅切换上传策略，未控制冷缓存。按执行顺序列出 `build/performance/j3-r2-组名/report.json` 的结果，汇总见 `build/scratch/engine-j3/summary-baseline-rev.json`。`baseline` 固定三页各 8 MiB，`defer` 推迟一帧安装，`move` 移交数组，`compact` 按需定页长，`both` 合用后两项。末两组反序复测定页长和基准。

每格按粤海 / 伦敦排列，耗时为 ms，内存为 MiB。最慢帧取各方向最大间隔，末两列为整个进程峰值，其余为各方向中位数。非本地重叠均为零。

| 组名 | 首次可控 | 首次提交 | 旧图释放 | 最慢帧 | 重叠私有提交 | 重叠工作集 | DXGI 本地重叠 | 峰值工作集 | 峰值提交 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 184.30 / 139.08 | 198.91 / 152.41 | 181.53 / 135.98 | 30.71 / 26.99 | 529.68 / 548.28 | 507.52 / 499.58 | 358.42 / 358.42 | 540.27 | 702.81 |
| defer | 200.95 / 156.26 | 217.44 / 167.43 | 198.76 / 153.58 | 32.40 / 22.07 | 502.81 / 508.94 | 477.43 / 453.64 | 358.42 / 358.42 | 521.09 | 668.93 |
| move | 183.36 / 140.63 | 196.18 / 154.12 | 180.56 / 137.88 | 32.41 / 26.02 | 505.97 / 509.16 | 479.62 / 455.04 | 358.42 / 358.42 | 520.80 | 669.22 |
| compact | 181.38 / 142.69 | 194.14 / 155.77 | 179.27 / 139.95 | 31.35 / 27.04 | 521.31 / 514.88 | 491.20 / 459.57 | 357.48 / 354.86 | 531.07 | 679.00 |
| both | 186.02 / 141.06 | 198.44 / 153.95 | 183.68 / 137.66 | 31.77 / 26.63 | 514.52 / 512.75 | 451.13 / 425.46 | 357.48 / 354.86 | 472.61 | 645.29 |
| compact-rev | 181.32 / 140.17 | 194.75 / 152.88 | 179.22 / 137.23 | 37.86 / 27.31 | 513.04 / 512.18 | 452.61 / 426.55 | 357.48 / 354.86 | 472.57 | 645.22 |
| baseline-rev | 181.92 / 142.58 | 194.05 / 156.23 | 179.53 / 139.61 | 33.25 / 26.61 | 505.02 / 505.32 | 444.98 / 419.21 | 358.17 / 357.92 | 466.75 | 637.56 |

推迟一帧安装使首次可控晚了 16.65 / 17.18 ms，未压低两图中的最慢帧，已撤回。固定页长基准的进程峰值工作集两次相差 73.51 MiB。各组的耗时和进程内存有波动，不能据此认定提速、缓解卡顿或降低进程内存。

- 异步加载线程按实际网格、物件和纹理尺寸估算页长，预留纹理行和层对齐空间，再向上取整到 64 KiB。每页至多 8 MiB，空数据和可能现场生成空间索引的网格沿用上限。渲染线程仍用三页。粤海 / 伦敦暂存从 24 MiB 降至 **23.0625 / 20.4375 MiB**，分别节省 **0.9375 / 3.5625 MiB**。DXGI 本地重叠中位数在正反序均降低。两图上传块数维持 9 / 5，分别跨 5 / 3 帧。八张官方图的无设备上传计划对照均未增加块数，见 `build/scratch/engine-j3/plan-final.log`。
- 异步请求把灯位、映射子网格分块和物件实例数组所有权交给候选场景，粤海 / 伦敦每次少复制 **1,110,112 / 462,936 字节**的 CPU 数据。上传依赖的源视图仍保留到最后一次提交，启动加载借用的只读包保持完整。两图静态资源始终为 77,172,781 / 38,110,698 字节，往返前后的新旧图资源数值相接，几何和标牌计数一致。取消或失败时销毁候选场景，旧场景仍可骑行。

移除策略开关后保留只读计数 `page_bytes`、`upload_blocks`、`moved_bytes`、`last_upload`。以上命令可复测当前策略。收口重链后 EXE 的 SHA-256 为 `245356ccc5bd41aca12ad9e78e4b8139cd964370000fb9d2fc1b238361c67fd1`。`--verify-three-maps` 通过取消、损坏输入、部分上传失败、已就绪取消、新请求替换、重试及设备重建，粤海重试记录 9 块、每页 8,060,928 字节、合计 24,182,784 字节，移交 1,110,112 字节。见 `build/scratch/engine-j3/final-build.log` 和 `build/scratch/engine-j3/recovery.log`。收口版未重复七组计时，本轮未在独显、移动真机或玩家地图上测量 GPU 切图。
