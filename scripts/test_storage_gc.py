"""Run with python -B scripts/test_storage_gc.py. Uses only isolated fixtures."""
from __future__ import annotations

from datetime import date
import json
import os
from pathlib import Path
from tempfile import TemporaryDirectory
import time
import unittest
from unittest.mock import patch
from zipfile import ZipFile

import release_retention
import storage_gc
import storage_policy


class StoragePolicyAndGC(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name).resolve()
        self.now = time.time()
        self.old_ts = self.now - 3600  # 1 hour ago (> default grace)
        self.today = date(2026, 12, 25)

    def _write(self, rel: str, data: bytes = b"x", mtime: float | None = None) -> Path:
        path = self.root / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        ts = self.old_ts if mtime is None else mtime
        os.utime(path, (ts, ts))
        return path

    def _touch_tree(self, folder: Path, ts: float) -> None:
        if folder.is_file():
            os.utime(folder, (ts, ts))
            return
        for dp, dns, fns in os.walk(folder):
            for f in fns:
                os.utime(Path(dp) / f, (ts, ts))
            for d in dns:
                os.utime(Path(dp) / d, (ts, ts))
        os.utime(folder, (ts, ts))

    def test_ephemeral_cleanup_preserves_protected_siblings(self):
        self._write("build/mobile-tools/qa-dead/ram.img", b"a" * 100)
        self._write("build/mobile-tools/android-home/disk.img", b"b" * 100)
        self._write("build/scratch/exp1/data.bin", b"c" * 50)
        self._write("build/official-courses/runs-123/out.txt", b"d" * 50)
        self._write("build/official-courses/ride.json", b"{}")
        self._write("build/route-workshop/ride-check/a.json", b"{}")
        self._write("build/route-workshop/whut.json", b"{}")
        for rel in (
            "build/mobile-tools/qa-dead",
            "build/scratch/exp1",
            "build/official-courses/runs-123",
            "build/route-workshop/ride-check",
        ):
            self._touch_tree(self.root / rel, self.old_ts)

        report = storage_gc.plan_and_run(root=self.root, apply=False, now=self.now, today=self.today)
        self.assertEqual(report["ephemeral"]["bytes"], 202)
        self.assertTrue((self.root / "build/mobile-tools/qa-dead").exists())

        applied = storage_gc.plan_and_run(root=self.root, apply=True, now=self.now, today=self.today)
        self.assertEqual(applied["ephemeral"]["bytes"], 202)
        self.assertFalse((self.root / "build/mobile-tools/qa-dead").exists())
        self.assertFalse((self.root / "build/scratch/exp1").exists())
        self.assertFalse((self.root / "build/official-courses/runs-123").exists())
        self.assertFalse((self.root / "build/route-workshop/ride-check").exists())
        self.assertTrue((self.root / "build/mobile-tools/android-home/disk.img").exists())
        self.assertTrue((self.root / "build/official-courses/ride.json").exists())
        self.assertTrue((self.root / "build/route-workshop/whut.json").exists())

    def test_active_lock_skips_live_and_allows_stale(self):
        live = self.root / "build/mobile-tools/qa-live"
        stale = self.root / "build/mobile-tools/qa-stale"
        self._write("build/mobile-tools/qa-live/ram.img", b"a" * 100)
        self._write("build/mobile-tools/qa-stale/ram.img", b"b" * 100)

        with storage_policy.active_lock(stale, "crashed-run"):
            pass
        # Simulate leftover unlocked .active.lock file from a crashed process.
        self._write("build/mobile-tools/qa-stale/.active.lock", b' {"pid": 999999}')
        self.assertFalse(storage_policy.is_locked(stale))

        with storage_policy.active_lock(live, "running"):
            self.assertTrue(storage_policy.is_locked(live))
            self._touch_tree(stale, self.old_ts)
            report = storage_gc.plan_and_run(root=self.root, apply=True, now=self.now, today=self.today)
            self.assertIn("build/mobile-tools/qa-live", report["skipped"]["locked"])
            self.assertTrue(live.exists())
            self.assertFalse(stale.exists())

    def test_evidence_phase1_slimming_keeps_reports_and_small_pngs(self):
        old_dir = self.root / "build/acceptance/motion01"
        new_dir = self.root / "build/acceptance/latest-run"
        self._write("build/acceptance/motion01/README.md", b"# doc")
        self._write("build/acceptance/motion01/summary.json", b"{}")
        self._write("build/acceptance/motion01/shot.png", b"png")
        self._write("build/acceptance/motion01/small.log", b"ok")
        self._write("build/acceptance/motion01/big.log", b"L" * (storage_policy.SLIM_LOG_MAX_BYTES + 10))
        self._write("build/acceptance/motion01/frame.bmp", b"B" * 2048)
        self._write("build/acceptance/motion01/dev/app.exe", b"E" * 1024)
        self._write("build/acceptance/latest-run/frame.bmp", b"N" * 2048)
        self._touch_tree(old_dir, self.old_ts - 1000)
        self._touch_tree(new_dir, self.old_ts)

        report = storage_gc.plan_and_run(root=self.root, apply=True, keep_full=1, now=self.now, today=self.today)
        self.assertEqual(report["errors"], [])
        # Latest kept un-slimmed.
        self.assertTrue((new_dir / "frame.bmp").exists())
        # Old slimmed: heavy blobs removed, docs/json/png/small.log kept.
        self.assertFalse((old_dir / "frame.bmp").exists())
        self.assertFalse((old_dir / "dev/app.exe").exists())
        self.assertFalse((old_dir / "big.log").exists())
        self.assertFalse((old_dir / "dev").exists())  # empty subdir cleaned
        self.assertTrue((old_dir / "README.md").exists())
        self.assertTrue((old_dir / "summary.json").exists())
        self.assertTrue((old_dir / "shot.png").exists())
        self.assertTrue((old_dir / "small.log").exists())

    def test_evidence_phase2_lru_budget(self):
        for i in range(4):
            d = self.root / f"build/acceptance/run-{i}"
            self._write(f"build/acceptance/run-{i}/README.md", b"x" * 100)
            self._touch_tree(d, self.old_ts - (4 - i) * 100)

        # Budget allows only 200 bytes; keep_runs=2 protects run-2 & run-3, evicting run-0 & run-1.
        report = storage_gc.plan_and_run(
            root=self.root,
            apply=True,
            budget_bytes=200,
            keep_full=0,
            keep_runs=2,
            now=self.now,
            today=self.today,
        )
        self.assertEqual(report["evidence_lru"]["bytes"], 200)
        self.assertFalse((self.root / "build/acceptance/run-0").exists())
        self.assertFalse((self.root / "build/acceptance/run-1").exists())
        self.assertTrue((self.root / "build/acceptance/run-2").exists())
        self.assertTrue((self.root / "build/acceptance/run-3").exists())

    def test_failed_or_incomplete_runs_survive_both_phases(self):
        for group in ("build/acceptance", "build-emulator"):
            for name, summary in (("bad", b'[{"status":"ok"},{"status":"exit 8"}]'),
                                  ("partial", b'[{"status":'), ("ok", b'[{"status":"ok"}]')):
                run = f"{group}/suite-{name}"
                self._write(f"{run}/summary.json", summary)
                self._write(f"{run}/case/failed.bmp")
                self._touch_tree(self.root / run, self.old_ts)
        for apply in (False, True):
            report = storage_gc.plan_and_run(root=self.root, apply=apply, budget_bytes=0,
                                             keep_full=0, keep_runs=0)
            self.assertEqual(len(report["evidence_slim"]["items"]), 2)
            self.assertEqual(len(report["evidence_lru"]["items"]), 2)
            self.assertEqual(len(report["skipped"]["failed"]), 4)
        self.assertEqual(len(list(self.root.rglob("failed.bmp"))), 4)

    def test_bad_metadata_never_authorizes_slimming(self):
        broken = (b'\xff', b'[]', b'{', b'{}', b'{"reason":false}',
                  b'{"reason":"old","expires":"2026-02-30"}',
                  b'{"reason":"pin","keep_blobs":0}',
                  b'{"reason":"pin","keep_blob":true}',
                  b'{"reason":"pin","keep_blobs":true,"keep_blobs":false}')
        for parent in ("scratch", "acceptance"):
            for i, data in enumerate(broken):
                rel = f"build/{parent}/broken-{i}"
                self._write(f"{rel}/.keep", data)
                self._write(f"{rel}/frame.bmp")
                self._touch_tree(self.root / rel, self.old_ts)
        report = storage_gc.plan_and_run(root=self.root, apply=True, budget_bytes=0, keep_full=0,
                                         keep_runs=0, slim_legacy_keep=True, include_expired_keep=True)
        self.assertEqual(report["total_bytes"], 0)
        self.assertEqual(len(report["warnings"]["invalid_keeps"]), 2 * len(broken))
        self.assertEqual(len(list(self.root.glob("build/*/broken-*/frame.bmp"))), 2 * len(broken))

    def test_new_keep_is_exclusive_and_round_trips(self):
        folder = self.root / "build/scratch/pin"
        folder.mkdir(parents=True)
        for args in (dict(reason=" "), dict(reason="copy", keep_blobs="false"),
                     dict(reason="copy", expires="yesterday")):
            with self.assertRaises(ValueError):
                storage_policy.write_keep(folder, root=self.root, **args)
        storage_policy.write_keep(folder, root=self.root, reason="日志", expires=self.today)
        with self.assertRaises(FileExistsError):
            storage_policy.write_keep(folder, root=self.root, reason="other")
        pin = storage_policy.parse_keep(folder, root=self.root, today=self.today)
        self.assertEqual((pin.reason, pin.expires, pin.keep_blobs, pin.expired),
                         ("日志", self.today.isoformat(), False, False))
        with self.assertRaises(ValueError):
            storage_policy.write_keep(self.root, root=self.root, reason="outside")

    def test_keep_json_policies_and_legacy(self):
        # 1. JSON keep with default keep_blobs=False -> slimmed in Phase 1, folder kept in Phase 2.
        d_meta = self.root / "build/acceptance/keep-meta"
        self._write("build/acceptance/keep-meta/.keep", json.dumps({"reason": "docs", "expires": "2027-01-31"}).encode())
        self._write("build/acceptance/keep-meta/README.md", b"doc")
        self._write("build/acceptance/keep-meta/frame.bmp", b"B" * 512)
        self._touch_tree(d_meta, self.old_ts - 500)

        # 2. JSON keep with keep_blobs=True and future expiry -> protected completely.
        d_blob = self.root / "build/acceptance/keep-blob"
        self._write(
            "build/acceptance/keep-blob/.keep",
            json.dumps({"reason": "baseline", "expires": "2027-01-31", "keep_blobs": True}).encode(),
        )
        self._write("build/acceptance/keep-blob/frame.bmp", b"B" * 512)
        self._touch_tree(d_blob, self.old_ts - 400)

        # 3. Expired JSON keep -> slimmed, and evicted only when include_expired_keep=True.
        d_exp = self.root / "build/acceptance/keep-exp"
        self._write(
            "build/acceptance/keep-exp/.keep",
            json.dumps({"reason": "old", "expires": "2026-12-01", "keep_blobs": True}).encode(),
        )
        self._write("build/acceptance/keep-exp/README.md", b"old-doc")
        self._write("build/acceptance/keep-exp/frame.bmp", b"B" * 512)
        self._touch_tree(d_exp, self.old_ts - 600)

        # 4. Legacy empty .keep -> protected unless slim_legacy_keep=True.
        d_leg = self.root / "build/acceptance/keep-legacy"
        self._write("build/acceptance/keep-legacy/.keep", b"")
        self._write("build/acceptance/keep-legacy/frame.bmp", b"B" * 512)
        self._touch_tree(d_leg, self.old_ts - 300)

        # Newest anchor
        d_new = self.root / "build/acceptance/keep-new"
        self._write("build/acceptance/keep-new/README.md", b"new")
        self._touch_tree(d_new, self.old_ts)

        r1 = storage_gc.plan_and_run(root=self.root, apply=True, budget_bytes=0, keep_full=1, keep_runs=1, now=self.now, today=self.today)
        self.assertFalse((d_meta / "frame.bmp").exists())
        self.assertTrue((d_meta / "README.md").exists())
        self.assertTrue((d_blob / "frame.bmp").exists())
        self.assertFalse((d_exp / "frame.bmp").exists())
        self.assertTrue(d_exp.exists())  # not evicted without --include-expired-keep
        self.assertTrue((d_leg / "frame.bmp").exists())
        self.assertEqual(len(r1["warnings"]["expired_keeps"]), 1)

        # Unlinking frame.bmp in r1 updated directory mtime to "now"; age trees again for r2.
        self._touch_tree(d_exp, self.old_ts - 600)
        self._touch_tree(d_leg, self.old_ts - 300)
        self._touch_tree(d_meta, self.old_ts - 500)
        self._touch_tree(d_blob, self.old_ts - 400)

        r2 = storage_gc.plan_and_run(
            root=self.root,
            apply=True,
            budget_bytes=0,
            keep_full=1,
            keep_runs=1,
            include_expired_keep=True,
            slim_legacy_keep=True,
            now=self.now,
            today=self.today,
        )
        self.assertFalse(d_exp.exists())
        self.assertFalse((d_leg / "frame.bmp").exists())
        self.assertTrue(d_blob.exists())
        self.assertTrue(d_leg.exists())
        self.assertEqual(r2["errors"], [])

    def test_saves_protection_and_unknown_dir_flag(self):
        # Ephemeral dir with saves/ must NOT be deleted.
        saved_scratch = self.root / "build/scratch/has-save"
        self._write("build/scratch/has-save/saves/profile.json", b'{"player":1}')
        self._touch_tree(saved_scratch, self.old_ts)

        # Unknown dir is reported but NOT deleted unless prune_unknown=True.
        unk = self.root / "build/random-gpt-dump"
        self._write("build/random-gpt-dump/junk.bin", b"J" * 200)
        self._touch_tree(unk, self.old_ts)

        r1 = storage_gc.plan_and_run(root=self.root, apply=True, now=self.now, today=self.today)
        self.assertTrue(saved_scratch.exists())
        self.assertIn("build/scratch/has-save", r1["skipped"]["saves"])
        self.assertEqual([i["path"] for i in r1["unknown"]["items"]], ["build/random-gpt-dump"])
        self.assertTrue(unk.exists())

        r2 = storage_gc.plan_and_run(root=self.root, apply=True, prune_unknown=True, now=self.now, today=self.today)
        self.assertFalse(unk.exists())
        self.assertEqual(r2["unknown"]["pruned_bytes"], 200)
        self.assertTrue(saved_scratch.exists())

    def test_release_retention_keep_latest_without_current_release(self):
        out = self.root / "build/delivery"
        emu = self.root / "build-emulator"
        out.mkdir(parents=True)
        emu.mkdir(parents=True)

        def make_release(version: str, build_num: int):
            prefix = f"FORZERO-2-v{version}"
            lines = []
            for suffix in release_retention.SUFFIXES:
                pkg = out / (prefix + suffix)
                if suffix == "-source.zip":
                    with ZipFile(pkg, "w") as z:
                        z.writestr(
                            f"{prefix}-source/version.json",
                            json.dumps({"version": version, "build": build_num}),
                        )
                elif suffix == "-Windows-x64.zip":
                    with ZipFile(pkg, "w") as z:
                        z.writestr(f"{prefix}-Windows-x64/app.exe", b"bin")
                else:
                    pkg.write_bytes(b"pkg")
                lines.append(f"{release_retention.digest(pkg)}  {pkg.name}")
            (out / (prefix + "-SHA256SUMS.txt")).write_text("\n".join(lines) + "\n", encoding="ascii")

        make_release("0.1.0-beta.9", 12)
        make_release("0.1.0-beta.10", 13)
        (emu / "FORZERO-2-v0.1.0-beta.9-x86_64.apk").write_bytes(b"apk9")
        (emu / "FORZERO-2-v0.1.0-beta.10-x86_64.apk").write_bytes(b"apk10")

        with (
            patch.object(release_retention, "ROOT", self.root),
            patch.object(release_retention, "OUT", out),
            patch.object(release_retention, "PREFIX", "FORZERO-2-v0.1.0-beta.11"),
            patch.object(release_retention, "VERSION", "0.1.0-beta.11"),
            patch.object(release_retention, "BUILD", 14),
        ):
            # Default strict mode still fails when beta.11 is absent.
            with self.assertRaises(ValueError):
                release_retention.prune(apply=False)
            # keep_latest=1 succeeds, prunes beta.9, keeps beta.10.
            release_retention.prune(apply=True, keep_latest=1)

        self.assertFalse((out / "FORZERO-2-v0.1.0-beta.9-SHA256SUMS.txt").exists())
        self.assertTrue((out / "FORZERO-2-v0.1.0-beta.10-SHA256SUMS.txt").exists())
        self.assertFalse((emu / "FORZERO-2-v0.1.0-beta.9-x86_64.apk").exists())
        self.assertTrue((emu / "FORZERO-2-v0.1.0-beta.10-x86_64.apk").exists())

    def test_scratch_keep_blobs_false_slims_archives_and_warns_heavy_blob_keep(self):
        draft = self.root / "build/scratch/local-draft"
        self._write(
            "build/scratch/local-draft/.keep",
            json.dumps({"reason": "draft", "expires": "2027-03-01", "keep_blobs": False}).encode(),
        )
        self._write("build/scratch/local-draft/README.md", b"# notes")
        self._write("build/scratch/local-draft/SHA256SUMS.txt", b"abc")
        self._write("build/scratch/local-draft/app.apk", b"A" * 512)
        self._write("build/scratch/local-draft/src.zip", b"Z" * 512)
        self._write("build/scratch/local-draft/shot.bmp", b"B" * 512)
        self._write("build/scratch/local-draft/tool.exe", b"E" * 512)
        self._touch_tree(draft, self.old_ts)

        big = self.root / "build/scratch/big-keep"
        self._write(
            "build/scratch/big-keep/.keep",
            json.dumps({"reason": "device-qa", "expires": "2027-03-01", "keep_blobs": True}).encode(),
        )
        self._write("build/scratch/big-keep/qa.apk", b"Q" * 2048)
        self._touch_tree(big, self.old_ts)

        with patch.object(storage_gc, "BLOB_KEEP_WARN_BYTES", 1024):
            report = storage_gc.plan_and_run(root=self.root, apply=True, now=self.now, today=self.today)

        self.assertEqual(report["errors"], [])
        self.assertTrue(draft.exists())
        self.assertTrue((draft / "README.md").exists())
        self.assertTrue((draft / "SHA256SUMS.txt").exists())
        self.assertTrue((draft / ".keep").exists())
        self.assertFalse((draft / "app.apk").exists())
        self.assertFalse((draft / "src.zip").exists())
        self.assertFalse((draft / "shot.bmp").exists())
        self.assertFalse((draft / "tool.exe").exists())
        self.assertEqual(report["evidence_slim"]["bytes"], 2048)

        # keep_blobs=True stays intact but triggers heavy_blob_keeps warning.
        self.assertTrue((big / "qa.apk").exists())
        self.assertEqual([w["path"] for w in report["warnings"]["heavy_blob_keeps"]], ["build/scratch/big-keep"])


if __name__ == "__main__":
    unittest.main()
