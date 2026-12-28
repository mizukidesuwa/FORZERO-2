"""Fetch and verify the exact SDK source files used by both mobile backends."""
from concurrent.futures import ThreadPoolExecutor
import hashlib
from pathlib import Path
from tempfile import NamedTemporaryFile
import urllib.request

HERE = Path(__file__).resolve().parent
SOURCE = HERE.parents[1] / "build/scratch/fsr31-mobile/source"
MANIFEST = HERE / "android/sdk.sha256"
BASE = ("https://raw.githubusercontent.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/"
        "c6efa6bf7f2027b3ec94f28578bb5965eabb9e55/")


def _fetch(entry):
    digest, name = entry.split()
    dst = SOURCE / name
    if dst.exists():
        data = dst.read_bytes()
    else:
        with urllib.request.urlopen(BASE + name, timeout=60) as response:
            data = response.read()
    if hashlib.sha256(data).hexdigest() != digest:
        raise ValueError(f"AMD source mismatch: {name}")
    if not dst.exists():
        dst.parent.mkdir(parents=True, exist_ok=True)
        with NamedTemporaryFile(dir=dst.parent, delete=False) as temp:
            temp.write(data)
        Path(temp.name).replace(dst)


def verified_sources():
    entries = MANIFEST.read_text("utf8").splitlines()
    with ThreadPoolExecutor(6) as pool:
        list(pool.map(_fetch, entries))
    return SOURCE / "sdk"
