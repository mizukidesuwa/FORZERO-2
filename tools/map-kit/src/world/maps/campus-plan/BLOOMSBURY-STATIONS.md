# Bloomsbury 地面车站与旅行落点

[站点表](../../../data/bloomsbury-stations.js)提供 13 个车站落点。车站与 UCL 主庭院分别登记。英文地铁站名按 [TfL 路线图](https://content.tfl.gov.uk/standard-tube-map.pdf)和[国王十字圣潘克拉斯站资料](https://tfl.gov.uk/tube/stop/940GZZLUKSX/king-s-cross-st-pancras-underground-station)核对。地铁站和铁路总站在同一广场上仍可有各自的入口。尤斯顿与[尤斯顿广场](https://tfl.gov.uk/tube/stop/940GZZLUESQ/)也是不同车站。

`doorX, doorZ` 指向街面入口，`x, z` 指向门外骑手起点，单位均为米。`heading` 从东向南为正，以弧度表示。下表的入口坐标来自[底图记录](BLOOMSBURY-SURVEY.md)所列 2026-12-15 Greater London PBF，数据来源为 © OpenStreetMap contributors，按 [ODbL 1.0](https://opendatacommons.org/licenses/odbl/1-0/) 提供。表中 node 和 way 编号对应这份摘录中的节点和道路。

| 车站 | 实地参照与来源 | 街面入口 X、Z | 骑手 X、Z |
| --- | --- | --- | --- |
| Euston Square | Gower Street 南口 A (node 9300541899)，另绘北口 B (node 1102565750) | −170.1, −148.1 | −172.2, −142.4 |
| Warren Street | Tottenham Court Road (node 2365046453)，另绘 Warren Street 一侧 (node 2365046457) | −352.9, −70.7 | −349.3, −71.7 |
| Goodge Street | Tottenham Court Road (node 1666386024) | −103.1, 378.6 | −100.1, 376.5 |
| Russell Square | Bernard Street 入口 (node 7557173555)，邻接出口 (node 1666386104) | 607.3, 92.6 | 606.4, 90 |
| Euston | 铁路总站南侧正门 (node 571462875) | −29, −411.6 | −25.61, −406.5 |
| St Pancras International | Euston Road 前场 (node 4293773567) | 536.5, −651 | 538, −647.2 |
| King's Cross | King’s Cross Square 铁路站房 (node 4294478732) | 685.7, −769 | 685.4, −763.4 |
| King's Cross St. Pancras | 广场南侧地铁站亭 (node 911189370) | 642.9, −713 | 647.2, −715.7 |
| Great Portland Street | 交通岛 A 口 (node 5055932491)，另绘 B 口 (node 5055932492) | −744.6, 29.5 | −742.6, 29.4 |
| Tottenham Court Road | St Giles Square 3 号口 (node 5461196611)，另绘 4 号口 (node 5461199022) | 204.5, 854.5 | 201.3, 850.2 |
| Holborn | Kingsway A 口 (node 5044663755)，另绘 High Holborn B 口 (node 850451674) | 898.2, 737.8 | 894.6, 739.3 |
| Oxford Circus | 东北角 1 号口 (node 659654480)与楼梯上端 (way 233334710) | −616.9, 952.7 | −619.1, 951.1 |
| Chancery Lane | Gray’s Inn Road 一侧上行楼梯 (way 733248246)与地面步道 (way 1349822881)交点 | 1484, 635.5 | 1482.2, 639.2 |

## 外观和通行

[场景发射器](../bloomsbury-stations.js)接管 13 个建筑轮廓的墙体和屋面，保留[地图布局](../bloomsbury-layout.js)的碰撞查询。车站只表现街道可见的外部。门扇始终闭合。楼梯只画地面栏杆、门和站名，不挖洞。两处栏杆按地面上行端定位，其中 Chancery Lane 的 2 号口节点 (node 6866516282)在台阶低端，栏杆向内退 1.7 米给街面步道留出净宽。样式、檐高、钟面和门扇宽度均为美术估计。模型由本地几何、字形和颜色生成，未嵌入照片。

- [尤斯顿广场南口照片](https://commons.wikimedia.org/wiki/File:Euston_Square_stn_south_entrance.JPG)可核对钢支撑、玻璃幕墙和入口转角。[沃伦街街景](https://www.geograph.org.uk/photo/5887889)对应转角砖墙、浅色水平带和双面悬牌。
- [Historic England 的罗素广场登记资料](https://historicengland.org.uk/listing/the-list/list-entry/1401730)记录了四个主拱窗与间隔小圆窗。[TfL 车站设计资料](https://content.tfl.gov.uk/station-design-idiom-2.pdf#page=213)用于区分罗素广场与古奇街两座深红釉面站房。[大波特兰街站资料](https://historicengland.org.uk/listing/heritage-gateway/results/record/0d636742-8028-4a8c-8b7c-e1f9aaf2d338/4d464cd9-8b53-4c1f-9899-a49b9fe7e821)对应浅色釉面和坡屋顶。
- [Network Rail 伦敦尤斯顿站图](https://www.networkrail.co.uk/wp-content/uploads/2022/08/London-Euston-Station-Map.pdf)用于核对广场方向。[国王十字站前立面](https://www.networkrail.co.uk/wp-content/uploads/2023/12/NR-GN-CIV-100-03-Station-Capacity-Planning-guidance.pdf#page=53)有两个大拱窗与中央钟塔。[圣潘克拉斯及前米德兰大酒店](https://historicengland.org.uk/listing/the-list/list-entry/1342037)以红砖和尖顶定位。
- [托特纳姆宫路入口](https://www.geograph.org.uk/photo/7319383)采用折面玻璃顶。[衡平巷入口照片](https://commons.wikimedia.org/wiki/File:Chancery_Lane_Station_-_geograph.org.uk_-_650921.jpg)用于核对街边护栏。

## 复核

在 6,222 个建筑分块的底图上，沿每个出发朝向从骑手后方 1 米到前方 25 米每 0.1 米检查一次，13 站共 3,393 点通过 `safeToRide` 和高程有限值检查。另验两处扶栏共 72 个碰撞采样点与铺装路网保留余量。静态检查不覆盖未来车辆运动。尤斯顿、国王十字圣潘克拉斯和衡平巷的出发朝向另按第三人称相机取景，避开后方的站牌和雨棚。整图按[工程索引](../../../../FORZERO-WORK-GUIDE.md#地图制作与渲染)复验，近景重点看高尔街的横向站名、罗素广场门扇与拱柱交界、国王十字钟塔下的中墩、玻璃站亭与铁路总站的间距。
