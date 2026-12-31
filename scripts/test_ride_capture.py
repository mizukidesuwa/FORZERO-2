"""Exercise the real ride and map validators with isolated client output."""
import json
from pathlib import Path
import struct
from tempfile import TemporaryDirectory
import unittest

from ride_capture import RideCapture, read_motion
from runtime_content import ROOT
from verify_map_preview import check_motion
from verify_ride_physics import check


class RideCaptureTest(unittest.TestCase):
    def setUp(self):
        scratch = ROOT / "build/scratch/ride-capture-tests"
        scratch.mkdir(parents=True, exist_ok=True)
        tmp = TemporaryDirectory(dir=scratch)
        self.addCleanup(tmp.cleanup)
        self.folder = Path(tmp.name)
        self.log = self.folder / "client.log"
        self.log.write_text("[OK] FORZERO 2 app exited cleanly\n", encoding="utf8")

    def trace(self, ticks):
        rows = [dict(tick=t, position=[0, -t / 30, 0], travel=t / 30, speed=4,
                     terrainContact=dict(front=True, rear=True)) for t in ticks]
        path = self.folder / "motion.jsonl"
        path.write_text("".join(json.dumps(row) + "\n" for row in rows), encoding="utf8")
        return path

    def case(self, preview):
        ticks = (16, 190, 370) if preview else (10, 80, 120, 144)
        for i, tick in enumerate(ticks, 1):
            size = 54 + 960 * 540 * 4
            with (self.folder / f"frame-{i:02d}-tick{tick}.bmp").open("wb") as bmp:
                bmp.write(struct.pack("<2sIIIIiiHH", b"BM", size, 0, 54, 40, 960, 540, 1, 32))
                bmp.truncate(size)
        if preview:
            data = dict(id="straight", spawn=dict(point=[0, 0]))
            return 380, lambda: check_motion(self.folder, data, self.log, RideCapture(ticks, last_tick=380))
        return 144, lambda: check(self.folder, "downhill", RideCapture(ticks))

    def test_downhill_gap_before_valid_finish(self):
        last, validate = self.case(False)
        self.trace(range(2, last + 1, 2))
        validate()
        self.trace(t for t in range(2, last + 1, 2) if t != 22)
        with self.assertRaisesRegex(ValueError, "expected tick 22"):
            validate()

    def test_preview_needs_the_trace_after_the_final_screenshot(self):
        last, validate = self.case(True)
        self.trace(range(2, last + 1, 2))
        validate()
        self.trace(range(2, 371, 2))
        with self.assertRaisesRegex(ValueError, "missing tick 372"):
            validate()

    def test_duplicate_reordered_extra_and_non_integer_ticks(self):
        for ticks in ([2, 2, 6], [4, 2, 6], [2, 4, 6, 8], [2.0, 4, 6]):
            with self.subTest(ticks=ticks):
                self.trace(ticks)
                with self.assertRaisesRegex(ValueError, "motion.jsonl"):
                    read_motion(self.folder, 6)

    def check_nan(self, preview, index, field):
        last, validate = self.case(preview)
        path = self.trace(range(2, last + 1, 2))
        lines = path.read_text(encoding="utf8").splitlines()
        lines[index] = json.dumps(json.loads(lines[index]) | {field: float("nan")})
        path.write_text("\n".join(lines), encoding="utf8")
        with self.assertRaisesRegex(ValueError, "non-finite motion value NaN"):
            validate()

    def test_nan_cannot_bypass_downhill_speed(self):
        self.check_nan(False, -1, "speed")

    def test_nan_cannot_bypass_preview_travel(self):
        self.check_nan(True, 0, "travel")

    def test_nested_non_finite_values(self):
        for token in ("Infinity", "-Infinity", "1e999"):
            with self.subTest(token=token):
                (self.folder / "motion.jsonl").write_text(
                    '{"tick":2,"terrainContact":{"pitch":' + token + '}}', encoding="utf8")
                with self.assertRaisesRegex(ValueError, "motion.jsonl:1: non-finite"):
                    read_motion(self.folder, 2)

    def test_wrong_tick_cannot_replace_downhill_frame(self):
        last, validate = self.case(False)
        self.trace(range(2, last + 1, 2))
        (self.folder / "frame-01-tick10.bmp").rename(self.folder / "frame-01-tick12.bmp")
        with self.assertRaisesRegex(ValueError, "frame-01-tick10.bmp"):
            validate()

    def test_request_keeps_frame_ticks_separate_from_exit(self):
        ticks = [16, 190, 370]
        request = RideCapture(ticks, last_tick=380)
        ticks.clear()
        self.assertIn("--capture-ticks=16,190,370", request.arguments())
        self.assertIn("--exit-after-ticks=380", request.arguments())
        self.assertEqual(request.frames(self.folder)[-1].name, "frame-03-tick370.bmp")

    def test_preview_rejects_truncated_pixels_and_wrong_dimensions(self):
        last, validate = self.case(True)
        self.trace(range(2, last + 1, 2))
        frame = self.folder / "frame-03-tick370.bmp"
        with frame.open("r+b") as bmp:
            bmp.seek(18)
            bmp.write(struct.pack("<ii", 540, 960))
        with self.assertRaisesRegex(ValueError, "wrong-sized BMP"):
            validate()
        with frame.open("r+b") as bmp:
            bmp.seek(18)
            bmp.write(struct.pack("<ii", 960, 540))
            bmp.truncate(54)
        with self.assertRaisesRegex(ValueError, "Incomplete"):
            validate()
