# 一代手感迁移

[开发入口](../AGENTS.md) · [当前任务](PLAN.md#从哪里开工) · 一代参考为 6.0.5 工作树、驾驶 `ride-controls-v8`。示例按两个项目同级放置。

**先拿一代跑出结果，再在 C++ 中复现。** 一代已有车辆数据、装配公式、输入处理、轮胎受力、路面查询、固定步进与镜头。玩家希望沿用这些成果。以前讨论的新公式和调校范围留给明确的升级任务。这里的脚本仅帮助读出一代行为，不引入二代运行时依赖。

## 先找生效的数据和调用链

在一代先看[工程索引中的运行时与模拟](../../FORZERO-6/FORZERO-WORK-GUIDE.md#52-运行时与模拟)。下表按差异出现的位置选读，不必整读所有源码。

| 差异最早出现在哪里 | 一代入口 | 先核对什么 |
|---|---|---|
| 起点、路面或接地 | [大坝选段](../../FORZERO-6/lab/hong-kong.js)、[建图](../../FORZERO-6/src/world/scene-builder.js)、[查询快照](../../FORZERO-6/src/world/simulation-world.js)、[环境](../../FORZERO-6/src/world/ride-environment.js) | `hkSections.dam` 对应 `tai-tam-endurance` 起点。先建图再捕获同修订查询。保留地图、起点、朝向、路面、坡度、天气、风、车流种子和碰撞设置。 |
| 原厂车或改件效果 | [车辆](../../FORZERO-6/src/data/vehicles.js)、[零件](../../FORZERO-6/src/data/parts.js)、[装车](../../FORZERO-6/src/ride/vehicles.js) | 自行车 ID 为 `bike`，先取 `stockBike` 和 `buildBike(tyres, gears, brakes, frame, sprint)` 的实际结果。摩托车 ID 为 `trail`，查 `buildVehicleTuning`。记录零件 ID 和合成后的有效值，避免只搬基础表。 |
| 按键、摇杆、手柄 | [驾驶规则](../../FORZERO-6/src/data/ride-controls.js)、[设备输入](../../FORZERO-6/src/ui/drive-input.js)、[控制滤波](../../FORZERO-6/src/ride/control-state.js) | 模式 `standard / advanced / pro`、按键保持时间、摇杆落指原点与尺寸、两轴死区、扳机压力、刹车按下序号。进阶和专业模式数字刹车的递增过程不同于模拟刹压。 |
| 帧与物理步错位 | [时钟](../../FORZERO-6/src/core/clock.js)、[实骑帧](../../FORZERO-6/src/runtime/ride-frame.js)、[计时实骑](../../FORZERO-6/src/race/time-trial.js)、[共用步进](../../FORZERO-6/src/simulation/step.js) | `PHYSICS_STEP` 是 1/120 秒。核对毫秒与秒、剩余时间、每步采样点、事件顺序和暂停。独立入口 [createRideSimulation](../../FORZERO-6/src/simulation/ride.js) 与实骑都走 `stepRider`。 |
| 动力、制动、转向或漂移 | [动力参数](../../FORZERO-6/src/data/dynamics.js)、[运动主流程](../../FORZERO-6/src/ride/physics.js)、[轮胎与悬挂](../../FORZERO-6/src/ride/dynamics.js)、[路面参数](../../FORZERO-6/src/data/surfaces.js)、[地形接触](../../FORZERO-6/src/ride/terrain-contact.js) | 从 `makeCyclist` 初态到 `moveCyclist`，跟踪轴荷、抓地、滑移、横向速度、偏航、悬挂和落地。优先保持单位、积分顺序、阈值、限幅与状态重置语义。 |
| 轨迹一致但感觉不对 | [骑行反馈](../../FORZERO-6/src/ride/ride-feedback.js)、[骑行镜头](../../FORZERO-6/src/render/ride-camera.js)、[界面参数](../../FORZERO-6/src/data/interface.js) | 对照相机模式、视野、弯心偏移、跟随平滑、侧倾、加减速伸缩、减弱动态设置和输入至显示延迟。不要改轮胎参数去掩盖镜头问题。 |

优先离线导出一代参数，供二代 C++ 共用，避免两端手填常数。样本旁记录提交号、可恢复的工作树差异或快照位置、关键文件哈希、驾驶规则版本、地图修订和步长。复跑先核对来源，变化时标明差异。

## 最小只读复现

在二代根目录用 PowerShell 和 Node.js 22 运行。直接加载一代随附香港图与原厂车，使用无风、无车流的隔离条件。前 180 步加速，后 60 步半压刹车。晴、雨各重复一次，检查相同环境下的两段一代轨迹。只在内存中运行，不读取玩家存档。

```powershell
@'
import assert from 'node:assert/strict';
import '../FORZERO-6/src/world/bundled-maps.js';
import { setActiveCampus } from '../FORZERO-6/src/core/state.js';
import { coursesByCampus, buildRidingScene } from '../FORZERO-6/src/world/scene-builder.js';
import { captureSimulationWorld } from '../FORZERO-6/src/world/simulation-world.js';
import { createRideEnvironment } from '../FORZERO-6/src/world/ride-environment.js';
import { createRideSimulation } from '../FORZERO-6/src/simulation/ride.js';
import { RIDE_RULES_REVISION } from '../FORZERO-6/src/data/ride-controls.js';
import { PHYSICS_STEP } from '../FORZERO-6/src/core/clock.js';
const campus = 'tai-tam-tuk';
const event = coursesByCampus[campus].find(e => e.id === 'tai-tam-endurance');
setActiveCampus(campus);
buildRidingScene(campus);
const world = captureSimulationWorld(campus, event.mapRevision);
function sample(weather) {
  const prefs = { rideMode:'standard', traffic:'off', windSpeed:0, collision:true };
  const environment = createRideEnvironment({campus, id:event.id}, prefs, null, null, {weather});
  const sim = createRideSimulation({world, event, vehicle:'bike', parts:{}, environment});
  const trace = [];
  for (let i=0; i<240; i++) {
    sim.step(i<180 ? {gas:true} : {brake:true, brakePressure:0.5});
    const r=sim.rider;
    const values=[...r.position,r.speed,r.heading,r.steering,r.brake];
    assert(values.every(Number.isFinite));
    trace.push([...values,r.surfaceKind]);
  }
  assert(trace[179][3]>0 && trace[239][3]<trace[179][3]);
  return trace;
}
console.log(RIDE_RULES_REVISION, PHYSICS_STEP, event.id, world.query.mapRevision);
for (const w of ['day','rain']) {
  const trace=sample(w);
  assert.deepEqual(sample(w), trace);
  console.log(w,trace.length,trace[179][3],trace[239][3]);
}
'@ | node --input-type=module
```

本次地图修订为 5。示例直接向 `sim.step` 注入指令，只验证一代直行制动可重复，未覆盖设备映射、过弯、跨语言对照或真人手感。

## 交给下一轮的对照材料

1. **先复用。** [一代操控回归](../../FORZERO-6/scripts/verify-ride-controls.mjs)有刹压、湿弯、反打、碰撞和悬挂场景。[配装对比](../../FORZERO-6/scripts/compare-loadouts.mjs)有模拟调用示例。不要用旧版夹具覆盖现役 v8，也不要把自动驾驶当作真人输入。
2. **区分输入层。** 优先复用真人记录，缺段可用脚本补并标明注入点。分存原始设备事件和逐步采用的 `DriveInput`，注明时间零点、单位、同刻顺序及死区和滤波是否已应用，避免重复处理。[计时影子](../../FORZERO-6/src/replay/replay-core.js)不能还原完整操作。
3. **确认跑过目标弯。** 保存装车结果、初态与实际生效的天气和路面。用位置或地标标出入弯、弯心和出弯，记录起步、过弯、刹停和掉头对应的步号。缺哪段就标哪段。
4. **分开查车和路。** 留下重建地图查询的方法及关键步的查询输入和返回值。回灌一代坡度、接地与路面结果可单测车辆算法。完整重放由二代自行查地面和碰撞，若仅此时出现偏差，先查地图。
5. **找第一次偏差。** 同一输入先在一代自重放，再由二代重放。逐步比接地、路面、位置、速度、朝向、转向、制动和侧滑。报告首个异常步前后的输入、状态、误差和容差依据，无需浮点逐位相等。
6. **画面与交接。** 同弯晴雨、同机位、同绘制尺寸和画质下看接地、路牌和镜头，手感留给真人判断。样本、工具和回归放在二代正式测试或工具目录。把复现命令、位置、已测范围和下一步写回计划。
