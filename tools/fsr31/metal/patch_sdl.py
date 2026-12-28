"""Extend only the extracted iOS kit's SDL Metal backend, never the vendor archive."""
import argparse
import hashlib
from pathlib import Path
import tarfile

BRIDGE = Path(__file__).resolve().parents[3] / "src/fsr31/metal"
VERSION = "SDL3-3.4.18"
DIGEST = "9c75cf16330322c217dedd2e0609f1124f1b54b8633e763467b4684d0f4334a3"
BACKEND = Path("src/gpu/metal/SDL_gpu_metal.m")


def patch(tree):
    archive = tree.with_name(VERSION + ".tar.gz")
    if tree.name != VERSION or hashlib.sha256(archive.read_bytes()).hexdigest() != DIGEST:
        raise ValueError(f"Expected the official {VERSION} archive")
    with tarfile.open(archive, "r:gz") as source:
        original = source.extractfile(f"{VERSION}/{BACKEND.as_posix()}").read()
    patched = original
    for marker, extra in (
        (b"typedef struct MetalTexture\n{\n", b"    MetalRenderer *fz_owner;\n"),
        (b"    metalTexture->handle = texture;\n", b"    metalTexture->fz_owner = renderer;\n"),
        (b"    METAL_CreateDevice\n};\n", b'\n#include "forzero_metal.inl"\n'),
    ):
        if patched.count(marker) != 1:
            raise ValueError(f"Unexpected SDL Metal backend near {marker!r}")
        patched = patched.replace(marker, marker + extra)
    backend = tree / BACKEND
    if backend.resolve() != backend.absolute() or backend.read_bytes() not in (original, patched):
        raise ValueError(f"Refusing to replace modified SDL source: {backend}")
    files = {backend.parent / name: (BRIDGE / name).read_bytes()
             for name in ("forzero_metal.h", "forzero_metal.inl")}
    files[backend] = patched
    for path, data in files.items():
        if path.is_symlink():
            raise ValueError(f"Unexpected link: {path}")
        if not path.exists() or path.read_bytes() != data:
            path.write_bytes(data)
    print("Verified SDL 3.4.18 and prepared its private Metal command bridge")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tree", type=Path)
    patch(parser.parse_args().tree)
