# 一代配套内容参考

以下为一代 6.0.5 原版约定，供旧作品迁移时查阅。游戏内安装、联机、手机接口及验收命令指向一代。二代开发版已接入本机安装、旅行、固定赛线、配套剧情与好友房传图。房间由游戏直接托管，使用房主本机地图库，操作见 [README](README.md#和好友一起骑)。下文的常驻服务配置仅适用于一代。

## 局域网固定赛道

房主在游戏内导入 JSON，从该地图旅行站选择固定赛道后创建房间。服务端通过地图格式、场景和 240,000 字节上限校验后保存本房间的地图包。尚未安装地图包的好友通过邀请加入，游戏临时载入指定修订，在离房后移除临时地图。若已安装同修订但内容不同的版本，游戏会拒绝加入，作者修订内容时应提高 `mapRevision`。准备和发车仍核对地图修订、规范化内容的 SHA-256 和赛线布局。常驻服务可通过 `FORZERO_LAN_MAPS` 为兼容原工作流预加载地图包。

## 制作配套剧情

先安装剧情引用的地图修订，再从「设置 → 存档与内容 → 剧情工坊」导入剧情 JSON。正式游玩和试演分别保存进度。试演的计时成绩、勋章、投递发现和剧情奖励归试演档案。作者可在车库导入配套骑手皮肤。

兼容旧剧情的 JSON 使用 `format: "forzero-story"` 和 `schemaVersion: 1`，文件上限 128,000 字节。用 `id` 和 `version` 标识作品及修订。在 `chapters[]` 指定 `entry` 和节点。对话节点可填 `speaker`、`text`、`next`，选项节点的每个选项填 `optionId`、`text`、`next`。活动节点可选择旅行 `travel`、计时 `time-trial` 或定点闪送 `courier`，填写 `mapId` 和 `mapRevision`，计时使用 `routeCode`，闪送使用 `landmarkId`。计时任务可用数值 `budget: 400` 或 `700` 锁定预算并禁止违禁配件。

活动节点可以填写固定 `next`，或使用 `branches` 匹配结果和事实，再用 `fallback` 处理其他情况。例如用 `status: "completed"`、`fact: "timeMs"` 和 `atMost: 19000` 判定十九秒内完赛。试玩时分别验证成功、失败和重试分支。改动已交付的脚本时更新 `version`。

### 5.7.0 手机与现场剧情

在作品引用的地图上导入剧情，分别验证「正式游玩」和「试演」。看地点、回复消息与开始骑行各自独立。到达后刹车停稳，检查任务结算与分支。分发新内容时更新作品修订号。

**文件与归属**　新格式必须填 `format` 为 `forzero-story`、`schemaVersion` 为数字 2。旧客户端会拒绝此格式。作品 `id`、作品修订字符串 `version` 与地点所需的 `mapRevision` 相互独立。ID 长度 1 至 64，以小写字母或数字起头，其余可含小写字母、数字、点、短横。修订还允许大写字母与下划线。非空文案上限 1200 个 UTF-16 码元。文件上限仍为 128000 字节，最多 16 章、全包 256 个节点、每处 12 个选项、每个活动 16 个结果分支。同类 ID 唯一，节点在全包唯一，普通后继和邀约回复只指向本章节点。

| 可选字段 | 内容与限制 |
| --- | --- |
| `requires` | 不重复的 App ID 数组，按需写 `messages`、`map`、`schedule`、`ride`。缺省为空。引用未登记或未声明的能力时导入失败。 |
| `contacts`、`conversations` | 两个数组各至多 32 项。联系人填 `id,name`，会话填 `id,title,contact`，其中 contact 引用本包联系人。会话需要 messages。 |
| `schedule` | 至多 64 项，每项填 `id,title,time,place`。时间是 24 小时制 HH:mm 文本。声明 schedule 和 map。日程本身只提供信息。 |
| `place` | 包含 `mapId,mapRevision,landmarkId` 的对象。使用地图已登记的投递地标。导入时检查已安装修订，查看和出发时复核当前地图。 |
| 节点 `status` | 填本包日程 ID 才在路面显示时间、目标和距离。点提示可看地点，× 只收起当前提示。未配置时不显示。与结果分支里的 status 分属不同字段。 |
| 节点 `presentation` | dialogue 或 choice 节点可指定 `dialogue` 在画面下方对话，或 `phone` 发即时消息。手机节点需 `conversation` 和 `text`，可带 place，使用原 next 或 options。省略后沿用工坊对话。 |
| 节点 `notifications` | 在非结束节点投递数组，不占用当前节点。每条带独立 `id,conversation,text`，可选 place、expiresAfter 和 options。全包最多 96 条。expiresAfter 为 1 至 86400 的整数，按实际骑行秒计，省略后有效到离章或结局。无 options 的消息仅供阅读。每个回复填 `optionId,text,next`，可选布尔 `decline`，默认 false。 |
| 活动 `visit` | 声明 map。parameters 使用与 place 一样的三个字段。骑到 10 米内、车速不超过 1.15 米/秒并停留 0.65 秒，返回 completed、landmarkId 与 timeMs。可为 cancelled、failed 设置分支或 fallback。 |

**继续游玩**　可延后回复的邀约按 ID 去重，同一时间只开始一个驾驶任务。消息记录最多保留 96 条，优先保留待答项。阅读和收起不会替你选择。退出后重新进工坊选同一模式。活动重启会绑定新的尝试编号，已结算的回执不会重复发放。schema 1 原档保留。外部作品按 ID 和修订续玩，升级后使用新进度，同名内置作品另存。内置作品可以由本地代码提供显式旧节点映射。外部 JSON 只支持已登记的数据字段，不能加载脚本、HTML、网络服务或内置专属任务。

### 开发者接入 App

在 `src/ui/phone/` 增加工厂并在 `install.js` 的装配处登记。接口见 [PhoneApp 与 Mount](src/ui/phone/shell.js) 和[只读仪表示例](src/ui/phone/ride-apps.js)。工厂只接收需要的快照、查询与操作。每个 App 声明唯一 id、title()、图标 SVG 路径 icon、available() 和 mount(view)，可选 badge() 与 widget()。mount 只渲染 view.root，使用 view.open({id,key})、back() 或 close() 导航。异步返回先核验 live()，挂载返回的清理函数在离开页面时执行。提交操作还需由活动或内容方重新核验归属。应用界面不存储剧情事实。

## 交付与复验

用离线摆放器创建新地图并设置独立 ID。先用一条直道跑通旅行、复位和计时，再补弯道、地形和路面。令人无法通过的围挡应布置在赛道之外或路线允许绕过的位置。起点、终点、沿线路口和围挡在游戏中各骑一次。

把同一份 JSON 交给有对应游戏版本的玩家。让玩家先走过站、围挡和复位点，再测试漏掉中间门与按序完赛。退出并重新打开游戏就能在旅行站再次选择已安装地图。格式或资产 ID 不合法时导入会指出问题字段。相同地图 ID 和相同修订对应同一份文件，导入不同内容时使用新的 `mapRevision`。变更道路、计时门位置、高程、路面或碰撞都需要新的修订。游戏保留已安装的旧修订和原成绩键；如果正在骑该地图，切到另一张图后再返回以启用新修订。

在交付说明写下地图标识、修订、兼容版本、已验收的设备、画质和事先设定的预算。用同一设备跑相同路线记录三角面、网格分块和帧耗时 P95。套件 `MAP-KIT.json` 的 `examplePerformanceBudget` 给出内部样本的参考预算及快渲染、FXAA 的测量条件。引擎仓库的 `node scripts/verify-map-packages.mjs --browser` 在候选游戏上复验独立的兼容性样本。
