"""Declarative build-storage policy, safety guards, .keep metadata, and OS locks."""
from __future__ import annotations

from contextlib import contextmanager
from dataclasses import dataclass
from datetime import date, datetime, timezone
import json
import os
from pathlib import Path
import re

from runtime_content import ROOT

BUILD_ROOTS = ("build", "build-emulator", "build-android")

# Immediate subdirectories under each build root that must never be auto-deleted
# or flagged as unknown. Sub-rules in EPHEMERAL_RULES / EVIDENCE_PARENTS still apply
# to children inside e.g. mobile-tools/, official-courses/, route-workshop/, scratch/.
PROTECTED_DIRS: dict[str, set[str]] = {
    "build": {
        "CMakeFiles",
        "src",  # CMake subdirectory for the optional GPU extension
        "Testing",
        "local-gcc",
        "media-tools",
        "roadside",
        "portable-obj",
        "shaders",
        "rivals",
        "traffic-reference",
        "city-map",
        "delivery",
        "audio-reference",
        "scene-check",
        "official-check",
        "career-check",
        "audio-check",
        "activities-check",
        "map-production",
        "source-check",
        "mobile-tools",
        "official-courses",
        "route-workshop",
        "scratch",
    },
    "build-emulator": {"CMakeFiles", "src", "shaders", "checks"},
    "build-android": {"CMakeFiles", "src", "shaders"},
}

# Disposable directories that can be removed wholesale once unlocked and past grace period.
EPHEMERAL_RULES: tuple[tuple[str, str], ...] = (
    ("build/mobile-tools", r"qa-.+"),
    ("build/scratch", r".+"),
    ("build/official-courses", r"runs-.+"),
    ("build/route-workshop", r"ride-check"),
)

# Evidence/preview/acceptance directories managed by two-phase slimming + LRU byte budget.
EVIDENCE_PARENTS: tuple[tuple[str, str], ...] = (
    ("build/acceptance", r".+"),
    ("build/performance", r".+"),
    ("build/portable-check", r".+"),
    ("build/whut-art-preview", r".+"),
    ("build-emulator", r"suite-.+"),
    ("build-emulator/checks", r"test-\d+"),
)

# Regenerable heavy files removed during Phase 1 slimming while keeping reports and small PNGs.
SLIM_EXTENSIONS = {
    ".bmp",
    ".exe",
    ".dll",
    ".fzmesh",
    ".fzmb",
    ".fzsg",
    ".fzms",
    ".fzwq",
    ".img",
    ".qcow2",
}
# Additional regenerable archives slimmed only inside pinned build/scratch/* dirs.
SCRATCH_SLIM_EXTENSIONS = SLIM_EXTENSIONS | {".apk", ".zip"}
SLIM_LARGE_LOG_EXTENSIONS = {".log", ".csv", ".jsonl"}
SLIM_LOG_MAX_BYTES = 5 * 1024 * 1024  # 5 MiB

DEFAULT_EVIDENCE_BUDGET_BYTES = 4 * 1024**3  # 4 GiB
BLOB_KEEP_WARN_BYTES = 500 * 1024 * 1024  # 500 MiB
DEFAULT_GRACE_SECONDS = 600
LOCK_FILENAME = ".active.lock"
KEEP_FILENAME = ".keep"
REPARSE_POINT_ATTR = 0x0400  # FILE_ATTRIBUTE_REPARSE_POINT on Windows
SAVE_DIR_NAMES = {"save", "saves"}

if os.name == "nt":
    import msvcrt
else:
    import fcntl


@dataclass(frozen=True)
class KeepInfo:
    path: Path
    reason: str
    expires: str | None
    expired: bool
    keep_blobs: bool
    legacy: bool
    invalid: bool = False


def is_reparse_or_symlink(path: Path) -> bool:
    if path.is_symlink():
        return True
    try:
        st = os.lstat(path)
        return bool(getattr(st, "st_file_attributes", 0) & REPARSE_POINT_ATTR)
    except OSError:
        return True


def is_local(path: Path, root: Path = ROOT) -> bool:
    """Return True only when path and all ancestors up to root are local non-reparse paths."""
    root_resolved = root.resolve()
    try:
        rel = path.relative_to(root_resolved)
    except ValueError:
        try:
            rel = path.relative_to(root)
            path = root_resolved / rel
        except ValueError:
            return False
    if ".." in rel.parts:
        return False
    cur = path
    while True:
        if os.path.lexists(cur):
            if is_reparse_or_symlink(cur):
                return False
            try:
                if cur.resolve() != cur:
                    return False
            except OSError:
                return False
        if cur == root_resolved:
            break
        if cur.parent == cur:
            return False
        cur = cur.parent
    return True


def is_under_build_roots(path: Path, root: Path = ROOT) -> bool:
    root_resolved = root.resolve()
    if not is_local(path, root_resolved):
        return False
    return any(
        path.is_relative_to(root_resolved / name) and path != root_resolved / name
        for name in BUILD_ROOTS
    )


def contains_saves(folder: Path) -> bool:
    """Return True if any descendant save/ or saves/ directory contains at least one file."""
    if not folder.is_dir() or is_reparse_or_symlink(folder):
        return False
    for dp, dns, _ in os.walk(folder, followlinks=False):
        dp_path = Path(dp)
        dns[:] = [d for d in dns if not is_reparse_or_symlink(dp_path / d)]
        for d in dns:
            if d.lower() in SAVE_DIR_NAMES:
                save_dir = dp_path / d
                for sdp, sdns, sfns in os.walk(save_dir, followlinks=False):
                    sdp_path = Path(sdp)
                    sdns[:] = [sd for sd in sdns if not is_reparse_or_symlink(sdp_path / sd)]
                    if sfns:
                        return True
    return False


def dir_size(path: Path) -> int:
    """Compute byte size without following symlinks or directory junctions."""
    if not os.path.lexists(path) or is_reparse_or_symlink(path):
        return 0
    if path.is_file():
        try:
            return os.lstat(path).st_size
        except OSError:
            return 0
    total = 0
    for dp, dns, fns in os.walk(path, followlinks=False):
        dp_path = Path(dp)
        dns[:] = [d for d in dns if not is_reparse_or_symlink(dp_path / d)]
        for f in fns:
            fp = dp_path / f
            if not is_reparse_or_symlink(fp):
                try:
                    total += os.lstat(fp).st_size
                except OSError:
                    pass
    return total


def latest_mtime(path: Path) -> float:
    """Return the latest mtime (seconds since epoch) across path and its local descendants."""
    latest = 0.0
    if not os.path.lexists(path) or is_reparse_or_symlink(path):
        return latest
    try:
        latest = max(latest, os.lstat(path).st_mtime)
    except OSError:
        return latest
    if path.is_dir():
        for dp, dns, fns in os.walk(path, followlinks=False):
            dp_path = Path(dp)
            dns[:] = [d for d in dns if not is_reparse_or_symlink(dp_path / d)]
            for d in dns:
                try:
                    latest = max(latest, os.lstat(dp_path / d).st_mtime)
                except OSError:
                    pass
            for f in fns:
                fp = dp_path / f
                if not is_reparse_or_symlink(fp):
                    try:
                        latest = max(latest, os.lstat(fp).st_mtime)
                    except OSError:
                        pass
    return latest


def _unique_fields(pairs: list[tuple[str, object]]) -> dict:
    fields = dict(pairs)
    if len(fields) != len(pairs):
        raise ValueError("Use each .keep key only once")
    return fields


def _keep_fields(reason: str, expires: str | None = None, keep_blobs: bool = False) -> dict:
    if not isinstance(reason, str) or not reason.strip() or not isinstance(keep_blobs, bool):
        raise ValueError("Use a non-empty reason and a boolean keep_blobs")
    fields = {"reason": reason, "keep_blobs": keep_blobs}
    if expires is not None:
        if not isinstance(expires, str) or date.fromisoformat(expires).isoformat() != expires:
            raise ValueError("Use YYYY-MM-DD for expires")
        fields["expires"] = expires
    return fields


def write_keep(folder: Path, *, reason: str, expires: date | None = None,
               keep_blobs: bool = False, root: Path = ROOT) -> None:
    if not is_under_build_roots(folder, root):
        raise ValueError("Use a local directory under a build root, e.g. build/scratch/<topic>/")
    if expires is not None and not isinstance(expires, date):
        raise ValueError("Pass a date for expires")
    fields = _keep_fields(reason, expires.isoformat() if expires else None, keep_blobs)
    with (folder / KEEP_FILENAME).open("x", encoding="utf-8") as output:
        json.dump(fields, output, ensure_ascii=False)


def parse_keep(folder: Path, *, root: Path = ROOT, today: date | None = None) -> KeepInfo | None:
    path = folder / KEEP_FILENAME
    if not os.path.lexists(path):
        return None

    def invalid(reason: str) -> KeepInfo:
        return KeepInfo(path, reason, None, False, True, legacy=False, invalid=True)

    if not is_local(path, root) or not path.is_file():
        return invalid("non-local-keep")
    try:
        raw = path.read_text(encoding="utf-8").strip()
    except (OSError, UnicodeError):
        return invalid("unreadable-keep")
    if not raw:
        return KeepInfo(path, "legacy-empty", None, False, True, legacy=True)
    try:
        fields = _keep_fields(**json.loads(raw, object_pairs_hook=_unique_fields))
    except (TypeError, ValueError, RecursionError):
        return invalid("unparsed-keep")
    expires = fields.get("expires")
    expired = bool(expires and (today or date.today()) > date.fromisoformat(expires))
    return KeepInfo(path, fields["reason"], expires, expired, fields["keep_blobs"], legacy=False)


def _lock_byte0(fd: int) -> None:
    os.lseek(fd, 0, os.SEEK_SET)
    if os.name == "nt":
        msvcrt.locking(fd, msvcrt.LK_NBLCK, 1)
    else:
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)


def _unlock_byte0(fd: int) -> None:
    os.lseek(fd, 0, os.SEEK_SET)
    if os.name == "nt":
        msvcrt.locking(fd, msvcrt.LK_UNLCK, 1)
    else:
        fcntl.flock(fd, fcntl.LOCK_UN)


class ActiveLock:
    """OS-backed non-inheritable advisory lock on <folder>/.active.lock."""

    def __init__(self, folder: Path, label: str = ""):
        self.folder = folder
        self.label = label
        self.lock_path = folder / LOCK_FILENAME
        self._handle = None
        self._locked = False

    def acquire(self) -> "ActiveLock":
        self.folder.mkdir(parents=True, exist_ok=True)
        handle = open(self.lock_path, "a+b")
        fd = handle.fileno()
        try:
            os.set_inheritable(fd, False)
        except OSError:
            pass
        try:
            handle.seek(0, os.SEEK_END)
            if handle.tell() == 0:
                handle.write(b" ")
                handle.flush()
            _lock_byte0(fd)
            self._locked = True
            payload = json.dumps(
                {
                    "pid": os.getpid(),
                    "label": self.label,
                    "started_utc": datetime.now(timezone.utc).isoformat(),
                },
                ensure_ascii=False,
            ).encode("utf-8")
            handle.seek(1)
            handle.truncate(1)
            handle.write(payload)
            handle.flush()
            self._handle = handle
            return self
        except Exception:
            try:
                if self._locked:
                    _unlock_byte0(fd)
            except OSError:
                pass
            self._locked = False
            handle.close()
            raise

    def release(self) -> None:
        handle = self._handle
        self._handle = None
        if handle is None:
            return
        try:
            if self._locked:
                _unlock_byte0(handle.fileno())
        except OSError:
            pass
        finally:
            self._locked = False
            try:
                handle.close()
            except OSError:
                pass
        try:
            self.lock_path.unlink()
        except OSError:
            pass

    def __enter__(self) -> "ActiveLock":
        return self.acquire()

    def __exit__(self, exc_type, exc, tb) -> None:
        self.release()


def acquire_lock_handle(folder: Path, label: str = "") -> ActiveLock:
    """Acquire and return an ActiveLock handle that the caller must release()."""
    return ActiveLock(folder, label=label).acquire()


@contextmanager
def active_lock(folder: Path, label: str = ""):
    """Context manager holding an OS lock inside folder while work is running."""
    lock = ActiveLock(folder, label=label)
    lock.acquire()
    try:
        yield lock
    finally:
        lock.release()


def is_locked(folder: Path) -> bool:
    """Return True if folder/.active.lock is currently held by a live process."""
    lock_path = folder / LOCK_FILENAME
    if not os.path.lexists(lock_path) or is_reparse_or_symlink(lock_path):
        return False
    try:
        with open(lock_path, "r+b") as handle:
            fd = handle.fileno()
            try:
                handle.seek(0, os.SEEK_END)
                if handle.tell() == 0:
                    return False
                _lock_byte0(fd)
            except OSError:
                return True
            try:
                _unlock_byte0(fd)
            except OSError:
                pass
            return False
    except OSError:
        # Permission/sharing violation on Windows implies another handle holds it.
        return True


def iter_rule_matches(rules: tuple[tuple[str, str], ...], root: Path = ROOT):
    """Yield (parent_rel, matched_path) for each local directory matching rules."""
    root_resolved = root.resolve()
    for parent_rel, pattern in rules:
        parent = root_resolved / parent_rel
        if not parent.is_dir() or not is_local(parent, root_resolved):
            continue
        regex = re.compile(pattern)
        try:
            entries = sorted(parent.iterdir(), key=lambda p: p.name)
        except OSError:
            continue
        for entry in entries:
            if not regex.fullmatch(entry.name):
                continue
            if not is_local(entry, root_resolved):
                continue
            if entry.is_dir():
                yield parent_rel, entry


def find_unknown_dirs(root: Path = ROOT) -> list[tuple[Path, int]]:
    """Return immediate child directories under build* not registered in policy."""
    root_resolved = root.resolve()
    evidence_containers: dict[str, set[str]] = {name: set() for name in BUILD_ROOTS}
    evidence_patterns: dict[str, list[re.Pattern[str]]] = {name: [] for name in BUILD_ROOTS}
    for parent_rel, pattern in EVIDENCE_PARENTS:
        parts = Path(parent_rel).parts
        if not parts or parts[0] not in evidence_containers:
            continue
        if len(parts) == 1:
            evidence_patterns[parts[0]].append(re.compile(pattern))
        else:
            evidence_containers[parts[0]].add(parts[1])

    unknown: list[tuple[Path, int]] = []
    for top in BUILD_ROOTS:
        top_dir = root_resolved / top
        if not top_dir.is_dir() or not is_local(top_dir, root_resolved):
            continue
        protected = PROTECTED_DIRS.get(top, set())
        containers = evidence_containers[top]
        patterns = evidence_patterns[top]
        try:
            entries = sorted(top_dir.iterdir(), key=lambda p: p.name)
        except OSError:
            continue
        for entry in entries:
            if not entry.is_dir() or is_reparse_or_symlink(entry):
                continue
            name = entry.name
            if name in protected or name in containers:
                continue
            if any(p.fullmatch(name) for p in patterns):
                continue
            unknown.append((entry, dir_size(entry)))
    unknown.sort(key=lambda item: item[1], reverse=True)
    return unknown
