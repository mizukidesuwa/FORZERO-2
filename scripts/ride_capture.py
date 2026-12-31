"""Read scripted Windows client captures against the requested simulation ticks."""
import json
from pathlib import Path

from runtime_content import checked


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
            try:
                row = json.loads(line)
            except ValueError as exc:
                raise ValueError(f"{path}:{line_number}: {exc}") from exc
            tick = row.get("tick") if isinstance(row, dict) else None
            if type(tick) is not int or tick != expected:
                raise ValueError(f"{path}:{line_number}: expected tick {expected}, got {tick!r}")
            rows.append(row)
    if len(rows) * 2 != last_tick:
        raise ValueError(f"{path}: missing tick {2 * len(rows) + 2} through {last_tick}")
    return rows
