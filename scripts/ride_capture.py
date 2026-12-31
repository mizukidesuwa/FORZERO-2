"""Use the same request to run and verify a scripted Windows client capture."""
from collections.abc import Sequence
from dataclasses import dataclass
import json
import math
from pathlib import Path
import struct

from runtime_content import checked


def _finite_float(token: str) -> float:
    value = float(token)
    if not math.isfinite(value):
        raise ValueError(f"non-finite motion value {token}")
    return value


# Python accepts both non-standard NaN/Infinity and overflowing exponents.
_MOTION = json.JSONDecoder(parse_constant=_finite_float, parse_float=_finite_float)


def motion_row(line: str, path: Path, line_number: int) -> dict:
    try:
        row = _MOTION.decode(line)
    except ValueError as exc:
        raise ValueError(f"{path}:{line_number}: {exc}") from exc
    if not isinstance(row, dict):
        raise ValueError(f"{path}:{line_number}: expected a motion record")
    return row


def read_motion(folder: Path, last_tick: int) -> list[dict]:
    """CameraTrace records one frame per two 120 Hz simulation steps."""
    if last_tick <= 0 or last_tick % 2:
        raise ValueError(f"Expected a positive even final tick, got {last_tick}")
    path = checked(folder / "motion.jsonl")
    rows = []
    with path.open(encoding="utf8") as stream:
        for line_number, line in enumerate(stream, 1):
            expected = 2 * line_number
            if expected > last_tick:
                raise ValueError(f"{path}:{line_number}: extra frame after tick {last_tick}")
            row = motion_row(line, path, line_number)
            tick = row.get("tick")
            if type(tick) is not int or tick != expected:
                raise ValueError(f"{path}:{line_number}: expected tick {expected}, got {tick!r}")
            rows.append(row)
    if len(rows) * 2 != last_tick:
        raise ValueError(f"{path}: missing tick {2 * len(rows) + 2} through {last_tick}")
    return rows


def bmp_pixels(path: Path, size: tuple[int, int]) -> memoryview:
    """The client saves full-size 32-bit SDL surfaces, including the BMP header."""
    data = checked(path).read_bytes()
    if len(data) < 54:
        raise ValueError(f"Truncated BMP header: {path}")
    magic, length, offset, dib, width, height, planes, bits, compression = struct.unpack_from(
        "<2sI4xIIiiHHI", data)
    if (magic != b"BM" or length != len(data) or dib < 40 or offset < 14 + dib
            or (width, height) != size or (planes, bits) != (1, 32) or compression not in (0, 3)
            or len(data) != offset + width * height * 4):
        raise ValueError(f"Incomplete or wrong-sized BMP: {path}, expected {size} at 32 bits")
    return memoryview(data)[offset:]


@dataclass(frozen=True)
class RideCapture:
    ticks: Sequence[int]
    size: tuple[int, int] = (960, 540)
    last_tick: int | None = None

    def __post_init__(self):
        # Freeze the caller's schedule so the launch and validation cannot diverge.
        object.__setattr__(self, "ticks", tuple(self.ticks))
        if not self.ticks or self.ticks[-1] > self.end:
            raise ValueError("Expected capture ticks within the requested ride")

    @property
    def end(self) -> int:
        return self.ticks[-1] if self.last_tick is None else self.last_tick

    def arguments(self) -> list[str]:
        return [f"--width={self.size[0]}", f"--height={self.size[1]}",
                "--capture-ticks=" + ",".join(map(str, self.ticks)), f"--exit-after-ticks={self.end}"]

    def frames(self, folder: Path) -> list[Path]:
        return [folder / f"frame-{i:02d}-tick{tick}.bmp" for i, tick in enumerate(self.ticks, 1)]

    def read(self, folder: Path) -> list[dict]:
        rows = read_motion(folder, self.end)
        frames = self.frames(folder)
        mismatch = set(frames) ^ set(folder.glob("*.bmp"))
        if mismatch:
            raise ValueError(f"Missing or unexpected frames in {folder}: {sorted(p.name for p in mismatch)}")
        for path in frames:
            bmp_pixels(path, self.size)
        return rows
