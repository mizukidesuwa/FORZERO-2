"""Reproduce wet cornering, brake turns, spins and steep grades through the Windows client."""
import json
import math

from capture_retention import rotate
from verify import BUILD, Report

SKIES = ("clear", "showers", "rain")


def controls(case, tick):
    gas = brake = sprint = False
    turn = 0
    pressure = 1
    if case in SKIES:
        gas = sprint = tick < 330
        brake = 330 <= tick < 390
        pressure = .2
        turn = .4 if brake else 0
    elif case == "spin":
        gas = sprint = tick < 345
        brake = 345 <= tick < 525
        turn = 1 if 345 <= tick < 548 else -1 if 548 <= tick < 612 else 0
    elif case == "counter":
        gas = tick < 409 or tick >= 495
        sprint = tick < 380
        brake = 380 <= tick < 498
        pressure = .86
        turn = 1 if 380 <= tick < 500 else -.85 if 500 <= tick < 558 else 0
    return dict(tick=tick, tMs=tick * 1000 / 120, gas=gas, gasPressure=int(gas),
                brake=brake, brakePressure=pressure * brake,
                digitalBrake=False, steering=turn, left=turn < 0, right=turn > 0,
                sprint=sprint, brakePress=int(brake))


def check(folder, case, ticks):
    rows = [json.loads(line) for line in (folder / "motion.jsonl").read_bytes().splitlines()]
    if not rows or rows[-1]["tick"] != ticks[-1] or len(list(folder.glob("*.bmp"))) != len(ticks):
        raise ValueError("Incomplete ride capture")
    if case in SKIES:
        turn = [r for r in rows if 330 <= r["tick"] <= 390]
        if ([r["tick"] for r in turn] != list(range(330, 391, 2)) or not 19 < turn[0]["speed"] < 20
                or any(r["puddleDepth"] or not r["paved"] for r in turn)):
            raise ValueError("Expected a clear stretch of pavement at turn-in speed")
        peak = max(r["gripLoad"] for r in turn)
        print(f"{case} peak grip load {peak:.1%}")
        low, high = {"clear": (.68, .78), "showers": (.78, .95), "rain": (1., 1.25)}[case]
        if not low < peak < high:
            raise ValueError(f"Unexpected {case} cornering load {peak:.1%}")
        return
    if case in ("uphill", "downhill"):
        direction = -1 if case == "uphill" else 1
        if (direction * rows[-1]["speed"] < 4 or rows[0]["position"][1] - rows[-1]["position"][1] < 3
                or any(not (r["terrainContact"]["front"] or r["terrainContact"]["rear"]) for r in rows)):
            raise ValueError("Lost contact or stalled on the 119% grade")
        return
    if case == "spin":
        if not any(r["speed"] < 0 and abs(r["lateralSpeed"]) > 3 for r in rows):
            raise ValueError("No sideways momentum through 90 degrees")
    elif max(abs(r["slideAngle"]) for r in rows) < .4 or abs(rows[-1]["slideAngle"]) > .05:
        raise ValueError("Brake turn or countersteer failed")
    speeds = [math.hypot(r["speed"], r["lateralSpeed"]) for r in rows]
    if max(a-b for a, b in zip(speeds, speeds[1:])) > .75:
        raise ValueError("Discontinuous loss of speed")


def main():
    report = Report()
    for case, ticks, options in (
        ("uphill", [10, 80, 120, 144], ["--script-start=-186,-62,-0.217729"]),
        ("downhill", [10, 80, 120, 144], ["--script-start=-186,-62,2.923864"]),
        ("counter", [370, 434, 476, 512, 560, 610], ["--vehicle=trail"]),
        ("spin", [340, 432, 486, 526, 560, 600], ["--vehicle=trail"]),
        *((sky, [330, 360, 390, 436], ["--vehicle=trail", f"--sky={sky}"]) for sky in SKIES),
    ):
        dest = report.folder / case
        dest.mkdir()
        inputs = dest / "controls.jsonl"
        inputs.write_text("".join(json.dumps(controls(case, t)) + "\n" for t in range(ticks[-1])), encoding="utf8")
        report.run(case, BUILD / "FORZERO 2.exe", "--no-audio", "--width=960", "--height=540",
                   "--map=tai-tam-tuk", "--script-mode=pro", "--capture-hud", "--trace-camera",
                   f"--save-dir={dest / 'profiles'}", f"--script-inputs={inputs}", f"--capture-dir={dest}",
                   "--capture-ticks=" + ",".join(map(str, ticks)), f"--exit-after-ticks={ticks[-1]}",
                   *options, validate=lambda _: check(dest, case, ticks))
    status = report.result()
    if not status:
        rotate(report.folder, series="ride-physics")
    return status


if __name__ == "__main__":
    raise SystemExit(main())
