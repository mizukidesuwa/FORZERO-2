# 离线参考图与方向传输

[实时光照与采图协议](RENDER_PROBES.md) · [当前阶段](../plans/PLAN.md#当前阶段)

## F1 传输缓存

[一级可见度函数](../src/engine/transfer.hpp)只依赖 C++20 标准库。调用方按整格坐标提供介质消光值（0–255）。函数沿 +X、−X、+Z、−Z 四个扇区各走两条四步光线，以低仰角和高仰角透过率的均值近似天空开放度。跳过接收体自身的格子。输出 4 个 0–1 可见度，无需保存地图、相机或昼夜状态。[独立例](../src/tools/transfer_check.cpp)覆盖实墙、半透明介质、屋顶与量化。

[烘焙工具](../src/tools/bake_transfer.cpp)读取校验后的 FZMB v4。它复用原网格光栅化得到的 4 米三维场，保留非空砖内的实体、相邻四向和下方接收点。场景材质 0 视作不透光，3 按 72/255 消光，灯位标记不遮光。覆盖范围受原体素采样、砖边界和 16 米水平半径限制。未纳入独立路边实例、动态物件、地形与道路遮挡，不能解析小于体素的隔墙、树冠孔隙或所有桥底。四方向开放度由运行时与原光场结合，日照和天气变化无需重烘焙。

[游戏读取端](../src/render/transfer_cache.hpp)按地图 ID、修订和源网格 CRC32 检查小端 FZTR v1。88 字节头包含魔数、版本、从网格 CRC 起的整体校验、网格 CRC、两个 32 字节标识、页数和字数。随后是与 RadianceGrid 相同的 64 位砖键、按层偏移与稀疏掩码、RGBA8 方向数据。值 0 表示无样点。1–255 表示开放度 0–1。读取端检查尺寸、校验、唯一键、偏移、掩码和非零通道。缺失、可用、不支持、损坏和来源不符有独立状态。CRC 用于配对和检错，不用于鉴权。缓存由渲染器随活动地图持有，默认关，关闭或不支持体积光时不加载。无缓存的玩家地图保持基础光照，原有作品和回放仍可使用。

Windows 宿主构建的 `forzero_app` 和默认目标会先烘焙八图。Android 和 iOS 打包脚本调用同一宿主目标，三端只携带通过头部与校验配对的可选缓存。[内容列表](../scripts/runtime_content.py)保留原始资产清单和快照。需要单独重建或检验时，在仓库根目录运行下列命令。

~~~powershell
python -B scripts/capture_retention.py
cmake --build build --target forzero_transfer_check forzero_transfers
ctest --test-dir build --output-on-failure -V -R '^(transfer_check|baked_transfers)$'
python -B scripts/capture_retention.py
~~~

[八图复验](../build/scratch/reference-transfer/verified-final.log)逐字节重烘焙，另验 CRC/修订不符、未知版本、字节损坏与无数据回退。3,309,193 个探针合计 16,112,556 字节，最大单通道量化误差 0.001779 以内。单图 297,128–5,290,908 字节，CPU 还需页索引，局部 256×256 RGBA8 纹理 256 KiB，每次完整上传同量数据。一次 Windows 运行生成 17.6–237.6 ms，内存解码 0.22–3.47 ms，提取均值 0.012–0.038 ms。生成计时含求解、编码、校验，不含 FZMB 读取和写盘。解码不含文件读取。离线追踪同期运行，数据只作量级估算。

每图从 24 个砖位置分别沿 X、Z 平移 64 米或沿 Y 平移 16 米。八图 9,437,184 个重叠纹素全部相同，其中 953,198 个有值，重复位置重复计数。直接抽稀至 8 米并取每个 2³ 格的低角样本，会丢失 202,167 个有值位置，其余方向平均绝对误差分图为 0.156–0.202。保留 4 米采样。这里检查的是 CPU 数据连续性，GPU 重光照、插值、时域与移动镜头画面另验。

## V2 玩家地图渐进计算

在高级画质中同时开启间接光照和方向间接光。官方地图查找原有 FZTR v1。玩家地图先查找已通过网格与世界配对的预览目录中的 `scene.fztr`，不从同名官方目录借用。作者文件只读，缺失、来源失配、不支持、损坏和可用分开处理。只有缺失时才使用客户端生成的缓存。缓存不参与地图身份、驾驶或联机协议。作者可以在新编译的预览目录执行下列命令，同目录已有缓存会拒绝写入。

~~~powershell
cmake --build build --target forzero_transfer
build/forzero_map_package_check.exe --compile tools/map-kit/scripts/fixtures/harbor-ugc.json build/scratch/light-preview
build/forzero_transfer.exe --preview build/scratch/light-preview
ctest --test-dir build --output-on-failure -R '^(transfer_check|baked_transfers)$'
python -B -X utf8 scripts/verify_transfer_revisit.py --build build --out build/scratch/light-revisit
~~~

### 随作品附带光照

作者可以从原稿制作一份可直接导入或试骑的副本。输出目录须已存在，目标文件须为新文件。工具使用正式地图库编译、求解，再把副本重新导入，核对规范稿、内容哈希与 FZTR 配对后才写入目标。已有附件或输出重名时拒绝写入。

~~~powershell
build/forzero_transfer.exe --attach tools/map-kit/scripts/fixtures/harbor-ugc.json build/scratch/harbor-lit.json
python -B -X utf8 scripts/verify_transfer_revisit.py --attached --build build --out build/scratch/light-attached
~~~

副本增加顶层 `lightingTransfer`，内容是 FZTR v1 的小写十六进制字符串。每字节占两个字符，副本总大小仍限 16 MiB。FZTR v1 的地图 ID 和修订各限 32 字节，超限或无样点的地图仍可使用普通原稿。旧客户端可能拒绝新增字段，向旧版分享时使用原稿。

本机安装和导出保留副本，已有同一修订时沿用已安装的原稿。编辑另存修订时去掉附件。房间只发送不含附件的规范稿，地图身份、计时、回放与联机协议不变。导入器拒绝空值、奇数位、非法字符和非字符串，只在本次编译目录还原固定文件名 `scene.fztr`。客户端开启方向间接光时检查版本、校验和、网格与地图身份，损坏、不支持或失配均保留原稿并使用基础光照。

Windows Vulkan 后台实测 Harbor 首次使用副本时，10、180、360 tick 的三张图与客户端自行计算完成后回访的画面逐像素一致。损坏和不支持两组共六张图与关闭方向间接光一致，三组各 180 条运动记录与关闭时一致。同修订移动护栏后网格变化，三次采样均未启用旧解。见 `build/scratch/end-light/ride.log`、`revisit.log` 和 `source-rgb.json`。

### 缺缓存时逐步计算

没有缓存时先用基础光照。对不超过 512 砖的玩家网格，[后台任务](../src/render/transfer_queue.cpp)按离骑手前方 16 米的距离排序，每帧至多推进一块 32 米砖。车速达到 40 km/h，或两次帧调用间隔达到 24 ms 时不派发新块。低内存事件会取消任务、释放备用解。超出预算的作品仍可使用作者提供的完整缓存。两种来源共用[四向求解器](../src/render/transfer_bake.hpp)，官方八图重算与原文件逐字节一致。

同一渲染器只保留最近完成的一份玩家解。重载时检查地图标识、修订与网格 CRC。编辑后按砖核对介质及光线可触及的相邻砖，重用不受影响的结果。后台线程完成整图求解后先校验和解码。单人自由骑行时，速度低于 40 km/h 且玩家主动切换骑行视角，可在原有镜头历史重置处接入已完成的解。队列检查地图、修订与网格 CRC 后移交一次，渲染线程无需读取文件或重新解码。连续镜头、竞赛、练习、联机和回放不触发这次切换。也可重新载入地图或重新开启方向间接光。切图取消未完成任务。

用 `python -B -X utf8 scripts/verify_transfer_cut.py --build build --out build/scratch/light-camera` 测试冷启动、回访与禁用，输出目录需未占用。脚本给 Harbor 玩家图添加两排共 14 栋建筑，走正式皮肤试穿、蹬踩、切换镜头与制动流程，按帧检查上传次数、镜头历史和实际光照状态。另运行 `python -B -X utf8 scripts/verify_transfer_revisit.py --build build --out build/scratch/light-continuous`，检查连续镜头中的稳定性。

### 重启后复用与失败保护

后台线程在整图解完成后提交 FZTR v1，预览会话使用 `build/map-preview/.transfer-light/`，本机地图库使用当前档案下的 `.transfer-light/`。这些目录由客户端指定，作品名称、地图路径和远端数据均不能选择写入路径。按网格 CRC 分配 16 个固定槽，单槽至多 512 砖，每个算法版本的有效数据最多约 16.8 MiB。槽号用于限制空间，命中时仍需按完整身份、版本、内容校验和及稀疏网格结构复核。不同地图争用同一槽时，旧图下次重算即可。损坏的本机副本可重建。作者文件损坏时仍显示原错误，保留原件。

单槽写锁隔离并发写入，临时文件成功关闭后原子替换。目录不可写、锁被占用或临时文件写入失败时保留内存中的完整解，仍可在同进程回访。进程异常退出留下的锁会阻止该槽继续写入，不影响其他槽或骑行。`baked_transfers` 覆盖终止与回访、同槽同修订改图、作者文件优先、占锁、临时文件冲突、损坏恢复及文件系统支持时的硬链接保护。

[独立进程核对](../scripts/verify_transfer_revisit.py)需要全新的输出目录。五次后台启动分别检查 Harbor 首访、回访、移动无碰撞护栏后的首访、再次回访和禁用光照。每次记录 3 张图的实际光照状态及 180 帧运动，核对原稿字节、同修订不同网格、单次骑行不切换和回访运动一致。编辑版首次加载与禁用光照的画面须逐像素一致。

本轮 Windows Vulkan 后台实测中，三组各 180 条运动记录完全一致，编辑版首次加载和禁用的 3 张图一致。两组回访都启用了方向间接光，与各自首访的单帧平均 RGB 绝对差最大为 0.02772（0–255）。原图和编辑版各生成 472 字节，同一修订的两份网格内容不同，分别与离线重算结果逐字节一致。见 `build/scratch/r6-light/revisit/rgb.json`、`disk.log` 和 `review.log`。

### 远区切换限制

当前 [光场](../src/gpu/light_field.cpp)共用一张最终图集。两次[间接光传播](../shaders/rad_transfer.frag.glsl)各可沿轴采四格，4 米网格使影响范围达到 32 米，还需考虑插值和表面法线方向的采样偏移。方向光照还会切换相机边缘衰减与近处动态遮蔽。若直接在骑行中打开整张图集，远区是否齐备并不能保证近景稳定。

在水平方向，64 米内可获完整权重，73.6 米之外权重归零。按 Harbor 的 18 个实际探针中心，以水平坐标 (3, 0) 和 (22, 0) 估算，相机边缘衰减带内的探针从 6 个变成 0 个，水平 32–64 米区间从 0 个变成 12 个。此处是探针分布检查，未估算遮挡或屏幕亮度。详见 `build/scratch/r6-light/far.py` 与 `far.log`。暂缓远区混合，下一步需隔离近景状态，比较高速穿区、回望和传送的连续帧。原稿可生成带附件的新副本，好友房间传图仍只发送规范稿。

V2 首轮正午对照用同一份渲染程序，单独替换方向光照注入着色器。Mitsuba 3.10.0 CPU，320×180，128 spp，种子 7 和 29。试验 A 调整侧向开敞度和漫反射回光，限制区域 RGB MAE 在大潭变化 −0.00756 / −0.00743，在武理变化 +0.00579 / +0.00499。试验 B 分开校正地面与墙面，对应变化为 −0.00009 / −0.00053 和 +0.01339 / +0.01350。两组都未在两图同时改善，已撤回着色器改动。保留 4 米精度。参考图未导出动态车身，不能据此评价骑手或车辆受光。见 `build/scratch/r5-light/dual`、`score` 和 `score-b`。两版均开启方向间接光时，在下方评分命令中加 `--same-transfer`。

## E3 独立参考

[批量工具](../scripts/lighting_reference.py)仅在开发机使用 Mitsuba 3.10.0、NumPy 和 Pillow。使用 CPU 的 scalar_rgb，不在客户端链接渲染器。已有 BMP、同名 .lighting.json 和场景目录时，离线步骤无需启动游戏。以下命令各用新目录，避免覆盖原始样本。若要核对现有结果，将样本目录换成下表所列原路径。

~~~powershell
python -B scripts/capture_retention.py
python -m venv build/scratch/reference-env
$py = 'build/scratch/reference-env/Scripts/python.exe'
& $py -m pip install mitsuba==3.10.0 numpy==2.2.6 Pillow==12.3.0
python -B scripts/render_samples.py --name reference-input
build/forzero_map_package_check.exe --compile tools/map-kit/scripts/fixtures/harbor-ugc.json build/scratch/reference-player
& $py -B scripts/lighting_reference.py build/performance/reference-input build/scratch/reference-scenes --mesh harbor=build/scratch/reference-player --spp 128
python -B scripts/render_samples.py --name reference-off --reference-only
python -B scripts/render_samples.py --name reference-on --reference-only --transfer-lighting
& $py -B scripts/lighting_reference.py build/performance/reference-off build/scratch/reference-pair --after build/performance/reference-on --spp 512 --second-seed 29
python -B scripts/capture_retention.py
~~~

读取 FZMS v4 官方或 v5 玩家场景，核对 CRC、地图 ID、修订与截图提供的 meshCrc。玩家几何用显式 --mesh 指定目录。官方 FZPR v1 按实例位置、偏航、缩放和色调展开 224 米内的近级模型。按相机正交基、水平视场和裁剪面投影。使用三角面法线、双面 Principled、顶点色 2.2 次幂和拍摄时材质表。开关关闭或无对应项时取默认材质。平行光按游戏的直接光系数乘 π 换算照度，环境贴图由天顶、地平线和下半球填充色生成，追踪最大深度 5。以深度近似均匀雾并沿用游戏曝光与 AgX 显示曲线。

未导出骑手、车辆、交通、界面及动态姿态，未模拟程序化地表、窗灯、标牌、雨滴、积水贴片、风摆、局部云影、泛光或游戏的全部材质与后处理。报告是显示 RGB 8 位刻度的差分，包含这些系统误差。首批 960×540 截图使用 BOX 缩至 320×180。全图另列一个限制区域（geometryROI），只取参考深度非零、横向 14%–86%、纵向 18%–80% 的位置，排除纵向 42% 以下中间 28% 的骑手区域。此矩形筛选无法剔除全部动态物体。darkROI 是该范围内参考亮度最低的四分之一。亮度偏差为游戏减参考，正值更亮。MAE 和 RMSE 按 RGB 通道统计。

[六组结果](../build/scratch/reference-e3-128/report.json)来自 `build/performance/e12-scenes`，128 spp，种子 7。这批历史截图只有地图和修订，无法反向核对截图时的源 CRC。比较图从左到右为参考、游戏、三倍绝对差。雨夜缺窗光和湿路反射，Harbor 缺程序化地表，尤其不宜按这些值判断色准。

| 机位 | 限制区域 MAE | 静态三角形 |
|---|---:|---:|
| [大潭正午](../build/scratch/reference-e3-128/tai-tam-tuk/frame-01-tick360/comparison.png) | 18.824 | 184,804 |
| [大潭黄昏](../build/scratch/reference-e3-128/sunset/frame-01-tick360/comparison.png) | 17.598 | 184,804 |
| [武理正午](../build/scratch/reference-e3-128/whut/frame-01-tick360/comparison.png) | 24.079 | 348,639 |
| [武理关天光材质](../build/scratch/reference-e3-128/disabled/frame-01-tick360/comparison.png) | 26.988 | 348,639 |
| [伦敦雨夜](../build/scratch/reference-e3-128/rain/frame-01-tick360/comparison.png) | 41.282 | 742,039 |
| [Harbor 玩家图](../build/scratch/reference-e3-128/player/frame-01-tick360/comparison.png) | 50.377 | 994 |

## F3 间接光复查

使用 `build/performance/f2-off` 与 `f2-adaptive` 配对。校验地图、网格 CRC、相机、时间、天光、材质、运动和历史状态相同。每张参考按种子 7 和 29 各追踪 512 spp，两个种子共用第一次的区域掩码。比较图依次为参考、关、三倍绝对差、开、三倍绝对差。roi.png 中黑色为排除区，白色为暗部，灰色为其余选区。gi-delta-x16.png 以灰度 128 表示无变化，开减关放大 16 倍。noise-x3.png 为两种子参考的三倍绝对差。

[浮点参考评分](../build/scratch/reference-f3-adaptive/report.json)以 8 位刻度计算，比较前保留参考小数。下表的首轮值对应种子 7，增量列给出两个种子各自的“开减关”。参考间 MAE 表示抽样波动的量级。

| 机位 | 首轮关 → 开 MAE | 两次 MAE 增量 | 参考间 MAE | 首轮暗部亮度偏差关 → 开 |
|---|---:|---:|---:|---:|
| [大潭](../build/scratch/reference-f3-adaptive/tai-tam-tuk/frame-01-tick360/comparison.png) | 18.789 → 18.980 | +0.191 / +0.192 | 1.490 | −12.607 → −13.889 |
| [武理](../build/scratch/reference-f3-adaptive/whut/frame-01-tick360/comparison.png) | 23.765 → 23.665 | −0.100 / −0.100 | 2.941 | +3.522 → +3.225 |

两组增量各自方向一致，量值小于逐像素采样波动。武理误差略减，大潭已偏暗的部分进一步变暗。两图限制区域的参考暗部都没有因开启而增亮超过两级的像素。这只能初筛异常增亮，不能排除薄墙、边界、桥底、夜间或移动中的漏光，也不能证明普遍画质提升。真机带宽、功耗、连续负载与 GPU 边界表现另验。Harbor 在 [GI 打开时的日志](../build/performance/f2-on/player/capture.log)显示缺少缓存并保留基础照明。

[三种实现对照](../build/scratch/reference-f3-sweep512/report.json)使用相同两张 512 spp 的 8 位 PNG 和掩码。相比初版，自适应方案使大潭额外压暗从 1.487 降至 1.282 级。再混合直射光的实验未进一步降低两图误差。[128 spp 复核](../build/scratch/reference-f3-sweep128/report.json)使用[另一次双种子参考](../build/scratch/reference-f3-seeds/report.json)，观察方向一致。存在旧采图目录时可用下列命令快速重算，后续变种可按同一目录布局追加。

~~~powershell
& $py -B scripts/compare_transfer.py build/scratch/reference-f3-adaptive build/scratch/reference-score build/performance/f2-on build/performance/f2-adaptive build/performance/f2-mix
~~~
