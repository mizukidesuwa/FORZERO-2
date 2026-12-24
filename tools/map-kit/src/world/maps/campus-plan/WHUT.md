# 武汉理工大学 · 老校区勘图与骑行

内置键 `whut`，修订 `whut-1`，工坊路网 `whut-network-v1`。从 [whut.js](../../../data/whut.js) 调整路口、地块和赛道。仅保留南湖到马房山的连续范围以及佰港城支线。照片和校图用于核对轮廓、朝向、地理关系，游戏中所有体块、门窗、路面及树木都由程序生成。

## 比例与误差

[学校 GIS](https://gis.whut.edu.cn/index.shtml) 北向上。以调查时 1280×720 南湖视图为相对坐标，鉴湖大门另一视图平移约 (+538,−201)，马房山视图平移约 (+988,−687)。平移以路口和校门对齐。坐标原点 (900,180)，右为东、下为南，横纵统一每格 1.36 游戏米。图上百米标尺约 65 格，游戏对整体距离作了压缩，路宽和路口转角再为车辆调整。不同时间的底图和照片存在差异，街巷、停车位、店招、立面开间、楼号、林木及商场距离均有估算。以下位置是取景与建模依据，不能用于实际道路导航。

|区段|核对视角和辨识点|骑行节点与近似处理|
|---|---|---|
|南湖南院|[招生网博学楼照片](https://zs.whut.edu.cn/material/2024/images/banner-2.jpg) 从广场朝北看弧廊、端塔与竖向柱列。[图书馆照片](https://youimg1.c-ctrip.com/target/100e180000013sfj37C02.jpg) 从广场向南看白色格栅、红色门廊、阶梯入口。[校友返校路线](https://www.whut.edu.cn/tongzhigonggao/202309/t20230926_1380130.shtml) 用于交叉检查。|智园宿舍向东出 `dorm → nh → west`，教学轴 `boW → bo → boE`，图书馆 `library`。球场、体育馆、越园和卓越门按 GIS 分区。食堂和住宅共用造型，窗灯单列。|
|南湖北院|[学校北院风物](https://www.whut.edu.cn/xiaoyuanwenhua/lgfw/index_5.shtml) 与 [通道报道](https://news.whut.edu.cn/zhxw/202509/t20250907_1348041.shtml)。沿学海路向北看球场与孵化楼，转东北进地库口。|北侧生活区、球场、孵化楼一带由 `jhN → ballN → inc → parkN` 串联。楼与地库口之间压缩为可骑道路，停车场内部简化。|
|鉴湖|[南面看鉴湖主楼](https://upload.wikimedia.org/wikipedia/commons/b/b2/Jianhu_Campus_IMG_20141104_125447.jpg) 可见双塔、空中连接、上翘檐线和横向裙楼。[楼名对照](https://www.sohu.com/a/423952279_816053) 可查爱特楼、心至楼。|从雄楚大道 `xSouth` 向北看大门，`jh → main` 是下车续骑。鉴湖水面和教学楼足迹概化，双塔结构单独建模。|
|西院|[飞马照片](https://upload.wikimedia.org/wikipedia/commons/3/38/%E6%AD%A6%E6%B1%89%E7%90%86%E5%B7%A5%E9%A3%9E%E9%A9%AC%E5%B9%BF%E5%9C%BA.jpg) 和 [学校风物](https://www.whut.edu.cn/xiaoyuanwenhua/lgfw/index_6.shtml)。由西偏南朝东北取景，观察飞马的翼、前蹄和水池。|从南门停车场向北沿运动场东侧进 `rose → dining → pegW → horse`，再经工大楼和珞狮路抵东院。飞马按低面数剪影重建。|
|东院|[教四楼参考](https://commons.wikimedia.org/wiki/File:East_Campus_IMG_20141023_175332.jpg)、[学校风物](https://www.whut.edu.cn/xiaoyuanwenhua/lgfw/index_7.shtml) 与 [航拍](https://www.vjshi.com/watch/12786299.html)。从教学路向东看浅色长翼、青蓝弧面玻璃和楼前红色小景。|从 `eastDoor → eastClass → teach4 → eastBus` 一路向南至体育场。按照片近似幕墙和入口比例，楼后小路合并。|
|伯乐山|[基金会的地理线索](https://edf.whut.edu.cn/jjh/category_article/1318/51) 和 [校方园景](https://www.whut.edu.cn/xiaoyuanwenhua/lgfw/index_9.shtml)。博学东楼往南看坡脚，林道转向理学院。|从 `ridge` 进入碎石林道，出 `boleE`。没有实测等高线，沿线约 7.8 米起伏和回头弯是游戏估算，林下地形、胎面与标记共用采样。|
|校外|[维佳佰港城](https://www.wjbgc.cn/) 与 [外观图](https://www.wjbgc.cn/images/0loupantu/w2.jpg)。丁字桥南路与建安街附近，街侧看弧形转角、挑檐与竖向色块。|从文治街往西转丁字桥南路，沿 `mallGate → mall` 到门前。省略中间支路，仅保留店面、停车、公交站和外街。商场内部使用原创「滴蜡DX」街机角落和玩家自己的骑手，商铺名与楼层为剧情设计。|

## 两个独立下穿

- [2015 年校车报道](https://news.whut.edu.cn/xysh/201503/t20150319_758438.shtml) 记录过从南湖新一楼经地下通道、鉴湖、工大路、飞马广场往东院教四楼的路线。图上按雄楚大道两侧出入口对齐 `mouth → exit`，游戏长约 246 米。旧通道的现行班次、车种和净空未获同等精度资料，游戏采用可骑行和乘车的历史路线改编。
- [2025 年校方启用消息](https://news.whut.edu.cn/zhxw/202509/t20250907_1348041.shtml) 及 [设计单位资料](https://www.whmedri.com.cn/view/1295.html) 记载的是另一条机动车通道。北院孵化楼地库至西院南门停车场，经工大路一带，报道约 270 余米、宽 7 米、高 4.5 米。游戏 `parkN → parking` 长 272 米，行车带宽 7 米，含额外路肩，路床下沉 5.2 米，顶板厚 0.66 米。坡口、顶板覆盖长度和净空作了近似。
- 两处均保留地面行车，路口只按拓扑连接。游戏允许单车和剧情接驳车双向通过。四站按需发车、课表、晚间作息、23:00 宿舍断电和群通知均为本作设定，不代表当前运营、通行许可或真实校规。

## 第二轮的街面和林下

- 南湖沿智园站朝东看食堂、门前停车和同向车流。参考[南湖林荫路](https://upload.wikimedia.org/wikipedia/commons/a/a6/South_Lake_Campus_IMG_20141012_164437.jpg)、[航拍视图](https://static.vrqjcs.com/web/work/2019/20190515110126209265.png)和[历史服务点资料](https://www.whut.edu.cn/tongzhigonggao/202001/t20200131_1380099.shtml)。用连续宅前便道串起分组车棚和宿舍入口。保留博学楼与图书馆之间的广场视线。
- 北院沿公寓路看两侧门脸，鉴湖从校门朝教学楼看前场。西院从地库朝南门停车场看墙带、黄线和白色分段衬板，参考[通道设计资料](https://www.whmedri.com.cn/view/1295.html)。南湖旧通道采用青色墙带区分。游戏内分缝与灯距为估算。
- 东院从思源路朝东院站看街巷，参考[东院老树](https://upload.wikimedia.org/wikipedia/commons/1/10/East_Campus_IMG_20140927_075416.jpg)的分叉、树干刷白及高树冠。西院与伯乐山对照[学校绿化报道](https://news.whut.edu.cn/zhxw/202411/t20241129_1305332.shtml)。伯乐山从坡脚沿碎石路进入，山坡上的树木和花灌木按本地地形采样。
- 校外朝商场转角看沿街铺面、公交站及停车带。全图 135 个地块、104 处远景建筑、254 组架棚的 1524 个停车位均为游戏布置量。教学楼侧翼、楼间便道、公共服务点、商业街和住宅轮廓没有逐栋测绘。早八、饭点与晚归按教学区和宿舍的相对方向调配车流，实际校园不采用这套模拟时刻表。

## 验收复现

从仓库根目录构建并运行。桌面和手机脚本分别打开本地 index 与手机单文件，浏览器使用临时资料目录。固定路段性能检查用相同的雨天、标准画质和高峰车流，取南湖赶早八起点后 44 米及 924 米，默认使用 `dist-v2/`。另测预览时让各命令的 `--build` 和性能检查的 `FORZERO_BUILD_DIR` 指向同一目录。

```powershell
npm run build -- --pages
node scripts/verify-whut.mjs
node scripts/verify-campuses.mjs --whut
node scripts/verify-campuses.mjs --whut --browser --exchange
node scripts/verify-whut-browser.mjs --day
node scripts/verify-whut-browser.mjs --branches
node scripts/verify-whut-browser.mjs --platform=mobile
node scripts/verify-whut-browser.mjs --open
node scripts/verify-whut-browser.mjs --arcade
node scripts/verify-whut-motion.mjs --matrix
node scripts/verify-whut-motion.mjs --matrix --mobile
```

其他独立选项见 [工程索引](../../../../FORZERO-WORK-GUIDE.md)。`views.json` 逐张记录游戏位置、朝向、天气和画布尺寸。地标图使用游戏内固定机位，剧情图保留操作界面。迟到用隔离档模拟等待 211 秒，跨区剧情长段使用固定步进驾驶输入，首程实际从界面加速、刹停、乘车及下车续骑。
