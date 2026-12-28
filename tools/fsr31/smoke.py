"""Check the Windows FSR client, or measure interpolated frames against native midpoints."""
import argparse
from datetime import datetime, timezone
import json
from pathlib import Path
import re
import shutil
from statistics import mean
import subprocess
import sys
from tempfile import TemporaryDirectory

from PIL import Image, ImageChops, ImageStat

from prepare import HERE, WORK

ROOT = HERE.parents[1]
sys.path.insert(0, str(ROOT/"scripts"))
from compare_frames import motion
from measure_performance import shader_digest
from runtime_content import digest
from verify_transfer_cut import scene

APP = WORK/"fsr31/app"
EXE = "FORZERO 2.exe"


TURN_TICKS = (598, 600, 602, 604, 606)


def run(folder, build, option, request, preview=None, *, generation=False, turn=False,
        midpoint=False, site="yuehai", vehicle="bike", shaders=None):
    folder.mkdir()
    args = [build/EXE, "--headless", "--no-audio",
            "--fsr-algorithm="+("fsr31" if request else "fsr1"), "--render-scale=100",
            "--frame-generation" if generation else "--no-frame-generation",
            "--fsr="+option, "--capture-dir="+folder.as_posix(),
            "--shader-dir="+(shaders or APP/"shaders").as_posix(), "--script-inputs=tools/render/ride.jsonl",
            "--trace-camera", "--save-dir="+(folder/"profile").as_posix(),
            "--preview-map="+preview.as_posix() if preview else "--map="+site]
    if turn:
        ticks = [t-int(midpoint) for t in TURN_TICKS]
        if midpoint:
            args.append("--script-midpoints")
        args.extend(("--camera=third", "--quality=ultra", "--width=1280", "--height=720",
                     "--capture-ticks="+",".join(map(str, ticks)), "--exit-after-frames=310",
                     "--vehicle="+vehicle, "--perf-frames",
                     "--traffic-density=3", "--time=12:00", "--weather=day"))
    else:
        args.extend(("--camera=first", "--quality=clear", "--width=960", "--height=540",
                     "--capture-ticks=30,60", "--exit-after-ticks=60"))
    (folder/"command.json").write_text(json.dumps(list(map(str, args)), indent=2), encoding="utf8")
    log = folder/"client.log"
    with log.open("xb") as stream:
        p = subprocess.run(args, cwd=ROOT, stdout=stream, stderr=subprocess.STDOUT,
                           timeout=120, creationflags=subprocess.CREATE_NO_WINDOW)
    text = log.read_text(encoding="utf8", errors="replace")
    expect = request and option != "off" and build == APP
    generated = generation and build == APP
    count = re.search(r"\bgeneratedFrames=(\d+)", text)
    if (p.returncode or not count or (int(count[1]) > 0) != generated
            or ("frameGeneration=1" in text) != generated
            or ("FSR frame generation active:" in text) != generated or "app exited cleanly:" not in text or "present=offscreen" not in text
            or ("FSR 3.1 active" in text) != expect
            or ("fsrActive=1" in text) != (expect or option not in ("off", "custom"))
            or (expect and option=="custom" and "FSR 3.1 active: 960x540 -> 960x540" not in text)
            or (build != APP and "Missing Vulkan FidelityFX runtime" not in text)
            or (preview and "[PREVIEW]" not in text)):
        raise RuntimeError(f"Unexpected result in {log}\n{text[-1000:]}")
    frames = sorted(folder.glob("frame-*.bmp"))
    if turn:
        if expect and "previous body=1, shadow motion=1" not in text:
            raise RuntimeError(f"Missing pose history or shadow pass in {log}")
        trace = (folder/"motion.jsonl").read_text(encoding="utf8").splitlines()
        if ([json.loads(line)["tick"] for line in trace] != list(range(2-int(midpoint), 621, 2)) or
                [p.name for p in frames] != [f"frame-{i:02}-tick{t}.bmp" for i, t in enumerate(ticks, 1)]):
            raise RuntimeError(f"Incorrect capture phase or incomplete motion in {log}")
    if len(frames) != (len(TURN_TICKS) if turn else 2) or any(f.stat().st_size < 960*540 for f in frames):
        raise RuntimeError(f"Incomplete captures in {folder}")
    extra = sorted(folder.glob("fg-frame-*.bmp"))
    if len(extra) != (len(frames) if generated else 0):
        raise RuntimeError(f"Unexpected intermediate captures in {folder}")
    for a, b in zip(frames, extra):
        real, middle = a.read_bytes(), b.read_bytes()
        if b.name != "fg-"+a.name or len(real) != len(middle) or real == middle or len(set(middle[128::4])) < 8:
            raise ValueError(f"Invalid interpolated image {b}")
    return [f.read_bytes() for f in frames]


def compare_midpoints(folder, site, vehicle, reference, candidate):
    # Fixed 1280x720 crops describe the capture, not renderer heuristics.
    regions = {"lower_center": (495, 410, 825, 680), "background": (25, 10, 1255, 385),
               "rear": (583, 559, 659, 631), "shadow": (590, 522, 755, 634), "rider": (592, 422, 651, 528)}
    results = {}
    for label, shaders in (("baseline", reference), ("candidate", candidate)):
        if label == "baseline" and shaders is None:
            continue
        run(folder/label, APP, "quality", True, generation=True, turn=True, site=site,
            vehicle=vehicle, shaders=shaders)
        if label == "candidate" and reference and any(r["changed"] for r in motion(folder/"baseline", folder/label)):
            raise RuntimeError(f"Different trajectories in {folder}")
        errors = {name: [] for name in regions}
        for i, t in enumerate(TURN_TICKS, 1):
            with Image.open(folder/"native"/f"frame-{i:02}-tick{t-1}.bmp") as native, \
                 Image.open(folder/label/f"fg-frame-{i:02}-tick{t}.bmp") as middle:
                if native.size != (1280, 720) or middle.size != native.size:
                    raise RuntimeError(f"Wrong resolution in {folder}")
                delta = ImageChops.difference(native.convert("RGB"), middle.convert("RGB"))
                for key, box in regions.items():
                    errors[key].append(mean(ImageStat.Stat(delta.crop(box)).mean))
        results[label] = {k: {"mean": mean(v), "frames": v} for k, v in errors.items()}
        print(folder.name, label, {k: round(mean(v), 4) for k, v in errors.items()}, flush=True)
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--midpoints", action="store_true", help="Measure interpolation against odd-tick native captures")
    parser.add_argument("--reference-shaders", type=Path, help="Optional previous compatible SPIR-V directory")
    parser.add_argument("--shaders", type=Path, help="Candidate SPIR-V directory for midpoint comparison")
    args = parser.parse_args()
    if (args.reference_shaders or args.shaders) and not args.midpoints:
        parser.error("Shader overrides apply to --midpoints only")
    out = WORK/"fsr31-ride"/datetime.now(timezone.utc).strftime("smoke-%Y%m%d-%H%M%S-%f")
    out.mkdir(parents=True)
    print(out, flush=True)
    if args.midpoints:
        results = {"client_sha256": digest(APP/EXE), "native_sha256": shader_digest(APP/"shaders"),
                   "candidate_sha256": shader_digest(args.shaders or APP/"shaders"),
                   "baseline_sha256": shader_digest(args.reference_shaders) if args.reference_shaders else None}
        for site, vehicle in (("yuehai", "bike"), ("whut", "bike"), ("tai-tam-tuk", "trail")):
            folder = out/f"{site}-{vehicle}"
            folder.mkdir()
            run(folder/"native", APP, "off", False, turn=True, midpoint=True, site=site, vehicle=vehicle)
            results[folder.name] = compare_midpoints(folder, site, vehicle, args.reference_shaders, args.shaders)
        (out/"midpoints.json").write_text(json.dumps(results, indent=2), encoding="utf8")
        return
    with TemporaryDirectory(prefix="no-sdk-", dir=out) as tmp:
        isolated = Path(tmp)
        for name in (EXE, "SDL3.dll"):
            shutil.copy2(APP/name, isolated/name)
        for label, option, path in (("disabled", "off", APP), ("missing", "quality", isolated),
                                    ("missing-native", "custom", isolated)):
            baseline = run(out/(label+"-baseline"), APP, option, False)
            actual = run(out/label, path, option, True, generation=path != APP)
            if actual != baseline:
                raise ValueError(f"Changed output for {label}")
    run(out/"native-aa", APP, "custom", True)
    source = out/"street.json"
    original = scene()
    source.write_bytes(original)
    for mode in ("fsr1", "fsr31"):
        run(out/mode, APP, "balanced", mode == "fsr31", source)
        if source.read_bytes() != original:
            raise ValueError("Preview changed player source")
    for label, option, request, preview in (("fg-native", "off", False, None),
            ("fg-aa", "custom", True, None), ("fg-fsr1", "balanced", False, source),
            ("fg-fsr31", "balanced", True, source)):
        actual = run(out/label, APP, option, request, preview, generation=True)
        if preview and (source.read_bytes() != original or
                        any(row["changed"] for row in motion(out/label[3:], out/label))):
            raise ValueError(f"Frame generation changed player map or trajectory: {label}")
    rows = motion(out/"fsr1", out/"fsr31")
    if not rows or any(row["changed"] for row in rows):
        raise ValueError("Player map trajectory changed")
    real = run(out/"turn", APP, "quality", True, turn=True)
    generated = run(out/"fg-turn", APP, "quality", True, generation=True, turn=True)
    if real != generated or any(row["changed"] for row in motion(out/"turn", out/"fg-turn")):
        raise ValueError("Frame generation changed real frames or motion during the turn")
    print("PASS disabled, missing DLL, native AA, player map, first person and third-person turn with frame generation")


if __name__ == "__main__":
    main()
