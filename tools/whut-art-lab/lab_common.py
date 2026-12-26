"""Shared stdlib-only path-safety and file-digest helpers for tools/whut-art-lab."""
from __future__ import annotations

import hashlib
import os
import secrets
import stat
from collections.abc import Callable
from datetime import datetime
from pathlib import Path

SHA256_CHUNK_BYTES = 1024 * 1024


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(SHA256_CHUNK_BYTES), b""):
            h.update(chunk)
    return h.hexdigest()


def is_reparse_or_symlink(path: Path) -> bool:
    try:
        if path.is_symlink():
            return True
        st = os.lstat(path)
    except OSError:
        return False
    if stat.S_ISLNK(st.st_mode):
        return True
    file_attrs = getattr(st, "st_file_attributes", 0)
    reparse_flag = getattr(stat, "FILE_ATTRIBUTE_REPARSE_POINT", 0x0400)
    return bool(file_attrs & reparse_flag)


def check_no_reparse_in_path(path: Path) -> str | None:
    cur = Path(os.path.abspath(str(path)))
    while True:
        if is_reparse_or_symlink(cur):
            return f"Refusing symlink or reparse point/junction: {cur}"
        parent = cur.parent
        if parent == cur:
            break
        cur = parent
    return None


def make_unique_out_dir_under(root_dir: Path, prefix: str) -> Path:
    stamp = datetime.now().strftime("%Y%m%d-%H%M%S")
    while True:
        cand = root_dir / f"{prefix}-{stamp}-{os.getpid()}-{secrets.token_hex(2)}"
        if not cand.exists() and not is_reparse_or_symlink(cand):
            return cand


def validate_empty_out_dir(
    raw: Path | None,
    *,
    make_default: Callable[[], Path],
    extra_check: Callable[[Path], str | None] | None = None,
) -> tuple[Path | None, str | None]:
    if raw is None:
        out_dir = make_default()
        err = check_no_reparse_in_path(out_dir)
        if err:
            return None, err
        if extra_check is not None:
            extra_err = extra_check(out_dir)
            if extra_err:
                return None, extra_err
        return out_dir, None

    out_dir = Path(os.path.abspath(str(raw)))
    err = check_no_reparse_in_path(out_dir)
    if err:
        return None, err
    if extra_check is not None:
        extra_err = extra_check(out_dir)
        if extra_err:
            return None, extra_err
    if out_dir.exists():
        if not out_dir.is_dir():
            return None, f"Output path exists and is not a directory: {out_dir}"
        entries = list(out_dir.iterdir())
        if entries:
            return None, f"Refusing non-empty output directory ({len(entries)} existing entries): {out_dir}"
    return out_dir, None
