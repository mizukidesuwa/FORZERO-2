"""Rotate only BMPs recorded by successful, project-local test runs."""
from pathlib import Path
import argparse
import json
import os
import re
import sys
from runtime_content import ROOT, digest

STAMP = r"\d{8}-\d{6}-\d{6}"
RUNS = {
    "build/acceptance": STAMP,
    "build/performance": r"[\w-]+",
    "build/portable-check": STAMP,
    "build-emulator": "suite-" + STAMP,
    "build-emulator/checks": r"test-\d+",
}


def storage_report(*, limit=25_000_000_000):
    """Report large build directories, including manually generated files."""
    def size(entry):
        if getattr(entry.stat(follow_symlinks=False), "st_file_attributes", 0) & 1024 or entry.is_symlink():
            return 0
        if entry.is_dir(follow_symlinks=False):
            with os.scandir(entry.path) as children:
                return sum(size(child) for child in children)
        return entry.stat(follow_symlinks=False).st_size

    groups = {}
    try:
        for name in ("build", "build-emulator", "build-android"):
            folder = ROOT / name
            if not folder.is_dir() or folder.resolve() != folder:
                continue
            with os.scandir(folder) as entries:
                for entry in entries:
                    key = name + "/" + entry.name if entry.is_dir(follow_symlinks=False) else name + "/*"
                    groups[key] = groups.get(key, 0) + size(entry)
    except OSError as error:
        print("Storage scan skipped:", error, file=sys.stderr)
        return
    total = sum(groups.values())
    if total >= limit:
        print(f"Build storage: {total/1e9:.2f} GB. Largest directories:", file=sys.stderr)
        for key in sorted(groups, key=groups.get, reverse=True)[:6]:
            print(f"  {groups[key]/1e9:.2f} GB  {key}", file=sys.stderr)
        try:
            from storage_policy import EPHEMERAL_RULES, find_unknown_dirs, iter_rule_matches
            unknown = find_unknown_dirs(ROOT)
            if unknown:
                names = ", ".join(p.relative_to(ROOT).as_posix() for p, _ in unknown[:5])
                suffix = f" (+{len(unknown) - 5})" if len(unknown) > 5 else ""
                print(f"Unregistered build dirs ({len(unknown)}): {names}{suffix}", file=sys.stderr)
            ephemeral = list(iter_rule_matches(EPHEMERAL_RULES, ROOT))
            if ephemeral:
                names = ", ".join(p.relative_to(ROOT).as_posix() for _, p in ephemeral[:5])
                suffix = f" (+{len(ephemeral) - 5})" if len(ephemeral) > 5 else ""
                print(f"Ephemeral dirs ({len(ephemeral)}): {names}{suffix}", file=sys.stderr)
            print("Run: python -B scripts/storage_gc.py", file=sys.stderr)
        except Exception:
            pass
    return total


def local(path):
    return path.resolve() == path and not path.is_symlink() and not (
        getattr(path.lstat(), "st_file_attributes", 0) & 1024)


def protected(folder):
    while folder != ROOT:
        if not local(folder) or os.path.lexists(folder / ".keep"):
            return True
        folder = folder.parent
    return False


def captures(folder, direct):
    cases = [folder] if direct else (p for p in folder.iterdir()
                                     if p.is_dir() and local(p) and not (p / ".keep").exists())
    for case in cases:
        for path in case.glob("*.bmp"):
            if path.is_file() and local(path):
                stat = path.stat()
                yield path, [stat.st_size, stat.st_mtime_ns]


def manifests(group, marker):
    parent = ROOT / group
    if not parent.is_dir() or protected(parent):
        return
    for folder in parent.iterdir():
        if not re.fullmatch(RUNS[group], folder.name) or not folder.is_dir():
            continue
        path = folder / marker
        try:
            if protected(folder) or not path.is_file() or not local(path):
                continue
            data = json.loads(path.read_text(encoding="utf-8"))
            if not isinstance(data, dict) or not data:
                continue
            bucket = data.get("series", "")
            files = data.get("files", data)
            if (not isinstance(bucket, str) or not isinstance(files, dict) or not files
                    or (group == "build/performance" and not bucket)
                    or not all(k.endswith(".bmp") and isinstance(v, list) and len(v) in (2, 3)
                               for k, v in files.items())):
                continue
            yield bucket, path.stat().st_mtime_ns, path, files
        except (OSError, ValueError, RuntimeError) as error:
            print("Skipped capture manifest", path, error, file=sys.stderr)


def prune(group, marker, *, apply=False, current=None, only_series=None):
    # Order by completion, since performance labels are arbitrary.
    batches = {}
    for series, stamp, manifest, files in manifests(group, marker):
        if only_series is not None and series != only_series:
            continue
        batches.setdefault(series, []).append((stamp, manifest, files))
    total = 0
    for runs in batches.values():
        for _, manifest, files in sorted(runs)[:-2]:
            folder = manifest.parent
            if folder == current:
                continue
            try:
                count = size = 0
                # Enumerate actual files. Never construct deletion paths from JSON keys.
                for path, info in captures(folder, group == "build-emulator/checks"):
                    expected = files.get(path.relative_to(folder).as_posix())
                    if not expected or expected[:2] != info or protected(path.parent):
                        continue
                    if len(expected) == 3 and digest(path) != expected[2]:
                        continue
                    if apply:
                        path.unlink()
                    size += info[0]
                    count += 1
                if count:
                    print("Removed" if apply else "Would remove", folder, count, "BMP,", size, "bytes")
                total += size
                if apply and count == len(files) and not protected(folder):
                    manifest.unlink()
            except (OSError, RuntimeError) as error:
                print("Skipped capture cleanup", folder, error, file=sys.stderr)
    return total


def rotate(folder: Path, *, full=False, series=""):
    """Call only after success. Leave failures, manual runs and pinned evidence alone."""
    if not folder.is_relative_to(ROOT) or folder == ROOT:
        return
    group = folder.parent.relative_to(ROOT).as_posix()
    if group not in RUNS or not re.fullmatch(RUNS[group], folder.name):
        return
    marker = ".full-captures.json" if full else ".captures.json"
    try:
        if protected(folder) or (group == "build/performance" and not series):
            return
        files = {p.relative_to(folder).as_posix(): info + [digest(p)]
                 for p, info in captures(folder, group == "build-emulator/checks")}
        if not files:
            return
        with (folder / marker).open("x", encoding="utf-8") as out:
            json.dump(dict(series=series, files=files), out)
        prune(group, marker, apply=True, current=folder, only_series=series)
    except (OSError, ValueError, RuntimeError) as error:
        print("Skipped capture cleanup:", error, file=sys.stderr)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--apply", action="store_true", help="Remove eligible BMPs after the two newest runs")
    args = parser.parse_args()
    total = sum(prune(group, marker, apply=args.apply) for group in RUNS
                for marker in (".captures.json", ".full-captures.json"))
    print("Removed" if args.apply else "Reclaimable", f"{total/2**20:.1f} MiB")
    storage_report(limit=0)
