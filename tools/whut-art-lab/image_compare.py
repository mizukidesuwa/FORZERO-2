"""Shared Pillow side-by-side image composer for tools/whut-art-lab."""
from __future__ import annotations

from pathlib import Path

from PIL import Image, ImageDraw


def make_side_by_side_png(
    left_bmp: Path,
    right_bmp: Path,
    dst: Path,
    left_label: str,
    right_label: str,
    title: str,
) -> None:
    im_l = Image.open(left_bmp).convert("RGB")
    im_r = Image.open(right_bmp).convert("RGB")
    w, h = im_l.size
    canvas = Image.new("RGB", (w * 2, h + 30), (24, 28, 32))
    canvas.paste(im_l, (0, 30))
    canvas.paste(im_r, (w, 30))
    draw = ImageDraw.Draw(canvas)
    draw.text((12, 8), f"{left_label}  |  {title}", fill=(220, 224, 230))
    draw.text((w + 12, 8), f"{right_label}  |  {title}", fill=(120, 230, 190))
    draw.line([(w, 0), (w, h + 30)], fill=(255, 255, 255), width=2)
    dst.parent.mkdir(parents=True, exist_ok=True)
    canvas.save(dst)
