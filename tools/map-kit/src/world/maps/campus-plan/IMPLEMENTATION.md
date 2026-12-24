# 工程接入与资产交付

[总计划](README.md) · [验收清单](VERIFY.md) · [证据记录](EVIDENCE.md)

以下入口按编写时的 5.2.2 工作树核对。动手前遵循仓库 `AGENTS.md`，查 `FORZERO-WORK-GUIDE.md`、`CHANGELOG.md` 顶部、`src/world/maps/README.md` 和 `src/render/README.md`，按当前代码复核签名。计划不锁定文件拆分或新版本号。

## P0～P2　先把真实街段做成可骑场景

1. **校准平面**　为每校记录原点、北向、图像坐标到游戏 `[x,z]` 的转换、米制尺度来源和校验点。建议取分散的非共线地标定位，再用独立路口检验偏差。楼高不能单独校准透视照片的地面距离。记录所有人为压缩与相邻街段的衔接。
2. **统一几何**　用同一份中心线和节点数据生成路面、俯视图、赛线、车流及工坊路网。分清同层交叉、跨线桥和封闭出入口。道路宽度、坡度、地块、天气点位与可调参数放到 `src/data/` 相关模块。建筑占地先确定可通行空间，再加细节。
3. **注册地图**　在 `src/data/maps.cjs` 核对稳定 ID，声明 `mapRevision`、显示名、站点、边界、到达点、朝向、标签和 `fixedCourses`。先只声明已完成的功能。按 `src/world/registry.js` 用 `registerCampus(id, provider, mapRevision)` 注册，经 `src/world/scene-builder.js` 导入。正式地图走原生内置入口。测试样例见 `scripts/fixtures/harbor-map.mjs`。
4. **提供查询**　实现 `buildScene`、`getCourses`、`rideElevation`、`safeToRide`、`surfaceAt` 和 `getReplayPaths`。按需补 `surfaceKindAt`、坡度、危险区、桥层、车流等查询。建筑、路缘和门洞与碰撞共用坐标。独立模拟应使用该修订保留的场景查询，切图后复查旧实例。
5. **短赛道**　用 `src/world/geometry.js` 中的 `street`、`joinTrack`、`makeCourse` 组织首条赛线。固定 ID 及顺序与目录一致。实骑发车、逐门计时、冲线和 R1 回导。加入新地图探针与独立回归数据，见 V03、V10、V24。
6. **示范区**　校门参考 `src/world/maps/szu/entrances.js`，沿街立面参考 `src/world/maps/ucl/streetscape.js`，普通楼群可查 `src/world/assets/campus-architecture.js`。用本校实景决定几何。首轮先看骑手眼高和远景，再对照近景与夜间。只有真实可骑的通道才加入路网。

## P3～P5　把完整玩法接到每张图

| 模块 | 现有入口与具体工作 |
| --- | --- |
| 场景与旅行 | `src/runtime/content-catalog.js`、`src/runtime/world-lifecycle.js`、`src/world/query.js`、`src/ui/medal-travel.js`。切图校验修订、加载与上传，在失败时恢复原场景。保证俯视图投影、触屏点选与历史回放按对应修订取数。 |
| 环境与骑行 | `src/data/environment.js`、`src/world/weather.js`、`src/world/maps/ucl/traffic.js`。核实风、雨、积水、车流和路面类型。沿用 `src/simulation/step.js` 与固定物理步长。 |
| 工坊与种子 | `src/world/seed-courses.js`、`src/world/route-resolver.js`、`src/race/route-validation.js`。提供 `buildNetwork`、`timingSpan`，声明稳定路网修订与独立种子前缀。节点、边 ID 和方向可重建。 |
| 固定赛与成绩 | `src/race/ride-launch.js`、`course-variants.js`、`course-benchmarks.js`、`result-policy.js`、`record-settlement.js`。沿用成绩证据和违规隔离，检查反向、闭环、基准、旧影子与地图修订。 |
| 闪送与追逃 | `src/data/courier-sites.js` 用稳定地标 ID、赛道和计时门对应地点。`src/data/district-scenes.cjs` 单独登记街区出生点、目标与撤离区，检查地面高度和遮挡。另测单人影子追捕和联机 1 追 N。 |
| 联机 | 两校最终分别支持 `online` 中的 `fixed`、`seed`、`network`。检查 `src/data/shared-rules.cjs`、`server/route-rules.cjs`、`server/server.mjs`、`src/online/client.js` 的准入、修订、布局指纹和房间切换。 |
| 表现与存档 | `src/data/english-text.js`、`src/ui/minimap.js`、`src/ui/save-sync.js`。本地化名称和提示，稳定 ID 不随语言变化。验证旧进度、回读和跨图成绩隔离。 |

**容易遗漏的接入点**

- 当前 `refreshPlayableMaps()` 在地图声明工坊或种子能力时要求 `timingSpan`。不要在白模阶段提前声明还没实现的能力。
- `networkForCampus()` 可以调用提供者的 `buildNetwork`。当前 `makeSeedCourse()` 的通用搜索分支还按 `seedNetworks[map.seed.generator]` 查找函数，并有深大和 UCL 专用处理。只填目录不足以开启深大式随机赛。优先复用公共搜索，补全新图入口、坡度和校外规则。保持既有 S2、U2 和 Q1 的重建结果。仅从固定候选抽取不能代替两校要求的路网搜索。
- `src/` 依赖图保持无环。新增纯逻辑按仓库约定启用 `// @ts-check` 和 JSDoc。模型通过受限依赖传入网格和碰撞回调。避免把整张地图逻辑放到 UI、旧地图或全局钩子。

## A　哪些资产值得随作者套件交付

先在仓库根目录按项目规范查目录和参数，再用真实对象的关键词及 ID 继续查找。下列示例用已有的长椅演示。

```powershell
node scripts/assets.mjs search 长椅
node scripts/assets.mjs describe park-bench --json
node scripts/assets.mjs example park-bench --map
node scripts/assets.mjs check park-bench --json
node scripts/assets.mjs preview park-bench
```

| 判断 | 处理 | 例子 |
| --- | --- | --- |
| 现有构件足够 | 在地图内按实景组合，核对现有参数和依赖 | 教学楼窗格、普通路灯 |
| 两校或其他地图可共用 | 在 `src/world/assets/` 对应分类写纯函数 `emitXxx(spec, dependencies)`，从 `index.js` 导出 | 架空层柱廊、停车棚、看台、连廊 |
| 可以让作者独立放置 | 确定参数、范围、单位、默认值、碰撞和预算，登记为 `public` | 参数化校园雨棚或车棚 |
| 依赖本校布局或特殊校名 | 作为校区专属组合维护。可复用的部分单独评估 | 郑大钟楼整体、工一馆特定入口 |

**公开流程**　核对 `src/data/map-authoring.js` 的目录版本和 `since`、`src/data/asset-examples.js` 的示例、`src/world/map-package-scene.js` 的装配及编辑器预览。只有公开 ID 可以写进地图包。内部发射器按需补 `scripts/lib/asset-examples.mjs` 样例。同步受影响地图验证、地图制作指南和 `src/world/maps/UGC.md`。逐项完成 V22。

**交付位置**　沿用 `scripts/build-map-author-kit.mjs` 生成的 `forzero-map-author-kit-<version>.zip`，核对 `ASSETS.json`、`ASSETS.md`、`MAP-KIT.json`、离线摆放器和依赖源码。正式发行再由 `scripts/stage-release.mjs` 纳入发行附件。套件与游戏使用匹配版本。参考照片只作观察，包内不混入采集照片、调试截图、原始存档或本计划 ZIP。

以上流程把“原来那里”理解为现有地图作者套件及其 GitHub Releases 附件。若实际有单独资产仓库，发布前再核实目标。当前交接仅覆盖本地准备和验收。
