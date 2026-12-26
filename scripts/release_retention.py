"""Preview old local release cleanup. --apply requires an intact current release."""
import argparse
import json
from pathlib import Path
import re
from zipfile import BadZipFile, ZipFile

from release_version import BUILD, PREFIX, VERSION
from runtime_content import ROOT, digest

OUT = ROOT / "build/delivery"
SUFFIXES = ("-Windows-x64.zip", "-arm64.apk", "-iOS-source.zip", "-source.zip")
RELEASE = re.compile(r"FORZERO-2-v(\d+\.\d+\.\d+(?:-(?:alpha|beta|rc)\.\d+)?)-SHA256SUMS\.txt")


def regular(path: Path):
    return path.is_file() and path.resolve() == path and not path.is_symlink()


def checked_release(prefix, version):
    manifest = OUT / (prefix + "-SHA256SUMS.txt")
    if not regular(manifest):
        raise ValueError("Missing or redirected manifest")
    sums = {}
    for line in manifest.read_text(encoding="ascii").splitlines():
        sha, name = line.split("  ", 1)
        if name in sums:
            raise ValueError("Duplicate checksum")
        sums[name] = sha
    # Only construct paths from known names. Comparison videos and reports stay.
    packages = [OUT / (prefix + suffix) for suffix in SUFFIXES]
    for path in packages:
        if not regular(path) or sums.get(path.name) != digest(path):
            raise ValueError("Missing or changed package: " + path.name)
    with ZipFile(packages[-1]) as source:
        meta = json.loads(source.read(prefix + "-source/version.json"))
    if meta["version"] != version or type(meta["build"]) is not int:
        raise ValueError("Unexpected version manifest")
    if len(sums) == len(packages):
        packages.append(manifest)
    return meta["build"], packages


def installed_files(archive):
    """Only remove files identical to the old ZIP. Never descend into saves."""
    folder = archive.with_suffix("")
    if not folder.exists():
        return []
    if not folder.is_dir() or folder.resolve() != folder:
        raise ValueError("Redirected installation")
    files = []
    with ZipFile(archive) as z:
        for entry in z.infolist():
            parts = entry.filename.split("/")
            if (parts[0] != folder.name or len(parts) < 2 or
                    any(p.lower() in ("", ".", "..", "saves", "save", ".git", ".keep")
                        or "\\" in p or ":" in p for p in parts)):
                raise ValueError("Unexpected installation path")
            path = folder.joinpath(*parts[1:])
            if not regular(path) or path.read_bytes() != z.read(entry):
                raise ValueError("Modified installation: " + str(path))
            files.append(path)
    return files


def _version_key(version: str):
    match = re.fullmatch(r"(\d+)\.(\d+)\.(\d+)(?:-(alpha|beta|rc)\.(\d+))?", version)
    if not match:
        return (0, 0, 0, 0, 0)
    major, minor, patch, pre, num = match.groups()
    stage = {"alpha": 1, "beta": 2, "rc": 3}.get(pre, 4)
    return (int(major), int(minor), int(patch), stage, int(num or 0))


def _prune_emulator_apks(*, apply=False, keep_latest: int):
    folder = ROOT / "build-emulator"
    if not folder.is_dir() or folder.resolve() != folder:
        return 0
    apk_re = re.compile(r"(FORZERO-2-v(\d+\.\d+\.\d+(?:-(?:alpha|beta|rc)\.\d+)?))-x86_64\.apk")
    keep_prefix = None
    marker = folder / ".last-emulator.json"
    if keep_latest >= 1 and marker.exists() and regular(marker):
        try:
            keep_prefix = json.loads(marker.read_text(encoding="utf-8")).get("prefix")
        except (OSError, ValueError):
            keep_prefix = None
    candidates = []
    for path in folder.glob("FORZERO-2-v*-x86_64.apk"):
        match = apk_re.fullmatch(path.name)
        if not match or not regular(path):
            continue
        prefix = match[1]
        if (folder / (prefix + ".keep")).exists():
            continue
        candidates.append((_version_key(match[2]), path.stat().st_mtime_ns, prefix, path))
    candidates.sort(reverse=True)
    keep_count = max(keep_latest, 0)
    total = 0
    for idx, (_, _, prefix, path) in enumerate(candidates):
        if idx < keep_count or (keep_prefix and prefix == keep_prefix):
            continue
        size = path.stat().st_size
        if apply:
            path.unlink()
        print("Removed" if apply else "Would remove", path.name, f"{size} bytes")
        total += size
    return total


def _remove_release_bundle(prefix, version, *, apply=False):
    folder = OUT / (prefix + "-Windows-x64")
    if (OUT / (prefix + ".keep")).exists() or (folder / ".keep").exists():
        return 0
    build, packages = checked_release(prefix, version)
    installed = installed_files(packages[0])
    files = installed + packages
    size = sum(p.stat().st_size for p in files)
    if apply:
        for path in files:
            path.unlink()
        # rmdir cannot remove saves, user additions or other non-empty folders.
        parents = {d for p in installed for d in p.parents if d.is_relative_to(folder)}
        for directory in sorted(parents, key=lambda p: -len(p.parts)):
            if directory.resolve() == directory and not any(directory.iterdir()):
                directory.rmdir()
    print("Removed" if apply else "Would remove", prefix, len(files), "files,", size, "bytes")
    return size


def prune(*, apply=False, keep_latest: int | None = None):
    if keep_latest is not None:
        if keep_latest < 0:
            raise ValueError("--keep-latest must be >= 0")
        total = 0
        if OUT.is_dir():
            if OUT.resolve() != OUT:
                raise ValueError("Redirected delivery directory")
            verified = []
            for manifest in sorted(OUT.glob("FORZERO-2-v*-SHA256SUMS.txt")):
                match = RELEASE.fullmatch(manifest.name)
                if not match:
                    continue
                prefix = "FORZERO-2-v" + match[1]
                try:
                    build, _ = checked_release(prefix, match[1])
                    verified.append((build, prefix, match[1]))
                except (OSError, ValueError, KeyError, BadZipFile) as error:
                    print("Skipped unverified release", prefix, error)
            verified.sort(reverse=True)
            for _, prefix, version in verified[keep_latest:]:
                try:
                    total += _remove_release_bundle(prefix, version, apply=apply)
                except (OSError, ValueError, KeyError, BadZipFile) as error:
                    print("Cleanup incomplete for", prefix, error)
        total += _prune_emulator_apks(apply=apply, keep_latest=keep_latest)
        print("Removed" if apply else "Reclaimable", f"{total/1e9:.3f} GB")
        return total

    if OUT.resolve() != OUT or checked_release(PREFIX, VERSION)[0] != BUILD:
        raise ValueError("Current release not verified")
    total = 0
    for manifest in sorted(OUT.glob("FORZERO-2-v*-SHA256SUMS.txt")):
        match = RELEASE.fullmatch(manifest.name)
        if not match:
            continue
        prefix = "FORZERO-2-v" + match[1]
        folder = OUT / (prefix + "-Windows-x64")
        if prefix == PREFIX or (OUT / (prefix + ".keep")).exists() or (folder / ".keep").exists():
            continue
        try:
            build, _ = checked_release(prefix, match[1])
            if not 0 < build < BUILD:
                continue
            total += _remove_release_bundle(prefix, match[1], apply=apply)
        except (OSError, ValueError, KeyError, BadZipFile) as error:
            print("Cleanup incomplete for", prefix, error)
    print("Removed" if apply else "Reclaimable", f"{total/1e9:.3f} GB")
    return total



def record_emulator(apk: Path):
    """Keep the last successful emulator build. Skip changed and pinned files."""
    folder = ROOT / "build-emulator"
    marker = folder / ".last-emulator.json"
    if apk != folder / (PREFIX + "-x86_64.apk") or not regular(apk):
        return
    current = {"prefix": PREFIX, "build": BUILD, "sha256": digest(apk)}
    if marker.exists():
        if not regular(marker):
            return
        previous = json.loads(marker.read_text(encoding="utf-8"))
        old = previous["prefix"]
        if not RELEASE.fullmatch(old + "-SHA256SUMS.txt") or previous["build"] > BUILD:
            return
        path = folder / (old + "-x86_64.apk")
        if (previous["build"] < BUILD and old != PREFIX and regular(path)
                and not (folder / (old + ".keep")).exists() and digest(path) == previous["sha256"]):
            path.unlink()
    from tempfile import NamedTemporaryFile
    with NamedTemporaryFile("w", dir=folder, delete=False, encoding="utf-8") as temp:
        json.dump(current, temp)
    Path(temp.name).replace(marker)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--apply", action="store_true")
    parser.add_argument("--keep-latest", type=int, default=None, help="Keep N newest verified releases even if version.json is not yet packaged")
    args = parser.parse_args()
    from capture_retention import storage_report
    prune(apply=args.apply, keep_latest=args.keep_latest)
    storage_report(limit=0)
