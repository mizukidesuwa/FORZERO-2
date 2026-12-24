# FORZERO 二代开发指导

核心平台：Windows、iOS、Android。构建与验证见 [docs/VERIFY.md](docs/VERIFY.md)，快速结构检查运行 `python -X utf8 scripts/quick_check.py`。

## 接手与边界

- 开发期间只读 [plans/PLAN.md](plans/PLAN.md) 开头与当前阶段；未指定子任务时接着最近未完成项做。需要回顾历史取舍或里程碑记录时按需查 [plans/DIRECTIONS.md](plans/DIRECTIONS.md) 或 [plans/HISTORY.md](plans/HISTORY.md)（讨论不作强制规则或测试断言）。
- **改动玩家体验前先说明取舍**：涉及改变操控、美术、玩家自由度、移除已有功能，或影响离线游玩、玩家作品、自定义音效时，先说明取舍再决定（反例：未经确认擅自放宽驾驶基线或改掉已有快捷键）。
- **勿提前清理 `plans/`**：单个任务或阶段通过不触发清理。仅在全项目最终验收通过后，先迁出仍有用的入口与验证方法到正式文档并确认无依赖，再移除 `plans/` 并更新本文件。

## 构建目录与数据安全

- 大型构建、采图、性能实验和交付前后运行 `python -B scripts/capture_retention.py`；三处构建目录合计达 25 GB 时，收尾说明本轮新增、回收与保留原因（仅提醒，不阻断）。
- **禁止破坏性批量清理**：禁止整树清空 `build*`、按时间/扩展名批量删除未登记文件，或删除失败证据、手动留档、未合并改动、玩家存档/作品、基线、交付件及 SDK/NDK/模拟器/工具链（反例：直接 `Remove-Item -Recurse build` 清掉未登记的失败现场或调试基线）。回收截图先预览再 `python -B scripts/capture_retention.py --apply`，发行包走 `scripts/release_retention.py`；手工清理前核对路径并跳过符号链接与目录联接。
- 优先复用构建目录；独立复建、临时克隆和对照实验用 `TemporaryDirectory` 隔离，先导出日志与结论再释放，失败时先保全复现材料。采图登记、`.keep` 保留与截图归档规则见 [docs/VERIFY.md](docs/VERIFY.md)。

## 验证与交接

- 涉及玩家表现时从真实入口操作，检查最终画面与运动过程，按任务覆盖窗口、全屏、触屏或手柄。
- **严禁虚报验收范围**：不能把截图留档、模拟器通过或编译成功写成真机已验；未运行的测试如实标注（反例：仅通过 Android 模拟器套件却在交接中写成“Android 已验”）。
- 交接只写改动、可复现命令、结果、未测项与下一步；失败指向日志与复现条件。阶段推进时更新 [plans/PLAN.md](plans/PLAN.md) 开头。
