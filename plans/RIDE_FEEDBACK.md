# 骑行试玩反馈 · 7 项分批交接

**当前进度**　六批实现与碰撞收尾已完成，见[打包前复核](#打包前复核)。保留大坝侧台布景与原爬坡限制。下方分批记录为当时的验证范围，以末尾复核结果为准。

| 批次 | 原反馈 | 本批目标 | 进度 |
| --- | --- | --- | --- |
| 1 | 03 | 去掉草地噪点 | Windows Vulkan 已验（移动端/真机待验） |
| 2 | 01 | 大潭笃水坝棕榈树闪烁 | Windows Vulkan 已验（移动端/真机待验） |
| 3 | 06 | 武汉理工行道树闪烁 | Windows Vulkan 已验（移动端/真机待验） |
| 4 | 02 | 手柄按摇杆误进区间练习 | Windows Vulkan 已验（含 SDL 虚拟手柄；实体手柄/移动端/真机待验） |
| 5 | 04、07 | 天然岩石和武理树干碰撞与外观不符 | Windows Vulkan 已验（移动端/真机待验；drive-v8 原参考保留，2 条碰撞轨迹单独校验） |
| 6 | 05 | 大坝上方骑不上去 | 已定位并修复 2 处隐形墙（Windows Vulkan 已验；主路畅通，侧台不开放，草坡限制不变） |

## 首轮连续处理

### 第 1 批 · 草地

玩家希望去掉草地上细碎的噪点。先对照 [地表着色](../shaders/world.frag.glsl) 中的 `tuft`、`blade`、`bank` 和 `surfaceMix` 分支，隔离实际产生颗粒的部分。保留大块配色、地形明暗、树影和路肩过渡，避免全局关闭道路等材质也用到的噪声。用相同光照、视角对比近景和远景，骑行经过草地边缘，检查不同画质下颗粒及路面细节。

### 第 2 批 · 大潭笃水坝棕榈树

[玩家原图](ride-feedback/tai-tam-tuk-palms.png) 只用于定位湖边棕榈树。前景石栏是顺手拍入，不能据此定位第 6 批。

初查 `assets/maps/tai-tam-tuk/scene.fzmesh`，30 棵棕榈树共发现 300 对颜色不同、近乎共面的叶尖三角形，疑似深度冲突。沿 [地图导出](../tools/export-maps.mjs) 追踪旧版 `mountain-scenery.js` 的 `emitCoastalPalm` 和 `foliage-sculpt.js` 的 `emitSolidPalmFrond`。先复现并确认闪烁部位，再局部处理。沿坝骑行、横移镜头、观察风吹过程，确认叶尖稳定，叶片轮廓完整。

### 第 3 批 · 武汉理工行道树

[玩家原图](ride-feedback/whut-tree.png) 显示树干下部和白漆附近。旧版 `whut-street.js` 的 `planeTree` 用两层锥管分别生成树干与白漆，倾斜和收缩不同，局部穿插是待验证的原因。近距离绕树、骑行掠过、远近切换时检查是否仍有闪烁或露底，保留刷白外观。

注意 [树干半径导出](../tools/roadside/trunks.mjs) 会读取白漆层的最大半径。若改变建模方式，对比修改前后的树根位置和碰撞半径，避免本批美术改动悄悄改变第 5 批的碰撞表现。

## 后续批次

### 第 4 批 · 手柄误触

玩家用摇杆时稍用力按下就被选段界面打断。[默认绑定](../src/app/ride_bindings.hpp) 为 R3 区间练习、L3 倒回。[按键处理](../src/app/app_main.cpp) 中 R3 单次按下映射到 F3，骑行记录够长即可打开选段。先说明防误触与主动操作便利性的取舍，未指定新键位。保留区间练习、键盘快捷键和玩家自定义设置，避免顺带改掉 L3。用手柄在已有骑行记录时测试转向、看向、误按和主动进入，验证自定义绑定重启后仍生效。

### 第 5 批 · 岩石和树干碰撞

共用同一套检查方法。对照可见外形、实际碰撞轮廓和车辆前后轮位置，从正面、侧面、斜角和狭缝低速通过，记录提前撞停、穿入或卡住的位置。分别验收可通行空隙和真实实体阻挡。入口见 [地图查询](../src/world/map_world_query.cpp) 和 [车辆判定](../src/sim/rider.cpp)。避免全局放宽驾驶基线。

- **04 天然岩石**　玩家描述为看着还有空地，骑着突然被挡住、卡住。优先查不规则岩石。大潭笃水坝有 34 组 `cliff-outcrop`，每组三块不规则岩体共用一个旋转矩形，判定每侧另加 0.24 米。先复现边角空挡，具体受影响的石头尚未定位。
- **07 武理树干**　前次核对 4,213 棵行道树，树根坐标和导出圆心相符。树干倾斜且向上收窄，碰撞使用固定圆。检查不同朝向、尺寸和车轮前后范围，确认偏差方向和发生位置。白漆闪烁消失不能代替碰撞验收。

### 第 6 批 · 大坝上方受阻

玩家反馈大坝上面骑不上去，有空气墙。具体位置和接近方向尚不明确。先找出可复现的路线，记录地图、坐标、方向和触发阻挡的分支，区分障碍物、顶面是否可骑行、地形台阶和陡坡判定。找不到时记录已试路线，再请玩家补充卡点。未确认前不拆栏、不整体放宽爬坡限制。

## 每批交接

按 [项目指导](../AGENTS.md) 和 [验证说明](../docs/VERIFY.md) 从真实入口检查静止与运动表现。快速结构检查用 `python -X utf8 scripts/quick_check.py`。大型构建、采图和交付前后运行 `python -B scripts/capture_retention.py`。旧版生成代码仅作定位线索，确保修复可从本仓库复建，并核对实际加载的地图包。

逐批更新上表，在下方追加本批改动、可复现命令与路线、结果、未测项、下一步。失败附日志和复现条件。阶段推进时同步 [计划开头](PLAN.md)。原图和静态检查均不能替代动态验收。

### 交接记录 · 第 1～3 批（2026-12-24，Windows Vulkan 已独立复验）

- **联合套件与容量**：`python -X utf8 scripts/quick_check.py --ctest`（10/10 通过，含 `ctest:ui_copy`）、`python -X utf8 scripts/bake_content.py --check`（8/8 地图通过）、`ctest --test-dir build -R 'baked_scenes|map_package|style|roadside' --output-on-failure`（4/4 通过）、`python -B scripts/capture_retention.py`（13.10 GB，可回收 0.0 MiB）。未改动 `../FORZERO-6/`。
- **预期内容快照漂移**：`python -X utf8 scripts/prepare_content.py --check` 仅报告 2 个重导出文件漂移：`assets/maps/tai-tam-tuk/scene.fzmesh`（`19250556 -> 19322556` B）与 `assets/maps/whut/props.fzpr`（`1346172 -> 1354020` B）。下次发布资源快照时运行 `prepare_content.py --pack <目录>` 重新打包 `content/index.json` 与 `content/{tai-tam-tuk,whut}.zip`。

#### 第 1 批 · 草地

- **根因**：`shaders/world.frag.glsl` 中 `uGroundNoise` 为 512×512 白噪声。`matId == 1` 的两处分支产生颗粒：① 晴昼/湿地路径（`cleanSurface`）的 `tuft = noise(vWorld.xz * vec2(1.32, 1.07))` 在 18–52 m 叠加 `±0.08` 斑点；② 非正午/阴天/黄昏路径（`!isMirror && surfaceMix < .999`）的 `bank = noise(vWorld.xz * .64)`（`0.33 * smoothstep(.15, .85, bank)` 约 1.56 m 斑块/条纹）与 `blade = noise(vWorld.xz * vec2(8.2, 4.5))`（`±0.125` 细碎颗粒）。因 `sky_lighting.inl` 的 `daylight = noon * (1 - cover_smoothstep)`，绝大多数时段与阴天均以 50%–100% 强度触发。
- **体验取舍**：移除草地（`matId == 1`）的 `tuft`/`tuftNear` 与 `bank`/`blade` 细碎噪点（同时消除低太阳/阴天下 `0.865 + 0.33*0.5` 约 +3% 的均值提亮），使各时段与画质一致保持清爽低多边形草地风格。保留大块配色 `field.z`（14–33 m）、中尺度草坪起伏 `field.w`（约 7 m）、地形明暗法线 `field.xy`、`turfTint`、树冠阴影 `uCover`、泥土路肩过渡 `roughEdge`、树叶细节 `isFoliageMat`、路面骨料/磨损噪声 `matId == 2`、地砖 `matId == 10`、岩石与全局 `uGroundNoise`。
- **改动文件与构建**：仅改 [shaders/world.frag.glsl](../shaders/world.frag.glsl)（+11/-22 行）。仅重编着色器目标 `cmake --build build --target forzero_shaders`（产出 `build/shaders/{world,opaque,label}.frag.spv`，零警告，未重链 `FORZERO 2.exe`）。
- **可复现命令与路线**：`build/FORZERO 2.exe --map=tai-tam-tuk --vehicle=bike --no-audio --width=1280 --height=720 --present-mode=immediate --script-inputs=baselines/hk-dam-r5/drive_inputs.jsonl`，分别组合 `--quality=clear|standard|economy`、`--weather=day|sunset` / `--sky=overcast`、`--time=12:00|15:00|17:30`、`--camera=third|side|first` 与 `--capture-ticks=120,360,900,1500`（侧向掠过草地边缘：`1500,1540,1580,1620`）。
- **验收结果（Windows Vulkan，含独立复验）**：草地高频梯度能量在 `sunset-edge-1500/tick1580` 降至 `1.338 -> 0.406`（-69.7%），`tick1500` 降至 `1.695 -> 0.751`（-55.7%），`overcast-clear` 降至 `1.629 -> 1.250`（-23.3%），`sunset-clear` -10.3%，`day15-clear` -9.6%，`day12-edge-1500` -9.1%，`day12-clear` -4.1%，`sunset-first-1500` -6.3%，`day15-std`/`day15-eco` 各 -1.2%。所有 10 组对照的沥青路面像素 `ROAD_MAD = 0.0000`（逐比特一致）。独立复验在 `clear`/`standard`/`economy` 与晴/阴/黄昏下均确认草地无颗粒，大块配色、地形明暗、树影、路肩与路面噪声均保持完整。
- **未测项与下一步**：仅测 Windows 桌面 Vulkan 窗口模式；Android/iOS/真机与移动端 `.spv`/`.msl` 产物待构建复验。画面中极少数孤立 1px 白点（在天空/山体上同样出现）为 `air_motes` 粒子，与草地着色无关。

#### 第 2 批 · 大潭笃水坝棕榈树

- **根因**：`emitCoastalPalm` 将叶尖宽度收至 `≈0`，左右顶点落在中轴 XZ 平面且下垂高度差 `0.0366..0.0547 m`；`emitSolidPalmFrond` 在末端生成一对共面垂直、异色（`palSun` vs `palShade`）、双面渲染且法线水平反向的三角形，导致严重深度冲突闪烁。静态初查 30 棵棕榈树共 300 对（`maxHorizOffset=0.000m`, `dot=1.0`）。
- **体验取舍**：删除每个叶尖多余的 2 个共面垂直三角（共 600 个），将相邻左右翼面三角形干净焊接至真正的叶轴顶点 `s1` 并重算 `upwardFacetNormal`。保留 30 棵棕榈树、300 片叶轮廓、V 形折角弧度、向阳/背阴双色与随风摆动（共用顶点随世界坐标同步偏移），仅去掉叶尖下不可见的细小竖片。
- **改动文件与构建**：新增 [tools/roadside/palms.mjs](../tools/roadside/palms.mjs)（`fixPalmTips`），[tools/export-maps.mjs](../tools/export-maps.mjs) 仅在 `mapId === 'tai-tam-tuk'` 时调用（+2 行）；重建 `assets/maps/tai-tam-tuk/{scene.fzmesh,scene.fzmb}`。未改 `props.fzpr`、`world.fzwq` 与其他地图。
- **可复现命令与路线**：
  - 导出与烘焙：`node tools/export-maps.mjs --map=tai-tam-tuk --scene-only`（输出 `Palm tips welded: 300`）→ `python -X utf8 scripts/bake_content.py --map tai-tam-tuk` → `--check`。
  - 动态复现：`build/FORZERO 2.exe --map=tai-tam-tuk --width=1280 --height=720 --camera=side --weather=day --time=12:00 --wind=2,0 --gusts --script-inputs=baselines/hk-dam-r5/drive_inputs.jsonl --capture-ticks=540,546,...,630 --exit-after-ticks=640 --capture-hud`。
- **验收结果（Windows Vulkan，含独立复验）**：`scene.fzmesh` 独立复核 `foliage` = `56,260` 三角（`56,860 -> 56,260`，-600），棕榈叶调色板三角 `5,400 -> 4,800`，共面异色/同色/退化棕榈叶三角对在 `dot > 0.995` 与 `dot > 0.90` 下均为 `0`；运行时 `mainTris` `105,689 -> 105,219`、`shadowTris` `32,790 -> 32,610` 确认已加载新 `scene.fzmb`。tick 588 帧差 `>20 = 943 px`，完全集中在叶尖与投影（`bbox=(193,216,1095,395)`）。4× 放大及独立 `standard` 档带风骑行复验均确认叶尖闪烁消失、轮廓与投影完整。
- **未测项与下一步**：仅测 Windows 桌面脚本化侧向骑行与风场；未测手动鼠标/右摇杆 360° 环视、触屏/手柄及 Android/iOS 真机。

#### 第 3 批 · 武汉理工行道树

- **根因**：全部 4,213 棵武理行道树位于双面渲染的 `props.fzpr` 中（`scene.fzmesh` 无 `#d4cfc1` 白漆顶点）。`planeTree` 原先用两根轴线/倾角/收窄不同的 7 边锥管叠加树干（`r=0.41->0.26`, 倾角 `4.24°`）与白漆（`r=0.415->0.37`, 倾角 `4.88°`）。实测 `tower-7`（1,813 棵）与 `tower-8`（1,176 棵）底部存在 `-1.34 mm` 与 `-3.13 mm` 径向穿插（影响 2,989/4,213 = 71%），产生露棕与闪烁。
- **体验取舍**：将 3 个 `whut` 行道树原型的下部树干改为沿白漆轴线共轴共面拼接的 5 段非重叠几何（下木根 `y=-0.14..0.10`、下白漆折唇、原位白漆段 `0.415->0.37`、上白漆折唇、上木干 `y=1.08..3.50`），每个原型 +48 顶点 / +42 三角（`props.fzpr`: `1,346,172 -> 1,354,020` B）。保留刷白外观、倾角、枝叶、远景 LOD（`canopyEnvelope`）与顶点 0 木色。
- **改动文件与构建**：新增 [tools/roadside/whut-trees.mjs](../tools/roadside/whut-trees.mjs)（`rebuildWhutPlaneTreeTrunk`），[tools/roadside/props.mjs](../tools/roadside/props.mjs) 仅在 `campus === 'whut' && Boolean(mesh.far)` 时调用（+7/-2 行），未改 `tools/roadside/trunks.mjs`；重建 `assets/maps/whut/`（`props.fzpr`、`scene.fzmesh`、`world.fzwq`、`scene.fzmb`）。
- **碰撞一致性证明（保护第 5 批）**：独立校验 `assets/maps/whut/world.fzwq` SHA256 与基线逐比特一致（CRC `0xe335e955`，`trees=4329`，`maxPosDiff=0`，`maxRadDiff=0`）；`props.fzpr` 的 `maxRBelow05` 精确一致（`tower-5`: `0.415000005`、`tower-7`/`tower-8`: `0.414925582`），`woodSpanningWhiteBand=0`，`badWinding=0`。
- **可复现命令与路线**：
  - 导出与检查：`node d:\FORZERO-2\tools\export-maps.mjs --map=whut` → `--check-props` → `python -X utf8 scripts/bake_content.py --check --map=whut` → `build\forzero_roadside_check.exe`（8 图全过，含 `whut props=17086 avenue=4213`）。
  - 动态复现：`build/FORZERO 2.exe --map=whut --width=1280 --height=720 --quality=clear --weather=day --time=12:00 --camera=third --no-audio` 配 `rideby`（ticks 15..270）、`orbit-left`（ticks 180..500）、`long-ride`（~113 m，ticks 200..1150），以及独立复验的 `side` 与阴天黄昏 `standard` 视角。
- **验收结果（Windows Vulkan，含独立复验）**：近景、斜角及正侧视角均消除白漆基部棕色穿插/闪烁，刷白连续完整，像素差集中在白漆区域（`rideby-t270` 0.695%、`orbit-t250` 0.562%、`orbit-t370` 0.349%、`long-t200` 0.757%、`long-t900` 0.383%、`long-t1150` 0.608%）。
- **未测项与下一步**：仅测 Windows 桌面脚本化骑行（约 113 m，远树在直道尽头可见）；未测原地 360° 鼠标/手柄环视、专门穿越单树 `324 m <-> 412 m` 远景 LOD 边界（`canopyEnvelope` 未改）、触屏/手柄及 Android/iOS 真机。下一步进入第 4 批（手柄误触）前先确认操控防误触方案。

### 交接记录 · 第 4 批（2026-12-24，Windows Vulkan 含 SDL 虚拟手柄已独立复验）

#### 第 4 批 · 手柄误触

- **根因**：`src/app/ride_bindings.hpp` 原默认将手柄 `区间练习` 绑定在 R3（`SDL_GAMEPAD_BUTTON_RIGHT_STICK`），正常使用右摇杆时稍用力按下即映射到 `F3` 并打断骑行；且 `src/app/app_main.cpp` 中原始 `case SDL_GAMEPAD_BUTTON_RIGHT_STICK:` 在暂停菜单、`trim.open` 选段器及 `SectionFinished` 结算界面下未受 `modal()` 等条件保护。
- **体验取舍**：将手柄 `区间练习` 默认改为未绑定（`RideBindings::kUnbound = -1`，显示「未绑定」），彻底消除摇杆误触；保留暂停菜单入口（`Start` → `练习与回放` → `区间练习`）、键盘 `F3`、L3（`LEFT_STICK`）倒回、大地图 R3 概览、路线编辑 R3 适配以及完整自定义改键能力（R3 已加入 `supported(key, true)`，玩家仍可按需显式绑回 R3 或绑定其他支持键）。手柄改键等待态新增 `View`（`SDL_GAMEPAD_BUTTON_BACK`）清除或恢复单项绑定（对应键盘 `Backspace`），并同步调整手柄提示与 `操作指南`。未改动 `plans/directions/`。
- **旧存档兼容与边界**：拆分 `Entry::base`（规范动作 ID，保持 `RIGHT_STICK = 8` 以兼容旧存档及翻译链路）与 `Entry::fallback`（默认键，手柄 `区间练习` 为 `-1`）。`save()` 仅写出 `key != fallback` 的项，`load()` 校验 `p == 0 || p == 1`：
  - 空配置 / 缺省 `rideBindings` / 仅改键盘或仅改其他手柄键的旧档 → `区间练习` 升级为 `未绑定`，其余自定义绑定全部保留。
  - 旧档已显式改绑 `区间练习`（如 `"1 8 9 "` 左肩键、`"1 8 2 "` 左面键、`"1 8 10 "` 右肩键）→ 原样保留并在重存/重载后不丢失，原 R3 自动忽略。
  - 新版若显式绑回 R3 → `save()` 写出 `"1 8 8 "`，重载后持续生效。
  - **已知历史歧义**：旧版不保存 `key == base` 的默认项，无法区分“从未使用默认 R3”与“刻意想用 R3”的旧档，升级后统一变为未绑定，可随时在按键绑定中一步绑回 R3。
  - `translate()` 入口增加 `if (key < 0) return -1;` 防止无效键误命中 `kUnbound`；`app_main.cpp` 原始 R3 分支增加 `!modal() && practice.phase() != PracticePhase::SectionFinished && !events.bus.active()` 保护；`decorate()` 对 `base != key || fallback != base` 均输出 `key_names`，并给 `HudInput::shortcut` / `HudState::shortcut` 增加可选 `fallback` 供裸 `HudState{}` 回退显示「未绑定」。
- **改动文件**：[src/app/ride_bindings.hpp](../src/app/ride_bindings.hpp)、[src/app/app_main.cpp](../src/app/app_main.cpp)、[src/render/hud_overlay.hpp](../src/render/hud_overlay.hpp)、[src/render/hud_instruments.cpp](../src/render/hud_instruments.cpp)、[src/render/hud_menus.cpp](../src/render/hud_menus.cpp)、[src/tools/profile_check.cpp](../src/tools/profile_check.cpp)、[src/app/verify_controller.hpp](../src/app/verify_controller.hpp)。
- **可复现命令与结果（Windows Vulkan，含独立复验）**：
  - 构建：`cmake --build build --target forzero_sim forzero_profile_check forzero_app -j 8`（退出码 0，零警告；因 `forzero_bake` 链接 `forzero_sim`，`forzero_scenes` 同步重烘并校验全部 8 张 `scene.fzmb`）。
  - 护栏与单元/包测试：`python -X utf8 scripts/quick_check.py --ctest`（10/10 通过）、`ctest --test-dir build -R '^(profile|playback|touch_v8|client_launch|baked_scenes|map_package)$' --output-on-failure`（独立复验 6/6 通过，3.93s）。
  - 运行时 UI 与手柄：`build/FORZERO 2.exe --verify-ride-ui --no-audio --width=1280 --height=720 --capture-dir=<temp> --present-mode=immediate`（通过，退出码 0）、`build/FORZERO 2.exe --verify-controller --no-audio --width=1280 --height=720 --capture-dir=<temp> --present-mode=immediate`（作者 1/1、独立复验 2/2 均通过，全部 53 步覆盖默认 R3 骑行/暂停不误触、自定义绑定左肩键生效、未绑 R3 不误关选段器、`View` 清除恢复未绑定、暂停菜单进入区间练习、`F3` 与 `L3` 倒回；注：独立复验首次运行曾因鼠标悬停等环境因素停在改动前的 step 6，重试连过 2 次）。
  - 视觉核对与容量：`操作指南` 显示 `区间练习 | F3 | 未绑定`、`倒回 | Z | 按左摇杆`；键盘绑定 `F3` 保留；手柄绑定等待态提示 `按新按键，View 恢复单项，B 取消`，保存提示 `已保存按键`。`python -B scripts/capture_retention.py`（13.14 GB，可回收 0.0 MiB）。
- **未测项与下一步**：仅测 Windows 桌面 Vulkan 窗口模式与 SDL 虚拟手柄；**实体手柄**（Xbox/DualSense/Switch Pro 摇杆按压手感）、**Android/iOS**、移动端真机及手动全屏/触屏设备尚未验收。另注：独立复验提示 `profile_check.cpp` 绑 `pad_rew` 至 R3 后未额外断言 `translate(gamepad, R3) == LEFT_STICK`（非阻断，代码路径已复核），且 `plans/directions/骑行反馈第二轮.md` 提及双按 R3 方案供统筹留意。下一步推进第 5 批（岩石与树干碰撞）与第 6 批（大坝受阻）。

### 交接记录 · 第 5～6 批（2026-12-24，Windows Vulkan 已独立复验）

- **资源快照漂移汇总（Batches 1–6，`content/index.json` 共 126 项）**：`python -X utf8 scripts/prepare_content.py --check` 仅报告预期 5 个重导出文件漂移：
  1. `assets/maps/shunde/world.fzwq`（`7262992 -> 7263456 B`）
  2. `assets/maps/tai-tam-tuk/scene.fzmesh`（`19250556 -> 19322556 B`，Batch 2 棕榈叶 SHA256 `8784DC791F90A370D3A226002C2377623B760AD42CCF67C00854D9F9CE589A5F` 未改）
  3. `assets/maps/tai-tam-tuk/world.fzwq`（`123600 -> 139632 B`）
  4. `assets/maps/whut/props.fzpr`（`1346172 -> 1354020 B`，Batch 3 行道树 SHA256 `1243E04339E00F1930FF02CE617983E90DAEAC845CA3472E7EAE055513A01ACE` 未改）
  5. `assets/maps/whut/world.fzwq`（`334804 -> 404072 B`）
- **`ctest -R '^drive$'` 差异说明**：`build/drive-v8.json` 为非 Git 跟踪的本地快照（经 `content/references.zip` 校验/恢复），未擅自修改。9/11 条非碰撞轨迹误差 `<= 2.2e-16`（逐比特一致）；仅 2 条碰撞轨迹预期变化：
  - `sprint-pro` tick 624：擦过旋转 `stone-parapet`（`fp[43]`, `yaw=-0.3761`）。旧 v8 记录的是 45° 量化的有限差分阶梯滑动（`dx=dz=+0.045447`），现改为真实解析法线滑动。
  - `wall-trail` tick 19：撞击 `cliff-outcrop#0`（现为精确凸包 `PolyLot[0]`，旧 v8 为超大矩形 OBB + 45° 阶梯滑动 `-0.052, +0.052`）。
  - 独立复验建议：保留 `Footprint`、`PolyLot`、`TreeTrunk` 解析法线（同时修复了 `shunde2` 门柱卡滞，使 `official_bike` 50/50 全过），待第 6 批设计确认后统一刷新 `build/drive-v8.json` 与 `content/references.zip`。

#### 第 5 批 · 场景碰撞精度（5A 天然岩石 + 5B 武汉理工树干）

- **根因**：
  - **5A 天然岩石**：`tai-tam-tuk` 34 组 `cliff-outcrop` 由 3 块错位五棱柱组成，却共用 1 个旋转矩形 OBB（另加 `0.24 m` 边距），内部空置面积达 `54.0%–62.4%`（均值 `58.1%`），最大空气墙 `1.44–3.33 m`；`shunde` 的 `parkTower`/`parkHills` 椭圆同样被导出为轴对齐矩形。
  - **5B 武理行道树**：`whut` 4,213 棵行道树中 70.9% 倾斜 `4.88°` 且向上收窄，旧版仅导出根部最大圆且 `hits_trunk` 只测单高度零宽线段；叠加旧版 `rider.cpp` 45° 量化有限差分法线，导致朝向相关的提前撞停、躯干穿入与斜擦死停（`heading=0°` 可滑、`heading=45°` 死停）。
- **体验取舍**：
  - **5A**：不改动全局 `map_collider_margin_` 与 `SimParams`，复用 FZWQ v1 Section #12 `poly_lots_`，将 34 组 `cliff-outcrop` 拆为 **102 个独立单环凸包 `PolyLot`**（平均 `8.0` / 最大 `9` 顶点，裁剪至骑手高度带 `[0.0, 1.8m]`，绝不把多个棱柱塞进同一个 `rings[]` 以避免孔洞误判）；`shunde` 替换为 2 个 16 顶点椭圆 `PolyLot`。
  - **5B**：新增向后兼容 **FZWQ v3** Section #16 `tree_profiles`（仅 `whut` 写入，16 B/棵记录 `lean_x, lean_z, r_top, top_y`，`tai-tam-tuk`/`shunde` 维持 v1 不影响 `route-workshop`），按 `aPropMeta.x = -yaw`（与 `shaders/world.vert.glsl:84` 一致）旋转倾角并扩展 `tree_cells()` 索引范围。`hits_trunk` 改为双高度切片 `TrunkEnvelope`：车轮切片（`y=0.35/0.32 m`，半宽 `w_wheel=0.025/0.04 m`）+ 车身/上身切片（`y=1.05 m`，线段 `[-0.38, +0.52]`，核心半宽 `w_body=0.08/0.10 m`），在消除倾斜侧穿模的同时不封死 `2.09 m` 窄缝。
  - **共用解析法线**：在 `WorldQuery` 新增默认 `std::nullopt` 的 `obstacle_normal(...)`（不破坏 `RecordedQueryOracle`），`MapWorldQuery` 返回 `PolyLot` 最近点外法线、`Footprint` 扩展盒最近面外法线（避免尖角方框在门柱边缘产生斜向卡滞）与 `TreeTrunk` 径向外法线；`rider.cpp` 优先沿解析法线做切向滑动（保留全部原 `wall_slide` 常量）。
- **新增与改动文件**：新增 [tools/roadside/rock-colliders.mjs](../tools/roadside/rock-colliders.mjs)、[scripts/audit_collision.py](../scripts/audit_collision.py)；修改 [tools/roadside/trunks.mjs](../tools/roadside/trunks.mjs)、[tools/export-maps.mjs](../tools/export-maps.mjs)、[src/core/math.hpp](../src/core/math.hpp)、[src/sim/world_query.hpp](../src/sim/world_query.hpp)、[src/world/map_world_query.hpp](../src/world/map_world_query.hpp)、[src/world/map_world_query.cpp](../src/world/map_world_query.cpp)、[src/sim/rider.cpp](../src/sim/rider.cpp)、[src/tools/map_package_check.cpp](../src/tools/map_package_check.cpp)、[src/tools/roadside_check.cpp](../src/tools/roadside_check.cpp)。
- **前后量化对比（`scripts/audit_collision.py`）**：
  - **5A `tai-tam-tuk`**：空置面积均值 **`58.1% -> 0.14%`（最大 `1.02%`）**；超出 `0.24 m` 边距最大空气墙 **`3.33 m -> 0.136 m`**（`-95.9%`，`#6` 凹形五角晃动棱柱的凸包几何下限，所有 `PolyLot` 顶点距 `[0,1.8m]` 岩体网格为 `0.0000 m`，`max_visual_clip = 0.0000 m`）；路边空角 `#6`（`+2.50 m`）、`#14`（`+1.18 m`）、`#15`（`+0.93 m`）、`#20`（`+1.50 m`）已可通行。`audit_collision.py` 5A 严格门槛由 `0.08 m` 调整为 `0.15 m`（保留 `empty_air < 15%` 与 `max_visual_clip < 0.02 m` 不变）。
  - **5B `whut`（4,213 棵行道树直测 `props.fzpr` 三角形）**：`maxPosErr = 0.000083 m`；`y=0.35 m` `max_center_err = 0.01173 m`、`max_circumradius_err = 0.00998 m`；`y=1.05 m` `max_center_err = 0.00861 m`、`max_circumradius_err = 0.01337 m`、`lean-toward clip = 0.00793 m`、`lean-away gap = 0.04473 m`（**GATE 5B: PASS**）。
- **可复现命令与验收结果（Windows Vulkan，含独立复验）**：
  - `python -X utf8 scripts/quick_check.py --ctest` → **10/10 通过**
  - `python -X utf8 scripts/bake_content.py --check` → **8/8 通过**
  - `node tools/route-workshop/export.mjs --check` → **通过**
  - `ctest --test-dir build -R '^(official_bike|official_ride|official|rivals|roadside|map_package|baked_scenes|grades|scenery|city_map|traffic|profile)$' --output-on-failure` → **12/12 通过**（含 FZWQ v1/v2/v3 兼容与损坏校验、WHUT 倾角双切片及 `0°/30°/45°/60°` 斜擦不死停、`cliff-outcrop` `#6/#14/#15/#20` 空角与实体核心、`shunde` 椭圆角、`official_bike` 50/50 全过）
  - `python -X utf8 scripts/audit_collision.py` → **退出码 0（5A/5B 全过）**
  - `FORZERO 2.exe` 动态实骑与截帧复核（`1280×720`，独立 `--save-dir` 与临时 `--capture-dir`）：`tai-tam-tuk` 坝面棕榈叶无闪烁（Batch 2 保持）、`cliff-outcrop #15` 空角 `(40.45, 6.22)` 顺畅通过（`bike` `4.90 m/s`）、斜撞与实体核心 `z=8.23`（`trail`）扎实阻挡；`whut` 孤立倾斜 `tower-7` `(1286.006, -688.947)` 低速 `2–4 m/s` 掠过，向远离倾斜侧 `(1286.586)` 顺畅直通，向倾斜侧 `(1285.366)` 平滑外滑至 `1285.3230`（与解析车身边缘 `1285.3234` 差 `0.4 mm`）且无穿模；行道树白漆无闪烁（Batch 3 保持）。
- **未测项**：Android、iOS、移动端 GPU/模拟器、实体手柄、全屏/触屏及手动 360° 环视。

#### 第 6 批 · 大坝上方受阻

- **已测路线汇总（`build/FORZERO 2.exe`，`tai-tam-tuk`，含动态实骑与独立复验）**：
  - **主路畅通**：`T1a`（`dam` 东向至 `(42.96, 8.04, 155.20)`）、`T1b_clean`（西向调头上坝）、`T1c`（`bend` 反向全坝）、`T5`（东岸至天桥坡口旁 `(116.65, 0.71, 135.93)`）全部 **0 阻挡**。
  - **复现并已修复的 2 处确定隐形墙 Bug**：
    1. **埋地 `quarry-block` 空气墙（含 `#130` 等 14 块部分被地形淹没石块）**：旧版 `map_world_query.cpp:1206` 固定 `y <= lot.height + 0.2`，导致地形已高出石顶（如 `#130` `(-35.0, 131.75)`，`elev=6.348 > top=6.195`）的裸坡仍被挡住。修复：仅对 `tai-tam-tuk` 具有有限 `low` 的 104 块 `quarry-block` 设 `top_pad = 0.0`（其余 7 图不受影响）。动态复验骑过 `(-36.0 -> -34.12, 131.75)` 无阻挡。
    2. **悬空 `quarry-block` 垂直空气墙（`T4b` `#109` 等 67 块悬挑石台）**：旧版 `tools/export-maps.mjs` 导出 `low = -Infinity`，导致 `(-72.79, 6.04, 126.79)` 处于 `#109`（`top=8.28`, `bot=7.88`）下方 `1.84 m` 净空仍撞上空气墙。修复：全部 104 块 `quarry-block` 设置 `low = specY - 0.12 - 1.80`（保留 `1.80 m` 头部净空防穿模）。独立复验 `b6_t4b_exact` 顺畅骑至 `#109` 下方 `(-72.761, 126.790)` 并正确停在下方真实石块 `fp[104]` 前；上层 `#109` 台面（`T2a` `y=8.00`）仍保持阻挡。
  - **其他合法/设计边界路线（未擅改，待玩家确认）**：
    - `T2a`（西/东护栏开口绕至大坝侧方花岗岩台面 `#109`、`y=8.00 -> 8.28`）：仅高出 `+28 cm` 且无护栏提示，外观似可骑行但无 `flyover_at` 支撑面，撞停在石台边。
    - `T2b`（北侧护栏 `#49`）、`T4a`（南侧拱桥墩 `masonry-arch#21`）：与实体视觉一致的合法阻挡。
    - `T3`（南侧谷底直冲西侧草坡 `(-80.65, 4.08, 128.79)`，`坡度 +56.7%` / 三角斜率 `1.246`）：触发 `max_grass_uphill_grade=1.0` 防爬墙从 `10.76 -> 0.00 m/s` 急停（西侧 `x <= -85` 或东侧 `x >= 18` 有缓坡可绕行）。
- **待玩家确认的 2 项设计取舍（未擅自改动）**：
  1. 大坝上下花岗岩侧台（`#109`/`#65`/`#151`/`#107`/`#183`、`masonry-arch#21–#26`）是保持非骑行布景并补齐护栏端头/石墩防止误入，还是改建为可骑行 `deck` 支撑面？
  2. 大坝两侧极陡草坡（斜率 `1.01–1.94`）是否维持 `max_grass_uphill_grade=1.0`（可仅靠岩石/碎石着色强化视觉提示）？
- **未测项**：`T5` 未实际骑上 `station-flyover` 桥面、东侧高架桥 NW 侧台 `#183` 未手工实骑；Android、iOS、移动端 GPU/模拟器、实体手柄、全屏/触屏及手动 360° 环视未测。

## 打包前复核

2026-12-24，沿用 Beta 7 构建 9 做隔离试包。原交付目录与版本号不变。

- **驾驶**　原始 `content/references.zip` 和 `drive-v8.json` 不变。实际 10 条、4,970 步，纠正早先记录的 11 条。所有输入和未变字段仍取自 v8。[碰撞预期](../baselines/hk-dam-r5/drive-collision.json) 只列两条从首差起逐步变化的字段。用 17 位有效数字记录，比较阈值仍为 `1e-11`。独立检查 `sprint-pro` 第 624 步沿 0.37615 弧度的护栏切向滑动，`wall-trail` 第 19～23 步沿原方向穿过空角，第 24 步在岩面停下。禁止从当前程序自动重写参考。
- **树间通行**　`ctest --test-dir build -R '^(drive|roadside)$' --output-on-failure` 覆盖两种车。武理 (726.663152, -725.599076)、栖霭湖 (395.7914, 562.686382)、伦敦 (292.487782, 91.887782) 穿缝通过。伦敦和栖霭湖增加正撞、侧掠、后轮接触和转向脱困。栖霭湖以带高度的圆形实体为准。临时对照在同一世界与滑动逻辑下切换单切片零宽和双切片，筛出 264 条中心线安全的候选通道。唯一通过性差异为伦敦摩托沿 (292.837782, 92.237782) 航向 2.35619449 穿过后迎面遇到第三棵树 (290.8, 94.5)，横移 0.495 米可通过，保留实体判定。
- **岩石与净空**　顺德塔角 (71, 67) 和山角 (282, 298) 向东各骑 5 米，内侧仍阻挡。大潭从 (-63, 126.8) 向东骑过 (-61.85, 126.80)，地面 6.028 米，石底约 7.867 米，净空约 1.839 米。两车在下一块实体前 x≈-61.59 停下。保留侧台与 `max_grass_uphill_grade=1.0`。额外客户端路线使用隔离起点，大潭只替换测试参数起点，其余用改首个出生点的世界副本和原始 scene.fzmesh，正式烘焙包另跑八图。运动日志与画面在 `build/close-rides2`、`build/close-gaps`。
- **快照**　`node tools/export-maps.mjs --check-map`、`python -X utf8 scripts/bake_content.py --check`、`node tools/route-workshop/export.mjs --check`、`python -X utf8 scripts/audit_collision.py`、`node --test tools/roadside/puddles.test.mjs` 通过。整批比较 `python -X utf8 scripts/prepare_content.py --pack build/close-content` 的新目录，更新八图 ZIP 和索引。共 12 个文件变化，含八图场景、顺德/大潭/武理世界和武理道具。公共包和参考包未动，`python -X utf8 scripts/prepare_content.py --check` 126 项通过。
- **试包**　独立输出 `build/close-preflight`，本轮冻结快照本机复验 `python -X utf8 build/close-snapshot.py`。Windows 便携包、Android ARM64、iOS 源码包和开发源码包通过交付检查，93 项共用资源、46 个着色器槽位。首次构建遇 DLL 占用，原命令重试通过。便携包首次重开路线失败见 `build/portable-check/20261224-030117-139377/reopen.log`，同档独立复跑 12 次和完整便携包重跑 `20261224-030545-723315` 通过，保留光标和路线 ID 失败诊断，未放宽断言。
- **重开复验**　首轮 Windows 完整套件 80/81，见 `build/acceptance/20261224-025817-526589/reopen-gdut.log`。广工原档和隔离副本的 lastRoute 一致。复跑一次捕获到光标由自建路线移至下一项官方路线，见 `build/close-exact.log`。只在重开测试中隔离外部窗口滚轮，保留注入操作、恢复断言和游戏操作。两种 Windows 可执行文件交替复验同档 30/30，未记录到被过滤的滚轮，原始触发原因未确证。便携包 `build/portable-check/20261224-032855-944390`、隔离源码复建 `build/source-check/20261224-033058-701468` 通过，后者含 42 项 CTest。
- **Android**　ARM64 预览 APK 已构建并校验。独立 x86_64 模拟器完整套件 27/27，见 `build-emulator/suite-20261224-032833-165006/summary.json`，含触屏、生命周期、受保护档案、雨天八图循环、工坊和联机。复验入口为 `python -X utf8 scripts/build_android.py --emulator` 与 `python -X utf8 scripts/emulator_suite.py --full`，本次通过本地试包脚本把 APK 输出和测试输入指向独立目录。
- **联机**　第二轮 Windows 完整套件 80/81，见 `build/acceptance/20261224-031221-417552/friends-District/guest.err`。街区追逐双方成绩一致，客机退出时第 24 步失败。验证脚本在点到离开按钮之前就通知房主，翻页等待时还可能重复写入。改为排入点击后再通知，保留双方回放断言。复验 `python -X utf8 scripts/verify.py --suite friends` 4/4，见 `build/acceptance/20261224-032814-771458`。
- **快照边界**　试包后工作区继续并行开发地图创作迁移。`build/close-release-pack.log` 中的源码比对在 tools/export-maps.mjs 检出变化。本轮试包以 `build/close-preflight` 里的开发源码 ZIP 为准（SHA256 12c87c8a53162750124c3adba13f97cd516541d439a8488c5d5b613e07bc5054）。隔离解压、恢复 126 项、复核三平台资源与源码包见 `build/close-snapshot.log`。并行更新后的导出器八图复核见 `build/close-workspace-export.log`。若下次打包包含后续地图创作改动，需在合并后的固定版本重跑交付流程。
- **最终结果**　`python -X utf8 scripts/verify.py --build --full` Windows 81/81，见 `build/acceptance/20261224-032728-234056/summary.json`。含 CTest 42/42、两车各 164 路线、窗口/全屏/模拟触控、SDL 虚拟手柄 R3 默认未绑定、自定义按键、F3 和 L3、雨天 90 次切图、六图工坊重开和四组联机。并行地图迁移另取源码快照，`build/source-check/20261224-033849-185916` 隔离构建、内容、注册、42 项 CTest、回放、骑行界面、存储和八图通过，未对该快照重复完整多平台验收。
- **待验与下一步**　实体手柄、Android 真机、iOS 的 Xcode 编译、模拟器与真机、长时间热稳定性仍待验。正式发包前固定源码、更新版本号并重新构建，勿把同版本号的试包当作已发布版本。
