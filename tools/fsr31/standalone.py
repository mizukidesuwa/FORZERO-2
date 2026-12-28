"""Build the opt-in GPU extension outside the game and run its headless tests.

Run the private SDL build and tools/fsr31/prepare.py first. No client, game
shader directory or data archive is used by these examples.
"""
from datetime import datetime, timedelta, timezone
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import sys
from tempfile import TemporaryDirectory

from prepare import DLL, FILES, HERE, SDK, WORK

sys.path.insert(0, str(HERE.parents[1] / "scripts"))
from engine_kit import ROOT, run
from storage_policy import is_local, write_keep


TESTS = {
    "gpu_upload", "gpu_indexed_draw", "gpu_shadow", "gpu_reflection", "gpu_dynamic",
    "gpu_motion", "gpu_first_frame", "gpu_surface", "gpu_caster", "gpu_light_field",
    "gpu_post", "gpu_velocity", "gpu_object_velocity", "gpu_fsr31",
}


def main():
    sdl = WORK / "fsr31-interop/out/SDL3.dll"
    source = ROOT / "src/gpu"
    adapter = ROOT / "src/fsr31"
    for path in (sdl, SDK, source, adapter, *source.rglob("*"), *adapter.rglob("*"), *SDK.rglob("*")):
        if not is_local(path) or not path.exists():
            raise ValueError(f"Missing or non-local GPU dependency: {path}")
    for name, digest in FILES.items():
        if hashlib.sha256((SDK / name).read_bytes()).hexdigest() != digest:
            raise ValueError(f"Unexpected AMD file: {name}")
    if (SDK / "forzero_vk.h").read_bytes() != (HERE / "interop/forzero_vk.h").read_bytes():
        raise ValueError("Stale bridge header. Run tools/fsr31/prepare.py")
    now = datetime.now(timezone.utc)
    report = WORK / "fsr31-objects" / f"standalone-{now:%Y%m%d-%H%M%S-%f}"
    if not is_local(report):
        raise ValueError("A local report path is required")
    report.mkdir(parents=True)
    write_keep(report, reason="Standalone GPU and FSR 3.1 verification logs",
               expires=(now + timedelta(days=30)).date())
    print(report, flush=True)
    env = os.environ.copy()
    for key in ("CPATH", "CPLUS_INCLUDE_PATH", "C_INCLUDE_PATH"):
        env.pop(key, None)
    with TemporaryDirectory(prefix="forzero-fsr31-") as tmp:
        base = Path(tmp).resolve()
        if base.is_relative_to(ROOT):
            raise ValueError("The temporary project must be outside the checkout")
        project = base / "gpu"
        build = base / "out"
        try:
            shutil.copytree(source, project)
            shutil.copytree(adapter, base / "fsr31")
            run(["cmake", "-S", str(project), "-B", str(build), "-G", "Ninja",
                 "-DCMAKE_BUILD_TYPE=Release", "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON",
                 "-DFORZERO_FSR31_DIR=" + SDK.as_posix()], base, report, "configure", env)
            run(["cmake", "--build", str(build), "--parallel", "4"], base, report, "build", env)
            for entry in json.loads((build / "compile_commands.json").read_bytes()):
                unit = (Path(entry["directory"]) / entry["file"]).resolve()
                if not any(unit.is_relative_to(folder) for folder in (project, base / "fsr31")):
                    raise ValueError(f"Unexpected source: {entry['file']}")
            for library in (sdl, SDK / DLL):
                shutil.copyfile(library, build / library.name)
            log = run(["ctest", "--test-dir", str(build), "--no-tests=error", "-V"],
                      base, report, "tests", env)
            passed = re.findall(rb"(?m)^\s*\d+/\d+ Test\s+#\d+: (gpu_\w+)\s+\.+\s+Passed\b", log)
            names = {name.decode("ascii") for name in passed}
            if len(passed) != len(TESTS) or names != TESTS:
                raise RuntimeError(f"Unexpected tests: missing {TESTS - names}, extra {names - TESTS}")
            print(f"Standalone GPU: {len(passed)} passed", flush=True)
        except Exception:
            shutil.copytree(base, report / "failed", symlinks=True)
            raise


if __name__ == "__main__":
    main()
