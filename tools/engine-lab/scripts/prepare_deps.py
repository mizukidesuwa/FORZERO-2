"""Explicit dependency preparation and offline verification for FORZERO 2 engine-lab.

Downloads only pinned official upstream release commits into <evidence-dir>/cache/.
Supports --offline mode with zero network calls and strict SHA-256 verification.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import shutil
import sys
import tarfile
import tempfile
import urllib.request

_SCRIPT_DIR = str(Path(__file__).resolve().parent)
if _SCRIPT_DIR not in sys.path:
    sys.path.insert(0, _SCRIPT_DIR)
from lab_hash import sha256_file  # noqa: E402

DEFAULT_LOCK = Path(__file__).resolve().parent.parent / "deps_lock.json"


def safe_extract_tar(archive: Path, dest_dir: Path) -> Path:
    dest_dir.mkdir(parents=True, exist_ok=True)
    dest_resolved = dest_dir.resolve()
    top_dirs: set[str] = set()
    with tarfile.open(archive, "r:gz") as tf:
        for member in tf.getmembers():
            if member.issym() or member.islnk():
                raise ValueError(f"Refusing symlink/hardlink in tarball: {member.name}")
            parts = Path(member.name).parts
            if not parts or parts[0].startswith("/") or ".." in parts:
                raise ValueError(f"Refusing unsafe tar path: {member.name}")
            target = (dest_resolved / member.name).resolve()
            if not target.is_relative_to(dest_resolved):
                raise ValueError(f"Tar member escapes destination: {member.name}")
            top_dirs.add(parts[0])
        tf.extractall(dest_resolved)
    if len(top_dirs) != 1:
        raise ValueError(f"Expected single top-level directory in {archive}, got {sorted(top_dirs)}")
    return dest_resolved / next(iter(top_dirs))


def download_file(url: str, dest: Path) -> None:
    dest.parent.mkdir(parents=True, exist_ok=True)
    req = urllib.request.Request(url, headers={"User-Agent": "forzero-engine-lab/1.0"})
    with tempfile.NamedTemporaryFile(dir=dest.parent, suffix=".download", delete=False) as tmp:
        tmp_path = Path(tmp.name)
    try:
        with urllib.request.urlopen(req, timeout=60) as resp:
            if resp.status != 200:
                raise RuntimeError(f"HTTP {resp.status} for {url}")
            with tmp_path.open("wb") as out:
                shutil.copyfileobj(resp, out)
        tmp_path.replace(dest)
    except Exception:
        tmp_path.unlink(missing_ok=True)
        raise


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cache-dir", type=Path, required=True, help="Target cache directory under build/acceptance/")
    parser.add_argument("--lock-file", type=Path, default=DEFAULT_LOCK)
    parser.add_argument("--offline", action="store_true", help="Verify cache only; forbid any network access")
    parser.add_argument("--pin-missing", action="store_true", help="Record verified SHA-256 into lock file when null")
    args = parser.parse_args()

    cache_dir = args.cache_dir.resolve()
    archives_dir = cache_dir / "archives"
    lock_data = json.loads(args.lock_file.read_text(encoding="utf-8"))
    lock_changed = False

    manifest_entries = []
    for dep in lock_data["dependencies"]:
        name = dep["name"]
        archive_path = archives_dir / dep["archive_name"]
        expected_sha = dep.get("archive_sha256")

        if not archive_path.is_file():
            if args.offline:
                raise FileNotFoundError(f"Offline mode: missing cached archive {archive_path}")
            print(f"[download] {name} {dep['version']} ({dep['commit'][:12]}) <- {dep['url']}", flush=True)
            download_file(dep["url"], archive_path)

        actual_sha = sha256_file(archive_path)
        if expected_sha is None:
            if args.offline or not args.pin_missing:
                raise ValueError(f"No pinned SHA-256 for {name}; rerun with --pin-missing when downloading")
            dep["archive_sha256"] = actual_sha
            expected_sha = actual_sha
            lock_changed = True
            print(f"[pin] {name} sha256={actual_sha}", flush=True)
        elif actual_sha != expected_sha:
            raise ValueError(f"SHA-256 mismatch for {archive_path}: expected {expected_sha}, got {actual_sha}")

        extract_root = cache_dir / name
        src_dir = None
        if extract_root.is_dir():
            subdirs = [p for p in extract_root.iterdir() if p.is_dir()]
            if len(subdirs) == 1:
                src_dir = subdirs[0]
        if src_dir is None:
            if args.offline:
                raise FileNotFoundError(f"Offline mode: missing extracted source dir under {extract_root}")
            if extract_root.exists():
                shutil.rmtree(extract_root)
            src_dir = safe_extract_tar(archive_path, extract_root)

        file_hashes = {}
        for rel in dep["required_files"]:
            fp = src_dir / rel
            if not fp.is_file():
                raise FileNotFoundError(f"Missing required file for {name}: {fp}")
            file_hashes[rel] = sha256_file(fp)

        lic_path = src_dir / dep["license_file"]
        manifest_entries.append({
            "name": name,
            "repo": dep["repo"],
            "version": dep["version"],
            "commit": dep["commit"],
            "url": dep["url"],
            "archive_path": str(archive_path),
            "archive_sha256": actual_sha,
            "archive_bytes": archive_path.stat().st_size,
            "source_dir": str(src_dir),
            "license_path": str(lic_path),
            "license_sha256": sha256_file(lic_path),
            "required_file_sha256": file_hashes,
        })
        print(f"[OK] {name} {dep['version']} verified at {src_dir}", flush=True)

    if lock_changed:
        args.lock_file.write_text(json.dumps(lock_data, indent=2) + "\n", encoding="utf-8")
        print(f"[OK] Updated pinned hashes in {args.lock_file}", flush=True)

    cache_dir.mkdir(parents=True, exist_ok=True)
    manifest = {
        "schema_version": 1,
        "offline": args.offline,
        "lock_file": str(args.lock_file.resolve()),
        "dependencies": manifest_entries,
    }
    manifest_path = cache_dir / "manifest.json"
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"[OK] Wrote {manifest_path}", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
