# Bloomsbury 米制底图与通行核对

2026 年 12 月 16 日提取并检查[试骑底图](../../../data/bloomsbury-survey.json)。范围约 4.625 平方公里，覆盖 UCL 主校园和周边的 Fitzrovia、Euston、King’s Cross、Holborn 部分街区。底图供室外平面试骑。道路开放时段、骑行权限、立体通道净高和建筑入口坡度均需另行确认。

## 数据与坐标

© OpenStreetMap contributors。本地图衍生地理数据库按 [ODbL 1.0](https://opendatacommons.org/licenses/odbl/1-0/) 提供。下载自 [Geofabrik Greater London](https://download.geofabrik.de/europe/united-kingdom/england/greater-london/index.html) 的 [2026-12-15 区域摘录](https://download.geofabrik.de/europe/united-kingdom/england/greater-london/greater-london-261215.osm.pbf)，PBF 头记录的截止时间是 2026-12-15 21:21:14 UTC。原文件 131,077,207 字节，SHA-256 为 `9a562064b37863421b0d4faa1f4081d4595052d57c023fa90fa23810cf1879d4`。滚动更新的 latest 文件会产生不同结果。

以 UCL 附近的北纬 51.52400°、西经 0.13300° 为原点建立平面近似。经纬度为十进制度，X 向东、Z 向南，单位为米。

```js
const x = (longitude + 0.133) * 69400
const z = (51.524 - latitude) * 111250
```

X 从 −800 至 1530，Z 从 −905 至 1080，即约西经 0.144527 至 0.110954、北纬 51.514292 至 51.532135。源点量化至 0.1 米。多边形布尔运算使用 0.05 米网格。量化步长仅表示计算精度。选取固定经纬度比例会带来局部比例误差，不能用于实地放样。

## 离线重建与比对

[离线入口](../../../../lab/art/bloomsbury/prepare.py)读取本地的 Geofabrik Greater London PBF，调用[平面几何转换](../../../../lab/art/bloomsbury/geometry.py)与[铺装、屋顶和净距检查](../../../../lab/art/bloomsbury/checks.py)。游戏构建和试骑均直接读 JSON，无需安装 GIS 工具。数据制作脚本不会联网或下载底图。

以下命令从二代仓库根目录运行。仅验证随库底图与小样本 PBF 时运行到 `verify.py` 即可。最后一行需要先将上文对应日期和摘要的 PBF 放在下载目录。重建时使用 Python 3.14 的独立环境。若已有对应环境，直接用其中的解释器运行最后一条命令即可。安装依赖时可用本地 wheel 目录配合 pip 的 `--no-index --find-links`。

```powershell
Set-Location tools/map-kit
$source = Join-Path $HOME 'Downloads/greater-london-261215.osm.pbf'
$work = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
py -3.14 -m venv "$work/venv"
$python = Join-Path $work 'venv/Scripts/python.exe'
& $python -m pip install --only-binary=:all: osmium==4.4.0 shapely==2.2.0 numpy==2.5.5
& $python -B lab/art/bloomsbury/verify.py
& $python -B lab/art/bloomsbury/prepare.py $source --out "$work/output" --compare src/data/bloomsbury-survey.json
```

脚本打印原始 PBF 和生成数据的 SHA-256、提取时间及各类道路最小净距。指定 `--compare` 时逐字节核对已有文件，差异会终止输出。新版本试算可省略 `--compare`。输出位置为指定目录下的 `bloomsbury-survey.json`，同名文件已存在时拒绝写入。检查失败时按报出的 OSM ID 核对源图、通道和墙体后再重算。

本次使用 Windows x64 的 Shapely 2.2.0（GEOS 3.14.1）。不同 GEOS 版本可能改变多边形或三角面的枚举顺序。与本文日期对应的 JSON 共 4,167,861 字节，SHA-256 为 `458bb25d45caf8b75d361095140c79322b2e89ee4b4611df085a5a609883414f`。

## 转换步骤

1. 用 osmium 的 `FileProcessor.with_locations().with_areas()` 展开路点和多边形关系，保留内环。为边缘预留约 250 米以上的余量。按节点、线首点、面外环首点初筛经度 −0.149 至 −0.107、纬度 51.511 至 51.536，再投影并按米制边界裁切。跨越整个预选框且首点在外的长线或大面可能遗漏。正数 ID 为 OSM way，负数为 OSM relation 的相反数。树点另取 `natural=tree`。
2. 保留地面道路、慢行线与标为 `building_passage` 的地面通道。排除施工、提案、地下、显式室内、私有或禁行路段、台阶、停车排间道及非地面层。沿街人行道、过街和安全岛不逐条做路网。去除无顶盖和穿楼标签且超过 82% 长度落入同一栋楼的步线。裁切后车道至少长 0.15 米，慢行线至少 0.9 米，无名慢行线至少 3.5 米。保留原有折点，去掉相邻重复点，按源 ID 排序。
3. `lines` 每行依次为源 ID、类别、估计半宽、坐标序列、名称。下表给出缺少宽度与车道数时的默认半宽。若有可解析的米制宽度，取其一半并限在 1.15 至 10.5 米。仅有车道数 n 时，双向路取默认值和 `min(8.8, 1.54*n + 0.35)` 中的较大值。标为单向的路取 2.5、默认值的 80% 和 `min(8.8, 1.54*n + 0.25)` 中的最大值。

| 类别 | OSM highway 与默认半宽（米） |
| --- | --- |
| city | trunk 5.0，primary 4.3，secondary 4.1，tertiary 3.6，对应的 link 3.1 |
| street | unclassified 3.6，residential 3.4，service 2.35，living_street 3.0 |
| path | pedestrian 2.75，footway 1.45，cycleway 1.55，track 1.8，path 1.4 |

4. 按半宽分组缓冲并合并中心线，每四分之一圆弧分两段。city 两侧加 2.4 米人行带，半宽至少 2.7 米的 street 两侧加 1.85 米。合并步行广场和慢行线。车道、慢行线、人行带的拓扑保留简化容差分别为 0.24、0.26、0.30 米。绿地合并公园、花园、草地、花坛、球场等图斑，简化容差 0.38 米。`parks` 是便于定位的外轮廓，地面绘制用经裁切的 `grass`。
5. 建筑取外墙和内院，排除单独屋顶、架空层、地下层、施工和小型附属物。主校园附近及重点建筑以 0.21 米、其余以 0.62 米容差简化，保留大于 6 平方米的内院。优先保留有名称的主体，去掉与 Senate House 重复的关系 1398551。普通楼体减去车道和慢行面外扩 0.47 米的范围，去掉小于 19 平方米或面积与周长比小于 0.83 米的残片。主庭的特殊处理见下节。
6. 从附加铺装里扣除车道与建筑，从绿地里扣除建筑和全部铺装。将全部面边界一起求并、在交点打断，重新构面后按内部代表点归属合并。这样共边只量化一次。用 GEOS 的约束 Delaunay 三角剖分生成 `points` 与 `faces`，每三个索引成一面，XZ 有向叉积为负。`blocks[].walls` 首环有向面积为正，内环为负，尾端不重复首点。`kind` 取 building 标签，`height` 与 `levels` 无可解析值时用 0 表示缺测。
7. 树点剔除界外、建筑内部、车行道内或离任一中心线小于该线半宽加 0.25 米的位置。数据只代表源图中的部分树木，未推断树冠、树种或树龄。

## 主校园例外与核对点

- 主庭入口 (way 1232962030)从 Gower Street 的 (−109.7, −32.3) 进入，接 4253497 到 (−82.4, −49.9)。两段均取 2.15 米半宽，保留门岗 90021958、90021966 的原始内墙。保留南北观测亭 4960711、4960709 的原始轮廓，南亭面积约 18.1 平方米，单独保留。
- Wilkins Building (way 680050665) 正面朝西南。South Wing (way 50059493) 保留面向主庭的弧墙。台阶平台 329305412 和南翼廊道 1265066821、90028241、1265066824 未并入地面路网，沿庭院外侧走 329305398。南翼背面的 329149452、681098587 分别估算 1.95、2.45 米半宽。
- Malet Place (way 4253295) 自 (7.5, 20.1) 至 (83.4, 133.9)。西侧依次可核对 Malet Place Engineering Building (way 27703019)、Roberts Building (way 802236338) 和 Engineering Front Building (way 802236339)。单独保留楼间步道 1515047052。849005552 是从 (49.7, 101.3) 至 (52.2, 105) 的上层金属连桥，地面不铺联络线。Roberts 入口坡道的线形和首层通行范围仍需另核。

## 车站地面边界

按[车站入口记录](BLOOMSBURY-STATIONS.md)核对站房，去掉 Euston、St Pancras 和 King’s Cross 的站厅、闸机与门内连线。制备脚本的 `STATION_INTERIORS` 列出 18 个源 ID，共去掉 19 段。街面入口、站前广场和沿街通道保留。工程学院三栋楼按实体碰撞，Roberts 与 Malet Place Engineering 之间保留地图中原有的露天步道。

## 数据检查

共 4,447 个道路源 ID，7 个各裁为两段，合计 4,454 段、17,465 个点。6,143 个源建筑经裁切生成 6,222 块，含 77 个内环。87 块有高度，3,478 块仅有楼层数，2,657 块两项均缺。另有 197 个绿地外轮廓和 1,893 个树点。车道、步行铺装、草地、屋顶分别有 13,131、27,307、3,729、35,987 个三角面。

逐段计算中心折线到最近建筑轮廓和树点的平面距离。余量等于距离减去该段估计半宽。各列独立取最小值，单位为米。

| 类别 | 段数 | 中心线最近墙距 | 对应位置 | 最小墙边余量 | 最小树心余量 |
| --- | ---: | ---: | --- | ---: | ---: |
| city | 1,275 | 3.623 | Chancery Lane 496107413 | 0.150 | 0.261 |
| street | 1,805 | 1.617 | Ormond Close 4253701 | 0.100 | 0.263 |
| path | 1,374 | 1.540 | Hand Axe Yard 1018802658 | 0.100 | 0.255 |

Gower Street 主车道最近墙距 7.427 米。主庭入口到门岗最近 2.254 米，扣半宽仍有约 0.104 米。Malet Place 最近墙距 3.010 米，Roberts 楼间步道为 1.810 米。实骑复测优先查门岗、贴墙转角和窄步道，树心余量不含树干半径。

检查包括所有三角面的方向、非零面积、索引和地图边界、墙环方向、内院与屋顶面积一致性、建筑 ID 与源轮廓相交。将三角面还原为多边形后，4,454 段中心线全部被对应铺装覆盖。车道、步行铺装、草地与楼体之间的交叠面积均为零。以上只检查底图几何。实际骑行还受游戏地标碰撞、转弯半径和装饰物摆放影响。
