#!/bin/sh
# Run against the unmodified Release simulator build in the extracted iOS kit.
set -eu
cd "$(dirname "$0")/../.."
exec python3 -u - <<'PY'
import json
import os
from pathlib import Path
import plistlib
import re
import shutil
import signal
import struct
import subprocess
import tempfile
import time
import traceback

build = Path("build-ios-simulator").resolve()
app = build / "Release-iphonesimulator/FORZERO 2.app"
reports = build / "fsr31-report"
reports.mkdir(parents=True, exist_ok=True)
report = Path(tempfile.mkdtemp(prefix="ride-", dir=reports))
print("Simulator evidence in", report)


def run(*args, timeout=45, optional=False, output=None, env=None):
    try:
        result = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                text=True, errors="replace", timeout=timeout, env=env)
    except subprocess.TimeoutExpired:
        if not optional:
            raise
        print("Timed out:", *args)
        return ""
    with (report / "commands.log").open("a") as log:
        print("$", *args, file=log)
        print(result.stderr, file=log)
        if output is None:
            print(result.stdout, file=log)
    if output is not None:
        output.write_text(result.stdout)
    if result.returncode and not optional:
        raise RuntimeError(f"{args} failed ({result.returncode}): {result.stderr or result.stdout}")
    return result.stdout.strip()


def sim(*args, **kwargs):
    return run("xcrun", "simctl", *args, **kwargs)


def create_device():
    runtimes = json.loads(sim("list", "runtimes", "-j"))["runtimes"]
    candidates = [r for r in runtimes if r.get("isAvailable") and r["name"].startswith("iOS ")
                  and r["version"].split(".")[0] in ("17", "18")]
    if not candidates:
        raise RuntimeError("Xcode 16.4 needs an installed iOS 17 or 18 simulator runtime")
    runtime = max(candidates, key=lambda r: tuple(map(int, r["version"].split("."))))
    # Use a small display to keep native-resolution passes affordable on hosted Macs.
    models = {m["name"]: m["identifier"] for m in json.loads(sim("list", "devicetypes", "-j"))["devicetypes"]}
    for name in ("iPhone SE (3rd generation)", "iPhone 15", "iPhone 14"):
        if name in models:
            print("Creating", name, runtime["name"])
            return sim("create", "FORZERO-" + report.name, models[name], runtime["identifier"])
    raise RuntimeError("No supported simulator iPhone model installed")


def validate(folder, mode):
    lines = (folder / "check.log").read_text().splitlines()
    summary = next(s for s in lines if s.startswith("[OK] FORZERO 2 app exited cleanly:"))
    ride = next(s for s in lines if s.startswith("[RIDE] second="))
    print(ride, summary, sep="\n")
    fields = dict(re.findall(r"\b(\w+)=([^ ]+)", summary))
    expected = dict(map="whut", fsr=mode, fsrActive="1", fsrAlgorithm="fsr31", fsrApplied="fsr31")
    if (fields["driver"].lower() != "metal" or any(fields.get(k) != v for k, v in expected.items())
            or "FORZERO client completed result=0" not in lines):
        raise RuntimeError("Metal FSR 3.1 did not complete in the requested mode")
    if float(re.search(r"metres=([0-9.]+)", ride)[1]) < 1:
        raise RuntimeError("Expected the rider to advance at least one metre")
    size = tuple(map(int, fields["drawable"].split("x")))
    render = size if mode == "custom" else tuple((n * 10 + 7) // 15 for n in size)
    if tuple(map(int, fields["render"].split("x"))) != render:
        raise RuntimeError("Unexpected FSR input resolution")
    previous = None
    for index in (1, 2):
        shot, = folder.glob(f"frame-{index:02}-tick*.bmp")
        bmp = shot.read_bytes()
        if bmp[:2] != b"BM" or struct.unpack_from("<ii", bmp, 18) != size:
            raise RuntimeError(f"Capture dimensions do not match the drawable: {shot}")
        offset = struct.unpack_from("<I", bmp, 10)[0]
        depth = struct.unpack_from("<H", bmp, 28)[0] // 8
        pixels = bmp[offset:]
        if (depth not in (3, 4) or len(pixels) < size[0]*size[1]*depth
                or len(set(pixels[1::depth])) < 8 or pixels == previous):
            raise RuntimeError(f"Blank, truncated or repeated ride capture: {shot}")
        previous = pixels
    # NSLog may be redacted. The client's final state and the dimensions are
    # mandatory even when no provider text is available from unified logging.
    native = "\n".join(p.read_text(errors="replace") for p in folder.glob("*.log") if p.name != "check.log")
    for marker in ("FSR provider 3.1.4,", "FSR 3.1 active:"):
        print(next((line for line in native.splitlines() if marker in line), f"No visible NSLog for {marker}"))


def ride(device, bundle, data, label, mode):
    folder = report / label
    folder.mkdir()
    work = data / "tmp" / label
    work.mkdir(parents=True)
    trace = work / "check.log"
    pid = None
    try:
        launch = sim("launch", "--terminate-running-process", f"--stdout={work}/stdout.log",
                     f"--stderr={work}/stderr.log", device, bundle,
                     "--endurance-seconds=30", "--map=whut", "--no-audio", "--quality=standard",
                     "--fps-limit=30", "--render-scale=100", "--fsr-algorithm=fsr31", "--fsr=" + mode,
                     "--capture-ticks=72,240", f"--capture-dir={work}", f"--save-dir={work}/profiles",
                     env={**os.environ, "SIMCTL_CHILD_FORZERO_TEST_LOG": str(trace)})
        print(label, launch)
        pid = int(launch.rsplit(":", 1)[1])
        # SDL_main returning does not necessarily terminate UIKit.
        deadline = time.monotonic() + 120
        while not (trace.exists() and "FORZERO client completed result=" in trace.read_text(errors="replace")):
            if time.monotonic() >= deadline:
                sim("io", device, "screenshot", folder / "timeout.png", optional=True, timeout=8)
                raise TimeoutError(f"{label} did not report completion")
            time.sleep(1)
    finally:
        sim("terminate", device, bundle, optional=True, timeout=10)
        for file in work.iterdir():
            if file.suffix in (".bmp", ".log") and file.is_file():
                shutil.copyfile(file, folder / file.name)
        if pid:
            sim("spawn", device, "log", "show", "--last", "3m", "--style", "compact",
                "--info", "--debug", "--predicate", f"processIdentifier == {pid}",
                optional=True, timeout=20, output=folder / "simulator.log")
    validate(folder, mode)
    print("PASS", label)


def main():
    info = plistlib.loads((app / "Info.plist").read_bytes())
    if info["DTPlatformName"] != "iphonesimulator":
        raise RuntimeError("Expected an iOS simulator app")
    bundle = info["CFBundleIdentifier"]
    device = create_device()
    try:
        sim("bootstatus", device, "-b", timeout=160)
        with tempfile.TemporaryDirectory(dir=build) as temp:
            copy = Path(temp) / app.name
            run("ditto", app, copy)
            run("codesign", "--force", "--sign", "-", "--timestamp=none", copy)
            sim("install", device, copy, timeout=75)
        data = Path(sim("get_app_container", device, bundle, "data"))
        if not data.is_absolute() or not data.is_dir():
            raise RuntimeError("Missing simulator app data container")
        failures = []
        for label, mode in (("quality", "quality"), ("native-aa", "custom")):
            try:
                ride(device, bundle, data, label, mode)
            except InterruptedError:
                raise
            except Exception:
                failures.append(label)
                (report / (label + "-failure.log")).write_text(traceback.format_exc())
                traceback.print_exc()
        if failures:
            raise RuntimeError(f"Failed FSR checks: {failures}")
    finally:
        try:
            sim("shutdown", device, optional=True, timeout=20)
        finally:
            sim("delete", device)


def cancelled(*_):
    raise InterruptedError("Simulator check cancelled")


signal.signal(signal.SIGTERM, cancelled)
try:
    main()
except BaseException:
    (report / "failure.log").write_text(traceback.format_exc())
    raise
PY
