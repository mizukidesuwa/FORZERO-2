"""Summarize contiguous intervals of one FORZERO ride CSV, without mixing graphics modes."""
import argparse
import csv
from itertools import groupby
import json
import math
from pathlib import Path


MODE = ("version build platform segment requested quality scale_pct limit target_fps fsr algorithm "
        "render_w render_h output_w output_h fg_request").split()
DETAIL = ("shadow_tier reflection_tier scenery_tier ao bloom volume_lighting fxaa_setting fsr_sharpness "
          "air_motes sky_lighting surface_response temporal_setting motion_filter_setting "
          "transfer_lighting place_dressing").split()
COUNTS = "sample real_frames generated_submits fg_available_frames fsr1_frames fsr31_frames".split()
TIMES = "elapsed_ms work_ms swap_wait_ms".split()
OPTIONAL = dict(p95_ms=float, worst_ms=float, presented=int, dropped=int, display_fps=float, gpu_samples=int, gpu_sum_ms=float,
                thermal=int, first_acquire_ms=float, second_acquire_ms=float, fg_direct_submits=int,
                acquire_samples=int, fence_wait_sum_ms=float, drawable_wait_sum_ms=float)
FIELDS = {**dict.fromkeys(COUNTS, int), **dict.fromkeys(TIMES, float), **OPTIONAL}


def parse(row):
    if None in row or None in row.values() or any(not row.get(k) for k in MODE):
        raise ValueError("missing or misaligned fields")
    for key, cast in FIELDS.items():
        if key in OPTIONAL and not row.get(key):
            row[key] = None
            continue
        value = cast(row[key])
        if not math.isfinite(value) or value < 0:
            raise ValueError(f"invalid {key}")
        row[key] = value
    n, g = row["real_frames"], row["generated_submits"]
    if (not n or not row["elapsed_ms"] or row["fg_request"] not in ("0", "1")
            or row["fsr1_frames"] + row["fsr31_frames"] > n
            or not g <= row["fg_available_frames"] <= n or (g and row["fg_request"] != "1")
            or (row["fg_direct_submits"] or 0) > min(g, row["fsr31_frames"])):
        raise ValueError("inconsistent frame counts or duration")
    if row["platform"] == "Android" and row["thermal"] is not None and row["thermal"] > 6:
        raise ValueError("invalid Android thermal status")
    if row["p95_ms"] is not None and row["worst_ms"] is not None and row["p95_ms"] > row["worst_ms"]:
        raise ValueError("p95 exceeds longest interval")
    first, second = row["first_acquire_ms"], row["second_acquire_ms"]
    if ((first is None) != (second is None) or
            first is not None and abs(first + second - row["swap_wait_ms"]) > .0020001):
        raise ValueError("inconsistent acquire times")
    # A request can remain unchanged while an unavailable provider falls back.
    row["applied"] = "off"
    if row["fsr1_frames"] or row["fsr31_frames"]:
        row["applied"] = next((name for name in ("fsr1", "fsr31") if row[name + "_frames"] == n), "mixed")


def summarize(rows):
    def total(key):
        if all(r[key] is not None for r in rows):
            return sum(r[key] for r in rows)

    def complete(key, other=None):
        # A late callback or an abandoned frame can affect just one window.
        return all(r[key] is not None and (other is None or r[other] is not None)
                   and r[key] + (r[other] if other else 0) == r["real_frames"] + r["generated_submits"]
                   for r in rows)

    n, ms = total("real_frames"), total("elapsed_ms")
    head = rows[0]
    result = dict(samples=[head["sample"], rows[-1]["sample"]], mode={k: head[k] for k in MODE},
                  applied=head["applied"],
                  details={k: head[k] for k in DETAIL} if all(head.get(k) for k in DETAIL) else None,
                  elapsed_ms=ms, real_fps=n * 1000 / ms)
    for key in COUNTS[1:] + ["fg_direct_submits", "presented", "dropped", "gpu_samples", "acquire_samples"]:
        result[key] = total(key)
    for key in ("work_ms", "swap_wait_ms", "first_acquire_ms", "second_acquire_ms"):
        result[key] = (sum(r[key] * r["real_frames"] for r in rows) / n
                       if all(r[key] is not None for r in rows) else None)
    # display_fps covers first-to-last presentation in each row. Inter-row gaps are unknown.
    result["display_fps"] = None
    if complete("presented", "dropped") and all(r["presented"] > 1 and r["display_fps"] for r in rows):
        span = sum((r["presented"] - 1) / r["display_fps"] for r in rows)
        result["display_fps"] = (result["presented"] - len(rows)) / span
    for key, counter in (("gpu", "gpu_samples"), ("fence_wait", "acquire_samples"),
                         ("drawable_wait", "acquire_samples")):
        duration = total(key + "_sum_ms")
        result[key + "_ms_per_real"] = duration / n if duration is not None and complete(counter) else None
    # The CSV contains interval percentiles, not individual frame times.
    for key, field in (("thermal_max", "thermal"), ("worst_ms", "worst_ms"), ("max_sample_p95_ms", "p95_ms")):
        result[key] = max(r[field] for r in rows) if all(r[field] is not None for r in rows) else None
    return result


def analyze(stream, first=1, last=None, full_only=False, split_thermal=False):
    reader = csv.DictReader(stream)
    if not reader.fieldnames or len(set(reader.fieldnames)) != len(reader.fieldnames):
        raise ValueError("missing or duplicate CSV header")
    rows = []
    previous = 0
    for row in reader:
        try:
            parse(row)
        except (KeyError, ValueError) as error:
            raise ValueError(f"line {reader.line_num}: {error}") from error
        sample = row["sample"]
        if sample <= previous:
            raise ValueError(f"line {reader.line_num}: unordered samples")
        previous = sample
        if sample >= first and (last is None or sample <= last) and (not full_only or row["elapsed_ms"] >= 1000):
            rows.append(row)
    if not rows:
        raise ValueError("no matching ride samples")

    def key(item):
        index, row = item
        return (row["sample"] - index, row["applied"], row["thermal"] if split_thermal else None,
                tuple(row.get(k) for k in MODE + DETAIL))

    return [summarize([row for _, row in group]) for _, group in groupby(enumerate(rows), key)]


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("csv", type=Path)
    parser.add_argument("--first", type=int, default=1)
    parser.add_argument("--last", type=int)
    parser.add_argument("--full-only", action="store_true", help="Exclude samples shorter than one second")
    parser.add_argument("--split-thermal", action="store_true", help="Start a new group when thermal state changes")
    args = parser.parse_args()
    try:
        with args.csv.open(encoding="utf-8-sig", newline="") as stream:
            print(json.dumps(analyze(stream, args.first, args.last, args.full_only, args.split_thermal),
                             indent=2, allow_nan=False))
    except (OSError, ValueError, csv.Error) as error:
        parser.error(str(error))
