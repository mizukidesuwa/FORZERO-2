"""Pure-function differential unit tests for tools/whut-art-lab/shadow-study/shadow_common.py (DEDUP-006)."""
from __future__ import annotations

import csv
import json
import os
import shutil
import statistics
import sys
import tempfile
import unittest
from pathlib import Path

STUDY_DIR = Path(__file__).resolve().parent
LAB_DIR = STUDY_DIR.parent
REPO_ROOT = LAB_DIR.parents[1]
SCRATCH_BASE = REPO_ROOT / "build" / "scratch" / "test-whut-shadow-common"
if str(STUDY_DIR) not in sys.path:
    sys.path.insert(0, str(STUDY_DIR))

import shadow_common as sc  # noqa: E402


def _make_synthetic_perf_log(*, include_spikes: bool = True, include_718: bool = True, count: int = 545) -> str:
    lines = ["[FIELDS] tick,shadow_tris,main_tris,shadow_draws,main_draws,interval"]
    for idx in range(count):
        tick = 118 + idx if include_718 else 1000 + idx
        if include_spikes and idx in (110, 250, 600 % max(1, count)):
            sh_tris = 4500
            sh_draws = 18
        else:
            sh_tris = 1000 + (idx % 7) * 10
            sh_draws = 6
        mn_tris = 25000 + (idx % 5) * 100
        mn_draws = 42 + (idx % 3)
        interval = round(7.5 + (idx % 19) * 0.25, 3)
        lines.append(f"[FRAME] {tick},{sh_tris},{mn_tris},{sh_draws},{mn_draws},{interval}")
    return "\n".join(lines) + "\n"


# Verbatim pre-refactor parsing logic from run_ablation.py
def _orig_ablation_parse(text: str, log_path: Path, overlap_before: list[str]) -> dict:
    lines = text.splitlines()
    hdr = next(l.split()[1].split(",") for l in lines if l.startswith("[FIELDS] "))
    rows = []
    for l in lines:
        if l.startswith("[FRAME] "):
            vals = next(csv.reader([l[8:]]))
            rows.append(dict(zip(hdr, vals)))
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

    def q(xs, p):
        xs = sorted(xs)
        idx = p * (len(xs) - 1)
        a = int(idx)
        return xs[a] + (xs[min(len(xs) - 1, a + 1)] - xs[a]) * (idx - a)

    by_tick = {int(r["tick"]): {"shadow_tris": int(r["shadow_tris"]), "main_tris": int(r["main_tris"]), "shadow_draws": int(r["shadow_draws"])} for r in samples}
    return {
        "log_path": str(log_path),
        "overlap_before": overlap_before,
        "frames": len(samples),
        "update_count": len(upd_idx),
        "normal_count": len(nrm_idx),
        "overall": {
            "main_tris": round(statistics.mean(mn_tris), 1),
            "shadow_tris": round(statistics.mean(sh_tris), 1),
            "main_draws": round(statistics.mean(mn_draws), 2),
            "shadow_draws": round(statistics.mean(sh_draws), 2),
        },
        "normal": {
            "shadow_tris": round(statistics.mean(sh_tris[i] for i in nrm_idx), 1),
            "shadow_draws": round(statistics.mean(sh_draws[i] for i in nrm_idx), 2),
            "shadow_tris_min": min(sh_tris[i] for i in nrm_idx),
            "shadow_tris_max": max(sh_tris[i] for i in nrm_idx),
        },
        "update": {
            "shadow_tris": round(statistics.mean(sh_tris[i] for i in upd_idx), 1) if upd_idx else None,
            "shadow_draws": round(statistics.mean(sh_draws[i] for i in upd_idx), 2) if upd_idx else None,
            "shadow_tris_min": min(sh_tris[i] for i in upd_idx) if upd_idx else None,
            "shadow_tris_max": max(sh_tris[i] for i in upd_idx) if upd_idx else None,
            "ticks": [int(samples[i]["tick"]) for i in upd_idx],
        },
        "tick_718": by_tick.get(718),
        "tick_228": by_tick.get(228),
        "interval_ms": {
            "p50": round(q(intervals, 0.50), 3),
            "p95": round(q(intervals, 0.95), 3),
            "p99": round(q(intervals, 0.99), 3),
            "mean": round(statistics.mean(intervals), 3),
        },
    }


# Verbatim pre-refactor parsing logic from run_candidate_eval.py
def _orig_candidate_parse(text: str, log_path: Path) -> dict:
    lines = text.splitlines()
    hdr = next(l.split()[1].split(",") for l in lines if l.startswith("[FIELDS] "))
    rows = [dict(zip(hdr, next(csv.reader([l[8:]])))) for l in lines if l.startswith("[FRAME] ")]
    samples = rows[60:]
    assert len(samples) == 485
    sh_tris = [int(r["shadow_tris"]) for r in samples]
    mn_tris = [int(r["main_tris"]) for r in samples]
    sh_draws = [int(r["shadow_draws"]) for r in samples]
    mn_draws = [int(r["main_draws"]) for r in samples]
    intervals = [float(r["interval"]) for r in samples]
    med_sh = statistics.median(sh_tris)
    upd = [i for i, v in enumerate(sh_tris) if v > med_sh * 1.5]
    nrm = [i for i in range(len(samples)) if i not in upd]
    by_tick = {int(r["tick"]): {"shadow_tris": int(r["shadow_tris"]), "main_tris": int(r["main_tris"]), "shadow_draws": int(r["shadow_draws"])} for r in samples}

    def q(xs, p):
        xs = sorted(xs)
        idx = p * (len(xs) - 1)
        a = int(idx)
        return xs[a] + (xs[min(len(xs) - 1, a + 1)] - xs[a]) * (idx - a)

    return {
        "log_path": str(log_path),
        "overall": {
            "main_tris": round(statistics.mean(mn_tris), 1),
            "shadow_tris": round(statistics.mean(sh_tris), 1),
            "main_draws": round(statistics.mean(mn_draws), 2),
            "shadow_draws": round(statistics.mean(sh_draws), 2),
        },
        "normal_count": len(nrm),
        "normal": {
            "shadow_tris": round(statistics.mean(sh_tris[i] for i in nrm), 1),
            "shadow_draws": round(statistics.mean(sh_draws[i] for i in nrm), 2),
        },
        "update_count": len(upd),
        "update": {
            "shadow_tris": round(statistics.mean(sh_tris[i] for i in upd), 1),
            "shadow_draws": round(statistics.mean(sh_draws[i] for i in upd), 2),
            "ticks": [int(samples[i]["tick"]) for i in upd],
        },
        "tick_718": by_tick.get(718),
        "tick_228": by_tick.get(228),
        "interval_ms": {
            "p50": round(q(intervals, 0.50), 3),
            "p95": round(q(intervals, 0.95), 3),
            "p99": round(q(intervals, 0.99), 3),
            "mean": round(statistics.mean(intervals), 3),
        },
    }


class TestShadowCommon(unittest.TestCase):
    def setUp(self) -> None:
        SCRATCH_BASE.mkdir(parents=True, exist_ok=True)
        self.tmp = Path(tempfile.mkdtemp(prefix=f"{self._testMethodName}-", dir=SCRATCH_BASE))

    def tearDown(self) -> None:
        if self.tmp.exists():
            shutil.rmtree(self.tmp)

    def test_percentile_parity(self) -> None:
        vecs = [[1.0], [10.0, 2.0, 8.0, 4.0], [float(i) * 0.3 for i in range(485)]]
        for xs in vecs:
            for p in (0.0, 0.25, 0.50, 0.95, 0.99, 1.0):
                s = sorted(xs)
                idx = p * (len(s) - 1)
                a = int(idx)
                expected = s[a] + (s[min(len(s) - 1, a + 1)] - s[a]) * (idx - a)
                self.assertEqual(sc.percentile(xs, p), expected)

    def test_parse_perf_split_differential(self) -> None:
        log_path = self.tmp / "run.log"
        # With update spikes and ticks 228/718 present
        t1 = _make_synthetic_perf_log(include_spikes=True, include_718=True)
        exp_ab = _orig_ablation_parse(t1, log_path, ["1234:FORZERO 2"])
        got_ab_raw = sc.parse_perf_split(t1, log_path, include_minmax=True, allow_empty_update=True)
        got_ab = {"log_path": got_ab_raw["log_path"], "overlap_before": ["1234:FORZERO 2"]}
        for k, v in got_ab_raw.items():
            if k != "log_path":
                got_ab[k] = v
        self.assertEqual(got_ab, exp_ab)
        self.assertEqual(list(got_ab.keys()), list(exp_ab.keys()))

        exp_cc = _orig_candidate_parse(t1, log_path)
        got_cc = sc.parse_perf_split(t1, log_path, include_minmax=False, allow_empty_update=False)
        self.assertEqual(got_cc, exp_cc)
        self.assertEqual(list(got_cc.keys()), list(exp_cc.keys()))

        # Without update spikes or ticks 228/718
        t2 = _make_synthetic_perf_log(include_spikes=False, include_718=False)
        exp_ab2 = _orig_ablation_parse(t2, log_path, [])
        got_ab2_raw = sc.parse_perf_split(t2, log_path, include_minmax=True, allow_empty_update=True)
        got_ab2 = {"log_path": got_ab2_raw["log_path"], "overlap_before": []}
        for k, v in got_ab2_raw.items():
            if k != "log_path":
                got_ab2[k] = v
        self.assertEqual(got_ab2, exp_ab2)

        # Wrong sample count raises AssertionError
        t_short = _make_synthetic_perf_log(count=100)
        with self.assertRaises(AssertionError):
            sc.parse_perf_split(t_short, log_path, include_minmax=True, allow_empty_update=True)

    def test_build_client_cmd_exact_order(self) -> None:
        exe = Path("build/FORZERO 2.exe")
        v_dir = Path("tmp/v")
        run_dir = Path("tmp/r")
        save_dir = run_dir / "save"
        inp = Path("tmp/in.jsonl")
        cmd = sc.build_client_cmd(
            exe, v_dir, run_dir, save_dir, "-865,76.7,0.202", inp, 1090, [240, 540],
            sky="clear", time_str="21:00", weather="day", perf=True, profile_gpu="frame",
        )
        expected = [
            str(exe), "--no-audio",
            "--width=1280", "--height=720",
            "--quality=clear", "--render-scale=100",
            "--present-mode=immediate",
            "--map=whut",
            "--trace-camera",
            "--script-mode=standard",
            "--script-start=-865,76.7,0.202",
            f"--script-inputs={inp}",
            f"--save-dir={save_dir}",
            f"--capture-dir={run_dir}",
            "--sky=clear", "--time=21:00",
            "--camera=third",
            "--exit-after-ticks=1090",
            f"--mesh={v_dir / 'scene.fzmb'}",
            f"--world={v_dir / 'world.fzwq'}",
            "--weather=day",
            "--capture-ticks=240,540",
            "--perf-frames", "--warmup-frames=60",
            "--profile-gpu=frame",
        ]
        self.assertEqual(cmd, expected)

    def test_execute_client_run_with_mock_stub(self) -> None:
        # Use a harmless Python stub (NEVER launch FORZERO 2.exe)
        run_dir = self.tmp / "ok_run"
        ok_stub = [sys.executable, "-c", "import sys; print('app exited cleanly'); sys.exit(0)"]
        # Patch build_client_cmd to return ok_stub while still verifying cmd.json, run.log, overlap
        orig_builder = sc.build_client_cmd
        try:
            sc.build_client_cmd = lambda *a, **kw: ok_stub  # type: ignore[assignment]
            txt, lp, ov = sc.execute_client_run(
                Path("stub"), self.tmp, self.tmp, run_dir, "0,0,0", self.tmp / "in.jsonl", 10,
                log_banner="[TEST] ok", error_prefix="stub failed",
                check_overlap_fn=lambda: ["999:mock"],
            )
            self.assertIn("app exited cleanly", txt)
            self.assertTrue(lp.is_file())
            self.assertTrue((run_dir / "save").is_dir())
            self.assertEqual(json.loads((run_dir / "cmd.json").read_text(encoding="utf8")), ok_stub)
            self.assertEqual(ov, ["999:mock"])

            fail_dir = self.tmp / "fail_rc"
            sc.build_client_cmd = lambda *a, **kw: [sys.executable, "-c", "import sys; sys.exit(3)"]  # type: ignore[assignment]
            with self.assertRaises(RuntimeError):
                sc.execute_client_run(
                    Path("stub"), self.tmp, self.tmp, fail_dir, "0,0,0", self.tmp / "in.jsonl", 10,
                    log_banner="[TEST] fail_rc", error_prefix="stub rc failed",
                    check_overlap_fn=lambda: [],
                )

            missing_marker_dir = self.tmp / "fail_marker"
            sc.build_client_cmd = lambda *a, **kw: [sys.executable, "-c", "print('no marker')"]  # type: ignore[assignment]
            with self.assertRaises(RuntimeError):
                sc.execute_client_run(
                    Path("stub"), self.tmp, self.tmp, missing_marker_dir, "0,0,0", self.tmp / "in.jsonl", 10,
                    log_banner="[TEST] fail_marker", error_prefix="stub marker failed",
                    check_overlap_fn=lambda: [],
                )
        finally:
            sc.build_client_cmd = orig_builder

    def test_create_study_out_dir_and_imports(self) -> None:
        d1 = sc.create_study_out_dir(self.tmp, "shadow-study")
        d2 = sc.create_study_out_dir(self.tmp, "shadow-study")
        self.assertTrue(d1.is_dir() and d2.is_dir())
        self.assertNotEqual(d1, d2)
        self.assertTrue(d1.name.startswith("shadow-study-"))

        import run_ablation  # noqa: F401
        import run_candidate_eval  # noqa: F401


if __name__ == "__main__":
    unittest.main()
