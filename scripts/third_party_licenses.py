"""Single source of truth for verbatim third-party license and notice texts."""
from __future__ import annotations

from pathlib import Path
import re
import tarfile

from runtime_content import checked

CGLTF_SOURCE_FILES = (
    "third_party/cgltf/cgltf.h",
    "third_party/cgltf/LICENSE",
    "third_party/cgltf/SOURCE.md",
)

MP3_SOURCE_FILES = ("third_party/dr_mp3/dr_mp3.h","third_party/dr_mp3/LICENSE","third_party/dr_mp3/SOURCE.md")

COMMON_BINARY_LICENSES = frozenset({
    "dr_mp3.txt",
    "cgltf.txt",
    "miniz.txt",
    "miniz-zip.txt",
    "quickjs.txt",
    "quickjs-unicode.txt",
    "quickjs-atomics.txt",
    "stb.txt",
    "fdlibm-v8.txt",
    "fsr1.txt",
})


def _require_markers(label: str, text: str, markers: tuple[str, ...]) -> bytes:
    cleaned = text.strip() + "\n"
    for marker in markers:
        if marker not in cleaned:
            raise ValueError(f"License notice for {label} is missing expected marker: {marker!r}")
    return cleaned.encode("utf-8")


def extract_stb_mit(root: Path) -> bytes:
    src = checked(root / "third_party/stb/stb_truetype.h").read_text(encoding="utf-8")
    match = re.search(
        r"(ALTERNATIVE A - MIT License\r?\n.*?)\r?\n-{10,}\r?\nALTERNATIVE B - ",
        src,
        re.DOTALL,
    )
    if not match:
        raise ValueError("Could not locate MIT license block in third_party/stb/stb_truetype.h")
    block = match.group(1).replace("\r\n", "\n")
    return _require_markers("stb_truetype", block, ("ALTERNATIVE A - MIT License", "Copyright (c) 2017 Sean Barrett"))


def extract_miniz_zip_notice(root: Path) -> bytes:
    src = checked(root / "third_party/miniz/miniz_zip.c").read_text(encoding="utf-8")
    match = re.match(r"(/\*{10,}.*?\*{10,}/)", src, re.DOTALL)
    if not match:
        raise ValueError("Could not locate copyright header in third_party/miniz/miniz_zip.c")
    block = match.group(1).replace("\r\n", "\n")
    return _require_markers("miniz_zip", block, ("Copyright 2016 Martin Raiber", "Permission is hereby granted"))


def extract_quickjs_unicode_license(root: Path) -> bytes:
    src = checked(root / "third_party/quickjs/libunicode-table.h").read_text(encoding="utf-8")
    match = re.search(r"/\*\s*(UNICODE LICENSE V3.*?\*/)", src, re.DOTALL)
    if not match:
        raise ValueError("Could not locate UNICODE LICENSE V3 block in third_party/quickjs/libunicode-table.h")
    block = match.group(1).rstrip("*/").replace("\r\n", "\n").strip()
    return _require_markers("quickjs-unicode", block, ("UNICODE LICENSE V3", "Unicode, Inc."))


def extract_quickjs_atomics_notice(root: Path) -> bytes:
    src = checked(root / "third_party/quickjs/quickjs-c-atomics.h").read_text(encoding="utf-8")
    match = re.match(r"(/\*.*?\*/)", src, re.DOTALL)
    if not match:
        raise ValueError("Could not locate copyright header in third_party/quickjs/quickjs-c-atomics.h")
    block = match.group(1).replace("\r\n", "\n")
    return _require_markers("quickjs-atomics", block, ("Copyright (c) 2023 Marcin Kolny", "Permission is hereby granted"))


def extract_fdlibm_v8_notice(root: Path) -> bytes:
    src = checked(root / "src/sim/ride_heading.hpp").read_text(encoding="utf-8")
    lines = src.replace("\r\n", "\n").splitlines()
    comment_lines: list[str] = []
    for line in lines:
        if line.startswith("//"):
            comment_lines.append(line[2:].lstrip(" ") if line.startswith("// ") else line[2:])
        else:
            break
    if not comment_lines:
        raise ValueError("Could not locate fdlibm/V8 notice header in src/sim/ride_heading.hpp")
    block = "\n".join(comment_lines)
    return _require_markers(
        "fdlibm-v8",
        block,
        ("Copyright (C) 1993 by Sun Microsystems, Inc.", "Copyright 2014, the V8 project authors."),
    )


def extract_sdl3_license_from_tar(sdl_tar_path: Path) -> bytes:
    checked(sdl_tar_path)
    with tarfile.open(sdl_tar_path, "r:gz") as tf:
        matches = [
            m for m in tf.getmembers()
            if m.isfile() and m.name.count("/") == 1 and m.name.endswith("/LICENSE.txt")
        ]
        if len(matches) != 1:
            raise ValueError(f"Expected single top-level LICENSE.txt in {sdl_tar_path}, found {[m.name for m in matches]}")
        data = tf.extractfile(matches[0]).read().decode("utf-8").replace("\r\n", "\n")
    return _require_markers("SDL3", data, ("Sam Lantinga", "This software is provided 'as-is'"))


def common_binary_license_files(root: Path) -> dict[str, Path]:
    return {
        "cgltf.txt": checked(root / "third_party/cgltf/LICENSE"),
        "dr_mp3.txt": checked(root / "third_party/dr_mp3/LICENSE"),
        "miniz.txt": checked(root / "third_party/miniz/LICENSE"),
        "quickjs.txt": checked(root / "third_party/quickjs/LICENSE"),
    }


def extract_fsr1_notice(root: Path) -> bytes:
    header = checked(root / "src/gpu/fsr1/ffx_a.h").read_text(encoding="utf-8")
    notice, separator, _ = header.partition("// ABOUT")
    if not separator:
        raise ValueError("Missing FSR 1 notice boundary")
    return _require_markers("FSR 1", notice, ("2021 Advanced Micro Devices", "2014 Michal Drobot",
                                             "Permission is hereby granted", "THE SOFTWARE IS PROVIDED"))


def common_generated_licenses(root: Path) -> dict[str, bytes]:
    return {
        "stb.txt": extract_stb_mit(root),
        "miniz-zip.txt": extract_miniz_zip_notice(root),
        "quickjs-unicode.txt": extract_quickjs_unicode_license(root),
        "quickjs-atomics.txt": extract_quickjs_atomics_notice(root),
        "fdlibm-v8.txt": extract_fdlibm_v8_notice(root),
        "fsr1.txt": extract_fsr1_notice(root),
    }


def cgltf_source_paths(root: Path) -> list[Path]:
    return [checked(root / rel) for rel in CGLTF_SOURCE_FILES]
