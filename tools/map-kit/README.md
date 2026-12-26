# FORZERO 2 离线地图作者套件

可以新建、编辑、校验和导出 `forzero-map` 地图。二代沿用一代的地图字段，容量扩展后的作品可能无法在旧版本打开。已构建的二代 Windows 源码版可独立试骑。开发版可直接安装 JSON，不需要 Node.js 或一代工程。F12 的 `.fzscene` 只给已有地图增加物件。

## 直接画地图

解压后双击 `map-editor.html`，初始地图已有一条 160 米直道和计时门。点左侧物件再点画布，用右侧属性修改参数，校验通过后导出 JSON。使用自己的地图 ID，改路、高程、门或碰撞时更新修订。打开导出的文件可继续编辑。

编辑器与 `node scripts/assets.mjs check` 共用同一字段规则：打开含未支持字段的作品时会明确列出路径并保留当前稿，不会静默丢弃后导出；格式合法但场景校验失败的作品会先提示，由作者决定是否点击“进入修复”。作者工具已提供候选 `schemaVersion: 3` 的交通路线与施工点编辑预览（详见 [FORMAT.md](FORMAT.md)），当前已发行游戏暂未接入运行时消费。

- `examples/straight.json` 是默认起点。`cycle-crossing.json`、`harbor.json`、`riverworks.json` 在同一目录中，适合看最小完整地图。
- `examples/deck.json` 演示桥面、桥下、投递和水域。`tai-tam-tuk.json` 是大潭笃整图。
- 查参数用 `ASSETS.json` 或 `ASSETS.md`，格式与碰撞约定见 [FORMAT.md](FORMAT.md)。目录 1–9，地图格式 1 和 2。容量和一代示例预算见 `MAP-KIT.json`。

## 在二代安装和骑行

1. 单人自由骑行进入 **设置 → 作品与存档 → 本机地图 → 安装地图**。从套件选择 `examples/cycle-crossing.json`，点“前往”。也能用 M → T 在内置八图后翻页选择。
2. 按 L 选“桥下直道”，可以切换方向。按 Enter 发车，按住 W 通过三道门。按 J 选车队赛。试闪送用 `examples/deck.json`。装好双层图后，在“作品与存档 → 安装剧情”选择 `stories/deck-story.json`，打开手机里的剧情工坊，选择 `deck-ride!1`。前往桥南驿站，在一分钟内完成计时，接单送到望水亭。
3. “编辑副本”保存一个带原作的离线 HTML，预填新的修订号。用桌面浏览器打开，编辑后导出 JSON，回到游戏安装。关闭不保存不会改变游戏里的图。“新建地图”从直道开始。“导出原稿”直接保存所选 JSON。
4. 一个档案最多 1000 个修订，原稿合计 1 GiB，单图原稿 16 MiB。校验结果显示道路里程、节点、物件和计时门总数。大型作品请先看[地图容量说明](FORMAT.md#二代地图容量)并在目标设备试骑。相同 ID 和修订的不同内容会被拒绝。大潭笃和其他内置 ID 保留，安装示例副本请先改 ID。删除需在 5 秒内再确认，正在骑的修订保留到离开。备份含原稿，重装同一版可重用原纪录。

## 和好友一起骑

1. 房主先安装并前往自制图，按 F4 打开好友联机。跨设备时先将房主地址切到局域网网卡。创建房间，复制邀请发给好友。也能在已有房间点“更换房间地图”，选择带修订号的本机地图。
2. 好友复制邀请，按 F4 点“加入房间”。只在信任的局域网中使用。自制图会发给房内所有人，内容包括道路、资产布置、固定赛线和地标。档案、独立剧情、F12 布置和作者原稿中的额外字段不会随地图发送。
3. 分享地图需要同版客户端。房间包按规范化后的大小计算，最多 16 MiB。双方核对地图 ID、修订、规范化内容和计时门布局。相同修订内容冲突时请房主另存新修订。访客可查看分块接收进度，点“取消接收并离开”并确认即可退出。未传完就断开时需重新加入，从头接收。访客缺图时会临时加载，退出后返回最近的非临时地图。想永久收藏请另取 JSON，在本机地图中安装。
4. 可以自由同游。比赛使用图内固定赛线，房主按 L 选线后回房点“更换赛道”，等所有人加载并准备后发车。独立命令行试骑使用单独档案，联机前请先安装作品。

## 用命令制作

使用 Node.js 22.15 或更新版本，在解压目录中执行，无需联网或安装 npm 包。示例用 PowerShell，保存时请换成未用过的文件名。

```powershell
node scripts/assets.mjs search public 长椅
node scripts/assets.mjs describe park-bench --json
node scripts/assets.mjs example park-bench --map | Set-Content -Encoding utf8 my-park.json
node scripts/assets.mjs check my-park.json --json
node scripts/assets.mjs preview park-bench
```

打开最后一条命令打印的 HTML 查看三维模型。编辑器能打开生成的地图。只要单件参数时去掉 `--map`。可用 `check -` 从标准输入读单个物件或整张图。失败时按 `part` 和 `hint` 修正后再查。检查大图省略 `--json` 可减少输出。

`public` 资产可写进地图。搜 `internal` 可找内部模型，用 `example emitLeapingCarp` 读取调用。搜 `helper` 可查几何工具。后两类只用于源码建模。调用行号限套件内代码。运行 `node scripts/assets.mjs check all` 自检资产。

## 在二代试骑

在二代源码目录中双击 `scripts/play-map.cmd` 试骑天桥，或把自己的 JSON 拖到这个脚本上。需先构建新版客户端和恢复官方场景，普通游戏安装包没有源码版的原始自行车网格。只想在浏览器制图时无须游戏。

在源码的 `tools/map-kit` 中执行以下命令。按需替换为自己的地图文件。使用解压的作者包时，先设置 `$env:FORZERO_ROOT` 为二代源码根目录，再将示例路径换成 `examples/deck.json`。

```powershell
node scripts/ride.mjs scripts/fixtures/harbor-ugc.json
node scripts/ride.mjs scripts/fixtures/riverworks-ugc.json --preset=reset-1 --fullscreen
node scripts/ride.mjs scripts/fixtures/cycle-crossing-ugc.json --convert-only
```

默认从出生点开始，复位点从 `reset-1` 编号。转换后会打印试骑目录，重复转换同一 ID 时更新该目录内的场景和物理文件。编辑后重新运行即可，不必重编游戏。原始 JSON 和官方资源不会被写回。请为作品使用独立 ID，大潭笃示例在试骑时自动使用 `preview-tai-tam-tuk`。

命令行试骑用于自由骑行。试骑的地图列表只有当前作品，档案留在 `build/map-preview/sessions`，不读取平时的骑行进度。要跑计时、车队赛和投递，请在正常游戏中安装。分享时提供 JSON，试骑缓存只在本机使用。

## 从二代源码重建

在 `tools/map-kit` 执行 `npm ci` 和 `npm run build`，打开仓库 `build/map-kit` 中的 HTML 或解压同目录的套件。源码里的搜索、示例和校验仅需 Node，打包与源码版三维预览使用 esbuild。运行 `npm test` 检查资产和独立包，`npm run test:editor` 用 Chrome 或 Edge 验证离线编辑和预览。新增建模源码时同步 `sources.txt`。

一代联机、剧情和手机接口的旧约定见[兼容参考](COMPATIBILITY.md)。

移植自 FORZERO 6.0.5，保留原资产定义、模型、校验器和离线编辑器。二代适配了依赖、打包、示例和测试。权利声明见发行包或仓库根目录的 LICENSE。
