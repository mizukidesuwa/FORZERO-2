"""Compare full physics traces from the cone and barrier rewind client checks."""
import argparse
import math
from pathlib import Path

FIELDS = (
    "step tick sim_time traffic_time replay gas pressure brake brake_pressure "
    "digital_brake steer has_steering left right sprint brake_press speed x z "
    "heading yaw lateral hits breaks load object_hits"
).split()
BRANCH = 456
LEAD_IN = 96


def compare(path: Path) -> None:
    lines = path.read_text(encoding="utf-8", errors="replace").splitlines()
    if not any(line.startswith(("[PASS] light rewind ", "[PASS] light barrier-rewind", "[PASS] light ballast-rewind")) for line in lines):
        raise ValueError("missing successful rewind check")
    if not any(line.startswith("[OK]") for line in lines):
        raise ValueError("missing clean client exit")
    steps = [line.split() for line in lines if line.startswith("[step] ")]
    if len(steps) < 2 * BRANCH:
        raise ValueError(f"need two complete {BRANCH}-step traces, found {len(steps)} steps")
    for tick, row in enumerate(steps):
        if len(row) < len(FIELDS) or (len(row) - len(FIELDS)) % 20:
            raise ValueError(f"malformed body data at step {tick}")
        if int(row[1]) != tick or int(row[4]) != int(BRANCH <= tick < BRANCH + LEAD_IN):
            raise ValueError(f"incorrect step number or replay flag at step {tick}")
    # Wall timeline advances. Traffic time, controls, rider and bodies must agree.
    for tick, (a, b) in enumerate(zip(steps[:BRANCH], steps[BRANCH:])):
        if len(a) != len(b):
            raise ValueError(f"body count changed at {tick}/{tick + BRANCH}")
        for i in (3, *range(5, len(a))):
            x, y = float(a[i]), float(b[i])
            if not (math.isfinite(x) and math.isfinite(y)) or abs(x - y) > 1e-9:
                name = FIELDS[i] if i < len(FIELDS) else f"body field {i - len(FIELDS)}"
                raise ValueError(f"{tick}/{tick + BRANCH} {name}: {x} vs {y}")
    if int(steps[BRANCH + LEAD_IN][5]) != 1:
        raise ValueError("accelerator missing at takeover")
    if not any(int(step[22]) or int(step[25]) for step in steps[:BRANCH]):
        raise ValueError("no object contact in reference trace")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("logs", nargs="+", type=Path)
    failed = False
    for path in parser.parse_args().logs:
        try:
            compare(path)
        except (OSError, ValueError) as error:
            print(f"FAIL {path}: {error}")
            failed = True
        else:
            print(f"PASS {path}: {LEAD_IN} replay + {BRANCH - LEAD_IN} live steps")
    return int(failed)


if __name__ == "__main__":
    raise SystemExit(main())
