"""Pixel-equality tests for tools/whut-art-lab/image_compare.py (DEDUP-FINAL Item 5a)."""
from __future__ import annotations

import shutil
import sys
import tempfile
import unittest
from pathlib import Path

from PIL import Image, ImageDraw

LAB_DIR = Path(__file__).resolve().parent
STUDY_DIR = LAB_DIR / "shadow-study"
REPO_ROOT = LAB_DIR.parents[1]
SCRATCH_BASE = REPO_ROOT / "build" / "scratch" / "test-whut-image-compare"
for _p in (str(LAB_DIR), str(STUDY_DIR)):
    if _p not in sys.path:
        sys.path.insert(0, _p)

import capture_compare as cc  # noqa: E402
import image_compare as ic  # noqa: E402
import run_candidate_eval as rce  # noqa: E402


def _orig_make_comparison_png(before_bmp: Path, after_bmp: Path, dst: Path, title: str):
    im_b = Image.open(before_bmp).convert("RGB")
    im_a = Image.open(after_bmp).convert("RGB")
    w, h = im_b.size
    canvas = Image.new("RGB", (w * 2, h + 30), (24, 28, 32))
    canvas.paste(im_b, (0, 30))
    canvas.paste(im_a, (w, 30))
    draw = ImageDraw.Draw(canvas)
    draw.text((12, 8), f"BEFORE  |  {title}", fill=(220, 224, 230))
    draw.text((w + 12, 8), f"AFTER   |  {title}", fill=(120, 230, 190))
    draw.line([(w, 0), (w, h + 30)], fill=(255, 255, 255), width=2)
    dst.parent.mkdir(parents=True, exist_ok=True)
    canvas.save(dst)


def _orig_make_pair_png(left_bmp: Path, right_bmp: Path, dst: Path, left_lbl: str, right_lbl: str, title: str):
    im_l = Image.open(left_bmp).convert("RGB")
    im_r = Image.open(right_bmp).convert("RGB")
    w, h = im_l.size
    canvas = Image.new("RGB", (w * 2, h + 30), (24, 28, 32))
    canvas.paste(im_l, (0, 30))
    canvas.paste(im_r, (w, 30))
    draw = ImageDraw.Draw(canvas)
    draw.text((12, 8), f"{left_lbl}  |  {title}", fill=(220, 224, 230))
    draw.text((w + 12, 8), f"{right_lbl}  |  {title}", fill=(120, 230, 190))
    draw.line([(w, 0), (w, h + 30)], fill=(255, 255, 255), width=2)
    dst.parent.mkdir(parents=True, exist_ok=True)
    canvas.save(dst)


class TestImageCompare(unittest.TestCase):
    def setUp(self) -> None:
        SCRATCH_BASE.mkdir(parents=True, exist_ok=True)
        self.tmp = Path(tempfile.mkdtemp(prefix="imgcmp-", dir=SCRATCH_BASE))

    def tearDown(self) -> None:
        if self.tmp.exists():
            shutil.rmtree(self.tmp)

    def test_pixel_exact_parity_for_both_wrappers(self) -> None:
        left = self.tmp / "left.bmp"
        right = self.tmp / "right.bmp"
        im_l = Image.new("RGB", (128, 72), (30, 60, 90))
        im_r = Image.new("RGB", (128, 72), (90, 40, 20))
        ImageDraw.Draw(im_l).rectangle([10, 10, 60, 50], fill=(240, 200, 40))
        ImageDraw.Draw(im_r).ellipse([20, 15, 100, 65], fill=(40, 220, 180))
        im_l.save(left)
        im_r.save(right)

        c_exp = self.tmp / "c_exp.png"
        c_got = self.tmp / "c_got.png"
        _orig_make_comparison_png(left, right, c_exp, "approach frame-001")
        cc.make_comparison_png(left, right, c_got, "approach frame-001")
        with Image.open(c_exp) as a, Image.open(c_got) as b:
            self.assertEqual(a.mode, b.mode)
            self.assertEqual(a.size, b.size)
            self.assertEqual(a.tobytes(), b.tobytes())

        p_exp = self.tmp / "p_exp.png"
        p_got = self.tmp / "p_got.png"
        _orig_make_pair_png(left, right, p_exp, "V5 (CURRENT)", "V6 (CANDIDATE)", "closeup tick40")
        rce.make_pair_png(left, right, p_got, "V5 (CURRENT)", "V6 (CANDIDATE)", "closeup tick40")
        with Image.open(p_exp) as a, Image.open(p_got) as b:
            self.assertEqual(a.mode, b.mode)
            self.assertEqual(a.size, b.size)
            self.assertEqual(a.tobytes(), b.tobytes())


if __name__ == "__main__":
    unittest.main()
