import csv
import io
import unittest

from ride_report import analyze, MODE, DETAIL


def sample(serial, **changes):
    row = dict.fromkeys(MODE, "1")
    row.update(sample=serial, real_frames=30, elapsed_ms=1000, generated_submits=29, fg_available_frames=30,
               fsr1_frames=0, fsr31_frames=30, work_ms=25, swap_wait_ms=20, presented=59, dropped=0,
               display_fps=60, gpu_samples=59, gpu_sum_ms=600, thermal=1)
    row.update(changes)
    return row


def report(*rows, **options):
    stream = io.StringIO()
    writer = csv.DictWriter(stream, sorted(set().union(*rows)))
    writer.writeheader()
    writer.writerows(rows)
    stream.seek(0)
    return analyze(stream, **options)


class RideReportTest(unittest.TestCase):
    def test_old_export_weighting(self):
        a = sample(153)
        b = sample(154, elapsed_ms=1500, real_frames=60, fg_available_frames=60, fsr31_frames=60,
                   generated_submits=59, presented=119, gpu_samples=119, display_fps=80, swap_wait_ms=5)
        row, = report(a, b)
        self.assertEqual(row["real_fps"], 36)
        self.assertAlmostEqual(row["display_fps"], 176 / (58 / 60 + 118 / 80))
        self.assertEqual(row["swap_wait_ms"], 10)
        self.assertIsNone(row["details"])
        self.assertIsNone(row["fg_direct_submits"])
        self.assertIsNone(row["second_acquire_ms"])

    def test_counter_coverage_per_sample(self):
        row = sample(1, first_acquire_ms=12, second_acquire_ms=8, fg_direct_submits=29,
                     acquire_samples=59, fence_wait_sum_ms=150, drawable_wait_sum_ms=420)
        data, = report(row)
        self.assertEqual((data["fence_wait_ms_per_real"], data["drawable_wait_ms_per_real"]), (5, 14))
        self.assertEqual(data["gpu_ms_per_real"], 20)
        a = dict(row, presented=57, dropped=1, gpu_samples=58, acquire_samples=60)
        b = dict(row, sample=2, presented=60, gpu_samples=60, acquire_samples=58)
        partial, = report(a, b)
        for key in ("display_fps", "gpu_ms_per_real", "fence_wait_ms_per_real", "drawable_wait_ms_per_real"):
            self.assertIsNone(partial[key])
        self.assertIsNone(report(dict(row, presented="", dropped="", display_fps=""))[0]["display_fps"])

    def test_split_on_changes_and_gaps(self):
        rows = [sample(i, **dict.fromkeys(DETAIL, "0")) for i in range(1, 9)]
        rows[2]["elapsed_ms"] = 90
        rows[4]["ao"] = 2
        rows[5]["segment"] = 2
        data = report(*rows, first=2, last=7, full_only=True)
        self.assertEqual([r["samples"] for r in data], [[2, 2], [4, 4], [5, 5], [6, 6], [7, 7]])
        self.assertEqual(data[2]["details"]["ao"], "2")

    def test_actual_upscaler_change(self):
        rows = report(sample(1), sample(2, fsr31_frames=26, fsr1_frames=4),
                      sample(3, fsr31_frames=0, fsr1_frames=30), sample(4, fsr31_frames=0))
        self.assertEqual([r["applied"] for r in rows], ["fsr31", "mixed", "fsr1", "off"])

    def test_thermal_and_frame_tail(self):
        data = [sample(i, platform="Android", thermal=t, p95_ms=18+i, worst_ms=40-i)
                for i, t in enumerate((0, 0, 2, "", 2), 1)]
        combined, = report(*data)
        self.assertIsNone(combined["thermal_max"])
        self.assertEqual((combined["worst_ms"], combined["max_sample_p95_ms"]), (39, 23))
        split = report(*data, split_thermal=True)
        self.assertEqual([r["thermal_max"] for r in split], [0, 2, None, 2])
        self.assertEqual(split[0]["samples"], [1, 2])
        self.assertEqual(split[0]["max_sample_p95_ms"], 20)
        self.assertIsNone(report(sample(1))[0]["worst_ms"])

    def test_invalid_samples(self):
        for change in (dict(real_frames=0), dict(fg_direct_submits=30), dict(work_ms="nan"),
                       dict(first_acquire_ms=11, second_acquire_ms=8), dict(fg_request=0),
                       dict(platform="Android", thermal=7), dict(p95_ms=41, worst_ms=40)):
            with self.subTest(change=change), self.assertRaises(ValueError):
                report(sample(1, **change))
        with self.assertRaises(ValueError):
            report(sample(2), sample(2))


if __name__ == "__main__":
    unittest.main()
