# 骑行采样

构建时从有符号 16 位小端 PCM 生成 `ride_bank.inc`。游戏离线播放。下表只列原有录音，来源页均标为 [CC0](https://creativecommons.org/publicdomain/zero/1.0/)。保留来源供复核。

| 文件 | 来源 | 起点及循环长度（秒） | 带通范围（Hz） |
| --- | --- | --- | --- |
| road.pcm | [BigSoundBank 1282 柏油路](https://bigsoundbank.com/bike-on-a-road-mtb-s1282.html) | 18 / 4.5 | 105–5350 |
| stones.pcm | [BigSoundBank 1284 碎石](https://bigsoundbank.com/bike-on-gravel-mtb-1-s1284.html) | 10 / 3.7 | 145–4900 |
| wheel.pcm（旧版对照，不再嵌入） | [BigSoundBank 0140 后轮](https://bigsoundbank.com/bicycle-rear-wheel-s0140.html) | 10 / 1.8 | 750–5700 |
| idle.pcm | [kyles 450019 车载](https://freesound.org/people/kyles/sounds/450019/) | 4 / 2.5 | 57–3600 |
| pull.pcm | [kyles 450019 车载](https://freesound.org/people/kyles/sounds/450019/) | 24 / 2.45 | 58–4300 |
| cruise.pcm | [kyles 450030 中速](https://freesound.org/people/kyles/sounds/450030/) | 9 / 3 | 55–3850 |

原始输入为 BigSoundBank WAV 和 Freesound 高质量 MP3 预览。转单声道、16 kHz，三阶 Butterworth 带通，额外取尾部 150 ms 与开头等功率交叉淡化，tanh 软限幅并统一至 RMS 5000 的有符号 16 位小端裸 PCM。草地复用降速低通后的碎石。怠速另做局部修复，方法见下文。

## 自行车传动

2026-12-26 使用 OpenAI Sound 分别生成链条和棘爪素材，未使用上表录音作为输入。以下成品已随源码保存，无需重新生成。

- `chain.pcm` 来自 7 秒匀速链传动。转单声道，48 kHz，从 0.58 秒取单层连续原声，120 Hz 高通，85 ms 等功率交叉淡化。最终循环 5.6 秒（268,800 帧），沿用踏频变速和踩踏力度控制。
- `pawls.pcm` 来自 5 秒花鼓棘爪录音。710–5900 Hz 带通后，在 434、287、1986、510、3641、352、1920、3726 ms 附近各取一次触齿声。保留短起音，收尾、软限幅、按 6/7 速率降调并配平。依次存为 8 × 384 帧，每段 24 ms。载入时插值到 48 kHz。原声试听播放第一段，滑行按车速轮换，静音重置序号。启用可用的 `freehub.wav` 时每次只播玩家样本。

## 迎风、打滑与涉水

下列原始素材均由 OpenAI Sound 生成。2026-12-26 剪辑后随游戏嵌入，共 390,400 字节。

| 文件 | 处理 | 游戏行为 |
| --- | --- | --- |
| airflow.pcm | 开放式迎风原声 10 秒，24 kHz 单声道，95 Hz 高通，320 ms 等功率交叉淡化，成品循环 8.5 秒 | 独立于打滑噪声。车速与尾流继续控制增益和滤波，平滑后的中心频率也驱动播放速率。 |
| scrub.pcm | 将橡胶拖擦、细颗粒与轮胎摩擦的干净片段按 220 ms 短窗错位叠加，软限幅，循环 3.2 秒 | 依据前后轮硬路面接触比例替换部分打滑噪声。打滑频率控制采样变速，原预警和失抓阈值不变。 |
| splash.pcm | 选用浅水飞溅，185–6300 Hz 带通，从 112 ms 开始取 500 ms，短起音、软限幅、淡出 | 替换原溅水槽位的三音合成。过水坑与落水恢复沿用同一槽位，试听与自定义 WAV 优先级不变。 |

## 冲击与怠速

- `contact.pcm` 是 OpenAI Sound 生成的轮胎触地、悬挂压缩和车架余响剪辑。前三段各 110 ms，取自三个不同的轻碰。后三段各 220 ms，叠合轮胎、压缩声与短暂车架声，错开起音、调节音高与动态，首尾归零。总长 15,840 帧。两个播放位置和变体序号由 `RideSynth` 管理，按接触与落地冲击的上升沿触发，在同类片段播完前不重触发，静音重置。物理以 120 Hz 更新，录音每两步混一次，跨步的短着地可由衰减冲击保留。
- `idle.pcm` 沿用上表录音和循环。修复 202、1145、2285 ms 附近的三处尖响。以 410 Hz 高通提取需修复的声部，低频保留。分别从同段 1671.5、1952、984.75 ms 开始取 77 ms 替换，写入点为 185、1128、2268 ms，首尾交叉淡化 14 和 22 ms。加载和巡航采样未改。

## Windows 回归

用现有开发构建目录，在项目根目录执行 PowerShell。测试输出目录与个人存档隔离。前 360 个物理步加速，之后放开输入，直行至路肩。ride.f32 是 48 kHz 单声道小端浮点混音。

```powershell
cmake --build build --target forzero_audio_check forzero_app --parallel 8
ctest --test-dir build -R '^ride_audio$' --output-on-failure
$d='build/scratch/ride-samples'
New-Item -ItemType Directory -Force $d | Out-Null
Get-Content tools/render/ride.jsonl -TotalCount 360 | Set-Content "$d/start.jsonl" -Encoding ascii
foreach ($v in 'bike','trail') {
    & 'build/FORZERO 2.exe' "--vehicle=$v" --map=tai-tam-tuk --width=640 --height=360 "--script-inputs=$d/start.jsonl" --capture-ride --capture-ticks=180,480,830 "--capture-dir=$d/$v-coast" "--save-dir=$d/save-$v" --exit-after-frames=420
}
```

长段对照使用前 1440 行输入、`--capture-ticks=480,940,1350`、`--exit-after-frames=720`，另选输出目录。用 `motion.jsonl` 核对同车运动轨迹。脚本采集走游戏内混音，跳过音频设备。

复现迎风和溅水时，在上面的 PowerShell 会话继续执行。直道持续给油 11 秒，再松开 3 秒。弯道使用现有物理验证输入，雨天在第 468 步进入水坑。

```powershell
@'
import json, sys
from pathlib import Path
sys.path.insert(0, "scripts")
from verify_ride_physics import controls
d = Path("build/scratch/ride-samples")
start = json.loads((d / "start.jsonl").read_text().splitlines()[0])
for case in ("straight", "rain", "spin", "counter"):
    with (d / (case + ".jsonl")).open("w") as stream:
        for i in range(1320 if case == "straight" else 620):
            row = dict(start, tick=i, tMs=i*1000/120) if case == "straight" else controls(case, i)
            print(json.dumps(row), file=stream)
'@ | python -B -
foreach ($v in 'bike','trail') {
    & 'build/FORZERO 2.exe' "--vehicle=$v" --map=whut --script-start=-921,811,0.296005 --width=640 --height=360 "--script-inputs=$d/straight.jsonl" --capture-ride --capture-ticks=360,1060,1560 "--capture-dir=$d/wind-$v" "--save-dir=$d/save-wind-$v" --exit-after-frames=840
}
foreach ($c in 'spin','rain','counter') {
    $sky=if ($c -eq 'rain') {'rain'} else {'clear'}
    & 'build/FORZERO 2.exe' --vehicle=trail --map=tai-tam-tuk --script-mode=pro "--sky=$sky" --width=640 --height=360 "--script-inputs=$d/$c.jsonl" --capture-ride --capture-ticks=330,390,490 "--capture-dir=$d/$c" "--save-dir=$d/save-$c" --exit-after-frames=310
}
```

复听冲击时沿用上面生成的 `straight.jsonl`、`--script-mode=pro`、`--capture-ride`，每次选不同采集目录和隔离存档目录。使用 `--capture-ticks=240,390,502,600 --exit-after-frames=420`，起点参数如下。

| 片段 | 地图 | 车辆 | `--script-start=x,z,heading` |
| --- | --- | --- | --- |
| ridge | tai-tam-tuk | bike | 88.7717352454,-130.991978679,-0.841353193879 |
| drop | tai-tam-tuk | bike | -141.091292353,-167.802742634,1.45694584443 |
| rough | tai-tam-tuk | trail | -184.37899946,37.0049089906,-0.0196485352775 |
| edge | tai-tam-tuk | bike | 139.134162119,154.537005711,2.48722350237 |
| bank | tai-tam-tuk | trail | -140.815927833,95.4943024033,1.2250591801 |
| turn | tai-tam-tuk | trail | 151.498837789,-132.691459834,-2.99117002028 |
| tiles | bloomsbury | bike | 74.4370852355,142.904228771,-0.336992978889 |

武理怠速与收油复听沿用上面的摩托直道起点，改为 600 帧，采图步为 180、420、850、1150。用 1200 步直行输入，idle 全程无油门刹车。gas 在第 120–525、670–810 步给满油，第 820–1099 步满刹，其余松开，步号从零算。

## B 至 G 基础版新增采样

2026-12-26，来源为 OpenAI Sound。换挡和刹车沿用单声道 16 kHz。车铃 `bell` 用单声道 48 kHz 保留第二击与尾音，从 4.371 秒开始取 1.6 秒，70 Hz 高通、13 kHz 低通，首尾淡入淡出。机械声 `shift` 分成四段 180 毫秒短音，按实际换挡方向及受力状态调用。制动 `pads` 由八个短摩擦片段错开拼接，刹车力度和速度驱动。旧动力和路面层仍参与混音。

环境使用 24 kHz 左右声道分平面存储，先左后右。对原始立体声做 55–65 Hz 高通和 320–400 ms 等功率交叉淡化。`leaves`、`nightfield`、`streetair`、`waterside`、`rainbed` 循环分别为 11.6、9.9、7.4、10.8、11.4 秒。

2026-12-28 从原始 Sound 文件重新导出链条、车铃、迎风及上述五层环境音。降采样前做抗混叠滤波。每段只用一个固定增益，左右声道共用，峰值不超过满幅的 93%。链条、车铃、水岸和雨声的尖峰与平均值相差较大，在播放器内用浮点增益补回响度，保留原来的强弱变化。自定义 WAV 仍按原规则覆盖。音乐另存于 `assets/music/`，按需流式读取。详见[试听与验证](../../docs/VERIFY.md#音效和音乐)。
