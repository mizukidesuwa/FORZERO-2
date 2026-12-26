"""Unified orchestrator for FORZERO 2 independent engine-lab (ENGINE-01..04).

Builds and verifies the full toggle matrix serially with identical compiler/flags:
  1. all-off      (no vendor dir required, no candidate libraries)
  2. cgltf-only   (FZ_LAB_CGLTF=ON)
  3. yyjson-only  (FZ_LAB_YYJSON=ON)
  4. imgui-only   (FZ_LAB_IMGUI=ON)
  5. all-on       (all three ON -> runs full diff, bench, GPU screenshots, interactions, audit)
  6. rollback-off (reconfigures all-on build dir back to all OFF and verifies legacy rollback)

Strictly keeps all builds, samples, screenshots, and reports under --evidence-dir.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys
import struct
import zlib

REPO_ROOT = Path(__file__).resolve().parent.parent.parent.parent
LAB_ROOT = Path(__file__).resolve().parent.parent


def run_cmd(cmd: list[str], cwd: Path = REPO_ROOT, log_path: Path | None = None) -> subprocess.CompletedProcess:
    print(f"[RUN] {' '.join(cmd)}", flush=True)
    proc = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True, encoding="utf-8", errors="replace")
    if log_path is not None:
        log_path.parent.mkdir(parents=True, exist_ok=True)
        log_path.write_text(
            f"$ {' '.join(cmd)}\n\n--- STDOUT ---\n{proc.stdout}\n\n--- STDERR ---\n{proc.stderr}\n\n[EXIT {proc.returncode}]\n",
            encoding="utf-8",
        )
    if proc.returncode != 0:
        print(proc.stdout[-2000:], flush=True)
        print(proc.stderr[-2000:], file=sys.stderr, flush=True)
        raise RuntimeError(f"Command failed (exit {proc.returncode}): {' '.join(cmd)}")
    return proc


def bmp_to_png(bmp_path: Path, png_path: Path) -> None:
    """Lossless pure-stdlib BMP (24/32-bit BI_RGB) -> PNG converter so screenshots can be viewed directly."""
    data = bmp_path.read_bytes()
    if data[:2] != b"BM":
        raise ValueError(f"Not a BMP file: {bmp_path}")
    pixel_offset = struct.unpack_from("<I", data, 10)[0]
    width, height = struct.unpack_from("<ii", data, 18)
    bpp = struct.unpack_from("<H", data, 28)[0]
    top_down = height < 0
    abs_h = abs(height)
    stride = ((width * (bpp // 8) + 3) // 4) * 4
    rows = bytearray()
    for y in range(abs_h):
        src_y = y if top_down else (abs_h - 1 - y)
        row_start = pixel_offset + src_y * stride
        rows.append(0)  # filter type 0 (None)
        if bpp == 32:
            row = data[row_start : row_start + width * 4]
            for x in range(width):
                b, g, r = row[x * 4], row[x * 4 + 1], row[x * 4 + 2]
                rows.extend((r, g, b))
        elif bpp == 24:
            row = data[row_start : row_start + width * 3]
            for x in range(width):
                b, g, r = row[x * 3], row[x * 3 + 1], row[x * 3 + 2]
                rows.extend((r, g, b))
        else:
            raise ValueError(f"Unsupported BMP bpp={bpp} in {bmp_path}")

    def chunk(ctype: bytes, payload: bytes) -> bytes:
        return struct.pack(">I", len(payload)) + ctype + payload + struct.pack(">I", zlib.crc32(ctype + payload) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", width, abs_h, 8, 2, 0, 0, 0)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(bytes(rows), 6)) + chunk(b"IEND", b"")
    png_path.parent.mkdir(parents=True, exist_ok=True)
    png_path.write_bytes(png)


def configure_and_build(build_dir: Path, cgltf: bool, yyjson: bool, imgui: bool, vendor_dir: Path | None, log_dir: Path, label: str) -> None:
    cmake = shutil.which("cmake") or "cmake"
    ninja = shutil.which("ninja")
    cmd = [
        cmake, "-S", str(LAB_ROOT), "-B", str(build_dir),
        "-DCMAKE_BUILD_TYPE=Release",
        f"-DFZ_LAB_CGLTF={'ON' if cgltf else 'OFF'}",
        f"-DFZ_LAB_YYJSON={'ON' if yyjson else 'OFF'}",
        f"-DFZ_LAB_IMGUI={'ON' if imgui else 'OFF'}",
    ]
    if ninja:
        cmd.extend(["-G", "Ninja"])
    if vendor_dir is not None:
        cmd.append(f"-DFZ_LAB_VENDOR_DIR={vendor_dir.as_posix()}")
    else:
        cmd.append("-DFZ_LAB_VENDOR_DIR=")
    run_cmd(cmd, log_path=log_dir / f"{label}-configure.log")
    run_cmd([cmake, "--build", str(build_dir), "--parallel", "8"], log_path=log_dir / f"{label}-build.log")


def run_engine02_captures(panel_exe: Path, shots_dir: Path, reports_dir: Path, log_dir: Path) -> dict:
    crossing_log = REPO_ROOT / "build/acceptance/lead-2a-1798167690181/gdut-crossing_retry/run.log"
    cutleft_log = REPO_ROOT / "build/acceptance/lead-2a-1798167690181/gdut-cut-left/run.log"
    captures = []
    specs = [
        ("crossing_tick2798", crossing_log, "rider/bike#41", 2798, None),
        ("crossing_tick2808_recovery", crossing_log, "rider/bike#41", 2808, None),
        ("cutleft_tick2078_exit", cutleft_log, "ALL", 2078, None),
        ("cutleft_interactive_resized", cutleft_log, "rider/shuttle#99", 1657, reports_dir / "engine02_interactions.json"),
    ]
    for stem, log_file, pair, tick, verify_json in specs:
        bmp = shots_dir / f"{stem}.bmp"
        png = shots_dir / f"{stem}.png"
        cmd = [
            str(panel_exe),
            "--log", str(log_file),
            "--select-pair", pair,
            "--seek-tick", str(tick),
            "--screenshot", str(bmp),
            "--exit-after-frames", "24" if verify_json else "6",
        ]
        if verify_json:
            cmd.extend(["--verify-interactions", str(verify_json)])
        run_cmd(cmd, log_path=log_dir / f"engine02-{stem}.log")
        bmp_to_png(bmp, png)
        captures.append({"name": stem, "bmp": str(bmp), "png": str(png), "log": str(log_file), "pair": pair, "tick": tick})
    inter = json.loads((reports_dir / "engine02_interactions.json").read_text(encoding="utf-8"))
    return {"captures": captures, "interactions": inter}


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--evidence-dir", type=Path, required=True)
    parser.add_argument("--task", choices=["all", "matrix", "engine01", "engine02", "engine03", "engine04"], default="all")
    parser.add_argument("--offline", action="store_true")
    args = parser.parse_args()

    ev = args.evidence_dir.resolve()
    cache_dir = ev / "cache"
    builds_dir = ev / "builds"
    samples_dir = ev / "samples"
    reports_dir = ev / "reports"
    shots_dir = ev / "screenshots"
    logs_dir = ev / "logs"
    for d in (builds_dir, samples_dir, reports_dir, shots_dir, logs_dir):
        d.mkdir(parents=True, exist_ok=True)

    # Always verify cache offline (no hidden downloads).
    prep_cmd = [sys.executable, "-B", "-X", "utf8", str(LAB_ROOT / "scripts/prepare_deps.py"), "--cache-dir", str(cache_dir), "--offline"]
    run_cmd(prep_cmd, log_path=logs_dir / "prepare-offline-check.log")

    matrix_results = {}

    def verify_state(label: str, cgltf: bool, yyjson: bool, imgui: bool, full: bool = False) -> Path:
        bdir = builds_dir / label
        configure_and_build(bdir, cgltf, yyjson, imgui, cache_dir if (cgltf or yyjson or imgui) else None, logs_dir, label)

        glb_exe = bdir / "forzero_lab_glb_diff.exe"
        json_exe = bdir / "forzero_lab_json_diff.exe"
        diag_test_exe = bdir / "forzero_lab_diag_test.exe"
        panel_exe = bdir / "forzero_lab_diag_panel.exe"

        if imgui != panel_exe.is_file():
            raise RuntimeError(f"[{label}] Expected panel_exe exists={imgui}, got {panel_exe.is_file()}")

        glb_cmd = [str(glb_exe), "--repo-root", str(REPO_ROOT), "--samples-dir", str(samples_dir / "glb")]
        json_cmd = [str(json_exe), "--repo-root", str(REPO_ROOT), "--samples-dir", str(samples_dir / "json")]
        if full:
            glb_cmd.extend(["--report", str(reports_dir / "engine01_report.json"), "--warmup", "5", "--rounds", "50"])
            json_cmd.extend(["--report", str(reports_dir / "engine03_report.json"), "--warmup", "5", "--rounds-large", "30", "--rounds-small", "80"])
        else:
            glb_cmd.extend(["--warmup", "1", "--rounds", "3"])
            json_cmd.extend(["--warmup", "1", "--rounds-large", "3", "--rounds-small", "5"])

        p_glb = run_cmd(glb_cmd, log_path=logs_dir / f"{label}-glb.log")
        p_json = run_cmd(json_cmd, log_path=logs_dir / f"{label}-json.log")
        p_diag = run_cmd([str(diag_test_exe), str(REPO_ROOT)], log_path=logs_dir / f"{label}-diag-test.log")

        # Extract final [STATS] lines as direct proof of active backends & call counts
        glb_stats = next((ln for ln in p_glb.stdout.splitlines() if ln.startswith("[STATS]")), "")
        json_stats = next((ln for ln in p_json.stdout.splitlines() if ln.startswith("[STATS]")), "")
        diag_out = next((ln for ln in p_diag.stdout.splitlines() if ln.startswith("[PASS]")), "")

        if "production_backend=production_cgltf" not in glb_stats:
            raise RuntimeError(f"[{label}] Expected production_cgltf active in {glb_stats}")
        if yyjson and "backend_default=yyjson" not in json_stats:
            raise RuntimeError(f"[{label}] Expected yyjson active in {json_stats}")
        if not yyjson and "backend_default=legacy" not in json_stats:
            raise RuntimeError(f"[{label}] Expected legacy JSON active in {json_stats}")

        matrix_results[label] = {
            "flags": {"FZ_LAB_CGLTF": cgltf, "FZ_LAB_YYJSON": yyjson, "FZ_LAB_IMGUI": imgui},
            "panel_built": panel_exe.is_file(),
            "glb_stats": glb_stats,
            "json_stats": json_stats,
            "diag_test": diag_out,
        }
        print(f"[MATRIX OK] {label}: {glb_stats} | {json_stats}", flush=True)
        return bdir

    e02_result = None
    if args.task in ("all", "matrix"):
        verify_state("all-off", False, False, False, full=False)
        verify_state("cgltf-only", True, False, False, full=False)
        verify_state("yyjson-only", False, True, False, full=False)
        b_imgui = verify_state("imgui-only", False, False, True, full=False)
        run_cmd([
            str(b_imgui / "forzero_lab_diag_panel.exe"),
            "--log", str(REPO_ROOT / "build/acceptance/lead-2a-1798167690181/gdut-crossing_retry/run.log"),
            "--select-pair", "rider/bike#41",
            "--seek-tick", "2798",
            "--exit-after-frames", "4",
        ], log_path=logs_dir / "imgui-only-smoke.log")

        b_all = verify_state("all-on", True, True, True, full=True)
        e02_result = run_engine02_captures(b_all / "forzero_lab_diag_panel.exe", shots_dir, reports_dir, logs_dir)

        # Rollback test: reconfigure the exact all-on build dir back to all OFF (unset vendor dir)
        configure_and_build(b_all, False, False, False, None, logs_dir, "rollback-off")
        p_glb_rb = run_cmd([str(b_all / "forzero_lab_glb_diff.exe"), "--repo-root", str(REPO_ROOT), "--samples-dir", str(samples_dir / "glb"), "--warmup", "1", "--rounds", "2"], log_path=logs_dir / "rollback-off-glb.log")
        p_json_rb = run_cmd([str(b_all / "forzero_lab_json_diff.exe"), "--repo-root", str(REPO_ROOT), "--samples-dir", str(samples_dir / "json"), "--warmup", "1", "--rounds-large", "2", "--rounds-small", "3"], log_path=logs_dir / "rollback-off-json.log")
        glb_rb = next((ln for ln in p_glb_rb.stdout.splitlines() if ln.startswith("[STATS]")), "")
        json_rb = next((ln for ln in p_json_rb.stdout.splitlines() if ln.startswith("[STATS]")), "")
        if "production_backend=production_cgltf" not in glb_rb or "backend_default=legacy" not in json_rb:
            raise RuntimeError(f"Rollback check failed: {glb_rb} | {json_rb}")
        matrix_results["rollback-off"] = {
            "flags": {"FZ_LAB_CGLTF": False, "FZ_LAB_YYJSON": False, "FZ_LAB_IMGUI": False},
            "glb_stats": glb_rb,
            "json_stats": json_rb,
            "note": "Reconfigured all-on build dir back to all OFF; production GLB stays on cgltf v1.15 while JSON reverts to legacy",
        }
        print(f"[MATRIX OK] rollback-off: {glb_rb} | {json_rb}", flush=True)

    elif args.task == "engine01":
        b = builds_dir / "all-on"
        configure_and_build(b, True, False, False, cache_dir, logs_dir, "single-engine01")
        run_cmd([str(b / "forzero_lab_glb_diff.exe"), "--repo-root", str(REPO_ROOT), "--samples-dir", str(samples_dir / "glb"), "--report", str(reports_dir / "engine01_report.json")], log_path=logs_dir / "single-engine01.log")
    elif args.task == "engine02":
        b = builds_dir / "imgui-only"
        configure_and_build(b, False, False, True, cache_dir, logs_dir, "single-engine02")
        e02_result = run_engine02_captures(b / "forzero_lab_diag_panel.exe", shots_dir, reports_dir, logs_dir)
    elif args.task == "engine03":
        b = builds_dir / "all-on"
        configure_and_build(b, False, True, False, cache_dir, logs_dir, "single-engine03")
        run_cmd([str(b / "forzero_lab_json_diff.exe"), "--repo-root", str(REPO_ROOT), "--samples-dir", str(samples_dir / "json"), "--report", str(reports_dir / "engine03_report.json")], log_path=logs_dir / "single-engine03.log")

    if args.task in ("all", "engine04"):
        run_cmd([
            sys.executable, "-B", "-X", "utf8", str(LAB_ROOT / "scripts/audit_deps.py"),
            "--repo-root", str(REPO_ROOT),
            "--vendor-manifest", str(cache_dir / "manifest.json"),
            "--out-json", str(reports_dir / "ENGINE-04-dependency-inventory.json"),
            "--out-md", str(reports_dir / "ENGINE-04-dependency-inventory.md"),
        ], log_path=logs_dir / "engine04-audit.log")

    summary = {
        "evidence_dir": str(ev),
        "task": args.task,
        "matrix": matrix_results,
        "engine02": e02_result,
    }
    summary_path = reports_dir / "summary.json"
    summary_path.write_text(json.dumps(summary, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"[DONE] Wrote {summary_path}", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
