"""Rotate only BMPs recorded by successful, project-local test runs."""
from pathlib import Path
import json
import os
import re
import sys
from runtime_content import ROOT

STAMP = r"\d{8}-\d{6}-\d{6}"
RUNS = {
    "build/acceptance": STAMP,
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
    return total


def captures(folder, direct):
    cases = [folder] if direct else (p for p in folder.iterdir()
                                     if p.is_dir() and p.resolve() == p)
    for case in cases:
        for path in case.glob("*.bmp"):
            if path.is_file() and path.resolve() == path:
                stat = path.stat()
                yield path, [stat.st_size, stat.st_mtime_ns]


def rotate(folder: Path, *, full=False):
    """Call after all checks pass. Failures, unmarked runs and .keep are untouched."""
    if not folder.is_relative_to(ROOT):
        return
    group = folder.parent.relative_to(ROOT).as_posix()
    pattern = RUNS.get(group)
    if not pattern or not re.fullmatch(pattern, folder.name):
        return
    direct = group == "build-emulator/checks"
    marker = ".full-captures.json" if full else ".captures.json"
    try:
        if folder.resolve() != folder:
            return
        files = {p.relative_to(folder).as_posix(): info for p, info in captures(folder, direct)}
        if not files:
            return
        with (folder / marker).open("x", encoding="utf-8") as out:
            json.dump(files, out)
        # Newest two successful runs of each kind stay available for comparison.
        runs = sorted(p for p in folder.parent.iterdir()
                      if re.fullmatch(pattern, p.name) and p.is_dir() and p.resolve() == p
                      and (p / marker).is_file() and not (p / ".keep").exists())
        for old in runs[:-2]:
            manifest = old / marker
            if manifest.resolve() != manifest or old == folder:
                continue
            recorded = json.loads(manifest.read_text(encoding="utf-8"))
            if not isinstance(recorded, dict):
                continue
            # Enumerate real files. Never use paths from a manifest for deletion.
            for path, info in captures(old, direct):
                if recorded.get(path.relative_to(old).as_posix()) == info:
                    path.unlink()
            manifest.unlink()
    except (OSError, ValueError, RuntimeError) as error:
        print(f"Skipped capture cleanup: {error}", file=sys.stderr)
