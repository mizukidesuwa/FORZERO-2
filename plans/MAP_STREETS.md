# 五图街面与通学路线

2026-12-26 阶段 5 已纳入 [Beta 13 构建 17](BETA.md)。Windows 便携版八个点位的运动与两帧画面已复测，均与阶段 5 一致。开发版从工程根目录启动 `build/FORZERO 2.exe`。地图专项未改动 Beta 12 发行包、存档或回放格式。

## 实骑位置

| 地图 | 建议骑行顺序和变化 | 边界 |
|---|---|---|
| 深大粤海 | 白石路桥下看第一轮 232 段隔离。沿南海大道和校外主路检查本轮新增 276 段护栏、低路缘和过街。 | 护栏与桥墩有碰撞，普通路缘可跨越。路口和两幅路重叠处留空。保留首轮双向车流车道修正。 |
| 武汉理工 | 雄楚门外、雄楚大道西端和建安街东端补街坊与店面。两处原有下穿补齐上层四道护栏，修正经过上层时镜头突然俯仰。 | 保留校外边界和原下穿位置。未扩展整个城区，街坊按游戏尺度估算。 |
| 伦敦 | Euston 出站看向 Gordon Street，经过 Drayton House、Bartlett 展橱到 Gower Street 门房。另一线由 Russell Square 沿 Bernard Street 到书店和 Malet Place。保留 UCLH 塔楼、急诊、救护车和 Lesgo、S&M、Laodl，补 Waterpebbles 转角书店。 | 集中在上课途中可见的街面。未逐栋复原店内及远景。旧地图源仍用于回归。 |
| 郑州大学 | 钟楼四池、凌波桥石柱和菱形桥栏、天健大道与泊月路过街、路牌和树池。 | 池沿有碰撞，四向可过，不触发落湖。保留厚山和校道高程。 |
| 广东工业大学 | 第二饭堂两侧铺装接到门前。双向导视、低石牌和树池帮助定位。知行大道至团结湖增设约 54 米铺装和树荫坐凳。 | 两侧同油门 2.5 秒末速度由 7.15 提至 10.77 米每秒。保留树干与根部。斜着驶出铺装仍会接触草地。 |

本阶段五图包 81,712,541 → 83,430,901 字节，增加 2.10%。专项初始共 80,623,830 字节。顺峰山、shunde2 和香港大潭三包未变。本阶段共享包、参考包及五图的 official.json、workshop.json、rivals.fzrv、rejoin.fzsp、props.fzpr 未变。包内容以 content/index.json 为准。

## 规则与兼容

- 运动层 RoadQuery 新增默认返回 false 的 deck_blocked(x,z,surface_y)。世界提供方用已有高度范围判断当前上层的障碍，只有轮胎使用上层承载面时才检查。下层仍按原地面规则处理。旧数据、无上层障碍的查询提供方和玩家路线无需迁移，FZWQ 布局未改。地图工具和原生查询同步，运动模块无地图名特例。
- 普通第三人称用接触层与坡度选择前视高度，避免镜头误瞄下方车道。状态留在 RideCamera，第一人称和侧视路径不变。上层直行、斜向撞栏及下层直行按横竖屏每两步投影检测头部和车轮。
- 可运行 `python -B -X utf8 scripts/prepare_content.py --check`、`python -B -X utf8 scripts/map_production.py --checks` 与 `python -B -X utf8 scripts/quick_check.py`。复建目录 `build/map-production/20261226-033845-809270`。98/98 逐字节一致，含旧回放、动态校园、harbor、预算、读回与碰撞检查。五图 511,490 个原有道路探针及对应回放摘要与阶段 4 相同。
- `cmake --build build --target forzero_app forzero_motion_check forzero_roadside_check forzero_playback_check --parallel 5`。关键复验用 `ctest --test-dir build -R "^(motion_standalone|roadside|playback|official_ride|workshop_ride|workshop_six_maps|map_package|traffic|touch_v8)$" --output-on-failure`。实际共跑 44 项，全部通过。含独立内核、未启用查询、八图和玩家样例。

## 终版验证

1. 晴天无动态车流，原生 120 Hz，自行车与越野摩托分别跑 38 条固定路线的 120 个方向及圈数变体。专项开始与阶段 5 每侧均跑重试，240 对全程计时、分段和回放相同。赛门记录共 3,044 个，累计约 493.23 公里，按一侧去重计算。
2. Windows 清晰 1280 × 720，100% 渲染，即时呈现。固定起点，忽略前 120 帧，随后采样 240 帧，三轮平均帧耗取中位数。阶段 4 → 5 的 Radeon 610M 结果为深大南海大道 6.20 → 6.27、武理下穿入口 6.56 → 6.64、伦敦 Gordon Street 9.09 → 8.93、郑大路口 6.60 → 6.88、广工湖边 6.69 → 6.78 毫秒。RTX 5070 Ti Laptop 终版约 0.55 至 0.65 毫秒。单点短测，部分有其他进程，不能外推整图。
3. 用独立存档目录运行 `--verify-traffic-race --map=yuehai --traffic-course=baishi --traffic-density=2 --traffic-seed=345 --traffic-measure --capture-ticks=120,720,1440,2160,3000,3960,5040`。按中线第 39 秒追尾一次。加 `--traffic-lift` 在 185 至 240 米降速，42 秒无碰撞，行驶 424.64 米，原组 465.54 米。其余 whut/avenue、bloomsbury/quad、zzu/heyuan、gdut/dorm-express 四段开局、进近和重试无撞击。这组没有测动态车流全程。
4. Windows 与 Android 14 x86_64 模拟器各测五图和三个分层场景。上层直行从 `--map=whut --script-start=-54.60271184,-87.32521022,0.7853981634 --camera=third` 起步，标准模式直行给油 300 步。安卓修正镜头前后 1,200 个样本除相机外逐项一致。按每两步的近似车手范围投影检查，出框样本归零。真机、实际触控、手柄和 iOS 未跑。
