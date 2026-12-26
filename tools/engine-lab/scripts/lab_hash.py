"""Shared stdlib-only SHA-256 streaming helper for tools/engine-lab/scripts.

Uses chunked hashing for Python 3.10+ compatibility (repo README minimum).
"""
from __future__ import annotations

import hashlib
from pathlib import Path

SHA256_CHUNK_BYTES = 1024 * 1024


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(SHA256_CHUNK_BYTES), b""):
            h.update(chunk)
    return h.hexdigest()
