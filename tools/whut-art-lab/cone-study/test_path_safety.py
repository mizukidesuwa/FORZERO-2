"""Unit tests for strict cone-study path safety (DEDUP-FINAL Item 3)."""
from __future__ import annotations

import os
import shutil
import stat
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

STUDY_DIR = Path(__file__).resolve().parent
POSE_DIR = STUDY_DIR / "pose-review"
REPO_ROOT = STUDY_DIR.parents[2]
SCRATCH_BASE = REPO_ROOT / "build" / "scratch" / "test-cone-path-safety"
for _p in (str(STUDY_DIR), str(POSE_DIR)):
    if _p not in sys.path:
        sys.path.insert(0, _p)

import path_safety as ps  # noqa: E402
import run_cone_study as rcs  # noqa: E402
import run_pose_review as rpr  # noqa: E402


class TestPathSafety(unittest.TestCase):
    def setUp(self) -> None:
        SCRATCH_BASE.mkdir(parents=True, exist_ok=True)
        self.tmp = Path(tempfile.mkdtemp(prefix=f"{self._testMethodName}-", dir=SCRATCH_BASE))
        self.preview_root = self.tmp / "preview"
        self.preview_root.mkdir()
        self._junctions: list[Path] = []

    def tearDown(self) -> None:
        for j in reversed(self._junctions):
            try:
                if ps.is_reparse_or_symlink(j):
                    os.rmdir(j)
            except OSError:
                pass
        if self.tmp.exists():
            shutil.rmtree(self.tmp)

    def _make_junction(self, link_path: Path, target_path: Path) -> bool:
        if os.name != "nt":
            return False
        res = subprocess.run(
            ["cmd", "/c", "mklink", "/J", str(link_path), str(target_path)],
            capture_output=True, text=True,
        )
        if res.returncode == 0:
            self._junctions.append(link_path)
            return True
        return False

    def test_normal_missing_nonempty_file_root_and_escape(self) -> None:
        empty = self.preview_root / "ok_empty"
        empty.mkdir()
        self.assertEqual(
            ps.validate_out_dir(empty, preview_root=self.preview_root, unique_prefix="t", require_under_preview_root=True),
            empty,
        )

        missing_multi = self.preview_root / "a" / "b" / "c"
        self.assertEqual(
            ps.validate_out_dir(missing_multi, preview_root=self.preview_root, unique_prefix="t", require_under_preview_root=True),
            missing_multi,
        )

        nonempty = self.preview_root / "nonempty"
        nonempty.mkdir()
        (nonempty / "x.txt").write_text("x", encoding="utf8")
        with self.assertRaisesRegex(RuntimeError, "non-empty"):
            ps.validate_out_dir(nonempty, preview_root=self.preview_root, unique_prefix="t", require_under_preview_root=True)

        reg_file = self.preview_root / "file.txt"
        reg_file.write_text("x", encoding="utf8")
        with self.assertRaisesRegex(RuntimeError, "not a directory"):
            ps.validate_out_dir(reg_file, preview_root=self.preview_root, unique_prefix="t", require_under_preview_root=True)

        with self.assertRaisesRegex(RuntimeError, "dedicated subdirectory"):
            ps.validate_out_dir(self.preview_root, preview_root=self.preview_root, unique_prefix="t", require_under_preview_root=True)

        outside = self.tmp / "outside"
        with self.assertRaisesRegex(RuntimeError, "strictly under"):
            ps.validate_out_dir(outside, preview_root=self.preview_root, unique_prefix="t", require_under_preview_root=True)

    def test_real_windows_junction_leaf_ancestor_dotdot_and_dangling(self) -> None:
        target = self.tmp / "real_target"
        target.mkdir()
        junc = self.preview_root / "junc"
        if not self._make_junction(junc, target):
            self.skipTest("Windows junction creation unavailable")

        # Leaf junction
        self.assertTrue(ps.is_reparse_or_symlink(junc))
        with self.assertRaisesRegex(RuntimeError, "junction"):
            ps.validate_out_dir(junc, preview_root=self.preview_root, unique_prefix="t", require_under_preview_root=True)

        # Ancestor junction
        with self.assertRaisesRegex(RuntimeError, "junction"):
            ps.validate_out_dir(junc / "child" / "out", preview_root=self.preview_root, unique_prefix="t", require_under_preview_root=True)

        # Raw lexical segment BEFORE '..' must still be caught!
        with self.assertRaisesRegex(RuntimeError, "junction"):
            ps.validate_out_dir(junc / ".." / "sibling", preview_root=self.preview_root, unique_prefix="t", require_under_preview_root=True)

        # REAL dangling/broken Windows junction: remove target so Path.exists() is False!
        os.rmdir(target)
        self.assertFalse(junc.exists())
        self.assertTrue(ps.is_reparse_or_symlink(junc))
        with self.assertRaisesRegex(RuntimeError, "junction"):
            ps.validate_out_dir(junc, preview_root=self.preview_root, unique_prefix="t", require_under_preview_root=True)
        with self.assertRaisesRegex(RuntimeError, "junction"):
            with mock.patch.object(rpr, "PREVIEW_ROOT", self.preview_root):
                rpr._check_safe_out_dir(str(junc))

    def test_mocked_dangling_symlink_and_permission_error(self) -> None:
        # Mocked because unprivileged Windows shells may lack SeCreateSymbolicLinkPrivilege.
        probe = self.preview_root / "sym_probe"
        fake_symlink = mock.Mock(st_mode=stat.S_IFLNK, st_file_attributes=0)
        with mock.patch("os.lstat", return_value=fake_symlink):
            self.assertTrue(ps.is_reparse_or_symlink(probe))
            self.assertIsNotNone(ps.check_no_reparse_in_path(probe))

        # PermissionError MUST NOT be swallowed!
        with mock.patch("os.lstat", side_effect=PermissionError("access denied")):
            with self.assertRaises(PermissionError):
                ps.is_reparse_or_symlink(probe)
            with self.assertRaises(PermissionError):
                ps.check_no_reparse_in_path(probe)

    def test_cli_help_for_both_runners(self) -> None:
        for script in (STUDY_DIR / "run_cone_study.py", POSE_DIR / "run_pose_review.py"):
            res = subprocess.run([sys.executable, str(script), "--help"], capture_output=True, text=True)
            self.assertEqual(res.returncode, 0, msg=res.stderr)


if __name__ == "__main__":
    unittest.main()
