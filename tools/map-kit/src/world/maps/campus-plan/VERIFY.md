# 双校园验收包

[双校资料](README.md) · [交付记录](DELIVERY.md) · [实现入口](IMPLEMENTATION.md) · [证据模板](EVIDENCE.md)

本次交付见 [候选构建与设备记录](DELIVERY.md)、[分区实拍对照](FIELD.md) 和 [校图校准](SURVEY.md)。状态均按各校的实际输入记录。实骑使用游戏物理与自动驾驶，浏览器通过隔离档操作。手机离线文件在桌面 Chrome 触屏模拟中检查，未测实体手机。缺图立面和地形见逐区估计。

## 一、校园是否可信，能否连续骑行

| ID | 输入与操作 | 通过依据 | 广工 | 郑大 |
| --- | --- | --- | --- | --- |
| V01 | 比对校方平面图、航拍与近期地面照，按区域索引地标、普通楼、入口、生活设施 | 资料来源、校区、年代、方向可追溯，冲突与盲区单列。每栋重点建筑可追到独立记录 | [通过 · 11 区与来源盲区](SURVEY.md#广工) | [通过 · 11 区与来源盲区](SURVEY.md#郑大) |
| V02 | 在布局图标出校门、路口、地标与桥。沿三条候选路线列出途经节点，选独立点复核坐标 | 北向、尺度来源、校验误差、压缩前后和断开原因明确。无跨层误连、虚构穿楼或无依据的捷径 | [通过 · 南门至工一约 346 米](SURVEY.md#广工) | [通过 · 南北田径场校准](SURVEY.md#郑大) |
| V03 | 全新测试档从深大旅行到目标校区，驶出站台，切换另一张图再返回。模拟目标场景加载失败 | 站名、朝向、地图修订、首条赛道和障碍一致。失败时原图可继续骑行，无残余场景或失效查询 | [通过 · 回滚后抵达广工](DELIVERY.md#三端) | [通过 · 回滚后抵达郑大](DELIVERY.md#三端) |
| V04 | 关闭导航按校门至地标、生活区至教学区、出校再入校三类路线连续骑行，再开小地图比对 | 经核实的路口依次可达，能根据建筑或环境辨认转向，记录起终点、途中节点、走错点与回程。P1 可先验一条 | [通过 · 24 次驾驶器实骑](FIELD.md#p6-分区复核) | [通过 · 28 次驾驶器实骑](FIELD.md#p6-分区复核) |
| V05 | 沿路中、路缘、斜向接缝和跨区边界双向骑行，贴近树池、路灯、校门、围栏、台阶后退开 | 路面类别和抓地符合观感，没有透明墙、重复铺装闪烁、卡死、悬空或穿模。纯视觉细节不额外挡路 | [通过 · 143190 点、4 次斜骑](DELIVERY.md#地面) | [通过 · 189390 点、10 次斜骑](DELIVERY.md#地面) |
| V06 | 针对实际存在的水岸、坡道、桥上桥下、架空层和通道做上下层、正反向及出界试验 | 高程连续，门洞可过，桥上不触发水域，下层不误过上层计时门。危险区自由骑行能复位，比赛判罚正确 | [通过 · 门洞和上下层](DELIVERY.md#地面) | [通过 · 四桥和厚山](DELIVERY.md#地面) |
| V07 | 每栋重点建筑对照同一方向的实景与游戏截图，检查入口、屋顶、楼层、窗列、退距、材质色块和树冠遮挡 | 有可重现的对照视角和差异说明。正面、斜侧、接近与回望按资料覆盖，未拍到的立面明确标注估算 | [通过 · 工一与图书馆等，含估计](FIELD.md#p6-分区复核) | [通过 · 钟楼与图书馆等，含估计](FIELD.md#p6-分区复核) |
| V08 | 按 G03 或 Z02 示范段骑行，再检查各区接缝，使用 1P、2P、3P、俯视和远景 | 转角前能读路，镜头不被墙体、桥底或树冠长期遮住，天际线与地标出现顺序合理。相邻区无重复生成或裂缝 | [通过 · 33 个机位和俯视图](FIELD.md#p6-分区复核) | [通过 · 38 个机位和俯视图](FIELD.md#p6-分区复核) |
| V09 | 同一路段跑晴天、黄昏、夜间、雨天，检查路灯、积水、车流方向和碰撞开关 | 夜间能辨认出入口，水面、灯位与雨天积水接地，车辆不占出生点或穿越隔离带。开关行为符合原规则 | [通过 · 四种天气、车流](FIELD.md#p5-玩法证据) | [通过 · 四种天气、车流](FIELD.md#p5-玩法证据) |

## 二、完整玩法是否达到深大与 UCL 的水平

| ID | 输入与操作 | 通过依据 | 广工 | 郑大 |
| --- | --- | --- | --- | --- |
| V10 | 全部固定赛道正反向实跑，闭环补 2、3 圈，开放线拒绝多圈。另做漏门、复位、重试 | 每条线记录方向、圈数、过门数、总门数、完成时间和结算状态。逆向门位、漏门提醒、重试归属正确 | [通过 · 5 条线共 14 场](FIELD.md#p5-玩法证据) | [通过 · 5 条线共 18 场](FIELD.md#p5-玩法证据) |
| V11 | 四车型跑代表赛道，固定线分别以单人和三名 AI 双向实测，抽查其他 AI 数量、档位、追尾和拥堵 | 玩家及对手能完赛，起点有净空，弯道和窄口无持续卡住。记录每个对手结果，区分模拟与浏览器 | [通过 · 四车与 30 名双向 AI](FIELD.md#p5-玩法证据) | [通过 · 四车与 30 名双向 AI](FIELD.md#p5-玩法证据) |
| V12 | 俯视图点选道路，构建跨区开放线和闭环，试反向、跨层、断边、超长、边数和字符超限 | 连通路线可计时、可重建。断边或超限被拒，限制按当前共享规则核对。触屏点选与底图一致 | [通过 · 触控及 12 场工坊](FIELD.md#p5-玩法证据) | [通过 · 触控及 10 场工坊](FIELD.md#p5-玩法证据) |
| V13 | 分别复制固定、种子、工坊三类 R1 码，在另一客户端导入。再替换校区、修订、前缀或边序列 | 正例两端路线、方向、圈数和布局指纹一致。无效或过期输入不被静默改成别的路线 | [通过 · 三类 R1 和拒绝用例](DELIVERY.md#联机) | [通过 · 三类 R1 和拒绝用例](DELIVERY.md#联机) |
| V14 | 同种子重复生成并跨图返回，抽取不同种子、固定周码和无解候选。至少实跑一次周赛 | 同图同修订同种子路线和环境一致，多种子能产生不同的合规路线。周码可分享，无解情况按现有规则处理 | [通过 · 周赛 23 门、夜间](DELIVERY.md#玩法) | [通过 · 周赛 21 门、雨天](DELIVERY.md#玩法) |
| V15 | 定点闪送逐点验证可达，选跨区任务完成、取消、重试，保存后重进 | 地标名、投递范围、地图图标与实际位置一致。进度不串图，回放包含送达标记 | [通过 · 12 点、实送东门](DELIVERY.md#玩法) | [通过 · 14 点、实送东门](DELIVERY.md#玩法) |
| V16 | 单人影子追捕在密集路口、通道和外路开始，测试拒绝、重试、暂停、继续、结束、取消、切换活动 | 追逃路径可骑，迟到回调不影响下一局，旧对局不重复结算 | [通过 · 三条线追捕与重试](FIELD.md#p5-玩法证据) | [通过 · 三条线追捕与重试](FIELD.md#p5-玩法证据) |
| V17 | 正式计时、违禁、练习、挑战、AI、联机分别完赛。再做勋章、个人最佳、预算挑战和赛段单练 | 符合资格的结果按规则归档，其他结果保持隔离。成绩键、车辆、天气、分段及地图身份可核对 | [通过 · 七类结果与预算档](DELIVERY.md#玩法) | [通过 · 七类结果与预算档](DELIVERY.md#玩法) |
| V18 | 导入导出影子，做好友对比、双车回放、复盘及单练。试不同布局和旧修订 | 正确图层与走线匹配，身份不符会拒绝或按原兼容规则处理，回放不改原成绩 | [通过 · 好友影子、双车和单练](DELIVERY.md#三端) | [通过 · 好友影子、双车和单练](DELIVERY.md#三端) |
| V19 | 两端分别用固定、随机种子、工坊路线建房，再做四人发车、房主跨图换线和准备中修订不一致 | 记录两端地图、路线码、布局指纹、发车和结算。旧准备状态失效，错误修订或布局无法混跑 | [通过 · 3 个四人房间](DELIVERY.md#联机) | [通过 · 3 个四人房间](DELIVERY.md#联机) |
| V20 | 2～4 人轮换 1 追 N。另做街区捉人双人换边、目标和撤离分支，检查遮挡、超时与回放 | 出生点安全、障碍生效、换边正确，两端角色、抓捕时间与终局一致。两种玩法各有记录 | [通过 · 工学馆换边与回放](DELIVERY.md#联机) | [通过 · 元和广场换边与回放](DELIVERY.md#联机) |
| V21 | 网页、桌面、手机离线端从旅行站进入，切换中英文，操作触屏、菜单、HUD、小地图、成绩与存档 | 无需导入，入口和地名完整，手机可操作，无溢出。测试档回读后地图进度和成绩一致 | [通过 · 桌面、网页、手机模拟](DELIVERY.md#三端) | [通过 · 桌面、网页、手机模拟](DELIVERY.md#三端) |

## 三、资产、回归和交付

| ID | 输入与操作 | 通过依据 | 广工 | 郑大 |
| --- | --- | --- | --- | --- |
| V22 | 按共享、公开、专属分类，检查模型尺寸、接地、碰撞、面数、目录版本与放置示例 | 有复用价值的资产有记录。公开 ID 可在作者套件摆放、导出、导入和进图，内部 ID 或过低目录版本被拒 | [通过 · 车棚和廊架](DELIVERY.md#资产) | [通过 · 车棚和廊架](DELIVERY.md#资产) |
| V23 | 以示范区、最密集街段、长视距、水边或高负载段做固定路线测量，反复切图 | 有构建、设备、渲染器、天气、画质、采样区间、帧间隔及内存报告。按项目硬件预算判定，未测设备写明 | [通过 · 4 段、触屏模拟和切图](DELIVERY.md#性能) | [通过 · 硬件达标，P2 绘制增幅超参考](DELIVERY.md#性能) |
| V24 | 核对深大、UCL、顺峰山、栖霭湖、香港及已安装地图，旧路线码、旧成绩、影子和存档 | 原有 24 条课程快照保持可核对。新图有独立证据。原 S2、U2、Q1、工坊边及栖霭湖成绩前缀保留，旧地图无非法变化 | [通过 · 旧 24 加新图独立 5 条](DELIVERY.md#回归) | [通过 · 旧 24 加新图独立 5 条](DELIVERY.md#回归) |
| V25 | 在同一候选版本复查功能缺口、发行物、作者套件和校验清单 | 标明各平台实测状态、版本、附件及哈希。无调试内容、个人存档、采集照片和计划附件。未实测的项目不能填通过 | [通过 · 本地五份文件](DELIVERY.md#交付) | [通过 · 本地五份文件](DELIVERY.md#交付) |

## 四、现有命令和覆盖边界

在仓库根目录按改动选跑。先确认工作树、测试输入、Node 与依赖环境。浏览器、存档和联机测试使用隔离的测试档。每次保留测试针对的真实地图 ID，可按 [证据模板](EVIDENCE.md) 记录。以下列的是可用命令，不代表它们已经覆盖新校区。

**文档或调查阶段**　检查链接、资料归属、分区编号和范围，执行 `git diff --check` 并单独检查未跟踪的新文档。生效源码修改后运行以下基础检查，按影响范围补充专项。

```powershell
npm run lint
npm run typecheck
npm run build
node scripts/verify-data.mjs
node scripts/verify-runtime-architecture.mjs
node scripts/verify-shunde2.mjs
```

**地图与几何**　先核对现有参照图。`verify-map-registration.mjs --browser` 使用 Harbor 示例。`verify-maps.mjs` 读取地图注册信息，比对快照、道路采样和影子。新图还要补实跑与地标专项。

```powershell
node scripts/verify-maps.mjs szu ucl
node scripts/verify-map-registration.mjs --browser
node scripts/verify-terrain-transition.mjs
node scripts/verify-assets.mjs
npm run verify:map-assets-perf
node scripts/verify-map-assets-perf.mjs --uploads
node scripts/verify-render-visibility.mjs
```

两校现已登记独立探针和首份基线。分别执行 `node scripts/verify-maps.mjs gdut` 与 `node scripts/verify-maps.mjs zzu`。两校都接入后再跑无参数的 `node scripts/verify-maps.mjs`。未知地图或缺失基线会报错。

**玩法、浏览器和多人**　现有专项用于保护公共逻辑。根据 V10～V21 追加新图输入和正反例。

```powershell
node scripts/verify-drafting-ai.mjs
node scripts/verify-deterministic-race.mjs
node scripts/verify-esm-parity.mjs
node scripts/verify-route-builder-chase.mjs
node scripts/verify-chase-blind.mjs
node scripts/verify-district-chase.mjs
node scripts/verify-district-replay.mjs
node scripts/verify-personal-results.mjs
node scripts/verify-replay-record.mjs
node scripts/verify-budget-challenge.mjs
node scripts/verify-save.mjs
node scripts/verify-ui.mjs --screenshots
node scripts/verify-browser.mjs
node server/verify.mjs
node scripts/verify-four-player.mjs
node scripts/verify-four-player.mjs --shunde2
```

**有公开资产时**　按 ID 先做单模型检查。作者套件独立构建只生成本地 ZIP。发行暂存验证放到具备发行输入的阶段。

```powershell
node scripts/verify-asset-authoring.mjs
node scripts/verify-map-packages.mjs
node scripts/verify-map-author-editor.mjs
node scripts/build-map-author-kit.mjs
node scripts/verify-map-packages.mjs --browser-case=published
```

**性能和最终回归**　大范围集成用 `npm run verify:all`。有代表性硬件上运行 `npm run verify:all -- --hardware`。正式发行按仓库流程运行 `npm run build:release`、`node scripts/verify-release-staging.mjs`、`node scripts/verify-desktop-start.mjs`。发布操作由维护者另行安排。

## 五、实现阶段必须补足的证据

1. **探针和基线**　`scripts/fixtures/map-registration.json` 有注册图的 `terrain`、`shapeTriangles` 和 `meshCells`。`scripts/fixtures/map-registered-regression.json` 保存注册图的回归样本。按相同口径为新 ID 采集并审阅。检查 `map-regression.json`、`map-assets-2.1.2.json` 和硬件对照文件。新图首次测量先报告实测和预算依据，不能把任何实测值自动认作合格上限。
2. **ESM 对拍**　`scripts/verify-esm-parity.mjs` 分别核对 24 条旧快照和 10 条新快照，同时校验总数与课程集合。为新图追加可审阅的独立预期，不得过滤掉新图或旧图、弱化断言或用新工作树重采旧基线。
3. **实跑**　参考 `scripts/lib/drive-fixed-course.mjs` 和 `scripts/lib/drive-course.mjs` 补新图正反向完赛、检查点、碰撞、净空、跨区及 AI 输入。种子和工坊必须实际重建、发车并结算。记录同输入单独与交错模拟结果。
4. **联机与多端**　四人脚本的 `--shunde2` 只覆盖栖霭湖专项。为新校区增加明确选图及路线断言。实际完成 V19、V20 后填表。浏览器应核对到达的地图、赛道和结算，不能仅凭启动成功。
5. **硬件**　`node scripts/verify-player-performance.mjs --touch-auto --soak` 默认触屏场景使用栖霭湖。加 --map=gdut 或 --map=zzu 后须确认到达对应校园再采样。固定设备、画质、天气和路线，以骑行 rAF 间隔算 FPS、尾帧和连续慢帧，分列主线程、GPU、切图峰值与稳态内存。软件渲染、桌面触屏模拟和真机分开报告。
6. **纳入持续验证**　新增脚本时更新 `scripts/verification-modules.mjs`、`scripts/verification-catalog.mjs` 和 `FORZERO-WORK-GUIDE.md`，检查 `node scripts/verify-ci-scope.mjs`。在 `CHANGELOG.md` 记录实际运行结果、路径与基线变动理由。
