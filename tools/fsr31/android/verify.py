"""Run the optional x86_64 Android APK on a disposable, headless emulator."""
import argparse
from datetime import datetime, timezone
import json
from pathlib import Path
import re
import sys
import time

from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "scripts"))
from emulator_suite import emulator, PACKAGE, TestDevice
from runtime_content import checked, digest

WORK = ROOT / "build/scratch/fsr31-mobile/x86_64"
ACTIVE = re.compile(r"FSR 3\.1 active: (\d+)x(\d+) -> (\d+)x(\d+)")
PROVIDER = re.compile(r"FSR provider 3\.1\.4, (\d+)x(\d+) -> (\d+)x(\d+)")


def run(connection, report, args):
    device = TestDevice(*connection, report)
    device.run(args, timeout=240)
    log = (report / "android.log").read_text("utf8", errors="replace")
    rows = [tuple(map(int, match)) for match in ACTIVE.findall(log)]
    if not rows or "FSR provider 3.1.4," not in log or re.search(
            r"FSR 3\.1 (?:unavailable|allocation failed|dispatch failed)", log):
        raise RuntimeError(f"Missing active FSR 3.1 or unexpected fallback in {report}")
    print("FSR 3.1 active", rows, flush=True)
    return rows


def check_generation(connection, folder, scale, enabled):
    # The endurance driver supplies inputs on an official course and logs
    # both actual distance and the final renderer state through mobile_main.
    device = TestDevice(*connection, folder)
    device.run(["--endurance-seconds=12", "--map=whut", "--quality=standard",
                "--fsr-algorithm=fsr31", "--fsr=" + scale, "--render-scale=100",
                "--frame-generation" if enabled else "--no-frame-generation",
                "--capture-ticks=180,300,430"], timeout=180)
    log = (folder / "android.log").read_text("utf8", errors="replace")
    summary = next((line for line in log.splitlines() if "[OK] FORZERO 2 app exited cleanly:" in line), "")
    fields = dict(re.findall(r"(\w+)=([^ ]+)", summary))
    distance = re.search(r"\[RIDE\] second=\d+ ticks=\d+ metres=([0-9.]+)", log)
    if (not distance or float(distance[1]) < 1 or fields.get("fsr") != scale or
            fields.get("fsrApplied") != ("off" if scale == "off" else "fsr31") or
            fields.get("frameGenerationRequested") != str(int(enabled)) or
            fields.get("frameGeneration") != str(int(enabled)) or
            ("FSR frame generation active:" in log) != enabled or
            "Frame generation unavailable" in log):
        raise RuntimeError(f"Unexpected FSR state or no ride in {folder}")
    count = int(fields["generatedFrames"])
    if (enabled and not 3 <= count <= int(fields["validFrames"])) or (not enabled and count):
        raise RuntimeError(f"Unexpected number of generated frames in {folder}: {count}")
    real = sorted(folder.glob("frame-*.bmp"))
    middle = sorted(folder.glob("fg-frame-*.bmp"))
    if len(real) != 3 or len({digest(p) for p in real}) != 3 or len(middle) != (3 if enabled else 0):
        raise RuntimeError(f"Missing or repeated captures in {folder}")
    for path in real + middle:
        with Image.open(path) as shot:
            picture = shot.convert("RGB")
            low, high = picture.convert("L").getextrema()
            if low == high:
                raise RuntimeError(f"Blank capture: {path}")
            if path in middle:
                with Image.open(folder / path.name.removeprefix("fg-")) as current:
                    if picture.size != current.size or not ImageChops.difference(picture, current.convert("RGB")).getbbox():
                        raise RuntimeError(f"Unexpected generated capture: {path}")
            picture.thumbnail((800, 800))
            picture.save(path.with_suffix(".png"))
    print(summary, flush=True)
    return {"generatedFrames": count, "metres": float(distance[1]), "summary": summary,
            "captures": {p.name: digest(p) for p in real + middle}}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--generation-only", action="store_true", help="Run just the three frame generation cases")
    args = parser.parse_args()
    apk = checked(WORK / "FORZERO-2-FSR31-x86_64.apk")
    report = WORK / datetime.now(timezone.utc).strftime("emu-%Y%m%d-%H%M%S")
    report.mkdir()
    results = {"apk": str(apk), "sha256": digest(apk)}
    with emulator(report) as connection:
        device = TestDevice(*connection, report)
        deadline = time.monotonic() + 60
        while device.shell("getprop init.svc.bootanim").strip() != b"stopped":
            if time.monotonic() > deadline:
                raise RuntimeError("Android boot timed out")
            time.sleep(.5)
        device.adb("install", "-r", str(apk))
        if not device.shell("pm path " + PACKAGE).startswith(b"package:"):
            raise RuntimeError("APK did not install")
        device.shell("wm user-rotation lock 1")
        time.sleep(1)
        for name, scale, enabled in (("fg-quality", "quality", True), ("fg-only", "off", True),
                                     ("fg-disabled", "custom", False)):
            results[name] = check_generation(connection, report / name, scale, enabled)
        if args.generation_only:
            (report / "generation-verified.json").write_text(json.dumps(results, indent=2), encoding="utf8")
            print(f"Verified frame generation: {report}")
            return
        for orientation, rotation in (("landscape", "1"), ("portrait", "0")):
            device.shell("wm user-rotation lock " + rotation)
            time.sleep(1)
            folder = report / orientation
            rows = run(connection, folder, ["--verify-environment", "--time=20:00", "--sky=showers"])
            for name in ("graphics-fsr", "graphics-fsr31", "graphics-native-aa"):
                with Image.open(folder / (name + ".bmp")) as shot:
                    if (shot.width > shot.height) != (rotation == "1"):
                        raise RuntimeError(f"Unexpected {orientation} capture {shot.size}")
                    shot.thumbnail((800, 800))
                    shot.convert("RGB").save(folder / (name + ".png"))
            if not any(i == (w*10+7)//15 and j == (h*10+7)//15 for i, j, w, h in rows):
                raise RuntimeError(f"No FSR 3.1 quality pass in {folder}")
            results[orientation] = rows
            # The menu asserts the active provider at each step, but the first
            # temporal reuse is logged only once. Exercise sustained Native AA
            # independently for each orientation and match the menu dimensions.
            providers = PROVIDER.findall((folder / "android.log").read_text("utf8", errors="replace"))
            native = run(connection, folder / "native-aa", [
                "--fsr-algorithm=fsr31", "--fsr=custom", "--render-scale=100", "--exit-after-frames=24"])
            if not any(i == w and j == h and (w > h) == (rotation == "1") and
                       tuple(map(str, (i, j, w, h))) in providers for i, j, w, h in native):
                raise RuntimeError(f"No matching Native AA history reuse in {folder}")
            results[orientation + "-native-aa"] = native
        device.shell("wm user-rotation lock 1")
        device.private("mkdir -p " + device.path)
        device.put("ride.jsonl", (ROOT / "tools/render/ride.jsonl").read_text("utf8"))
        controls = device.private("pwd").decode().strip() + "/" + device.path + "/ride.jsonl"
        time.sleep(1)
        ride = report / "ride"
        results["ride"] = run(connection, ride, [
            "--map=tai-tam-tuk", "--vehicle=bike", "--script-inputs=" + controls,
            "--camera=third", "--isolate-script-input", "--weather=rain", "--quality=standard",
            "--fsr-algorithm=fsr31", "--fsr=quality", "--capture-ticks=180,300,430", "--exit-after-ticks=450"])
        frames = sorted(ride.glob("frame-*.bmp"))
        if len(frames) != 3 or len({digest(frame) for frame in frames}) != 3:
            raise RuntimeError("Missing or repeated FSR 3.1 ride frames")
        for frame in frames:
            with Image.open(frame) as shot:
                shot.thumbnail((800, 800))
                shot.convert("RGB").save(frame.with_suffix(".png"))
    (report / "verified.json").write_text(json.dumps(results, indent=2), encoding="utf8")
    print(f"Verified FSR 3.1 quality and Native AA: {report}")


if __name__ == "__main__":
    main()
