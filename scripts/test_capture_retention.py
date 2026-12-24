"""Run with python -B scripts/test_capture_retention.py. Uses only isolated fixtures."""
import json
import os
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import capture_retention as retention


class Retention(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name).resolve()
        override = patch.object(retention, "ROOT", self.root)
        override.start()
        self.addCleanup(override.stop)

    def frame(self, group, label):
        folder = self.root / group / label
        case = folder if group.endswith("checks") else folder / "ride"
        case.mkdir(parents=True)
        path = case / "frame.bmp"
        path.write_bytes(b"test")
        return folder, path

    def test_performance_order_and_pin(self):
        paths = {}
        for i, label in enumerate(["z", "y", "rain", "b", "a"]):
            folder, paths[label] = self.frame("build/performance", label)
            retention.rotate(folder, series="wet" if label == "rain" else "dry")
            os.utime(folder / ".captures.json", (100+i, 100+i))
            if label == "y":
                (folder / ".keep").touch()
        self.assertFalse(paths["z"].exists())
        self.assertTrue(all(paths[k].exists() for k in ("y", "rain", "b", "a")))

    def test_changed_unregistered_and_full(self):
        group = "build/acceptance"
        pairs = [self.frame(group, f"20261222-010101-{i:06}") for i in range(6)]
        first, path = pairs[0]
        retention.rotate(first)
        stamp = path.stat().st_mtime_ns
        path.write_bytes(b"edit")
        os.utime(path, ns=(stamp, stamp))
        retention.rotate(pairs[1][0], full=True)
        # No rotate on failure.
        for folder, _ in pairs[3:]:
            retention.rotate(folder)
        self.assertEqual([p.exists() for _, p in pairs], [True, True, True, False, True, True])

    def test_legacy_preview_and_apply(self):
        for group, prefix in (("build/portable-check", "20261222-010101-00000"),
                              ("build-emulator", "suite-20261222-010101-00000"),
                              ("build-emulator/checks", "test-")):
            for i in range(3):
                folder, path = self.frame(group, prefix + str(i))
                marker = folder / ".captures.json"
                info = [4, path.stat().st_mtime_ns]
                marker.write_text(json.dumps({path.relative_to(folder).as_posix(): info,
                                              "../../other.bmp": info}), encoding="utf8")
                os.utime(marker, (100+i, 100+i))
                if not i:
                    old = path
            manual = old.with_name("manual.bmp")
            manual.write_bytes(b"test")
            self.assertEqual(retention.prune(group, marker.name), 4)
            self.assertTrue(old.exists())
            self.assertEqual(retention.prune(group, marker.name, apply=True), 4)
            self.assertTrue(manual.exists())
            self.assertFalse(old.exists())
            self.assertEqual(retention.prune(group, marker.name, apply=True), 0)


if __name__ == "__main__":
    unittest.main()
