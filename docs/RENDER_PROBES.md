# 渲染对照

## 专题二远景与实骑

### 武理「佰港城夜归」

从佰港城外街右转进丁字桥南路，沿长直道过缓右弯，正对文治街社区高楼。窗格比墙面突出约 28 mm。原投影把远处几何压在接近 1 的深度值上，运动时整排玻璃和墙面会交替胜出。第一人称还会稳定地只画墙。停车截图无法排除这两种故障。

- 通用相机接收实际视点、视场角、宽高比和裁剪距离，在合成视图矩阵前构造反向 Z 投影。场景仍使用 D32 浮点深度和原近远平面，近为 1，远为 0。主画面和倒影按更近者通过，天空只填空处，握把、湿路、水面裁剪与屏幕空间效果沿用同一约定。距离还原见 [scene_depth.h](../src/render/scene_depth.h)。光源阴影和高度场使用各自投影。
- [独立相机检查](../src/tools/frame_prepare_check.cpp)覆盖三种近裁剪距离和偏离原点的运动相机。[实骑脚本](../scripts/verify_scene_depth.py)从登记路线取出发姿态，关闭自由车流，按实测相机逐帧投影顶层窗格。每扇窗须比相邻窗框暗 15 个色阶以上，整排窗中心平均亮度相邻帧变化小于 2，近处有窗内阴影时小于 6。约 375 m 处只采没有树冠遮挡的 4 扇，其余位置采 12 扇。地点与阈值只存在于验收脚本。
- Windows 2026-12-26，晴天正午、1600×900、Clear 100%。第三人称从第 390 到 428 tick 每两步采一帧，约 220 m 处旧版峰值 50.87，修复后两卡均为 0.09。旧版第一人称变化只有 0.02，窗框对比度却接近零。修复后两卡对比度均大于 44。两卡分别通过远处、停车、缓弯、第一人称、转向、接近和近景共 128 帧。
- 管理学院楼牌面由办公楼和校园布景两处生成。保留楼体主牌、与雨棚留出 4 cm，移除武理 7 块重复蓝牌及背板。共用楼体的广工和郑大同步更新牌位。登记武理的道路查询、场景实例、路线和地图版本不变，未引入另行预览的美术改动。

### 同画质帧耗

Windows Release、Vulkan、立即呈现、无音频，固定相同输入和登记资源，前 120 帧预热。每组新旧交替运行三轮，表中为各轮统计量的中位数，单位 ms。武理每轮计 1680 帧，粤海计 1101 帧。以下是隔离专题二改动的测量，避免将同期交通与界面改动算入。整合版另行复测。

| 设备和场景 | 平均帧耗 | P95 | P99 |
|---|---:|---:|---:|
| Radeon 610M 武理 | 19.715 → 10.959 | 21.481 → 13.029 | 22.916 → 14.601 |
| Radeon 610M 粤海 | 14.118 → 10.849 | 17.115 → 12.860 | 17.953 → 14.235 |
| RTX 5070 Ti Laptop 武理 | 1.112 → 0.783 | 1.370 → 1.077 | 1.486 → 1.526 |
| RTX 5070 Ti Laptop 粤海 | 0.818 → 0.724 | 1.219 → 1.180 | 1.502 → 1.524 |

主场景按材质和实例先写建筑、植被、路边物件及湿路的深度，使用相同的风动、远近模型覆盖与顶点变换，再对可见像素计算光照。干路和稀疏表面保留一次绘制。没有新增全屏纹理。代价是武理主场景平均绘制数约从 240 增至 394，粤海从 264 增至 460。独显 P99 没有同步改善，移动设备需独立计时。

核显干路诊断中，武理静态与实例的等待时间合计从 13.67 降至 4.63 ms，另付 0.98 ms 深度开销。粤海从 9.17 降至 5.41 ms，深度开销 0.87 ms。诊断分段会主动提交并等待，只用于判断成本来源。固定深度修复再比较着色优化，晴天 17 帧、雨天组合效果 21 帧中 22 帧逐像素相同，其余有少量像素差异，单帧最大平均绝对误差为 0.0041（0–255），4884 个运动采样一致。

### 伦敦与粤海往返

每轮 8 次往返，每设备、版本、方向共 24 次。分别列出从请求到首个可控制输入、首次提交及从请求到交接后第 4 帧内最大帧间隔的中位数，单位 ms。中位数不能代表单次最坏情况。

| 设备与目的地 | 首次可控 | 首次提交 | 切图期间最慢间隔 |
|---|---:|---:|---:|
| Radeon 610M 粤海 | 191.637 → 136.837 | 204.528 → 144.423 | 29.632 → 20.140 |
| Radeon 610M 伦敦 | 140.575 → 68.415 | 153.529 → 77.321 | 24.065 → 16.874 |
| RTX 5070 Ti Laptop 粤海 | 97.816 → 71.070 | 100.483 → 73.933 | 11.211 → 7.112 |
| RTX 5070 Ti Laptop 伦敦 | 97.221 → 42.331 | 99.102 → 44.234 | 8.404 → 7.735 |

核显基线在 48 次交接中有 47 次最慢帧落在交接后第 2 帧。调整上传顺序后，进入粤海有 23/24 次落在交接前 1 帧，进入伦敦仍有 19/24 次在交接后第 2 帧。独显多数仍在交接当帧，单次最坏间隔 12.44 → 12.77 ms。把全部纹理移到最前会拖慢核显进入粤海，未采用。

- [上传器](../src/render/mesh_upload.hpp)在交互式切图时将部分独立几何块放到尾部，维持纹理行与 mipmap 的依赖顺序，上传页数上限不变。二进制资源仍逐字节做 IEEE CRC-32 校验，支持的处理器加速，其他处理器走原表算法。
- [路线图缓存](../src/race/workshop_network.hpp)按输入文件完整字节复用最近两份不可变路网。骑行会话持有，待切换地图复制引用，取消或失败不能改写现有缓存。访问地图仍重建探索和赛局状态。玩家已安装地图和未提供路网的地图沿用原分支，未知版本与无效数据分别处理。没有修改存档、作品或回放格式。
- 三轮进程提交峰值中位数，核显 667.7 → 714.1 MiB，独显 808.4 → 731.2 MiB。峰值工作集分别为 525.6 → 527.7、346.6 → 347.3 MiB。整合版先后两次各跑 12 次往返，进程提交峰值核显 656.4、719.3 MiB，独显 828.5、823.9 MiB。两地图每次回访的静态 GPU 资源字节数一致，后 6 次回访同图本地显存读数稳定。未证实进程峰值下降，也不能据此排除长期泄漏。

复现时给不同构建指定各自的 `--build` 和新名称，另换 `--adapter high`。主场景诊断与正式帧耗分开运行。

~~~powershell
python -B -X utf8 scripts/measure_performance.py --name scene-low --adapter low --repeat 3 --loops 8 --cases ride yuehai maps
python -B -X utf8 scripts/measure_performance.py --name stages-low --adapter low --repeat 1 --gpu stages --scene-probe full --cases ride yuehai
~~~

## J2 主场景分段

同一份 Beta 11 构建 14 的 Windows 对象文件只替换渲染器与对应着色器，在 AMD Radeon 610M、Vulkan、1600×900、Clear 100%、立即呈现、关闭音频下复放武理大道和手机操作。保留前 120 帧日志，各指标从第 121 帧开始统计。

~~~powershell
python -B scripts/capture_retention.py
python -B -X utf8 scripts/measure_performance.py --name probe-full --gpu stages --scene-probe full --repeat 1 --cases ride
python -B -X utf8 scripts/measure_performance.py --name probe-geometry --gpu stages --scene-probe geometry --repeat 1 --cases ride
~~~

诊断在干燥主场景中拆开五组命令，分别提交并等待，输出每帧 `[SCENE]` 与汇总 `scene_ms`。两次平均 240 次主绘制、282936 个三角形。第二次保留同一绘制清单，仅允许 1×1 裁剪区通过，仍含提交、顶点、部分光栅和同步成本。驱动可提前剔除裁剪区外的工作，两列之差只能定位像素覆盖相关开销。每次空提交等待约 0.05 ms。诊断不用于正式计时或验图。

| 武理平均等待 ms | 静态 | 路边实例 | 天空 | 标牌 | 动态及特效 |
|---|---:|---:|---:|---:|---:|
| [完整覆盖](../build/performance/j2-scene-full/scene.json) | 4.490 | 9.087 | 0.185 | 0.090 | 0.273 |
| [1×1 裁剪](../build/performance/j2-scene-geometry/scene.json) | 0.405 | 0.453 | 0.070 | 0.064 | 0.088 |

按相机水平距离把静态网格分为 64 m 内外两组，组内仍合批。单次[武理筛查](../build/performance/j2-near/report.json)为 19.62 / 21.51 / 22.41 ms（平均、P95、P99）。没有改善，未并入客户端。

### 材质常量专化实验

在同一个 `world.frag.glsl` 中固定路边实例的材质号 0，保留双面叶片、风摆和互补渐隐。先跑专化版，再用同轮未改的 Beta 11 客户端复测，两例交错，每例三次。每次按帧时间分布计算平均、P95、P99 和最慢一帧，再各取三次中位数。下表单位毫秒，[原版](../build/performance/j2-same-run/report.json)、[实验](../build/performance/j2-prop1/report.json)和[差分](../build/performance/j2-prop1/compare.json)保留。测试发生在天光、材质、时域和新玩法合入之前。

| 场景 | 平均 | P95 | P99 | 最慢 | 峰值工作集 / 末帧私有 MiB |
|---|---:|---:|---:|---:|---:|
| 武理原版 | 19.474 | 21.370 | 22.476 | 23.982 | 213.3 / 341.6 |
| 武理专化 | 18.258 | 20.160 | 21.064 | 22.989 | 213.6 / 343.1 |
| 粤海原版 | 14.501 | 17.160 | 18.310 | 19.541 | 239.0 / 340.9 |
| 粤海专化 | 14.407 | 17.190 | 18.445 | 19.859 | 238.8 / 341.1 |

武理均值减少 1.216 ms，粤海的三轮高分位分布重叠，未证明有收益。两图的绘制次数和三角形数量保持一致。分开的 17 张图有 15 张逐像素相同，武理 960 帧和 1680 帧分别有 1 和 3 个像素差一个 8 位色阶。[开启编译优化](../build/performance/j2-prop1-day/rgb.json)和[关闭编译优化](../build/performance/j2-prop2-day/rgb.json)均未通过 `--exact`。粤海 [1221 条连续运动记录](../build/performance/j2-prop1-day/motion.json)一致。

~~~powershell
python -B -X utf8 scripts/measure_performance.py --build build/scratch/j2/prop1 --name prop-repeat --repeat 3 --cases ride yuehai
python -B -X utf8 scripts/measure_performance.py --build build/scratch/j2/base --name base-repeat --repeat 3 --cases ride yuehai
python -B -X utf8 scripts/compare_performance.py build/performance/base-repeat build/performance/prop-repeat
python -B -X utf8 scripts/compare_frames.py build/performance/j2-base-day build/performance/j2-prop1-day --motion-out build/scratch/j2/motion-repeat.json --exact
~~~

## 天光与材质

`src/engine/lighting.hpp` 仅依赖标准库。一级接收归一化太阳高度、日照、云量、降水、能见度（米）和时间（秒），返回直射和漫射增益、消光系数、地平线混合、云层投影和遮光量。无数据、不支持的版本和非法输入分别返回 `Missing`、`Unsupported` 和 `Invalid`。各类表面只读湿度，输出粗糙度、反射率、漫反射增益和表层强度。轮影接受支撑、抬轮量与间隙。状态由游戏持有，模拟、存档里的驾驶参数、碰撞和回放格式不变。

二级沿用原有太阳、调色与天气时钟。天光和地面使用同一份云密度纹理和世界投影，局部光场在相机周围渐隐。道路与铺装用材质号 2、10，建筑 0，植被 3 或实例标记，车身和骑手 5、13，水面 4。外部 PBR 和标牌保留原材质。接触影读前叉、轮毂、轮径和支撑状态。画质页独立保存 `skyLighting`、`surfaceResponse`，旧档缺项和恢复默认时均关闭。

在开发截图命令前设置 `$env:FZ_LIGHTING_REFERENCE='1'`，客户端在每张室外 BMP 旁生成同名 `.lighting.json`。版本 1 包含地图标识与修订、相机正交基和半视场正切、线性颜色、太阳方向、湿度、曝光、可选材质表和两项启用状态。几何由离线工具读取同一修订的场景和路边实例，材质表只在 `surfaceResponse=true` 时应用。截图后执行 `$env:FZ_LIGHTING_REFERENCE=$null`。

### 默认路径复核

武理[同一原版复拍](../build/performance/j2-base-recheck/rgb.json)的 10 张全部相同。路边实例专化只随动态天光、材质或有效的方向间接光启用。关闭新功能时，world、opaque、label、sky、fxaa 和 rad_inject 这六个片元着色器的 SPIR-V 与 J2 原版逐字节相同。中途[集成复拍](../build/performance/e12-off/rgb.json)的 17 张中 16 张相同，另一张 avenue-1200 的 30184 个差异像素均在发现提示框 横坐标 543 至 1056、纵坐标 91 至 149 内，粤海 [1221 条运动记录](../build/performance/e12-off/motion.json)相同。该次集成复拍未通过全画面精确比对。

## 开关与场景验证

| 画质与帧率 | 命令行 | 存档字段 | 依赖和回退 |
|---|---|---|---|
| 动态天光与云影 | --sky-lighting | skyLighting | 无天气数据时沿用原有光照 |
| 材质与接触影 | --surface-response | surfaceResponse | 未知材质保持原响应 |
| 运动细节过滤 | --motion-filter | motionFilter | 独立空间过滤，无需帧历史 |
| 时域稳定 | --temporal | temporal | 设备无法采样和渲染 RGBA16F、管线或纹理创建失败时显示不可用 |
| 场所布景 | --place-dressing | placeDressing | 上层按场所数据提供实例 |
| 方向间接光 | --transfer-lighting | transferLighting | 间接光照已关或缓存不可用时给出对应提示 |

各项默认关闭，不改变现有画质预设。Windows Vulkan 客户端的 --verify-environment 以键盘和 SDL 触摸事件操作菜单，检查渲染器实际配置、保存后重读与恢复默认。1280×720、[414×896](../build/performance/f2-check/portrait/graphics-custom.bmp)、[360×640](../build/performance/f2-check/small/graphics-custom.bmp) 均通过。选项使用原菜单通用动作，未在本次专项逐项实测物理手柄和真机触控。

~~~powershell
ctest --test-dir build -R 'lighting_check|view_history_check|transfer_check' --output-on-failure
python -B -X utf8 scripts/render_samples.py --name light-base --reference-only
python -B -X utf8 scripts/render_samples.py --name light-cached --transfer-lighting
& 'build/FORZERO 2.exe' --verify-environment --no-audio --low-power --present-mode=immediate --width=360 --height=640 --save-dir=build/scratch/light-menu/profile --capture-dir=build/scratch/light-menu/frames
~~~

对照脚本在 build/performance 下创建新目录，保留客户端命令、日志、原尺寸 BMP 和参数。每次使用新名称。参考参数另含 meshCrc、transferLighting、motionFilter、temporal、historyReused 和 historyProbe。CRC 与地图标识、修订共同匹配当前几何。大潭和武理各取相同输入的第 360 tick。完整样本再含大潭 17:50 多云、布鲁姆斯伯里 20:00 雨天、玩家 Harbor 和武理全关。时间与天气在同一相机轨迹上固定，连续变化另由 lighting_check 的千步扫描覆盖。

## F2 方向间接光

F1 校验缓存后，渲染器沿既有 64×16×64 辐照网格的吸附原点提取四向可见度，上传到一张 256×256 RGBA8 纹理，额外 256 KiB。只在原点变化或缓存失效时重新上传。方向顺序为 +X、−X、+Z、−Z，各通道 0 表示无样本，1 到 255 映射到 0 至 1。入射方向越接近水平，直接光遮挡越依赖该方向。侧向可见度决定天空漫射贡献，开阔处降低侧向遮挡权重。近处骑手和交通物体在接收面补偿动态遮挡，每帧最多五个，14 至 20 米渐隐。物体过密时该上限仍可能使遮挡提前消失。

缺失、版本不支持、损坏、配对不符或 GPU 上传不可用时继续使用原有间接光。打开新项且下层间接光关闭时保持用户原设置。官方[大潭](../build/performance/f2-adaptive/tai-tam-tuk/frame-01-tick360.bmp)和[武理](../build/performance/f2-adaptive/whut/frame-01-tick360.bmp)运行时均读到对应缓存。相对同天光材质的缓存关闭样本，整图 RGB 平均绝对差分别为 0.3645 和 0.3617。无缓存的[玩家地图](../build/performance/f2-adaptive/player/frame-01-tick360.bmp)和关闭该项的[同一场景](../build/performance/e12-scenes/player/frame-01-tick360.bmp)逐像素一致。全关武理复拍也逐像素一致。

[离线双种子比较](../build/scratch/reference-f3-sweep512/report.json)按 512 样本每像素、静态区域和 8 位 PNG 参考进行。武理的 RGB 平均绝对误差变化 −0.100 和 −0.100，大潭 +0.191 和 +0.192。大潭暗区相对关闭时仍暗约 1.28 个色阶。初版额外暗化更多，混合已有遮挡以及[固定侧向权重](../build/scratch/reference-f3-visibility/report.json)两种实验没有同时改善两个场景。保留自适应权重并默认关闭，未证实普遍改善。

## F3 吸附原点与建筑亮度

日间、落日和雨夜的 Windows 样本使用相同脚本输入、第三人称、960×540 和 100% 比例。在每种条件下都开启动态天光、材质，关闭时域与空间过滤，只切换方向间接光。逐帧追踪相机时客户端关闭自由交通。先用 transfer_bytes 找到 262144 字节的完整可见度上传，排除初次填充，并用相机轨迹复算原点。每个孤立切换截取前后三帧，另取前后各一个运动相近的非切换帧对。两轮检查运动轨迹、场景标识与校验码、实绘大小、天气、相机及每帧绘制统计。两次截图的差分再作相邻帧差，可以观察可选效果变化，仍含光照自身的运动、遮挡和量化影响。

在[日间 R5 报告](../build/scratch/directions-integration/gpu-boundary-r5/report.json)中，武理 617 帧残差均值未超过对照帧最大值。粤海 175、277 帧分别超过 0.0142 和 0.0358 个 8 位色阶，局部 32 像素方块变化更明显。为检查开关两侧是否都有跳变，按日间峰值区域的像素中心向配对的 FZMS 建筑三角面投射射线，将交点投影到前后三帧，双线性采样两组最终 RGB。只保留六帧都在屏内的点，使用 0.2126、0.7152、0.0722 加权计算屏幕亮度。表中为切换帧相对上一帧的区域亮度均值变化，单位为 8 位色阶。

| R5 粤海 | 区域左上角与共同点数 | 日间关 / 开 | 落日关 / 开 | 雨夜关 / 开 |
|---|---|---:|---:|---:|
| 175 帧，高度原点 −16 → 0 米 | (0, 0)，766 | +26.10 / +23.63 | +10.73 / +9.79 | 缺同一切换样本 |
| 277 帧，横向原点 0 → −64 米 | (352, 224)，1024 | +13.29 / +10.13 | +4.77 / +3.03 | +7.68 / +6.89 |

同一立面的相邻采样可用于排查普通运动。277 帧内侧对照区日间只变化 −0.26 / −0.28。175 帧没有水平光场更新，单看 field 会漏检。两个峰值在关闭方向间接光后仍存在。重投影只考虑建筑网格，没有读取 GPU 深度，其他前景可能遮挡部分样本。

### 可选路径的连续渐隐

体积网格以 4 米为一格，水平半径 128 米，垂向半径 32 米。水平中心按 64 米对齐，保留至相机偏离超过 52 米。高度独立按最近 16 米对齐，最大偏差 8 米。冠层参考面另有 16 米偏移，不参与体积高度吸附。因此任意有效原点都覆盖相机周围水平 76 米、垂向 24 米的区域。渲染器将这两个半径换算为 19 和 6 格，写入原有顶点常量 uWind.zw。只有方向间接光和配对体积均有效时才写入。关闭、缺少缓存或缓存无效时保持原有采样。

顶点先沿法线偏移 1.45 米，再计算该采样点离连续区域与实际体积边界的较小距离，沿用 0.6 到 3 格的渐隐。相对相机的水平两轴偏移各不超过 64 米、垂向偏移不超过 12 米时为全权重。任一水平轴达到 73.6 米或垂向达到 21.6 米时降为零。非零样本距图集边界大于半格，可供插值。较远和较高的建筑可能少收部分反弹光，边界处间接光传播所依赖的相邻体素也仍可能改变。没有新增纹理、历史、绑定、图集上传或 GPU 同步。Windows、Android 和 Apple 共用这个顶点着色器，均需重新生成各自的着色器产物，常量布局、缓存及回放格式不变。

R5 固定交点的顶点渐隐权重可按上述公式离线估计，再用交点的重心坐标插值。175 帧峰值区域的旧模型均值为 0.3486 → 1，新模型为 0.3484 → 0.3489。277 帧为 0.0406 → 1 和 0.0359 → 0.0412。这些数值只表示模型权重。实测亮度还受体积内容、表面材质和后处理影响。验收需单独比较开启方向间接光的两版亮度，并逐像素确认关闭组保持原样。若关闭组依然存在原有跳变，开关差分可能随开启组改善而增大。

在本地保留的专项环境中，以下命令重读已有样本、进行无地图合成检查并比较同条件的两版结果。比较时替换为已采集的运行名。落日和雨夜分别对应采集参数 --condition sunset 和 --condition rain-night。合成检查覆盖 76830 个顶点采样，验证三个轴的单独及联合切换、整格插值所需边距、近处权重和 1 厘米移动的连续性。固定相机在两种有效吸附原点间切换的最大权重变化由 1 降至 0。

~~~powershell
$p='build/scratch/directions-integration'
& "$p/reference-env/Scripts/python.exe" -B "$p/gpu_boundary.py" gpu-boundary-r5 --analyze-only
& "$p/reference-env/Scripts/python.exe" -B "$p/gpu_boundary_facade.py" --self-test
& "$p/reference-env/Scripts/python.exe" -B "$p/gpu_boundary_facade.py" gpu-boundary-r6 --compare gpu-boundary-r5
~~~

### R7 候选的长三角形间接光补偿

武理日间第 617 帧左侧道路上，772 个重投影采样点离相机的距离中位数为 24.03 米，所在三角形的最长边中位数却有 113.31 米。远端顶点离开有效光场会压低近处的插值结果。R6 连续渐隐使该区域切换时的平均亮度变化从 R5 的 +10.83 降至 −0.55，但切换后三帧比 R5 平均暗 11.35 个色阶。[独立 RGB 候选](../build/scratch/directions-integration/gpu-boundary-color/whut.json)在相同采样点的切换变化为 −0.56，后三帧相对 R5 的差值缩小至 −0.73。这是局部场景对照，最终集成版本仍需单独复验。

R7 在位置 10 增加一个透视校正的标量插值量 w，表示顶点间接光采样的渐隐权重。渲染器只在方向间接光和配对体积有效时，把相同的水平与垂向有效半径传给顶点常量 uWind.zw、片元常量 uScreenSize.zw。镜面绘制只改 uScreenSize.xy 的目标尺寸。计算片元采样点与相机的距离时，根据水位和反射眼高还原主视图眼高，使两端使用同一光场。关闭或缺少可用缓存时 w 为零，保留原有间接光路径。

片元计算同一连续区域在实际采样位置的目标权重 t。当 0 < w < 1 且 t > w 时，补偿后的有效权重为 w + (t − w) × C(w)，其中 C(w) = 1 − (1 − w)³ × (1 + 3w)。增益中的 C(w) / w 用多项式 w × (6 − 8w + 3w²) 求值，避免除以微小权重。仅对辐照 RGB 乘增益。Alpha 存储几何遮挡，继续按原权重计算，避免把少量有效顶点的遮挡扩展到整面。原本没有样本的表面不会凭空获得辐照，权重已满或目标更低时不作补偿。

上述 --self-test 还覆盖 101101 组 w 和 t，检查单调性、边界、低权重及四个水面高度。数值扫描中的最大增益约为 1.8154。这个方法不能恢复完全丢失的光照方向，少数顶点也可能带来偏色和局部过亮。新增开销主要是标量插值和混合权重片元上的运算，不增加采样次数。Windows、Android 与 Apple 均应配套重建顶点和片元程序，并复查开关关闭时的 RGB、开启时的固定位置亮度和整帧成本。

## G1 到 G3 运动与历史

回放切换跟拍车辆、变更路边机位或跳转时间时会变更视图标识。即使两辆车距离很近、朝向相同，也不会沿用上一视图。渲染器在尝试取得交换链图像前处理复位和切镜信号，提交失败则放弃这一帧的历史。可以用 `ctest --test-dir build --output-on-failure -R "^(view_history_check|playback)$"` 复验。

设备第一次真正读取并成功提交上一帧历史时会打印 `Temporal history active: 宽x高`。关闭该项、首帧填充和几何诊断都不会产生这条记录。看到 `Temporal history unavailable` 时按回退路径核查，不把开关位置当成已启用的证据。

一级 view_history.hpp 只依赖标准库。调用方持有上一帧的视图、场景代次、尺寸、相机姿态和时间。只有相邻有效帧且视角、位移和时间差满足阈值才允许复用。切镜、复位、倒回、换图、尺寸或画质变化会使历史失效。二级由渲染器保存当前视图的两张 RGBA16F，切换视图后重新填充，关闭时释放。不为其他视图保留副本。两张共 16 字节每渲染像素，960×540 约 7.91 MiB，1600×900 约 21.97 MiB。

时域重建在色调映射之后、HUD 之前。静态世界用当帧深度、视锥和上帧矩阵计算屏幕运动矢量，不额外保存全屏速度纹理。骑手、幽灵、交通网格和移动灯光保守覆盖 32×20 屏幕格。格内当前帧直接使用新颜色，历史的负深度让下一帧刚显露的区域也能拒绝旧颜色。动态对象没有逐骨骼运动矢量。历史双线性四个采样点均须通过深度和可见性检验，采样前约束坐标，旧颜色限制在当帧四邻域内。运动和颜色差过大时降低历史权重。天空不参与积累。独立的空间过滤适当延长路边细节渐隐区间并抑制单像素亮度尖峰。截图和屏显使用同一世界纹理、参数和着色器，截图路径将已合成的画面复制至交换链。没有拍摄物理显示器做硬件色彩校验。

~~~powershell
python -B -X utf8 scripts/verify_motion_filters.py --name motion-check
python -B -X utf8 scripts/verify_motion_filters.py --name motion-check --analyze-only
~~~

脚本用静止与大潭骑行各跑全关、仅时域、几何拒绝诊断、仅空间、两项合用。诊断只用于标记几何有效性，FZ_HISTORY_PROBE=1 时蓝色为当前动态覆盖，红色为上帧覆盖刚显露，黄色为其余深度不符，绿色为可参与混合的区域。诊断不反映最终混合权重。用对应的普通帧计算 RGB 误差，保留最终空间抗锯齿与半精度转换的影响。首次试跑的静止输入缺字段，失败日志保留在 build/performance/g3-geometric/idle/off/capture.log，已补全。

[960×540 逐帧结果](../build/performance/g3-motion/report.json)中，静止 12 条和骑行 319 条相机及运动记录在五组间完全一致。前两张历史失效时仅时域组和全关图逐像素一致。静止第 20、22、24 tick 平均绝对差 0.0171，骑行第 620 至 638 tick 每隔两步共十帧为 0.1242。十帧动态覆盖累计 729000 像素，平均差 0.0152，峰值 24。上帧动态覆盖后显露累计 50631 像素，每帧 5038 至 5082，平均差 0.0070，峰值 6。其他深度不符区域平均差 0.1313，峰值 32。边缘的空间抗锯齿仍可读到邻近已混合像素。差值均以 8 位色阶表示，无法排除未覆盖场景的拖影。

[同一骑行十帧的屏幕亮度二阶差分绝对值均值](../build/performance/g3-motion/regions.json)如下。采样框固定，包含相机移动和真实物体位移，只呈现这些片段的波动，不能直接推断主观清晰度。

| 区域 | 关闭 | 仅空间 | 仅时域 | 合用 |
|---|---:|---:|---:|---:|
| 标线 | 6.32 | 6.15 | 6.32 | 6.15 |
| 树冠 | 8.89 | 8.42 | 8.68 | 8.23 |
| 护栏 | 9.53 | 9.36 | 9.00 | 8.85 |
| 车轮与辐条 | 12.75 | 11.69 | 12.75 | 11.69 |

另跑过 --verify-street 的武理交通与 --verify-three-maps 的切图流程。尚未在移动真机测功耗、持续帧耗和显存带宽，也未逐机型验证不支持格式时的驱动行为。

## 组合复测

### 逐帧数据量

启用现有 `--perf-frames` 后，按 `[FIELDS]` 给出的列名读取每行 `[FRAME]`。前 28 列顺序不变，末尾追加下列三项。旧日志没有对应列时应标为未采集。

| 列名 | 成功提交帧的计数口径 |
|---|---|
| `transfer_bytes` | FZTR 的 RGBA8 四向可见度实际上传字节。整张图为 256 × 256 × 4 = 262144 字节。仅刷新光照且沿用已有纹理时为 0。关闭、缺少有效缓存或未上传时也为 0。 |
| `history_bytes` | 写入一张 RGBA16F 历史目标的逻辑字节，即实绘宽 × 实绘高 × 8。初次填充和失效后重建也计入。关闭、不可用或未写入时为 0。 |
| `history_reused` | 正常时域绘制绑定可复用的上帧历史并提交时为 1。初次填充、历史失效、未启用和几何拒绝诊断时为 0。此标记不统计通过逐像素拒绝检验的数量。 |

首帧填充与原点切换的上传成本可从完整日志单独统计。比较稳定运行时，和帧耗一样跳过前 120 帧。`interval` 的单位是毫秒。分别按 `sum(bytes) × 1000 / sum(interval) / 1048576` 计算同一窗口的逻辑 MiB/s。1600×900 全分辨率每次历史写入为 11520000 字节。这个口径不计历史采样读取、深度读取、压缩、缓存命中或分块渲染中的片上存取，不能据此推断物理显存带宽或功耗。

### 采样命令

正式采样时不要设置诊断环境变量。各命令保留同一设备、相同输入与 1600×900。compare_performance.py 会拒绝开关不同的报告，旧报告按全部关闭解析。同一开关组合的不同构建可以直接比对。跨组合的成本需从各自报告分别读取。

~~~powershell
python -B scripts/capture_retention.py
python -B -X utf8 scripts/measure_performance.py --name integrated-off --cases ride yuehai --repeat 3
python -B -X utf8 scripts/measure_performance.py --name integrated-motion --cases ride yuehai --repeat 3 --motion-filter --temporal
python -B -X utf8 scripts/measure_performance.py --name integrated-light --cases ride yuehai --repeat 3 --sky-lighting --surface-response --transfer-lighting
python -B -X utf8 scripts/measure_performance.py --name integrated-all --cases ride yuehai --repeat 3 --sky-lighting --surface-response --transfer-lighting --motion-filter --temporal --place-dressing
python -B scripts/capture_retention.py
~~~
