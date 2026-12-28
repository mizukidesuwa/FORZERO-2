"""Check off, missing-runtime fallback and a player map using the real client."""
from datetime import datetime, timezone
from pathlib import Path
import re
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory

from prepare import HERE, WORK

ROOT = HERE.parents[1]
sys.path.insert(0, str(ROOT/"scripts"))
from compare_frames import motion
from verify_transfer_cut import scene

APP = WORK/"fsr31/app"
EXE = "FORZERO 2.exe"


def run(folder, build, option, request, preview=None, *, generation=False):
    folder.mkdir()
    args = [build/EXE, "--headless", "--no-audio", "--quality=clear",
            "--fsr-algorithm="+("fsr31" if request else "fsr1"), "--render-scale=100",
            "--frame-generation" if generation else "--no-frame-generation",
            "--fsr="+option, "--camera=first", "--width=960", "--height=540",
            "--capture-dir="+folder.as_posix(), "--capture-ticks=30,60", "--exit-after-ticks=60",
            "--shader-dir="+(APP/"shaders").as_posix(), "--script-inputs=tools/render/ride.jsonl",
            "--trace-camera", "--save-dir="+(folder/"profile").as_posix(),
            "--preview-map="+preview.as_posix() if preview else "--map=yuehai"]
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
    if len(frames) != 2 or any(f.stat().st_size < 960*540 for f in frames):
        raise RuntimeError(f"Incomplete captures in {folder}")
    extra = sorted(folder.glob("fg-frame-*.bmp"))
    if len(extra) != (len(frames) if generated else 0):
        raise RuntimeError(f"Unexpected intermediate captures in {folder}")
    for a, b in zip(frames, extra):
        real, middle = a.read_bytes(), b.read_bytes()
        if len(real) != len(middle) or real == middle or len(set(middle[128::4])) < 8:
            raise ValueError(f"Invalid interpolated image {b}")
    return [f.read_bytes() for f in frames]


def main():
    out = WORK/"fsr31-ride"/datetime.now(timezone.utc).strftime("smoke-%Y%m%d-%H%M%S-%f")
    out.mkdir(parents=True)
    print(out, flush=True)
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
    print("PASS disabled, missing DLL, native AA, player map and first-person motion with and without frame generation")


if __name__ == "__main__":
    main()
