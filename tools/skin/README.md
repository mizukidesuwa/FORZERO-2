# 骑手皮肤

自由骑行时按 Shift+K，或从车库进入骑手皮肤。先选「试穿落日小熊猫」，也可把 [示例配方](example.json) 拖入皮肤页，或复制 JSON 后按 Ctrl+V。选择「应用并保存」后骑行，选「标准骑手」换回原厂。复制新名称后按 Ctrl+R 可改名。删除要在五秒内再次确认。

模型可以是完整的一代 SkinSpec v1、自定义 QSS 2 模型、基础配方，或带有 confidence 和 spec 的提案。导入只接受声明式模型。模型限定车型时，在未列出的车上显示标准骑手。二代当前实骑支持自行车和摩托车。

选择「切换角度」依次查看正面、左侧、右侧、背面、斜后方和脸部特写。前五张同时展示骑手和整车。自行车会采用当前车架、涂装、把位和轮组。「定格动作」使用一代的 0.7 秒姿态，定格时仍能切换角度。选「恢复动作」后可继续切换到自动旋转。「导出六视图」将六个角度排成三列两行，按当前预览车型在 `skins/exports` 写入 1536×1024 PNG，文件名带有模型编号、哈希和车型。同一皮肤和车型重复导出时会覆盖上次联图。

自由骑行按 V 或 K 看第一人称。手部、腕饰和前臂来自当前骑手皮肤，摩托车右手跟随油门，刹车拉杆随刹压转动。车把会随轮胎接触和路面粗糙度振动，落地和悬挂受压时前臂随之弯曲。没有手臂的模型只显示车辆控件。

## 制作和修订

1. 在皮肤页选「导出创作模板」。当前存档目录下的 `skins/exports` 会生成示例 JSON 和四档中英文 QSS 2 提示词。可直接编辑配方，也可以把提示词和参考图交给创作工具。
2. 导入后检查转动预览。选择「导出当前模型」得到展开后的独立 JSON。旧版模型可用「升级副本」按原比例生成带新编号的 QSS 2 副本。若超出新格式限制，原稿仍在。
3. 选择「保留原稿」和「锁定部件」，按部件编号选择，或仅开放头部或身体。导出精修提示词后在同一页导入修改稿。新稿如改动锁定图元、配色或关节链，会被拒绝。选择「对照原稿」查看原件，切回新版后可应用。退出皮肤页会清除未保存草稿和本次锁定。
4. 皮肤库在当前存档的 `skins/library.json`。文件写入成功后才切换已穿戴模型。共享作品用单个导出文件即可。

## 复验

在二代根目录执行。

```powershell
pwsh -File scripts/build.ps1 -LocalGcc
ctest --test-dir build -R '^skin$' -V
& '.\build\forzero_skin_check.exe' tools/skin/example.json
& '.\build\FORZERO 2.exe' --verify-skin --map=bloomsbury --capture-dir=build/skin-ui
& '.\build\FORZERO 2.exe' --verify-skin --map=bloomsbury --vehicle=trail --capture-dir=build/skin-trail
```

`forzero_skin_check` 对照 [一代样本](reference.json) 的规范哈希、三角面数和再次导入结果，检查两车多帧的索引与坐标、镜像、非法输入、存取和修订保护。另检查两车完整网格、六个角度的边界、联图各格内容和横竖屏握把的近景深度。振动、冲击压缩和握把位移对照一代 `src/ride/ride-feedback.js` 的 `createRideFeedback(true)`、`src/data/ride-controls.js` 和 `src/render/rider-view.js`。游戏检查使用独立临时存档，通过 SDL 事件完成试穿、定格、选角、导出六视图、取消、拖入文件、应用、模型导出、实骑、第一人称刹车、恢复和二次确认删除。

## 数据来源

`node tools/skin/export.mjs` 从同级一代工作区读取公开源码。它调用一代 `skin-bases.cjs` 生成各组合选项的数据，按部件组去重，并将 2048 组配方与原生成器逐项比较。生成的 `src/race/skin_data.inc` 包含基础部件、选项、约束、示例和提示词。样本数据来自一代 `scripts/fixtures/rider-skin-reference.mjs`、五种基础款和本目录示例的原始校验结果。只在明确更新来源时重新生成并审阅差异。普通构建和游戏运行均不需要一代或 Node.js。

原生实现按一代 `src/data/shared-rules.cjs`、`skin-v2.cjs`、`skin-surfaces.cjs`、`src/ride/rider-skin.js`、`skin-animation.js`、`skin-studio.js` 和 `models.js` 迁移。当前 HUD 使用按深度排序的三角形预览，材质和遮挡以实骑为准。
