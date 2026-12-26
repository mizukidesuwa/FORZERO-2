# 五图街面与通学路线

2026-12-26 开发版。本轮修改官方地图源、导出清单、资源快照、白石路车流及相应回归检查。入口仍为 `build/FORZERO 2.exe`。未改 Beta 12 发行包，未发布，未改存档格式。

## 已接入

| 地图 | 本轮改动 | 保留与边界 |
|---|---|---|
| 深大粤海 | 白石路 232 段有碰撞的栏杆，低路缘、过街、右转和学府路人行道。修正两座桥共 7 根桥墩在原生导出时被自身排除的问题。双向直行车流按中间车道校正。 | 车速配置、车流数量和既有路口不变。反光片是配色模拟。 |
| 武汉理工 | 雄楚大道西端、建安街东端补回转区。南湖及西院两处原有下穿补地面护栏、去向牌、首排楼与校界。智苑食堂前车架让出入口。 | 在既有道路边界内表现外街。跨下层车道的中段栏杆无独立碰撞，防止封住下层。外街楼房按游戏尺度估算。 |
| 伦敦 | UCLH 裙楼、塔楼、主入口、急诊、救护车。Gower Street 主门双向牌、围栏和过街，Euston、Russell Square 方向导视与沿线四家化名店铺。 | 优先通学转角及主要出入口。未逐栋还原全部临街立面，不加未核实的公交站或施工围挡。旧地图源仍用于回归。 |
| 郑州大学 | 15 处低草坡、映月潭及眉湖分段岸线、凌波桥端头、荷园商业街、广场边缘。 | 原校道和厚山越野路面高程不变。坡肩是景观估算。 |
| 广东工业大学 | 东区重点宿舍门廊、楼号及短铺装，广工通道两端分向，图书馆入口、团结湖、工学馆侧门、第二饭堂标识。 | 保留桥面及下层路线、门前柱廊和树列。饭堂招牌有树冠遮挡，通道灯带仅为外观。 |

地图包总计 80,623,830 → 81,712,541 字节，约 +1.35%。未改顺峰山、shunde2 和大潭三包。五图 official.json、workshop.json、rivals.fzrv、rejoin.fzsp 均与改前逐字节相同。交通共享包与参考包仅调整粤海文件。广工和郑大只简化部分树冠侧枝，保留树干和碰撞，沿用原美术预算。

## 复查

- `python -B -X utf8 scripts/prepare_content.py --check` 检查包内文件哈希。
- `python -B -X utf8 scripts/map_production.py --checks` 隔离复建 97/97，含登记地图、旧回放、动态校园、harbor 样例、美术预算、碰撞及读回。详见 `build/map-production/20261226-024623-509771`。白石路只切换护栏碰撞时，194,400 个样点仅 7 个地面点由通变阻，位于两处上跨附近。已单独检查桥面通行。
- `cmake --build build --target forzero_roadside_check --parallel 4` 后运行 `ctest --test-dir build -R "^(world_events|transfer_check|scenery|map_package|baked_scenes|baked_transfers|rivals|grades|activities|city_map|traffic|traffic_objects|barrier|official|exploration|official_ride|official_reference|roadside|workshop_routes|workshop_ride|workshop_six_maps|venues|playback|profile)$" --output-on-failure`，24/24 通过。计数按导出表更新，增加了护栏、两侧车道、上下层和 UCLH 救护车断言。
- Windows 开发客户端固定起点，1280 × 720，清晰，100% 渲染，无车流，AMD 610M 和 RTX 5070 Ti Laptop 各三轮。前 120 帧不计，随后 240 帧。610M 的白石路、智园路平均帧耗中位数分别从 9.71、8.55 ms 变为 10.24、9.36 ms。仅代表该机单一视角，部分测量有并行复建。广工、郑大的性能样本与画面对照使用精简树冠后的版本。
- `--verify-traffic-race --traffic-density=2 --traffic-seed=345` 检查 13 条路线的开局、进近和重试，不代表全部完赛。原生测试菜单有时未打开或选错，需要重试。元和路线自行车 45 秒行驶 517 米，距第二门仍有 4.16 米，换用 `--vehicle=trail` 在相同窗口过门。白石路按中线追上前车发生一次追尾。同种子加 --traffic-lift，185 至 240 米降速，42 秒内零撞击。两轮行驶距离不同。
- 未验真机、手柄或完整触控流程。下轮优先人工复骑白石路跟车、武理校门外连续性，以及被树冠遮挡的广工第二饭堂。

另有一项仓库检查待 UI 专题处理。运行 `python -B -X utf8 scripts/quick_check.py` 时，ui_copy 在 `src/render/hud_guide.cpp` 的 `%d / %d` 触发分隔符检查。该文件在并行开发中，本轮未改。
