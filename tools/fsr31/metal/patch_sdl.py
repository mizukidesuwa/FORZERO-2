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
    # SDL 3.4.18 uses the destination width as the transfer stride on Metal.
    # A padded R8 update (e.g. 3 glyph pixels per 4-byte row) then shifts all
    # but the first row. Keep the specified pitch, including the zero defaults.
    for before, after in (
        (b"sourceBytesPerRow:BytesPerRow(destination->w,",
         b"sourceBytesPerRow:BytesPerRow(source->pixels_per_row ? source->pixels_per_row : destination->w,"),
        (b"sourceBytesPerImage:SDL_CalculateGPUTextureFormatSize(textureContainer->header.info.format, destination->w, destination->h, 1)",
         b"sourceBytesPerImage:SDL_CalculateGPUTextureFormatSize(textureContainer->header.info.format, "
         b"source->pixels_per_row ? source->pixels_per_row : destination->w, "
         b"source->rows_per_layer ? source->rows_per_layer : destination->h, 1)"),
    ):
        if patched.count(before) != 1:
            raise ValueError("Unexpected SDL Metal transfer pitch")
        patched = patched.replace(before, after)
    previous = patched
    marker = b"            [metalCommandBuffer->handle presentDrawable:windowData->drawable];"
    if patched.count(marker) != 1:
        raise ValueError("Unexpected SDL Metal presentation")
    patched = patched.replace(marker, (
        b"#ifdef SDL_PLATFORM_IOS\n"
        b"            extern void FZ_ObservePresent(id<MTLCommandBuffer>, id<CAMetalDrawable>);\n"
        b"            FZ_ObservePresent(metalCommandBuffer->handle, windowData->drawable);\n"
        b"#endif\n" + marker))
    observed = patched
    # SDL waits for a slot in its in-flight ring and then for a CAMetalLayer
    # drawable. Time just these calls, never the release or reporting code.
    fence = (b"        if (windowData->inFlightFences[windowData->frameCounter] != NULL) {\n"
             b"            if (block) {\n")
    end_fence = b"            } else {\n                // If we are not blocking and the least recent fence is not signaled,"
    drawable = b"        windowData->drawable = [windowData->layer nextDrawable];\n"
    if any(patched.count(m) != 1 for m in (fence, end_fence, drawable)):
        raise ValueError("Unexpected SDL Metal swapchain acquisition")
    patched = patched.replace(fence, (
        b"#ifdef SDL_PLATFORM_IOS\n"
        b"        Uint64 fzFenceNs = 0;\n"
        b"#endif\n" + fence +
        b"#ifdef SDL_PLATFORM_IOS\n"
        b"                const Uint64 fzStart = SDL_GetTicksNS();\n"
        b"#endif\n"))
    patched = patched.replace(end_fence, (
        b"#ifdef SDL_PLATFORM_IOS\n"
        b"                fzFenceNs = SDL_GetTicksNS() - fzStart;\n"
        b"#endif\n" + end_fence))
    # A timed-out nextDrawable must leave *texture NULL and the command
    # buffer cancellable. Do not append windowData or present a nil drawable.
    patched = patched.replace(drawable, (
        b"#ifdef SDL_PLATFORM_IOS\n"
        b"        extern void FZ_ObserveAcquire(Uint64, Uint64);\n"
        b"        const Uint64 fzDrawableStart = SDL_GetTicksNS();\n"
        b"#endif\n" + drawable +
        b"#ifdef SDL_PLATFORM_IOS\n"
        b"        if (!windowData->drawable) return true;\n"
        b"        FZ_ObserveAcquire(fzFenceNs, SDL_GetTicksNS() - fzDrawableStart);\n"
        b"#endif\n"))
    backend = tree / BACKEND
    if backend.resolve() != backend.absolute() or backend.read_bytes() not in (original, previous, observed, patched):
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
