"""Shared stdlib-only helpers for tools/whut-art-lab/shadow-study."""
from __future__ import annotations

import csv
import json
import statistics
import subprocess
import sys
from collections.abc import Callable
from pathlib import Path

_LAB_DIR = str(Path(__file__).resolve().parents[1])
if _LAB_DIR not in sys.path:
    sys.path.insert(0, _LAB_DIR)
from lab_common import make_unique_out_dir_under  # noqa: E402


def percentile(xs: list[float], p: float) -> float:
    xs = sorted(xs)
    idx = p * (len(xs) - 1)
    a = int(idx)
    return xs[a] + (xs[min(len(xs) - 1, a + 1)] - xs[a]) * (idx - a)


def create_study_out_dir(preview_root: Path, prefix: str) -> Path:
    out_dir = make_unique_out_dir_under(preview_root, prefix)
    out_dir.mkdir(parents=True, exist_ok=False)
    return out_dir


def build_client_cmd(
    exe: Path,
    v_dir: Path,
    run_dir: Path,
    save_dir: Path,
    start: str,
    inp: Path,
    exit_ticks: int,
    capture_ticks: list[int] | None = None,
    *,
    sky: str = "clear",
    time_str: str = "12:00",
    weather: str | None = None,
    perf: bool = False,
    profile_gpu: str = "off",
) -> list[str]:
    cmd = [
        str(exe), "--no-audio",
        "--width=1280", "--height=720",
        "--quality=clear", "--render-scale=100",
        "--present-mode=immediate",
        "--map=whut",
        "--trace-camera",
        "--script-mode=standard",
        f"--script-start={start}",
        f"--script-inputs={inp}",
        f"--save-dir={save_dir}",
        f"--capture-dir={run_dir}",
        f"--sky={sky}", f"--time={time_str}",
        "--camera=third",
        f"--exit-after-ticks={exit_ticks}",
        f"--mesh={v_dir / 'scene.fzmb'}",
        f"--world={v_dir / 'world.fzwq'}",
    ]
    if weather:
        cmd.append(f"--weather={weather}")
    if capture_ticks:
        cmd.append("--capture-ticks=" + ",".join(map(str, capture_ticks)))
    if perf:
        cmd.extend(["--perf-frames", "--warmup-frames=60"])
    if profile_gpu != "off":
        cmd.append(f"--profile-gpu={profile_gpu}")
    return cmd


def execute_client_run(
    exe: Path,
    root: Path,
    v_dir: Path,
    run_dir: Path,
    start: str,
    inp: Path,
    exit_ticks: int,
    capture_ticks: list[int] | None = None,
    *,
    sky: str = "clear",
    time_str: str = "12:00",
    weather: str | None = None,
    perf: bool = False,
    profile_gpu: str = "off",
    log_banner: str,
    error_prefix: str,
    check_overlap_fn: Callable[[], list[str]],
) -> tuple[str, Path, list[str]]:
    run_dir.mkdir(parents=True, exist_ok=False)
    save_dir = run_dir / "save"
    save_dir.mkdir(parents=True, exist_ok=False)
    overlap = check_overlap_fn()
    cmd = build_client_cmd(
        exe, v_dir, run_dir, save_dir, start, inp, exit_ticks, capture_ticks,
        sky=sky, time_str=time_str, weather=weather, perf=perf, profile_gpu=profile_gpu,
    )
    (run_dir / "cmd.json").write_text(json.dumps(cmd, indent=2) + "\n", encoding="utf8")
    log_path = run_dir / "run.log"
    print(f"{log_banner} (pre_overlap={bool(overlap)})", flush=True)
    with log_path.open("wb") as lf:
        res = subprocess.run(
            cmd, cwd=root, stdout=lf, stderr=subprocess.STDOUT, timeout=240,
            creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0),
        )
    text = log_path.read_text(encoding="utf8", errors="replace")
    if res.returncode != 0 or "app exited cleanly" not in text:
        raise RuntimeError(f"{error_prefix}: {log_path}")
    return text, log_path, overlap


def parse_perf_split(
    text: str,
    log_path: Path,
    *,
    include_minmax: bool = False,
    allow_empty_update: bool = False,
) -> dict:
    lines = text.splitlines()
    hdr = next(l.split()[1].split(",") for l in lines if l.startswith("[FIELDS] "))
    rows = [dict(zip(hdr, next(csv.reader([l[8:]])))) for l in lines if l.startswith("[FRAME] ")]
    samples = rows[60:]
    assert len(samples) == 485, f"Expected 485 samples, got {len(samples)}"

    sh_tris = [int(r["shadow_tris"]) for r in samples]
    mn_tris = [int(r["main_tris"]) for r in samples]
    sh_draws = [int(r["shadow_draws"]) for r in samples]
    mn_draws = [int(r["main_draws"]) for r in samples]
    intervals = [float(r["interval"]) for r in samples]
    med_sh = statistics.median(sh_tris)
    upd_idx = [i for i, v in enumerate(sh_tris) if v > med_sh * 1.5]
    nrm_idx = [i for i in range(len(samples)) if i not in upd_idx]

    by_tick = {
        int(r["tick"]): {
            "shadow_tris": int(r["shadow_tris"]),
            "main_tris": int(r["main_tris"]),
            "shadow_draws": int(r["shadow_draws"]),
        }
        for r in samples
    }

    overall = {
        "main_tris": round(statistics.mean(mn_tris), 1),
        "shadow_tris": round(statistics.mean(sh_tris), 1),
        "main_draws": round(statistics.mean(mn_draws), 2),
        "shadow_draws": round(statistics.mean(sh_draws), 2),
    }
    normal = {
        "shadow_tris": round(statistics.mean(sh_tris[i] for i in nrm_idx), 1),
        "shadow_draws": round(statistics.mean(sh_draws[i] for i in nrm_idx), 2),
    }
    if include_minmax:
        normal["shadow_tris_min"] = min(sh_tris[i] for i in nrm_idx)
        normal["shadow_tris_max"] = max(sh_tris[i] for i in nrm_idx)

    if allow_empty_update and not upd_idx:
        update = {
            "shadow_tris": None,
            "shadow_draws": None,
        }
        if include_minmax:
            update["shadow_tris_min"] = None
            update["shadow_tris_max"] = None
        update["ticks"] = []
    else:
        update = {
            "shadow_tris": round(statistics.mean(sh_tris[i] for i in upd_idx), 1),
            "shadow_draws": round(statistics.mean(sh_draws[i] for i in upd_idx), 2),
        }
        if include_minmax:
            update["shadow_tris_min"] = min(sh_tris[i] for i in upd_idx)
            update["shadow_tris_max"] = max(sh_tris[i] for i in upd_idx)
        update["ticks"] = [int(samples[i]["tick"]) for i in upd_idx]

    interval_ms = {
        "p50": round(percentile(intervals, 0.50), 3),
        "p95": round(percentile(intervals, 0.95), 3),
        "p99": round(percentile(intervals, 0.99), 3),
        "mean": round(statistics.mean(intervals), 3),
    }

    if include_minmax:
        return {
            "log_path": str(log_path),
            "frames": len(samples),
            "update_count": len(upd_idx),
            "normal_count": len(nrm_idx),
            "overall": overall,
            "normal": normal,
            "update": update,
            "tick_718": by_tick.get(718),
            "tick_228": by_tick.get(228),
            "interval_ms": interval_ms,
        }
    return {
        "log_path": str(log_path),
        "overall": overall,
        "normal_count": len(nrm_idx),
        "normal": normal,
        "update_count": len(upd_idx),
        "update": update,
        "tick_718": by_tick.get(718),
        "tick_228": by_tick.get(228),
        "interval_ms": interval_ms,
    }
