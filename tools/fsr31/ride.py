"""Run the same headless Windows ride with FSR 1 and opt-in FSR 3.1.

Use --full for the 1,221-frame performance fixture. Captures run separately
from timings. A baseline-only run tests the fixture without claiming parity.
"""
import argparse
from datetime import datetime, timezone
import json
import os
from pathlib import Path
import re
import subprocess
import sys

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))
from compare_frames import compare, motion
from measure_performance import RIDE_FRAMES, check_resolution, shader_digest, summarize
from runtime_content import checked, digest


def run(exe, case, density, folder, mode, count, ticks, high_power):
    folder.mkdir(parents=True)
    env = os.environ.copy()
    for key in ("FZ_HISTORY_PROBE", "FZ_SCENE_PROBE", "FZ_LIGHTING_REFERENCE"):
        env.pop(key, None)
    cmd = [str(exe), "--headless", "--no-audio", "--present-mode=immediate",
           "--width=1600", "--height=900", "--quality=clear", "--fsr=quality",
           "--fsr-algorithm="+mode, "--fsr-sharpness=25", "--warmup-frames=120", "--perf-frames",
           "--map=" + case, "--script-inputs=tools/render/ride.jsonl", "--camera=third",
           "--sky=rain", "--time=20:00", f"--traffic-density={density}",
           f"--exit-after-frames={count}", "--save-dir=" + (folder / "profiles").as_posix()]
    if not high_power:
        cmd.append("--low-power")
    if ticks:
        cmd += ["--trace-camera", "--capture-dir=" + folder.as_posix(),
                "--capture-ticks=" + ",".join(map(str, ticks))]
    log = folder / "client.log"
    print(log, flush=True)
    with log.open("xb") as stream:
        result = subprocess.run(cmd, cwd=ROOT, env=env, stdout=stream, stderr=subprocess.STDOUT,
                                timeout=420, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    text = log.read_text(encoding="utf8", errors="replace")
    if result.returncode or "app exited cleanly:" not in text:
        raise RuntimeError(f"Client failed ({result.returncode}) in {log}\n{text[-800:]}")
    if ("FSR 3.1 active" in text) != (mode == "fsr31"):
        raise RuntimeError(f"Unexpected upscaler, requested {mode} in {log}")
    if mode == "fsr31" and ("FSR provider 3.1.4," not in text or
                            not re.search(r"object draws=[1-9]\d*, rain mask=1", text) or
                            "FSR 3.1 dispatch failed" in text):
        raise RuntimeError(f"Missing provider, rigid velocities, rain mask or dispatch in {log}")
    row = summarize(text, case, include_frames=True)
    check_resolution(row, "quality", 100, 25)
    if (row["present"] != "offscreen" or row["driver"] != "vulkan" or row["map"] != case
            or row["time"] != "20:00" or row["weather"] != "rain"
            or row.get("traffic", {}).get("density") != density
            or bool(row["traffic"]["fleet"]) != bool(density)
            or not row.get("fast") or row["ticks"] != 2 * count
            or [r["tick"] for r in row["frames"]] != list(range(2, 2 * count + 1, 2))):
        raise ValueError(f"Unexpected ride conditions or incomplete motion in {log}")
    return {k: row[k] for k in ("adapter", "driver", "render", "drawable", "hdr", "traffic",
                                "trajectory", "validFrames", "wall", "fast", "peak")}


def check_images(folder, count, ticks):
    lines = (folder / "motion.jsonl").read_text(encoding="utf8").splitlines()
    if [json.loads(line)["tick"] for line in lines] != list(range(2, 2 * count + 1, 2)):
        raise ValueError(f"Incomplete camera trace in {folder}")
    files = [f"frame-{i:02d}-tick{tick}.bmp" for i, tick in enumerate(ticks, 1)]
    if sorted(p.name for p in folder.glob("*.bmp")) != files:
        raise ValueError(f"Unexpected capture sequence in {folder}")
    for name in files:
        with Image.open(folder / name) as image:
            # Ignore the outer HUD. A blank scene can still have working menus.
            low, high = image.crop((400, 225, 1200, 675)).convert("L").getextrema()
            if image.size != (1600, 900) or low == high:
                raise ValueError(f"Blank or incorrectly sized scene in {folder / name}")
    return files


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, default=Path("build/scratch/fsr31/app"))
    parser.add_argument("--baseline-only", action="store_true")
    parser.add_argument("--full", action="store_true")
    parser.add_argument("--high-power", action="store_true")
    args = parser.parse_args()
    exe = checked(ROOT / args.build / "FORZERO 2.exe")
    output = ROOT / "build/scratch/fsr31-ride" / datetime.now(timezone.utc).strftime("%Y%m%d-%H%M%S-%f")
    output.mkdir(parents=True)
    count = RIDE_FRAMES if args.full else 240
    ticks = [120, 360, 362, 364] + ([620, 1500, 1950, 2200, 2440] if args.full else [])
    report = dict(exe=str(exe), sha256=digest(exe), shaders=shader_digest(exe.parent / "shaders"),
                  baseline_only=args.baseline_only, high_power=args.high_power, ticks=ticks, cases={})
    # Pair dense campus traffic with the traffic-free dam.
    for case, density in (("yuehai", 3), ("tai-tam-tuk", 0)):
        folder = output / case
        rows = report["cases"][case] = {}
        for mode in (["fsr1"] if args.baseline_only else ["fsr1", "fsr31"]):
            timing = run(exe, case, density, folder / mode / "timing", mode, count, [], args.high_power)
            shots = folder / mode / "capture"
            capture = run(exe, case, density, shots, mode, count, ticks, args.high_power)
            rows[mode] = timing
            for key in ("adapter", "driver", "render", "drawable", "hdr", "traffic", "trajectory"):
                if timing[key] != capture[key] or timing[key] != rows["fsr1"][key]:
                    raise ValueError(f"{key} changed between runs in {folder}")
            files = check_images(shots, count, ticks)
            print(case, mode, timing["adapter"], f'mean {timing["wall"]["mean"]:.3f} ms',
                  f'fast P99 {timing["fast"]["wall"]["p99"]:.3f} ms', flush=True)
        if not args.baseline_only:
            before, after = (folder / mode / "capture" for mode in ("fsr1", "fsr31"))
            rows["motion"] = motion(before, after)
            if any(row["changed"] for row in rows["motion"]):
                raise ValueError(f"Camera or simulation diverged in {folder}")
            rows["images"] = {name: compare(before / name, after / name) for name in files}
            if not any(row["pixels"] for row in rows["images"].values()):
                raise ValueError(f"Both upscalers produced identical images in {folder}")
    path = output / "report.json"
    path.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf8")
    print("Baseline only" if args.baseline_only else "FSR 1 and FSR 3.1 compared", path)


if __name__ == "__main__":
    main()
