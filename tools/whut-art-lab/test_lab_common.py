"""Differential unit tests for tools/whut-art-lab/lab_common.py (DEDUP-003 & DEDUP-004)."""
from __future__ import annotations

import hashlib
import os
import stat
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

LAB_DIR = Path(__file__).resolve().parent
REPO_ROOT = LAB_DIR.parents[1]
SCRATCH_BASE = REPO_ROOT / "build" / "scratch" / "test-whut-lab-common"
if str(LAB_DIR) not in sys.path:
    sys.path.insert(0, str(LAB_DIR))

import build_preview as bp  # noqa: E402
import capture_compare as cc  # noqa: E402
import lab_common as lc  # noqa: E402


# Verbatim pre-refactor copies used for differential assertions.
def _orig_is_reparse_or_symlink(path: Path) -> bool:
    try:
        if path.is_symlink():
            return True
        st = os.lstat(path)
    except OSError:
        return False
    if stat.S_ISLNK(st.st_mode):
        return True
    file_attrs = getattr(st, "st_file_attributes", 0)
    reparse_flag = getattr(stat, "FILE_ATTRIBUTE_REPARSE_POINT", 0x0400)
    return bool(file_attrs & reparse_flag)


def _orig_check_no_reparse_in_path(path: Path) -> str | None:
    cur = Path(os.path.abspath(str(path)))
    while True:
        if _orig_is_reparse_or_symlink(cur):
            return f"Refusing symlink or reparse point/junction: {cur}"
        parent = cur.parent
        if parent == cur:
            break
        cur = parent
    return None


def _orig_bp_validate_out_dir(raw: Path | None) -> tuple[Path | None, str | None]:
    if raw is None:
        return None, None
    abs_path = Path(os.path.abspath(str(raw)))
    err = _orig_check_no_reparse_in_path(abs_path)
    if err:
        return None, err
    if abs_path.exists():
        if not abs_path.is_dir():
            return None, f"Output path exists and is not a directory: {abs_path}"
        entries = list(abs_path.iterdir())
        if entries:
            return None, f"Refusing non-empty output directory ({len(entries)} existing entries): {abs_path}"
    return abs_path, None


def _orig_cc_validate_out_dir(raw: Path | None, build_dir: Path | None = None) -> tuple[Path | None, str | None]:
    out_dir = Path(os.path.abspath(str(raw)))
    err = _orig_check_no_reparse_in_path(out_dir)
    if err:
        return None, err
    if build_dir is not None:
        inside_err = cc.check_out_dir_not_inside_inputs(out_dir, build_dir)
        if inside_err:
            return None, inside_err
    if out_dir.exists():
        if not out_dir.is_dir():
            return None, f"Output path exists and is not a directory: {out_dir}"
        entries = list(out_dir.iterdir())
        if entries:
            return None, f"Refusing non-empty output directory ({len(entries)} existing entries): {out_dir}"
    if build_dir is not None:
        inside_err = cc.check_out_dir_not_inside_inputs(out_dir, build_dir)
        if inside_err:
            return None, inside_err
    return out_dir, None


def _safe_remove_junction(path: Path) -> None:
    if path.exists() or lc.is_reparse_or_symlink(path):
        os.rmdir(path)


class TestLabCommon(unittest.TestCase):
    def setUp(self) -> None:
        SCRATCH_BASE.mkdir(parents=True, exist_ok=True)
        self.tmp = Path(tempfile.mkdtemp(prefix=f"{self._testMethodName}-", dir=SCRATCH_BASE))
        self._created_junctions: list[Path] = []

    def tearDown(self) -> None:
        # Remove junctions safely with rmdir first so target contents are never touched.
        for j in reversed(self._created_junctions):
            try:
                _safe_remove_junction(j)
            except OSError:
                pass
        if self.tmp.exists():
            import shutil
            shutil.rmtree(self.tmp)

    def _make_junction(self, link_path: Path, target_path: Path) -> bool:
        if os.name != "nt":
            return False
        res = subprocess.run(
            ["cmd", "/c", "mklink", "/J", str(link_path), str(target_path)],
            capture_output=True, text=True,
        )
        if res.returncode == 0:
            self._created_junctions.append(link_path)
            return True
        return False

    def test_path_safety_basic_and_relative(self) -> None:
        empty_dir = self.tmp / "empty"
        empty_dir.mkdir()
        nonempty_dir = self.tmp / "nonempty"
        nonempty_dir.mkdir()
        (nonempty_dir / "a.txt").write_text("hi", encoding="utf8")
        reg_file = self.tmp / "file.txt"
        reg_file.write_text("data", encoding="utf8")
        missing_single = self.tmp / "no_such"
        missing_multi = self.tmp / "a" / "b" / "c"
        rel_path = self.tmp / "empty" / ".." / "new_rel"

        for p in (empty_dir, nonempty_dir, reg_file, missing_single, missing_multi, rel_path):
            self.assertEqual(lc.is_reparse_or_symlink(p), _orig_is_reparse_or_symlink(p))
            self.assertEqual(lc.check_no_reparse_in_path(p), _orig_check_no_reparse_in_path(p))
            self.assertEqual(bp.validate_out_dir(p), _orig_bp_validate_out_dir(p))
            self.assertEqual(cc.validate_out_dir(p), _orig_cc_validate_out_dir(p))

    def test_windows_junction_leaf_and_ancestor(self) -> None:
        target = self.tmp / "real_target"
        target.mkdir()
        junc = self.tmp / "junc_dir"
        if not self._make_junction(junc, target):
            self.skipTest("Windows junction creation unavailable")
        child = junc / "nested" / "out"
        self.assertTrue(lc.is_reparse_or_symlink(junc))
        self.assertEqual(lc.is_reparse_or_symlink(junc), _orig_is_reparse_or_symlink(junc))
        self.assertEqual(lc.check_no_reparse_in_path(junc), _orig_check_no_reparse_in_path(junc))
        self.assertEqual(lc.check_no_reparse_in_path(child), _orig_check_no_reparse_in_path(child))
        self.assertEqual(bp.validate_out_dir(junc), _orig_bp_validate_out_dir(junc))
        self.assertEqual(bp.validate_out_dir(child), _orig_bp_validate_out_dir(child))
        self.assertEqual(cc.validate_out_dir(child), _orig_cc_validate_out_dir(child))

    def test_mocked_lstat_oserror_reparse_and_symlink(self) -> None:
        p = self.tmp / "mocked_target"
        with mock.patch("os.lstat", side_effect=OSError("boom")):
            self.assertFalse(lc.is_reparse_or_symlink(p))
            self.assertFalse(_orig_is_reparse_or_symlink(p))

        fake_reparse = mock.Mock(st_mode=stat.S_IFDIR, st_file_attributes=0x0400)
        with mock.patch("os.lstat", return_value=fake_reparse):
            self.assertTrue(lc.is_reparse_or_symlink(p))
            self.assertTrue(_orig_is_reparse_or_symlink(p))
            self.assertEqual(lc.check_no_reparse_in_path(p), _orig_check_no_reparse_in_path(p))

        fake_symlink = mock.Mock(st_mode=stat.S_IFLNK, st_file_attributes=0)
        with mock.patch("os.lstat", return_value=fake_symlink):
            self.assertTrue(lc.is_reparse_or_symlink(p))
            self.assertTrue(_orig_is_reparse_or_symlink(p))

    def test_capture_compare_input_isolation(self) -> None:
        build_dir = self.tmp / "build_in"
        before_dir = build_dir / "before"
        after_dir = build_dir / "after"
        before_dir.mkdir(parents=True)
        after_dir.mkdir(parents=True)
        sibling = self.tmp / "out_ok"

        for cand in (
            before_dir,
            before_dir / "sub",
            before_dir / "sub" / "deep",
            after_dir,
            after_dir / "sub",
            before_dir / ".." / "after" / "nested",
            sibling,
        ):
            self.assertEqual(
                cc.validate_out_dir(cand, build_dir),
                _orig_cc_validate_out_dir(cand, build_dir),
            )

    def test_auto_unique_out_dir_respects_preview_root(self) -> None:
        fake_root = self.tmp / "preview_root"
        fake_root.mkdir()
        with mock.patch.object(bp, "PREVIEW_ROOT", fake_root):
            out_dir, err = bp.validate_out_dir(None)
            self.assertIsNone(err)
            assert out_dir is not None
            self.assertEqual(out_dir.parent, fake_root)
            self.assertTrue(out_dir.name.startswith("preview-"))
        with mock.patch.object(cc, "PREVIEW_ROOT", fake_root):
            out_dir2, err2 = cc.validate_out_dir(None)
            self.assertIsNone(err2)
            assert out_dir2 is not None
            self.assertEqual(out_dir2.parent, fake_root)
            self.assertTrue(out_dir2.name.startswith("capture-"))

    def test_sha256_edge_cases_and_streaming(self) -> None:
        cases = [
            ("empty.bin", b""),
            ("small.txt", "hello world 测试".encode("utf8")),
            ("测试目录/中文文件.bin", bytes(range(256)) * 4),
            ("boundary_minus1.bin", b"A" * (1024 * 1024 - 1)),
            ("boundary_exact.bin", b"B" * (1024 * 1024)),
            ("boundary_plus1.bin", b"C" * (1024 * 1024 + 1)),
            ("multichunk.bin", (bytes(range(256)) * 4096) * 2 + b"tail"),
        ]
        # Lazy-import run_ablation only after ensuring shadow-study path is clean.
        study_dir = str(LAB_DIR / "shadow-study")
        if study_dir not in sys.path:
            sys.path.insert(0, study_dir)
        import run_ablation as ab  # noqa: E402

        for rel, payload in cases:
            fp = self.tmp / rel
            fp.parent.mkdir(parents=True, exist_ok=True)
            fp.write_bytes(payload)
            expected = hashlib.sha256(payload).hexdigest()
            self.assertEqual(expected, expected.lower())
            self.assertEqual(lc.sha256(fp), expected)
            self.assertEqual(bp.sha256(fp), expected)
            self.assertEqual(cc.sha256(fp), expected)
            self.assertEqual(ab.sha256(fp), expected)

        # Verify streaming chunk size (never single whole-file read for >1 MiB file)
        big = self.tmp / "multichunk.bin"
        read_sizes: list[int] = []
        orig_open = Path.open

        class _SpyFile:
            def __init__(self, f):
                self._f = f

            def read(self, n=-1):
                read_sizes.append(n)
                return self._f.read(n)

            def __enter__(self):
                self._f.__enter__()
                return self

            def __exit__(self, *args):
                return self._f.__exit__(*args)

        def _spy_open(path_obj, *args, **kwargs):
            return _SpyFile(orig_open(path_obj, *args, **kwargs))

        with mock.patch.object(Path, "open", _spy_open):
            _ = lc.sha256(big)
        self.assertGreaterEqual(len(read_sizes), 3)
        self.assertTrue(all(sz == 1024 * 1024 for sz in read_sizes))

        # Missing file raises FileNotFoundError
        with self.assertRaises(FileNotFoundError):
            lc.sha256(self.tmp / "does_not_exist.bin")

    def test_cli_help_direct_invocation(self) -> None:
        for script in ("build_preview.py", "capture_compare.py"):
            res = subprocess.run(
                [sys.executable, str(LAB_DIR / script), "--help"],
                capture_output=True, text=True,
            )
            self.assertEqual(res.returncode, 0, msg=f"{script} failed: {res.stderr}")


if __name__ == "__main__":
    unittest.main()
