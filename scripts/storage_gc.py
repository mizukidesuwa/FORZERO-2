"""Two-phase, budget-driven build storage garbage collector.

Default mode is dry-run preview; pass --apply to delete eligible files/directories.
Never follows symlinks/junctions, never touches paths outside build*, never deletes
active OS-locked runs or directories containing saves/.
"""
from __future__ import annotations

import argparse
from datetime import date
import json
import os
from pathlib import Path
import shutil
import stat
import time

from runtime_content import ROOT
from storage_policy import (
    BLOB_KEEP_WARN_BYTES,
    DEFAULT_EVIDENCE_BUDGET_BYTES,
    DEFAULT_GRACE_SECONDS,
    EPHEMERAL_RULES,
    EVIDENCE_PARENTS,
    KEEP_FILENAME,
    LOCK_FILENAME,
    SAVE_DIR_NAMES,
    SCRATCH_SLIM_EXTENSIONS,
    SLIM_EXTENSIONS,
    SLIM_LARGE_LOG_EXTENSIONS,
    SLIM_LOG_MAX_BYTES,
    KeepInfo,
    contains_saves,
    dir_size,
    find_unknown_dirs,
    is_local,
    is_locked,
    is_reparse_or_symlink,
    is_under_build_roots,
    iter_rule_matches,
    latest_mtime,
    parse_keep,
)

LEGACY_WARN_BYTES = 100 * 1024 * 1024  # 100 MiB


def _fmt_size(num_bytes: int) -> str:
    if num_bytes >= 1024**3:
        return f"{num_bytes / (1024**3):.2f} GiB"
    if num_bytes >= 1024**2:
        return f"{num_bytes / (1024**2):.1f} MiB"
    return f"{num_bytes / 1024:.1f} KiB"


def _rel(path: Path, root: Path) -> str:
    try:
        return path.relative_to(root).as_posix()
    except ValueError:
        return str(path)


def _remove_tree(path: Path, root: Path, errors: list[dict[str, str]]) -> int:
    """Safely remove a local directory under build* and return bytes freed."""
    if not is_under_build_roots(path, root) or not os.path.lexists(path):
        errors.append({"path": _rel(path, root), "error": "refused: outside build* or non-local"})
        return 0
    before = dir_size(path)

    def _on_error(func, target, exc_info):
        try:
            os.chmod(target, stat.S_IWRITE | stat.S_IREAD)
            func(target)
        except Exception as exc:
            errors.append({"path": target, "error": str(exc)})

    try:
        shutil.rmtree(path, onerror=_on_error)
    except Exception as exc:
        errors.append({"path": _rel(path, root), "error": str(exc)})
    after = dir_size(path) if os.path.lexists(path) else 0
    return max(0, before - after)


def _collect_slim_candidates(
    folder: Path,
    *,
    extensions: set[str] | None = None,
) -> list[tuple[Path, int]]:
    """Collect regenerable heavy files inside folder without descending into save(s)/."""
    candidates: list[tuple[Path, int]] = []
    exts = SLIM_EXTENSIONS if extensions is None else extensions
    if not folder.is_dir() or is_reparse_or_symlink(folder):
        return candidates
    for dp, dns, fns in os.walk(folder, followlinks=False):
        dp_path = Path(dp)
        dns[:] = [
            d
            for d in dns
            if d.lower() not in SAVE_DIR_NAMES and not is_reparse_or_symlink(dp_path / d)
        ]
        for name in fns:
            if name in (KEEP_FILENAME, LOCK_FILENAME):
                continue
            fp = dp_path / name
            if is_reparse_or_symlink(fp) or not fp.is_file():
                continue
            try:
                sz = os.lstat(fp).st_size
            except OSError:
                continue
            ext = fp.suffix.lower()
            if ext in exts or (ext in SLIM_LARGE_LOG_EXTENSIONS and sz > SLIM_LOG_MAX_BYTES):
                candidates.append((fp, sz))
    return candidates


def _apply_slim(
    folder: Path,
    root_resolved: Path,
    *,
    apply: bool,
    extensions: set[str] | None = None,
    errors: list[dict[str, str]],
) -> tuple[int, int, int]:
    """Slim folder in place. Returns (file_count, freed_bytes, planned_bytes)."""
    candidates = _collect_slim_candidates(folder, extensions=extensions)
    if not candidates:
        return 0, 0, 0
    planned = sum(sz for _, sz in candidates)
    if apply:
        freed = 0
        file_count = 0
        for fp, sz in candidates:
            if not is_under_build_roots(fp, root_resolved):
                errors.append({"path": _rel(fp, root_resolved), "error": "refused: outside build*"})
                continue
            try:
                os.chmod(fp, stat.S_IWRITE | stat.S_IREAD)
                fp.unlink()
                freed += sz
                file_count += 1
            except OSError as exc:
                errors.append({"path": _rel(fp, root_resolved), "error": str(exc)})
        _remove_empty_subdirs(folder)
    else:
        freed = planned
        file_count = len(candidates)
    return file_count, freed, planned


def _remove_empty_subdirs(folder: Path) -> None:
    """Remove empty subdirectories inside folder, preserving folder itself and save(s)/."""
    for dp, dns, fns in os.walk(folder, topdown=False, followlinks=False):
        dp_path = Path(dp)
        if dp_path == folder:
            continue
        if dp_path.name.lower() in SAVE_DIR_NAMES or is_reparse_or_symlink(dp_path):
            continue
        try:
            if not any(dp_path.iterdir()):
                dp_path.rmdir()
        except OSError:
            pass


def _failed_run(folder: Path) -> bool:
    """verify.py and emulator_suite.py publish one status per step."""
    summary = folder / "summary.json"
    if not os.path.lexists(summary):
        return False
    if is_reparse_or_symlink(summary) or not summary.is_file():
        return True
    try:
        rows = json.loads(summary.read_text(encoding="utf-8-sig"))
    except (OSError, ValueError, RecursionError):
        return True
    return isinstance(rows, list) and (
        not rows or any(not isinstance(row, dict) or row.get("status") != "ok" for row in rows)
    )


def _keep_dict(info: KeepInfo, root: Path, size: int) -> dict:
    return {
        "path": _rel(info.path.parent, root),
        "reason": info.reason,
        "expires": info.expires,
        "expired": info.expired,
        "keep_blobs": info.keep_blobs,
        "legacy": info.legacy,
        "invalid": info.invalid,
        "bytes": size,
    }


def plan_and_run(
    *,
    root: Path = ROOT,
    apply: bool = False,
    budget_bytes: int = DEFAULT_EVIDENCE_BUDGET_BYTES,
    grace_seconds: int = DEFAULT_GRACE_SECONDS,
    keep_full: int = 1,
    keep_runs: int = 2,
    include_expired_keep: bool = False,
    slim_legacy_keep: bool = False,
    prune_unknown: bool = False,
    now: float | None = None,
    today: date | None = None,
) -> dict:
    root_resolved = root.resolve()
    ref_now = time.time() if now is None else now
    ref_today = date.today() if today is None else today

    ephemeral_items: list[dict] = []
    evidence_slim_items: list[dict] = []
    evidence_lru_items: list[dict] = []
    unknown_items: list[dict] = []
    unknown_pruned_items: list[dict] = []
    skipped_locked: list[str] = []
    skipped_failed: list[str] = []
    skipped_saves: list[str] = []
    skipped_recent: list[str] = []
    skipped_pinned: list[dict] = []
    pinned_all: list[dict] = []
    errors: list[dict[str, str]] = []

    ephemeral_bytes = 0
    evidence_slim_bytes = 0
    evidence_lru_bytes = 0
    unknown_pruned_bytes = 0

    # Step A: Disposable ephemeral directories.
    for parent_rel, folder in iter_rule_matches(EPHEMERAL_RULES, root_resolved):
        rel = _rel(folder, root_resolved)
        if not is_under_build_roots(folder, root_resolved):
            continue
        if is_locked(folder):
            skipped_locked.append(rel)
            continue
        if contains_saves(folder):
            skipped_saves.append(rel)
            continue
        if ref_now - latest_mtime(folder) < grace_seconds:
            skipped_recent.append(rel)
            continue
        sz = dir_size(folder)
        keep = parse_keep(folder, root=root_resolved, today=ref_today)
        if keep and not (keep.expired and include_expired_keep):
            can_slim = (
                (not keep.keep_blobs)
                or keep.expired
                or (keep.legacy and slim_legacy_keep)
            )
            freed = 0
            if can_slim:
                exts = SCRATCH_SLIM_EXTENSIONS if parent_rel == "build/scratch" else SLIM_EXTENSIONS
                file_count, freed, planned = _apply_slim(
                    folder, root_resolved, apply=apply, extensions=exts, errors=errors
                )
                if planned:
                    evidence_slim_items.append(
                        {"path": rel, "files": file_count, "bytes": freed, "planned_bytes": planned}
                    )
                    evidence_slim_bytes += freed
            post_sz = max(0, sz - freed)
            keep_info = _keep_dict(keep, root_resolved, post_sz)
            pinned_all.append(keep_info)
            if not can_slim:
                skipped_pinned.append(keep_info)
            continue
        if apply:
            freed = _remove_tree(folder, root_resolved, errors)
        else:
            freed = sz
        ephemeral_items.append({"path": rel, "bytes": freed, "planned_bytes": sz})
        ephemeral_bytes += freed

    # Gather evidence folders grouped by parent rule.
    evidence_records: list[dict] = []
    for parent_rel, _ in EVIDENCE_PARENTS:
        matches = [
            folder
            for _, folder in iter_rule_matches(((parent_rel, dict(EVIDENCE_PARENTS)[parent_rel]),), root_resolved)
        ]
        entries = []
        for folder in matches:
            entries.append((latest_mtime(folder), folder))
        entries.sort(key=lambda item: item[0], reverse=True)
        for rank, (mtime, folder) in enumerate(entries):
            sz = dir_size(folder)
            keep = parse_keep(folder, root=root_resolved, today=ref_today)
            locked = is_locked(folder)
            has_saves = contains_saves(folder)
            recent = (ref_now - mtime) < grace_seconds
            failed = parent_rel in ("build/acceptance", "build-emulator") and _failed_run(folder)
            if failed:
                skipped_failed.append(_rel(folder, root_resolved))
            rec = {
                "parent": parent_rel,
                "folder": folder,
                "rel": _rel(folder, root_resolved),
                "rank": rank,
                "mtime": mtime,
                "size": sz,
                "projected_size": sz,
                "keep": keep,
                "locked": locked,
                "failed": failed,
                "has_saves": has_saves,
                "recent": recent,
                "evicted": False,
            }
            if keep:
                pinned_all.append(_keep_dict(keep, root_resolved, sz))
            evidence_records.append(rec)

    # Step B: Evidence Phase 1 — slim regenerable heavy files while keeping reports & small PNGs.
    for rec in evidence_records:
        folder: Path = rec["folder"]
        rel: str = rec["rel"]
        if rec["failed"] or rec["rank"] < max(0, keep_full):
            continue
        if rec["locked"]:
            skipped_locked.append(rel)
            continue
        if rec["recent"]:
            skipped_recent.append(rel)
            continue
        keep: KeepInfo | None = rec["keep"]
        can_slim = (
            keep is None
            or not keep.keep_blobs
            or keep.expired
            or (keep.legacy and slim_legacy_keep)
        )
        if not can_slim:
            continue
        file_count, freed, planned = _apply_slim(
            folder, root_resolved, apply=apply, extensions=SLIM_EXTENSIONS, errors=errors
        )
        if not planned:
            continue
        rec["projected_size"] = max(0, rec["size"] - freed)
        evidence_slim_items.append(
            {"path": rel, "files": file_count, "bytes": freed, "planned_bytes": planned}
        )
        evidence_slim_bytes += freed

    # Step C: Evidence Phase 2 — enforce total evidence byte budget by LRU eviction.
    projected_total = sum(rec["projected_size"] for rec in evidence_records)
    if projected_total > budget_bytes:
        lru_candidates = []
        for rec in evidence_records:
            if rec["rank"] < max(0, keep_runs):
                continue
            if rec["locked"] or rec["recent"] or rec["failed"]:
                continue
            if rec["has_saves"]:
                if rec["rel"] not in skipped_saves:
                    skipped_saves.append(rec["rel"])
                continue
            keep = rec["keep"]
            if keep is not None and not (keep.expired and include_expired_keep):
                continue
            lru_candidates.append(rec)
        lru_candidates.sort(key=lambda r: r["mtime"])
        for rec in lru_candidates:
            if projected_total <= budget_bytes:
                break
            folder = rec["folder"]
            rel = rec["rel"]
            planned = rec["projected_size"]
            if apply:
                freed = _remove_tree(folder, root_resolved, errors)
            else:
                freed = planned
            rec["evicted"] = True
            projected_total = max(0, projected_total - freed)
            evidence_lru_items.append({"path": rel, "bytes": freed, "planned_bytes": planned})
            evidence_lru_bytes += freed

    # Step D: Unknown top-level directories under build*.
    for folder, sz in find_unknown_dirs(root_resolved):
        rel = _rel(folder, root_resolved)
        unknown_items.append({"path": rel, "bytes": sz})
        if not prune_unknown:
            continue
        if is_locked(folder):
            skipped_locked.append(rel)
            continue
        if contains_saves(folder):
            skipped_saves.append(rel)
            continue
        if ref_now - latest_mtime(folder) < grace_seconds:
            skipped_recent.append(rel)
            continue
        keep = parse_keep(folder, root=root_resolved, today=ref_today)
        if keep and not (keep.expired and include_expired_keep):
            skipped_pinned.append(_keep_dict(keep, root_resolved, sz))
            continue
        if apply:
            freed = _remove_tree(folder, root_resolved, errors)
        else:
            freed = sz
        unknown_pruned_items.append({"path": rel, "bytes": freed, "planned_bytes": sz})
        unknown_pruned_bytes += freed

    expired_keeps = [p for p in pinned_all if p["expired"]]
    heavy_legacy_keeps = [p for p in pinned_all if p["legacy"] and p["bytes"] >= LEGACY_WARN_BYTES]
    heavy_blob_keeps = [
        p
        for p in pinned_all
        if p["keep_blobs"] and not p["legacy"] and not p["invalid"] and p["bytes"] >= BLOB_KEEP_WARN_BYTES
    ]
    total_reclaimed = ephemeral_bytes + evidence_slim_bytes + evidence_lru_bytes + unknown_pruned_bytes

    return {
        "apply": apply,
        "budget_bytes": budget_bytes,
        "grace_seconds": grace_seconds,
        "evidence_projected_bytes": projected_total,
        "total_bytes": total_reclaimed,
        "ephemeral": {"bytes": ephemeral_bytes, "items": ephemeral_items},
        "evidence_slim": {"bytes": evidence_slim_bytes, "items": evidence_slim_items},
        "evidence_lru": {"bytes": evidence_lru_bytes, "items": evidence_lru_items},
        "unknown": {"items": unknown_items, "pruned_bytes": unknown_pruned_bytes, "pruned": unknown_pruned_items},
        "skipped": {
            "locked": sorted(set(skipped_locked)),
            "failed": sorted(skipped_failed),
            "saves": sorted(set(skipped_saves)),
            "recent": sorted(set(skipped_recent)),
            "pinned": skipped_pinned,
        },
        "warnings": {
            "invalid_keeps": [p for p in pinned_all if p["invalid"]],
            "expired_keeps": expired_keeps,
            "heavy_legacy_keeps": heavy_legacy_keeps,
            "heavy_blob_keeps": heavy_blob_keeps,
        },
        "errors": errors,
    }


def _print_report(report: dict) -> None:
    mode = "APPLIED" if report["apply"] else "DRY-RUN"
    verb = "Removed" if report["apply"] else "Would remove"
    print(f"=== storage_gc ({mode}) ===")
    print(f"  Evidence budget : {_fmt_size(report['budget_bytes'])}")
    print(f"  Evidence after  : {_fmt_size(report['evidence_projected_bytes'])}")

    for key, label in (
        ("ephemeral", "Ephemeral cleanup"),
        ("evidence_slim", "Evidence Phase 1 (slim blobs)"),
        ("evidence_lru", "Evidence Phase 2 (LRU eviction)"),
    ):
        section = report[key]
        print(f"\n[{label}] {verb}: {_fmt_size(section['bytes'])} ({len(section['items'])} dirs)")
        for item in section["items"]:
            extra = f", {item['files']} files" if "files" in item else ""
            print(f"  {_fmt_size(item['bytes']):>10s}  {item['path']}{extra}")

    unk = report["unknown"]
    if unk["items"]:
        status = f"{verb} {_fmt_size(unk['pruned_bytes'])}" if unk["pruned"] else "reported only (use --prune-unknown)"
        print(f"\n[Unknown build dirs] {len(unk['items'])} dirs ({status})")
        for item in unk["items"]:
            print(f"  {_fmt_size(item['bytes']):>10s}  {item['path']}")

    sk = report["skipped"]
    if any(sk.values()):
        print("\n[Skipped]")
        for label, key in (
            ("active lock", "locked"),
            ("failed or incomplete run", "failed"),
            ("contains saves/", "saves"),
            ("within grace period", "recent"),
        ):
            if sk[key]:
                print(f"  {label}: {', '.join(sk[key])}")
        if sk["pinned"]:
            print(f"  pinned (.keep): {', '.join(p['path'] for p in sk['pinned'])}")

    warn = report["warnings"]
    if any(warn.values()):
        print("\n[Warnings]")
        for p in warn["invalid_keeps"]:
            print(f"  INVALID {p['path']}/.keep ({p['reason']}): preserved in full. "
                  "Use storage_policy.write_keep with a reason, optional expiry date and boolean keep_blobs.")
        for p in warn["expired_keeps"]:
            print(f"  EXPIRED .keep ({p['expires']}): {p['path']} ({_fmt_size(p['bytes'])}) reason={p['reason']!r}")
        for p in warn["heavy_legacy_keeps"]:
            print(f"  HEAVY LEGACY .keep: {p['path']} ({_fmt_size(p['bytes'])}) - migrate to JSON or pass --slim-legacy-keep")
        for p in warn["heavy_blob_keeps"]:
            print(f"  HEAVY BLOB .keep: {p['path']} ({_fmt_size(p['bytes'])}) expires={p['expires']} reason={p['reason']!r}")

    if report["errors"]:
        print("\n[Errors]")
        for err in report["errors"]:
            print(f"  {err['path']}: {err['error']}")

    print(f"\nTotal {'reclaimed' if report['apply'] else 'reclaimable'}: {_fmt_size(report['total_bytes'])}")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--apply", action="store_true", help="Delete eligible files and directories")
    parser.add_argument("--budget-gb", type=float, default=4.0, help="Target evidence budget in GiB (default: 4.0)")
    parser.add_argument("--grace-seconds", type=int, default=DEFAULT_GRACE_SECONDS, help="Skip directories modified within this window")
    parser.add_argument("--keep-full", type=int, default=1, help="Newest runs per evidence parent kept un-slimmed")
    parser.add_argument("--keep-runs", type=int, default=2, help="Newest runs per evidence parent protected from LRU eviction")
    parser.add_argument("--include-expired-keep", action="store_true", help="Allow evicting directories whose JSON .keep has expired")
    parser.add_argument("--slim-legacy-keep", action="store_true", help="Allow Phase 1 slimming inside legacy empty .keep folders")
    parser.add_argument("--prune-unknown", action="store_true", help="Also delete unregistered top-level build* directories")
    parser.add_argument("--json", action="store_true", help="Print JSON report instead of summary text")
    args = parser.parse_args()

    budget_bytes = max(0, int(args.budget_gb * (1024**3)))
    report = plan_and_run(
        root=ROOT,
        apply=args.apply,
        budget_bytes=budget_bytes,
        grace_seconds=max(0, args.grace_seconds),
        keep_full=max(0, args.keep_full),
        keep_runs=max(0, args.keep_runs),
        include_expired_keep=args.include_expired_keep,
        slim_legacy_keep=args.slim_legacy_keep,
        prune_unknown=args.prune_unknown,
    )
    if args.json:
        print(json.dumps(report, ensure_ascii=False, indent=2))
    else:
        _print_report(report)
    return 1 if report["errors"] else 0


if __name__ == "__main__":
    raise SystemExit(main())
