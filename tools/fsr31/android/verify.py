"""Run the optional x86_64 Android APK on a disposable, headless emulator."""
from datetime import datetime, timezone
import json
from pathlib import Path
import re
import sys
import time

from PIL import Image

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "scripts"))
from emulator_suite import emulator, PACKAGE, TestDevice
from runtime_content import checked, digest

WORK = ROOT / "build/scratch/fsr31-mobile/x86_64"
ACTIVE = re.compile(r"FSR 3\.1 active: (\d+)x(\d+) -> (\d+)x(\d+)")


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


def main():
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
            if not any(i == w and j == h for i, j, w, h in rows):
                raise RuntimeError(f"No Native AA pass in {folder}")
            results[orientation] = rows
        # Verify native resolution independently of when the menu logs its first reuse.
        rows = run(connection, report / "native-aa", [
            "--fsr-algorithm=fsr31", "--fsr=custom", "--render-scale=100", "--exit-after-frames=24"])
        if not any(i == w and j == h for i, j, w, h in rows):
            raise RuntimeError("No Native AA pass")
        results["native-aa"] = rows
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
