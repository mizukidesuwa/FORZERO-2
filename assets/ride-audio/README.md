# 骑行采样

以下录音的来源页均标为 [CC0](https://creativecommons.org/publicdomain/zero/1.0/)。保留来源供复核。游戏内嵌处理后的片段，运行时无需联网。

| 文件 | 来源 | 起点及循环长度（秒） | 带通范围（Hz） |
| --- | --- | --- | --- |
| road.pcm | [BigSoundBank 1282 柏油路](https://bigsoundbank.com/bike-on-a-road-mtb-s1282.html) | 18 / 4.5 | 105–5350 |
| stones.pcm | [BigSoundBank 1284 碎石](https://bigsoundbank.com/bike-on-gravel-mtb-1-s1284.html) | 10 / 3.7 | 145–4900 |
| wheel.pcm | [BigSoundBank 0140 后轮](https://bigsoundbank.com/bicycle-rear-wheel-s0140.html) | 10 / 1.8 | 750–5700 |
| idle.pcm | [kyles 450019 车载](https://freesound.org/people/kyles/sounds/450019/) | 4 / 2.5 | 57–3600 |
| pull.pcm | [kyles 450019 车载](https://freesound.org/people/kyles/sounds/450019/) | 24 / 2.45 | 58–4300 |
| cruise.pcm | [kyles 450030 中速](https://freesound.org/people/kyles/sounds/450030/) | 9 / 3 | 55–3850 |

原始输入为 BigSoundBank WAV 和 Freesound 高质量 MP3 预览。转单声道、16 kHz，三阶 Butterworth 带通，额外取尾部 150 ms 与开头等功率交叉淡化，tanh 软限幅并统一至 RMS 5000 的有符号 16 位小端裸 PCM。CMake 生成 ride_bank.inc。草地复用降速低通后的碎石，踩踏和花鼓共用后轮录音。风、打滑及落地保留程序效果。

## Windows 回归

用现有开发构建目录，在项目根目录执行 PowerShell。测试输出目录与个人存档隔离。前 360 个物理步加速，之后放开输入，直行至路肩。ride.f32 是 48 kHz 单声道小端浮点混音。

```powershell
cmake --build build --target forzero_audio_check forzero_app --parallel 8
ctest --test-dir build -R '^ride_audio$' --output-on-failure
$d='build/ride-samples'
New-Item -ItemType Directory -Force $d | Out-Null
Get-Content baselines/hk-dam-r5/drive_inputs.jsonl -TotalCount 360 | Set-Content "$d/start.jsonl" -Encoding ascii
foreach ($v in 'bike','trail') {
    & 'build/FORZERO 2.exe' "--vehicle=$v" --width=640 --height=360 "--script-inputs=$d/start.jsonl" --capture-ride --capture-ticks=180,480,830 "--capture-dir=$d/$v-coast" "--save-dir=$d/save-$v" --exit-after-frames=420
}
```
