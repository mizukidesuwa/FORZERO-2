"""Differential unit tests for tools/engine-lab/scripts/lab_hash.py (DEDUP-010)."""
from __future__ import annotations

import hashlib
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

SCRIPT_DIR = Path(__file__).resolve().parent
REPO_ROOT = SCRIPT_DIR.parents[2]
SCRATCH_BASE = REPO_ROOT / "build" / "scratch" / "test-engine-lab-hash"
if str(SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPT_DIR))

import audit_deps  # noqa: E402
import lab_hash  # noqa: E402
import prepare_deps  # noqa: E402


def _orig_sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


class TestLabHash(unittest.TestCase):
    def setUp(self) -> None:
        SCRATCH_BASE.mkdir(parents=True, exist_ok=True)
        self.tmp = Path(tempfile.mkdtemp(prefix=f"{self._testMethodName}-", dir=SCRATCH_BASE))

    def tearDown(self) -> None:
        if self.tmp.exists():
            shutil.rmtree(self.tmp)

    def test_sha256_file_differential_and_streaming(self) -> None:
        cases = [
            ("empty.bin", b""),
            ("text.txt", "engine-lab 测试\n".encode("utf-8")),
            ("中文目录/二进制.bin", bytes(range(256)) * 8),
            ("boundary_minus1.bin", b"X" * (1024 * 1024 - 1)),
            ("boundary_exact.bin", b"Y" * (1024 * 1024)),
            ("boundary_plus1.bin", b"Z" * (1024 * 1024 + 1)),
            ("multichunk.bin", (bytes(range(256)) * 4096) * 2 + b"end"),
        ]
        for rel, payload in cases:
            fp = self.tmp / rel
            fp.parent.mkdir(parents=True, exist_ok=True)
            fp.write_bytes(payload)
            expected = _orig_sha256_file(fp)
            self.assertEqual(expected, hashlib.sha256(payload).hexdigest().lower())
            self.assertEqual(lab_hash.sha256_file(fp), expected)
            self.assertEqual(audit_deps.sha256_file(fp), expected)
            self.assertEqual(prepare_deps.sha256_file(fp), expected)

        # Streaming chunk verification
        big = self.tmp / "multichunk.bin"
        read_sizes: list[int] = []
        orig_open = Path.open

        class _Spy:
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

        with mock.patch.object(Path, "open", lambda p, *a, **kw: _Spy(orig_open(p, *a, **kw))):
            _ = lab_hash.sha256_file(big)
        self.assertGreaterEqual(len(read_sizes), 3)
        self.assertTrue(all(n == 1024 * 1024 for n in read_sizes))

    def test_errors_propagate(self) -> None:
        with self.assertRaises(FileNotFoundError):
            lab_hash.sha256_file(self.tmp / "missing.bin")
        fp = self.tmp / "ioerr.bin"
        fp.write_bytes(b"data")
        with mock.patch.object(Path, "open", side_effect=OSError("disk error")):
            with self.assertRaises(OSError):
                lab_hash.sha256_file(fp)

    def test_cli_help(self) -> None:
        for script in ("audit_deps.py", "prepare_deps.py"):
            res = subprocess.run([sys.executable, str(SCRIPT_DIR / script), "--help"], capture_output=True, text=True)
            self.assertEqual(res.returncode, 0, msg=res.stderr)


if __name__ == "__main__":
    unittest.main()
