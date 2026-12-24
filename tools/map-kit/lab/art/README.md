# 二代地图装饰资产工坊

## 在香港地图上试骑一批模型

以下命令从二代工程根目录运行。先构建 Windows 客户端并恢复官方资源。每次使用新的试验名，最多 44 个小写英文字母、数字和连字符，首字符为字母或数字。

```powershell
node tools/map-kit/lab/art/scenery.mjs --trial=coast-01 --ride
```

这个命令把替换模型编入独立的二代试骑地图，输出在 `build/map-art/coast-01/`。默认替换全部三类。加 `--only=park-bench` 只替换长椅，也可选 `street-lamp`、`road-chevron` 或 `original`。去掉 `--ride` 只生成场景和报告。再次打开已有试验可在工程根目录运行 `& '.\build\FORZERO 2.exe' --preview-map=build/map-art/coast-01`。不同方案各用一个目录，不覆盖原文件。

| 公开 ID | 香港摆放 | 本地坐标和限制 | 原件保留的行为 |
| --- | --- | --- | --- |
| `road-chevron` | 22 组共 55 块弯道牌 | 单块宽 1.04 米，正面 +Z，最多 180 个三角形 | 读取原有牌数、间距和朝向，逐根立柱贴地 |
| `street-lamp` | 41 盏路灯 | 灯头朝 +X，宽 1.155 米，最多 440 个三角形 | 保留灯光中心 `[.8,3.527,0]` 与原点地面高程 |
| `park-bench` | 18 张木椅 | 宽 2.07 米，面朝 +Z，最多 1250 个三角形 | 椅座保持水平，0.36 米以下的支脚随坡面延伸 |

三者保留无碰撞属性。地图包、安装归属、赛线和存档格式保持不变。首批原型使用本项目的 `Shape` 和 [木椅](bench.js)、[路灯及标牌](roadside.js)，按项目许可使用。原料、生成物和验证报告分开保存。

- `models/` 包含样件、作者与许可清单。默认生成 GLB 和内嵌 glTF，编译器回读两种格式并比对几何与颜色。
- `report.json` 记录文件摘要、四条赛线布局、碰撞足迹数、来源、许可、尺寸、接地、实例和面数。编译时还会比对替换前后的物理文件。
- 试验只作用于这份地图。模型外观用二代原生试骑查看，桌面浏览器的单件对照另见下文。

### 从 Blender 回传

复制 `models/` 到独立的编辑目录。保留 `manifest.json` 中的三个 ID。每项指定同名的 `.glb` 或 `.gltf`、作者或来源 `source` 和许可 `license`。保留模型的米制尺寸，Y 轴向上，脚底位于 0，应用变换。每件使用一个带法线和 `COLOR_0` 的不透明三角图元，嵌入全部缓冲区。此入图路径只处理静态顶点色，不导入贴图、骨骼、动作或外部引用。编译器不会自动归一化尺寸。替换文件后另建一次试验。

```powershell
node tools/map-kit/lab/art/scenery.mjs --trial=coast-02 --input=build/map-art/coast-01/models --ride
```

校验失败时按对应 ID 检查 [局部尺寸范围](roadside.js) 与 [编译规则](compile-scenery.mjs)。旧试验和原始工程不受影响。外部输入只复制清单选中的源文件。模型仅进入本地试验，作者和许可声明由提供者填写。

## 校园长椅单件对照

切换到 `tools/map-kit` 后运行 `node lab/art/build.mjs`。首次在这里运行 `npm ci`。打开 `lab/art/dist/index.html` 可离线对比，模型已嵌入本地脚本。浏览器另验 `node lab/art/verify.mjs`。没有改地图资产、碰撞、路网和存档。

- **A 原版木椅**直接调用 FORZERO 的 `emitParkBench`，保留 2.07 m 宽、Y 向上、面朝 +Z 的约定。
- **B 荔园木椅**以 FORZERO 的 Shape 生成斜撑、扶手、黄铜连接件和带倒角的木条，经本地静态网格编译器导出自包含的 glTF、GLB 和简化 GLB。将原始 sRGB 顶点色转为线性 COLOR_0。单件试验由 自研解码器 读回 glTF，成排模式使用三组 WebGL2 实例绘制与 LOD，各行中心距相机达到 12 m 时使用简化版。滚轮改变距离并观察底部统计。批次数仅指模型主绘制，另有阴影与地面。A、B 适用仓库原有 PolyForm Noncommercial 1.0.0，离线版附 `LICENSE.txt`。
- **C 公园长椅**由 Quaternius 创作，取自 [Bench 的 Poly Pizza 资源页](https://poly.pizza/m/jLxjFxFRpw)，标注 [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/)。[原始 GLB](https://static.poly.pizza/1361c268-20f7-4e73-a931-ce434c6b503e.glb) 共 21,952 字节，SHA-256 为 `9e923fef29388cca35f8eb473e95bc5ef32fea733682e9e54b6b944e3c055204`。磁盘保留原件，预览时等比统一椅宽、绕 Y 转 180°、居中并贴地，保留原始木色与材质参数。

## 制作自己的替换样件

1. 在 [Blender 的 glTF 工作流](https://docs.blender.org/manual/en/2.90/addons/import_export/scene_gltf2.html)中导入 `courtyard.glb`，按米制作静态模型。椅脚接触地面，宽度沿 X，Blender 使用 Z 向上，导出时启用 +Y Up。应用缩放，检查面朝向和法线。导出选中模型，不带相机、灯光和动画，使用标准 PBR 材质、法线、UV 及所需顶点色。
2. 优先导出二进制 GLB。也可用全嵌入的 glTF 2.0，PNG 或 JPEG 内嵌，关闭 Draco。此试验不读取旁边的 .bin、远程文件、骨骼或动作。网页仅用于本地可信模型。点击“导入 glTF / GLB”替换 C，文件只在内存处理，刷新复原。通用导入默认模型面向 +Z，预览等比调成 2.07 m 宽并自动贴地。
3. `budget.json` 由构建器核对索引、有限数、归一法线、尺寸、地面、材质、UV、顶点色及回读结果。实验预设每件最多 4,000 面、12,000 顶点、6 个网格批次，文件不超过 2 MiB，单张贴图边长不超过 1,024。以上仅用于单件长椅预览。正式地图资产仍按地图指南验接地、地形、批次与硬件。
4. 预览器共用 `lab/preview.js`，支持静态三角形、节点变换、顶点色和嵌入式基础色纹理。仅解析本地模型，不执行 Blender。
