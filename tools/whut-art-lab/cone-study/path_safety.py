"""Strict stdlib-only path-safety checks for tools/whut-art-lab/cone-study.

Deliberately does NOT import `lab_common.py` because lab_common swallows all
OSError exceptions (fail-open). This module treats only missing-path errors
(FileNotFoundError, NotADirectoryError) as absent and propagates real access
errors such as PermissionError, while inspecting raw link segments BEFORE
collapsing `..` or calling `exists()` (so dangling symlinks/junctions are caught).
"""
from __future__ import annotations

import os
import secrets
import stat
from datetime import datetime
from pathlib import Path

_REPARSE_FLAG = getattr(stat, "FILE_ATTRIBUTE_REPARSE_POINT", 0x0400)


def is_reparse_or_symlink(path: Path) -> bool:
    """Return True if `path` itself is a symlink or Windows reparse point/junction.

    Does NOT call `path.exists()`, so dangling symlinks/junctions return True.
    Only FileNotFoundError / NotADirectoryError return False; other OSErrors propagate.
    """
    try:
        st = os.lstat(path)
    except (FileNotFoundError, NotADirectoryError):
        return False
    if stat.S_ISLNK(st.st_mode):
        return True
    attrs = getattr(st, "st_file_attributes", 0)
    return bool(attrs & _REPARSE_FLAG)


def _iter_raw_prefixes(raw_path: Path) -> list[Path]:
    """Enumerate every named prefix segment of `raw_path` without resolving `..`."""
    parts = raw_path.parts
    if not parts:
        return []
    prefixes: list[Path] = []
    cur = Path(parts[0])
    prefixes.append(cur)
    for part in parts[1:]:
        if part in ("", "."):
            continue
        if part == "..":
            # Keep inspecting lexical parent without passing '..' directly to lstat.
            if cur.parent != cur:
                cur = cur.parent
            continue
        cur = cur / part
        prefixes.append(cur)
    return prefixes


def check_no_reparse_in_path(
    path: Path,
    *,
    base_dir: Path | None = None,
    message_prefix: str = "Refusing symlink or reparse point/junction",
) -> str | None:
    """Check raw lexical segments (including before `..`) and every ancestor to root."""
    if path.is_absolute():
        anchored = path
    else:
        anchor_root = base_dir if base_dir is not None else Path.cwd()
        anchored = anchor_root / path

    checked: set[str] = set()

    # 1. Inspect raw lexical path segments BEFORE collapsing '..' (catches `junc/../out`).
    for candidate in _iter_raw_prefixes(anchored):
        key = os.path.normcase(str(candidate))
        if key in checked:
            continue
        checked.add(key)
        if is_reparse_or_symlink(candidate):
            return f"{message_prefix}: {candidate}"

    # 2. Walk upward from abspath() to filesystem root to verify all ancestors.
    cur = Path(os.path.abspath(str(anchored)))
    while True:
        key = os.path.normcase(str(cur))
        if key not in checked:
            checked.add(key)
            if is_reparse_or_symlink(cur):
                return f"{message_prefix}: {cur}"
        parent = cur.parent
        if parent == cur:
            break
        cur = parent
    return None


def make_unique_subdir(root_dir: Path, prefix: str) -> Path:
    stamp = datetime.now().strftime("%Y%m%d-%H%M%S")
    while True:
        cand = root_dir / f"{prefix}-{stamp}-{os.getpid()}-{secrets.token_hex(2)}"
        if not is_reparse_or_symlink(cand) and not cand.exists():
            return cand


def validate_out_dir(
    requested: Path | str | None,
    *,
    preview_root: Path,
    unique_prefix: str,
    base_dir: Path | None = None,
    require_under_preview_root: bool = False,
    create: bool = False,
    reparse_prefix: str = "Refusing symlink or reparse point/junction",
) -> Path:
    if requested is None:
        raw = make_unique_subdir(preview_root, unique_prefix)
    else:
        p = Path(requested)
        if p.is_absolute():
            raw = p
        else:
            raw = (base_dir if base_dir is not None else Path.cwd()) / p

    err = check_no_reparse_in_path(raw, base_dir=base_dir, message_prefix=reparse_prefix)
    if err:
        raise RuntimeError(err)

    abs_target = Path(os.path.abspath(str(raw)))
    if require_under_preview_root:
        resolved_root = preview_root.resolve()
        resolved_target = abs_target.resolve()
        try:
            resolved_target.relative_to(resolved_root)
        except ValueError as exc:
            raise RuntimeError(
                f"Output directory must reside strictly under {resolved_root}, got {resolved_target}"
            ) from exc
        if resolved_target == resolved_root:
            raise RuntimeError(
                f"Output directory must be a dedicated subdirectory under {preview_root}/"
            )

    if is_reparse_or_symlink(abs_target):
        raise RuntimeError(f"{reparse_prefix}: {abs_target}")

    if abs_target.exists():
        if not abs_target.is_dir():
            raise RuntimeError(f"Output path exists and is not a directory: {abs_target}")
        if any(abs_target.iterdir()):
            raise RuntimeError(f"Refusing non-empty output directory: {abs_target}")

    if create:
        abs_target.mkdir(parents=True, exist_ok=True)
    return abs_target
