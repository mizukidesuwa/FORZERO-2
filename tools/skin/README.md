# 骑手皮肤

自由骑行时按 Shift+K，或从车库进入骑手皮肤。先选「试穿落日小熊猫」，也可把 [示例配方](example.json) 拖入皮肤页，或复制 JSON 后按 Ctrl+V。选择「应用并保存」后骑行，选「标准骑手」换回原厂。复制新名称后按 Ctrl+R 可改名。删除要在五秒内再次确认。

模型可以是完整的一代 SkinSpec v1、自定义 QSS 2 模型、基础配方，或带有 confidence 和 spec 的提案。导入只接受声明式模型。模型限定车型时，在未列出的车上显示标准骑手。二代当前实骑支持自行车和摩托车。

选择「切换角度」依次查看正面、左侧、右侧、背面、斜后方和脸部特写。前五张同时展示骑手和整车。自行车会采用当前车架、涂装、把位和轮组。「定格动作」固定在 0.7 秒的姿态，定格时仍能切换角度。选「恢复动作」后可继续切换到自动旋转。「导出六视图」将六个角度排成三列两行，按当前预览车型在 `skins/exports` 写入 1536×1024 PNG，文件名带有模型编号、哈希和车型。同一皮肤和车型重复导出时会覆盖上次联图。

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

原生检查使用 [11 份固定样本](reference.json) 核对两车网格、六视图、修订保护与握把近景。

## 数据来源

在二代根目录运行 `node tools/skin/export.mjs --check`。导出器从本地模型定义、[示例](example.json)和[中英文创作提示词](prompts.json)生成数据，逐项比较 2,048 组配方，并核对固定样本的哈希和三角面数。去掉 `--check` 只更新 `src/race/skin_data.inc`，样本保持独立。
