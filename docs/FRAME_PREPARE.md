# 每帧绘制准备

J4 的本轮优化位于二级游戏渲染与窗口入口。赛线、地图、交通快照与 HUD 状态仍由游戏持有。没有改变计时、接触求解、驾驶参数、回放及玩家作品格式。

## 实现与适用范围

- [路线箭头](../src/render/gate_mesh.cpp)在一个赛局代次内缓存赛线的水平前缀长度、当前门区间和锚点。前缀累加及最近点的比较顺序与原实现一致。每帧仍在当前路段内做骑手投影，并按实际骑手位置截断 118 m 范围内的箭头前缀。锚点移动或两侧门的抬高状态改变才重建箭头，按需从同一地图的静态道路及桥面采样高度、纵横坡。工作坊门、区间门及没有预览路线的数据沿用其正常入口；不绘制箭头时释放缓存。开始新赛局、重试、安装新地图时废弃旧数据。
- [交通清单](../src/render/traffic.cpp)复用已有路径的 24 m 分段边界，在完整姿态求解前排除已结束的时间区间和明显超出绘制范围的路线段。判定以镜头水平位置、原绘制距离、最大侧移以及 1 m 余量为输入。发生过响应的车辆、可脱离路线的物体及施工设施均进入原姿态求解。颜色、LOD、透明度、近裁面、影子、提示和绘制顺序仍由同一函数计算。该判断只供显示，物理与回放状态不受影响。玩家作品与内置地图共用判断，未启用交通时清单为空。
- [HUD](../src/render/hud_overlay.cpp)输出到调用方复用的顶点向量，每帧重建顶点、交互热区及电话分页。窗口、安全区和触屏尺寸通过原入口计算。包括尺寸设置内的实时预览。返回新向量的工具入口继续使用相同实现。
- [客户端回放](../src/app/app_main.cpp)在播放器没有交通快照时直接从空绘制清单开始。此前该分支会根据当前交通生成清单，随后清空；街边布置仍可在此后追加。

## 独立检查与热点对照

在 Windows 仓库根目录运行。该检查不建立窗口，也不依赖人的实际操作。

~~~powershell
cmake --build build --target forzero_frame_prepare_check --parallel 6
ctest --test-dir build -R "^frame_prepare$" --output-on-failure
& .\build\forzero_frame_prepare_check.exe --bench
# 本批玩家交通生成样例已由工坊校验产出，可加：
& .\build\forzero_frame_prepare_check.exe --player-traffic=build/scratch/directions-integration/samples/harbor-v3-traffic-works.json
~~~

[专项](../src/tools/frame_prepare_check.cpp)直接比较改前箭头计算与新缓存的每帧箭头、顶点及索引。覆盖八图官方和设计赛线 23,120 帧，玩家港口两方向 64 帧，另有合成自交、重复节点、跨层、终点、重试、同址换路线及跨图输入。箭头双路结果完全一致。

交通按同一时刻、同一骑手和镜头状态进行满扫与提前拒绝对照，逐项核对 mesh、矩阵、透明度、LOD 与顺序。含八图自由骑行高密度、武理及粤海赛事车流、玩家施工交通、离轨车辆的历史响应和未启用场景。郑大高密度 305 个对象、239 个镜头样本，原完整位置查询 72,895 次降至 6,754 次。提前结束 66,141 次（包括不可见时间区间与超出保守边界的对象）。港口玩家交通有 13 个自由骑行对象和 8 个赛事对象。

HUD 对比每一顶点、热区、分页状态，包括桌面、横竖触屏、菜单、指南、电话、暂停、尺寸预览、隐藏界面及安全区偏移。两遍 48 帧完全一致，预热后一遍没有再次分配顶点缓冲。该样本保留 5,000 个顶点容量（160,000 字节）。

Release C++ 工具测量各组完整帧序列，依次交替改前、改后执行三轮，取中位数。普通堆分配由专项的 C++ `operator new` 计数；HUD 的报告包含顶点之外的标签、布局等分配。热点 CPU 耗时不能换算为客户端 FPS。完整记录见 `build/scratch/frame-j4/bench.log` 与 `check.log`。

| 相同输入 | 帧数 | 之前 ms | 之后 ms | 普通堆分配之前 / 之后 |
|---|---:|---:|---:|---:|
| 粤海耐力赛线箭头 | 11,989 | 91.517 | 5.289 | 11,989 / 6 |
| 郑大高密度交通 | 2,390 | 101.835 | 49.777 | 7,870 / 7,870 |
| 郑大低密度交通 | 1,120 | 11.984 | 6.003 | 1,570 / 1,570 |
| 武理 HUD 布局 | 2,880 | 35.334 | 16.292 | 31,685 / 29,166 |

粤海赛线有 1,558 个预览点，两组遍历的骑手投影区间均为 982,467 个候选线段。长度计算 18,621,972 → 1,557，门匹配点扫描 25,995,307 → 41,197，锚点生成 11,989 → 1,194，路面高度与坡度采样箭头 354,566 → 35,411（每个箭头 5 个高度点）。两份输出均为 354,566 个箭头。两条 double 向量容纳该赛线的前缀和线段长度，逻辑大小合计 24,928 字节，另存至多两组 30 个箭头的缓冲。

## Windows 实际入口复查

本轮冻结改前可执行文件 SHA-256 `edefa1c5360bff26422c73cb8b7d12c7fc6dedaa8dde65aefd26c71e2e3c65f3`，改后 `245356ccc5bd41aca12ad9e78e4b8139cd964370000fb9d2fc1b238361c67fd1`。均从仓库根目录读取相同资源，分别使用其冻结着色器目录。两次重新建隔离档案。AMD Radeon 610M，960×540 实绘，Clear 100%、立即呈现、关闭音频。这里进行功能、运动及像素复核，采图与其他平台验证并行，帧时不计为正式性能结果。

- 武理固定 60 Hz 的真实赛局入口使用 `--verify-traffic-race --map=whut --traffic-seed=1 --traffic-density=3`。两端开始、通过第二门、重试均通过，1,683 帧的模拟拍、骑手 x/z、绘制数量、顶点上传和门缓存字段全部一致。51 条交通、接触及恢复日志逐行一致。18 张截图同尺寸，合计 9,331,200 像素的全部 RGB 色阶完全一致，含过弯、交通、门、提示及 HUD。目视检查了从发车、行进、转弯至过门后的连续样本。
- 粤海 `--verify-courses --map=yuehai` 通过真实菜单、手柄方向键、触屏方向及圈数切换、车库、反向三圈赛局发车及重试。捕获路线表、反向三圈、倒计时及首次过门后的画面，均检查实际布局及箭头。这个入口采用实际帧时间（改前 935 帧、改后 896 帧），截图的运动时点不能逐帧对齐，单列功能复查。
- 伦敦 `--verify-playback --map=bloomsbury` 两端通过路边与跟随机位、暂停倍速、触屏和鼠标拖动、双骑手、重试、分段、地图、旧友人及工坊轨迹导入。定点 seek、follow、路线图、双人、chase、工坊六张 RGB 截图完全一致。其余五张由实时时钟推进、成绩或播放中的操作时点生成，单列功能复查。目视检查了全部 11 张改后截图。旧档及无车流回放可正常显示。

命令、截图及逐字段报告在 `build/scratch/frame-j4/gpu/<用例>/`。例如武理的 `comparison.json`，记录文件名、不同色阶最大值和每项确定性字段的差异数。小图 `route-contact-sheet.png`、`playback-contact-sheet.png` 记录目视检查样本。

香港抽水站跨线天桥另作无交通固定步对照，使用 `--verify-traffic-race --map=tai-tam-tuk --traffic-course=pumping-station-flyover --traffic-density=0 --traffic-offset=0`，选取 0、300、600、900、1200、1500、1680 拍采图。两端 1,023 帧的全部上述确定字段一致，29 条轨迹相关日志逐行一致。7 张 RGB 截图完全一致。小图 `bridge-contact-sheet.png` 中已目视检查上桥、桥心转弯、第二门及落坡过程。两组固定步用例合计 2,706 帧和 25 张逐像素相同的截图。

玩家地图实际入口使用 `--verify-library=tools/map-kit/scripts/fixtures/cycle-crossing-ugc.json --map=whut`。两端均通过导入、导出、旅行、反向预览以及桥下正向完赛，改后测试记录用时 7,364 ms。采用实时时钟推进，改前、改后分别 2,709 和 2,754 帧，结果作为功能复查。目视检查 `player-contact-sheet.png` 的菜单、桥下箭头、过门及完赛；`riding.bmp` 两端均在切图过渡时捕获黑屏，该图不计作地图画面证据。

实际客户端可从保留的两个 EXE 复现。以下为武理固定步例，其他用例替换检查入口及采图拍数，并使用尚未存在的新输出目录。冻结版本包含本批 J3 的最终资源加载变更；因此实际客户端以轨迹和画面为比较量，热点耗时以专项的同程序满扫对照为准。

~~~powershell
$old = "build/scratch/directions-integration/before-j4"
$new = "build/scratch/frame-j4/after"
foreach ($client in $old,$new) {
    $label = Split-Path $client -Leaf
    & "$client/FORZERO 2.exe" "--shader-dir=$client/shaders" --no-audio --width=960 --height=540 --quality=clear --render-scale=100 --low-power --present-mode=immediate --time=12:00 --sky=clear --perf-frames --verify-traffic-race --map=whut --traffic-seed=1 --traffic-density=3 "--capture-ticks=0,300,420,480,540,600,660,780,1440,1620,1740,1800,1860,1920,1980,2040,2160,3000" "--save-dir=build/scratch/frame-j4/recheck/$label/saves" "--capture-dir=build/scratch/frame-j4/recheck/$label/frames"
}
~~~

实际同输入对照与 CTest 均为 Windows。本专项未单独运行独显、全屏或移动设备。结尾存储只读预览 21.93 GB，保留冻结客户端、文字结果和小图，未回收文件。
