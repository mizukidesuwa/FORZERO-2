"""Keep gallery assembly and archive inspection on the same native frame pairs."""
import unittest

from motion_report import PRESETS, TICKS, paired_images


def sequence(weather, site="whut"):
    return dict(id=site, weather=weather, presets=list(PRESETS), images=list(TICKS),
                frames=TICKS[-1]//2, eyeMetres={"max":0}, positionMetres={"max":0},
                backVector={"max":0})


class ComparisonTest(unittest.TestCase):
    def test_both_presets(self):
        rows=[sequence(sky) for sky in ("day","rain","sunset","night")]
        names=paired_images(rows)
        self.assertEqual(len(set(names)), 24)
        self.assertEqual(rows[2]["paths"][1], ["whut/sunset/standard/frame-02-tick360.bmp",
                                               "whut/sunset/clear/frame-02-tick360.bmp"])
        self.assertEqual(names, [p for row in rows for pair in row["paths"] for p in pair])

    def test_incomplete_and_unaligned_rejected(self):
        for patch in (dict(presets=["web","clear"]),dict(images=[120]),dict(frames=1),
                      dict(eyeMetres={"max":float("nan")}),dict(positionMetres={"max":.01}),
                      dict(backVector={"max":.01}),dict(id="../whut")):
            with self.subTest(patch=patch), self.assertRaises(ValueError):
                paired_images([sequence("day")|patch, sequence("rain")])
        for rows in ([],[sequence("rain")],[sequence("day"),sequence("day")],
                     [sequence("day"),sequence("rain"),sequence("rain","shunde")]):
            with self.subTest(rows=rows), self.assertRaises(ValueError):
                paired_images(rows)
