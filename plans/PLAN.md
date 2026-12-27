# FORZERO 二代开发计划

## 当前阶段

### 三轮玩法交付

Windows x64 本地可玩包已交付，版本为 0.1.0-beta.15（构建 19）。运行 `python -X utf8 scripts/package_windows.py` 复建并验证解压包，详见[更新日志](../CHANGELOG.md)。同游需双方更新并由房主重新复制邀请。

1. [好友自由同游](../docs/EXPLORATION.md)完成 Windows 后台双客户端验证。同图和跨图均检查了房主车流、集合、断线重连和关闭车流。模拟层及房间测试补查远距离碰撞、施工留存、晚加入与第三人接收。两台实体设备的局域网同游与竞赛仍待验证。
2. [驾驶与配装](../docs/RIDE_PAIRS.md)及[武理探索](../docs/EXPLORATION.md)已实骑。修复终点前的假转向提示。未改驾驶参数和操作方式。
3. [作品经济与作者调试](../docs/CAREER_STORIES.md)用同一部[骑行社作品](../tools/story/economy.json)完成 Windows 后台实骑、读档与失败恢复。第三版作品按需启用经济，旧作品沿用原规则。

作者调试已核对无效引用的章节、节点和选项，检查变量、条件、奖励和账本。临时重试从所选节点和初始资产开始，原试演和正式进度均保留。复验见[同游与作品实骑](../docs/VERIFY.md#同游与作品实骑)。

[工坊实现](../src/race/story_workshop.cpp) · [构建与验证](../docs/VERIFY.md) · [远期方向](DIRECTIONS.md)
