# 戈登街、戈登广场与 Chenies Mews

本组外景以 2026 年 9 月戈登街改造开放后的街道为参考。[地块参数](../../../data/bloomsbury-campus.js)登记接管整栋外观的 13 个轮廓、正立面所在边、檐高估计和街具点位。[场景模块](../bloomsbury-campus.js)沿[测绘底图](BLOOMSBURY-SURVEY.md)原有外环逐边封墙，屋面复用已剖分三角形。地图仍用原轮廓查询碰撞。各入口、车库门和玻璃面都保持封闭。

## 从戈登广场骑向学生中心

- [UCL 竣工报道](https://www.ucl.ac.uk/news/2026/sep/ucl-celebrates-gordon-street-and-gordon-square-west-transformation)和[校方街景照片](https://www.ucl.ac.uk/estates/news/2026/jun/gordon-street-and-gordon-square-west-new-place-pause-meet-and-connect)可核对橙色桌椅、花箱、车架、二百周年旗帜和 Christopher Ingold Building 的绿墙与雨棚。路面沿戈登广场西侧和戈登街两段测绘步行道铺设。旗杆参与碰撞，摆放前检查支路、建筑和既有树木。旗帜排版、家具组合和植物分布由游戏重新设计。
- [学生中心建筑资料](https://www.brick.org.uk/brick-bulletin/student-centre)和[伦敦建筑调查第 19 卷](https://discovery.ucl.ac.uk/id/eprint/10220500/1/University-College-London.pdf#page=310)说明临街两层玻璃基座、浅色砖墩、侧向百叶和花园面较小的窗。临街四开间分置在两段错开的楼面上。屋顶设备和窗间距按街景估配。
- [剧院外观及翻修说明](https://www.building.co.uk/buildings/projects-bloomsbury-theatre-london/5098224.article)和[剧院到访指南](https://www.bloomsburytheatre.com/sites/default/files/2026-01/Bloomsbury%20Theatre%20Visual%20Story.pdf)可核对混凝土拱列、外挑砖墙和雨棚上方的蓝色英文标识。拱数、高度、字形和海报图案为近似表现。
- [考古研究所](https://www.layersoflondon.org/map/records/ucl-institute-of-archaeology)在广场北侧。主楼用暖色砖带、连续排窗和平屋顶，在实测退进的短边设置封闭入口。

## 沿 Chenies Mews 骑向托灵顿街

[伦敦建筑调查第 19 卷第 404–407 页](https://discovery.ucl.ac.uk/id/eprint/10220500/1/University-College-London.pdf#page=423)记录了旧车库、研究楼和南段后建住宅。西侧 51–67 号的七个主要开间由两个地块共同表现，69–75 号 Roger Williams Building 用黄砖、灰色顶层和宽窗区分。路边保留局部石块和排水篦。东侧七座两层住宅沿实测街墙分布，木门、浅拱扇窗、壁灯和窗套是对街巷类型的取舍。没有逐户核实门色、拱型和地址边界。

## 复核

运行 `node scripts/build-bloomsbury.mjs` 后，使用 `node scripts/verify-all.mjs --module=bloomsbury --summary` 检查地图。以下坐标为游戏内东向、南向米制平面点，便于在同一机位复看日夜、雨天和第一人称遮挡。

| 观察点 | 朝向 | 核对内容 |
| --- | --- | --- |
| (128, 13) | (84, −51) | 戈登广场西侧花箱、桌椅与路面边带 |
| (69, −82) | (44, −95) | 学生中心四开间、门楣与斜百叶 |
| (59, −102) | (31, −118) | 剧院蓝色标识、拱腹和悬挑砖墙 |
| (−82, 101) | (−56, 145) | 西侧院系楼、排水篦和窄巷视距 |
| (−52, 145) | (−25, 176) | 住宅木门、浅拱、壁灯和后巷转角 |
