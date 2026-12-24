# 地图数据与资产用法

以下为一代 6.0.5 的地图约定。二代开发版可离线制作、校验、独立试骑和安装。固定赛线、门和投递点沿用这些字段。

## 离线摆放器

解压作者套件后双击 `map-editor.html`。可直接使用内置的同版目录，也可通过「读取 ASSETS.json」打开套件中的目录。「打开地图」可载入自己的地图。点击或拖入目录中的资产放置它，在图面上拖动资产和道路节点，切到「高度网格」后上下拖动节点改变高程。右侧属性可编辑赛线、门、出生点、复位点、危险区和投递点；地图属性下方提供新增对象的入口。红色图形是碰撞足迹，浅蓝色是天桥桥面和坡道。校验通过后导出 JSON。发布后的地图有改动时，请填写新的修订号。

### 在摆放器查看模型

在左侧选「Park bench」并放到路旁，等地图校验通过，在右侧点「查看三维模型」。拖动旋转，滚轮缩放，点「正面」「侧面」「俯视」核对轮廓，点「透视」恢复取景。网格取地图实际高程，红色多边形显示该资产的碰撞足迹。可以选择门机 `portal-crane`，开启 `collides` 后检查四个脚和中央空隙。方向轴用世界坐标，Y 向上。模型预览显示几何和顶点色，立面窗格、树冠重塑、天气和标牌以游戏内为准。缺少 WebGL 2 时仍可用二维摆放与校验。

在套件目录中可运行 `node scripts/assets.mjs search public 长椅`、`node scripts/assets.mjs describe park-bench --json` 和 `node scripts/assets.mjs check my-map.json --json`。地图包只允许公开目录中的 ID。公园椅的脚会贴合坡地，座面保持水平。门机和观景亭应选整平台地。

## 文件结构

| 字段 | 填写方式 |
| --- | --- |
| `format`、`schemaVersion`、`assetVersion` | 使用 `forzero-map` 和套件声明的格式版本。目录 1 中的围挡仍可在目录 2 的游戏中使用。使用切石料块的地图声明 `assetVersion: 2`。 |
| `id`、`mapRevision` | 地图 ID 用小写字母开头，可含小写字母、数字和连字符。修订可用字母、数字、点、下划线和连字符。使用具有辨识度的 ID，内置地图 ID 已占用。 |
| `name`、`station` | 地图和旅行站显示名。 |
| `bounds`、`rotation` | 四个边界 `minX`、`maxX`、`minZ`、`maxZ` 用米。地图右方是 +X，下方是 +Z。可选 `rotation` 用弧度，默认 0。 |
| `terrain` | 按 `rows` × `columns`（每边支持 `2`–`97`）定义矩形高度网格。节点均匀分布，包含外边界。按 Z 从小到大排列各行，每行按 X 从小到大填写 `heights`，单位是米。单元沿左上到右下的对角线分为两个平面。地表 `color` 为 `#RRGGBB`。 |
| `spawn`、`resetPoints` | 写 `{ "point": [x, z], "heading": 0 }`。朝向用弧度，0 沿 +X，π/2 沿 +Z。放在有净空的铺装路或碎石路上，高程取地面。旅行使用 `spawn`。从边界驶出时，自由骑行复位优先落到附近可用的道路。道路被遮挡时在申明的复位点中选择。 |
| `roads` | 每条道路含唯一 `id`、以米计的 `halfWidth`、`surface`（`paved` 或 `gravel`）和按顺序排列的 `points`（`[x,z]`）。路外地面按草地处理。道路沿地面高程铺设。相邻道路需要同点连接，弯曲段应留出边界和路肩。 |
| `courses` | 固定路线有 `id`、`name`、可选 `description` 和一组有序 `sections`。`sections` 引用 `road`，用 0 至 1 的 `start`、`end` 表示道路里程比例。省略时沿整条路，反向时可以从较大的比例骑向较小的比例。各段终点和下段起点须在 0.5 m 内相接。 |
| `courses[].flyover` | 可选布尔值。省略或填 `false` 时沿地面。填 `true` 时按公开骑行天桥的桥面高度骑行和计时，通过接地坡脚往返地面。 |
| `courses[].gates` | 沿组装后的赛道排列。`at` 表示路线里程比例。第一道门是 0，终点门是 1，中间至少隔 5 m。`name` 是门的显示名，`halfWidth` 默认 3 m。发车位置在起点之前，须留有可骑空间。 |
| `courierSites` | 格式 2 可选。每项填写稳定的 `id`、`name`、可选 `district`、`courseId` 和从 0 开始的 `gateIndex`。选择铺装或碎石地面上有净空的计时门。 |
| `water`、`cliffs` | 格式 2 可选。每项是地图边界内的矩形 `minX`、`maxX`、`minZ`、`maxZ`。`water` 另填绝对水面标高 `level`，水面下的地面会触发落水；`level` 接近海平面（约 `0.017 ± 0.15 m`）时自动启用 4.0 实时平面反射与波纹水体，其他标高按纯色水面绘制。标记 `cliffs` 的地面会按原有落崖规则处理。支持高度足够的天桥通行。 |
| `assets` | 每条放置记录提供公开资产 `id` 及目录所列参数（最多 `640` 条）。宽度、深度和高度用米，`yaw` 用弧度。零朝向时宽度沿 X，正朝向把 +X 端转向 −Z。`collides: true` 登记与模型同位置、朝向的足迹。可用 `barrier` 封闭施工路段，用 `quarry-block` 布置石料堆或划出路肩。 |

切石料块也可放入其他地图包。以下示例给一块宽 3.2 米、深 1.4 米、高 0.9 米的石料开启碰撞。

```json
{ "id": "quarry-block", "x": 12, "z": 24, "width": 3.2, "depth": 1.4, "height": 0.9, "yaw": 0, "collides": true }
```

目录 2 也提供木质长椅 `park-bench` 和弯臂路灯 `street-lamp`。两者用 `x`、`z` 与 `yaw` 定位，随地形抬升，适合站台和休息区的装饰。

目录 3 提供天桥、花坛和校门。摆放天桥后，分别骑过两侧引坡和桥下通道，核对上下层的地面高度与通行净空。使用这些资产的地图声明 `assetVersion: 3`。

- `cycle-footbridge` 的桥面沿本地 X 轴跨过街道，两端坡道向本地 +Z 延伸 49 米。两条坡脚中心相距 `span` 米（默认 32 米）。为坡脚留出接入人行道的空间，并让桥墩避开车道。桥面和地面分别通行。
- `tree-planter` 自带行道树、石边、种植土和地被。花坛长 2.36 米、宽 1.38 米，长边沿本地 X 轴。放在步道外沿，将连续通道留在花坛一侧。
- `campus-portal` 包含石柱、绿色门楣与压顶。门洞沿本地 Z 轴通行，净宽约 6.2 米。

### 校园连廊

目录 9 增加 `campus-arcade`。下列放置记录需声明 `"assetVersion": 9`。廊顶长 12 米、宽 5.35 米，沿本地 X 轴每隔 12 米拼接一节。平地上使用，旋转角为弧度，缩放范围 0.5～2。默认仅装饰，开启碰撞后仅六个柱脚挡车，中间保留 3.62 米净宽（原比例）。

```json
{"id":"campus-arcade","x":36,"z":26,"scale":1,"yaw":0,"collides":true}
```

同目录 `cycle-shelter` 包含 6 辆停放的单车和 6.87 × 2.83 米车棚。原点在地台中心，本地 +Z 是取车面，碰撞只覆盖 6.4 × 2.12 米停车区域。示例 `{"id":"cycle-shelter","x":-16,"z":23,"yaw":0,"collides":true}`。

### 工业与水工构件

目录 8 提供五个可独立摆放的构件。默认不产生碰撞，`scale` 为 0.5 至 2，绕竖轴旋转时几何和足迹共用变换。将以下放置记录加入声明 `"assetVersion": 8` 的地图，先在平坦地面试放，留出基座空间。

```json
{"id":"portal-crane","x":36,"z":26,"scale":1,"yaw":0,"collides":true}
```

| ID | 默认尺寸与可通行空间 |
| --- | --- |
| `rock-bench` | 24 × 9 米阶梯岩壁，开采面朝 +Z。 |
| `transfer-plant` | 51 × 19 米输送台和三座料仓，整个平台阻挡骑手。 |
| `portal-crane` | 四座支脚各占 1.6 × 3.3 米，门下可穿行。 |
| `sawtooth-hall` | 25.3 × 12.35 米砖砌厂房，五跨采光顶。 |
| `lock-gate` | 两扇木闸在原点合拢，闸叶、配重长梁和铰柱各有足迹。对齐水面高度，另设水域。 |

### 连续立面与外围栏杆

游戏 4.0.x 的资产目录 7 新增：`colonial-house`（带坡屋顶与窗框的砖/石/赭石水务建筑）、`tree-grove`（按坡面逐棵落地的山地阔叶林丛）、`cliff-outcrop`（多棱面花岗岩露头）、`coastal-palm`（亚热带棕榈）、`trail-arch`（郊野公园木石门架）、`road-chevron`（弯心黄黑导向标）、`valve-tower`（花岗岩水坝水闸阀塔）、`brick-chimney`（红砖水务烟囱）、`timber-jetty`（水岸木栈桥）、`mountain-pine`（层状尖顶松）、`hillside-tree`、`masonry-arch` 与 `stone-parapet`，并将高度网格上限放宽至 `97 × 97`、资产数量上限放宽至 `640`、地形法线自动支持陡坡岩壁着色、高宽铺装公路自动带标线；声明海平面反射水域的目录 7 / 精细网格地图还会自动在外围延展无缝外海面与远景海岛山脊剪影。声明 `"assetVersion": 7` 即可使用。

游戏 3.1.14 的资产目录 6 增加六角观景亭。将 `{"id":"park-pavilion","x":20,"z":18,"yaw":0}` 放在平整的台地上，屋檐半径 4.65 米。柱脚有碰撞，中心可穿行。也可放置宫粉紫荆 `flowering-tree` 和水岸蒲苇 `reed-clump`。两者均使用 `x`、`z`、`yaw`，树干有碰撞。地图包声明 `"assetVersion": 6`。

游戏 3.1.13 的资产目录 5 提供整段沿街立面与带石基座的铁栏杆。窗格墙以底边中点定位，`y` 为相对地面的高度，正面朝局部 +Z。`finish` 可选 `brick`、`stone` 或 `steel`，宽高各支持 0.3 至 24 米。栏杆以中心定位，沿局部 X 延伸，`width` 支持 0.5 至 64 米，整段参与碰撞。以下两项可放入声明 `"assetVersion": 5` 的地图包。

```json
[
  {"id":"street-frontage","x":40,"z":12,"y":3.5,"width":12,"height":9,"finish":"brick","yaw":0},
  {"id":"boundary-rail","x":48,"z":18,"width":16,"yaw":0}
]
```

### 建筑立面构件

游戏 3.1.12 的资产目录 4 提供上下推拉窗 `sash-window`、三面凸窗 `canted-bay` 和阶梯山墙 `stepped-gable`。三者都以底边中点定位。`y` 是底边离该点地面的高度，`yaw` 为零时正面朝 +Z。宽、高各支持 0.3 至 24 米。这些构件仅绘制立面，碰撞由主体建筑提供。把下列放置记录加入声明 `"assetVersion": 4` 的地图包即可在坡地上布置一扇二楼窗。

```json
{ "id": "sash-window", "x": 12, "z": 7, "y": 4.2, "width": 1.35, "height": 2.1, "yaw": 0 }
```

### 桥面与桥下赛线

为桥面赛线画一条道路中心线，从坡脚沿坡道、转向平台和桥跨走到另一端。将该道路的区间填进 `sections`，在对应赛道上加 `"flyover": true`。游戏会沿中心线核对坡道是否连续、有无障碍，以及路线是否经过实际的高架桥面。发车和反向发车端要留出约 5.2 米的可骑进场距离。计时门按里程比例放置，`halfWidth` 应符合该处实际通行宽度。

桥下可沿另一条道路单独定义赛道。道路的 `surface` 决定地面是铺装还是碎石，桥面使用自己的铺装层。将两条赛线各骑一遍，再反向各骑一遍。在桥下赛线沿桥面穿过同一平面坐标时，计时门应保持未通过。桥面对应的门也应拒绝桥下骑手。两条路线都要测试赛中复位。

## 建模与验收

**组合一件新模型**　先找 `localModel` 的调用。它用同一个局部坐标变换生成盒子和足迹。所有尺寸用米，Y 向上，正 yaw 从 +X 转向 −Z，角度用弧度。局部原点设在两脚中心的地面上。`box` 取中心和全尺寸，`solid(u,v,宽,深,顶高)` 仅在 `collides: true` 且传入 `footprint` 时生效。给两脚各一个足迹，中间留空。以下命令会打印可复制的 ES 模块，末条直接在 Node 运行。

```powershell
node scripts/assets.mjs example localModel
node scripts/assets.mjs example localModel | node --input-type=module -
```

新增实现放在对应的资产分类，经 `index.js` 导出。为内部发射器在 [recipes](scripts/lib/asset-examples.mjs) 加一条真实调用。示例把各层几何收进私有网格，标牌文字等依赖使用无界面替身，实际地图仍需注入对应回调。公开资产由 [mapAssetDefinitions](src/data/map-authoring.js) 生成默认示例，导入类型、版本白名单与装配分派仍须显式接入。示例的自动填参只用于新建，导入已有 JSON 时不会补齐必填项。

**贴坡与方向**　用 `localFrame(site).ground(u,v,sample)` 将脚部位置转到地图平面再取高度。公园椅在内置地图可传绝对 `groundAt`，此时 `y` 是额外偏移。地图包由装配器把相对 `groundOffset` 传给椅脚，最后只加一次中心高程。庭院椅默认面向局部 +Z，原有 UCL 布置使用 `reverse:true` 保留朝向。门机应放在平坦地面，四块支座可选碰撞。

**多截面与缓存**　运行 `node scripts/assets.mjs example loftRings | node --input-type=module -`。每行输入为 `[x,y,切线法向半径,Z半径]`。`ellipseSections` 沿 XY 平面路径生成等点数椭圆环，半径为正，避免重合点或折返零切线。`loftRings` 也接受自定义环，首尾点不重复，按边序号与段号配色。端面由造型者封口。`appendModel` 用正比例缩放，把独立缓存网格追加到已有层，保留法线、颜色、UV 与索引顺序。双鲤沿用旧的相反旋向，在发射器边界转换 yaw。可运行 `node scripts/assets.mjs preview emitLeapingCarp` 查看实物。

**验收**　`node scripts/assets.mjs check all` 覆盖全部样例。指定 `check park-bench --json` 也会运行接地专项。遇到非零退出，按诊断中的 `asset`、`part`、`input`、`actual`、`expected` 和 `hint` 定位问题。结构检查只对已声明部件语义的模型生效。运行 `node scripts/verify-asset-authoring.mjs` 复查目录。
