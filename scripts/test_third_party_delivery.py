"""Isolated unit & negative tests for third-party license extraction and delivery checks.

Run with:
    python -B -X utf8 scripts/test_third_party_delivery.py
"""
from __future__ import annotations

from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest
from zipfile import ZipFile

SCRIPTS_DIR = Path(__file__).resolve().parent
if str(SCRIPTS_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPTS_DIR))

import deliver  # noqa: E402
from release_version import WINDOWS as WIN, ANDROID, APPLE, SOURCE as PACK  # noqa: E402
from runtime_content import ROOT, RIDE_AUDIO_SOURCES, checked, runtime_assets  # noqa: E402
from source_kit import sources  # noqa: E402
from third_party_licenses import (  # noqa: E402
    CGLTF_SOURCE_FILES, MP3_SOURCE_FILES,
    COMMON_BINARY_LICENSES,
    common_binary_license_files,
    common_generated_licenses,
)


def _rewrite_zip_without(src: Path, dst: Path, drop: set[str], mutate: dict[str, bytes] | None = None) -> None:
    mutate = mutate or {}
    with ZipFile(src, "r") as zin, ZipFile(dst, "w") as zout:
        for item in zin.infolist():
            if item.filename in drop:
                continue
            payload = mutate.get(item.filename, zin.read(item.filename))
            zout.writestr(item, payload)


class ThirdPartyDeliveryTests(unittest.TestCase):
    def test_extractors_produce_expected_notices(self):
        files = common_binary_license_files(ROOT)
        self.assertEqual(set(files.keys()), {"cgltf.txt", "miniz.txt", "quickjs.txt", "dr_mp3.txt"})
        for name, path in files.items():
            self.assertGreater(path.stat().st_size, 100, name)
        self.assertIn("Johannes Kuhlmann", files["cgltf.txt"].read_text(encoding="utf-8"))

        gen = common_generated_licenses(ROOT)
        self.assertEqual(
            set(gen.keys()),
            {"stb.txt", "miniz-zip.txt", "quickjs-unicode.txt", "quickjs-atomics.txt", "fdlibm-v8.txt", "fsr1.txt"},
        )
        self.assertEqual(set(files.keys()) | set(gen.keys()), COMMON_BINARY_LICENSES)
        self.assertIn(b"Advanced Micro Devices", gen["fsr1.txt"])
        self.assertIn(b"Michal Drobot", gen["fsr1.txt"])
        self.assertIn(b"Sean Barrett", gen["stb.txt"])
        self.assertIn(b"Martin Raiber", gen["miniz-zip.txt"])
        self.assertIn(b"UNICODE LICENSE V3", gen["quickjs-unicode.txt"])
        self.assertIn(b"Marcin Kolny", gen["quickjs-atomics.txt"])
        self.assertIn(b"Sun Microsystems, Inc.", gen["fdlibm-v8.txt"])
        self.assertIn(b"V8 project authors", gen["fdlibm-v8.txt"])
        self.assertNotIn(b"---", gen["stb.txt"])

        for rel in CGLTF_SOURCE_FILES:
            p = checked(ROOT / rel)
            self.assertGreater(p.stat().st_size, 100, rel)

    def test_deliver_inspect_positive_and_negative_missing_files(self):
        with TemporaryDirectory(prefix="fz-tp-test-") as tmp_str:
            tmp = Path(tmp_str)
            build_dir = tmp / "build"
            delivery_dir = tmp / "delivery"
            build_dir.mkdir()
            delivery_dir.mkdir()
            shaders = ["test.vert.spv"]
            (build_dir / "forzero-shaders.txt").write_text("\n".join(shaders) + "\n", encoding="utf-8")

            shared = list(runtime_assets())
            win_licenses = set(COMMON_BINARY_LICENSES) | set(deliver.MINGW_AND_WIN_LICENSES)
            mobile_licenses = set(COMMON_BINARY_LICENSES) | {"SDL3.txt"}

            # 1. Windows synthetic archive
            win_zip = delivery_dir / f"{WIN}.zip"
            with ZipFile(win_zip, "w") as z:
                for rel in shared:
                    z.write(checked(ROOT / rel), f"{WIN}/{rel}")
                z.writestr(f"{WIN}/shaders/test.vert.spv", b"spv")
                for prog in ("FORZERO 2.exe", "SDL3.dll", "libgcc_s_seh-1.dll", "libiconv-2.dll",
                             "libwinpthread-1.dll", "libstdc++-6.dll"):
                    z.writestr(f"{WIN}/{prog}", b"bin")
                for name, src in deliver.WINDOWS_EXTRAS.items():
                    z.write(checked(src), f"{WIN}/{name}")
                for lic in win_licenses:
                    z.writestr(f"{WIN}/licenses/{lic}", f"license {lic}\n".encode("utf-8"))

            # 2. Android synthetic APK
            apk = delivery_dir / ANDROID
            with ZipFile(apk, "w") as z:
                for rel in shared:
                    z.write(checked(ROOT / rel), f"assets/content/{rel}")
                z.writestr("assets/content/shaders/test.vert.spv", b"spv")
                z.writestr("classes.dex", b"dex")
                z.writestr("lib/arm64-v8a/libmain.so", b"so")
                z.writestr("lib/arm64-v8a/libSDL3.so", b"so")
                for lic in mobile_licenses:
                    z.writestr(f"assets/licenses/{lic}", f"license {lic}\n".encode("utf-8"))

            # 3. iOS synthetic source kit
            ios_zip = delivery_dir / APPLE
            ios_content_keys = set(shared) | {"shaders/test.vert.msl"} | {f"licenses/{n}" for n in mobile_licenses}
            with ZipFile(ios_zip, "w") as z:
                z.write(checked(ROOT / "version.json"), "version.json")
                z.write(checked(ROOT / "src/gpu/CMakeLists.txt"), "src/gpu/CMakeLists.txt")
                for rel in (*CGLTF_SOURCE_FILES, *MP3_SOURCE_FILES, "third_party/stb/stb_truetype.h", *RIDE_AUDIO_SOURCES):
                    z.write(checked(ROOT / rel), rel)
                for req in ("vendor/SDL3-3.4.18.tar.gz", "platform/ios/configure.sh",
                            "platform/ios/check-simulator.sh", "CMakeLists.txt", "src/platform/mobile_main.cpp"):
                    z.writestr(req, b"ok")
                for rel in shared:
                    z.write(checked(ROOT / rel), f"content/{rel}")
                z.writestr("content/shaders/test.vert.msl", b"msl")
                for lic in mobile_licenses:
                    z.writestr(f"content/licenses/{lic}", f"license {lic}\n".encode("utf-8"))
                z.writestr("content/index.txt", "\n".join(sorted(ios_content_keys)) + "\n")

            # 4. General source kit synthetic zip
            src_zip = delivery_dir / f"{PACK}.zip"
            expected_sources = sorted(set(sources()))
            for rel in CGLTF_SOURCE_FILES:
                self.assertIn(rel, expected_sources)
            with ZipFile(src_zip, "w") as z:
                refs = []
                for rel in expected_sources:
                    if rel.startswith(("baselines/", "tools/")):
                        refs.append(rel)
                    z.write(checked(ROOT / rel), f"{PACK}/{rel}")
                z.writestr(f"{PACK}/reference-files.txt", "\n".join(refs) + "\n")

            # Positive check must pass
            deliver.inspect(False, False, delivery_dir=delivery_dir, build_dir=build_dir)

            # Negative cases: missing cgltf header / license / SDL3 / stb / index entry / lab leak
            negatives = [
                ("win_missing_cgltf_license", win_zip, {f"{WIN}/licenses/cgltf.txt"}, {}),
                ("win_empty_cgltf_license", win_zip, set(), {f"{WIN}/licenses/cgltf.txt": b""}),
                ("android_missing_cgltf_license", apk, {"assets/licenses/cgltf.txt"}, {}),
                ("android_missing_fdlibm_license", apk, {"assets/licenses/fdlibm-v8.txt"}, {}),
                ("ios_missing_gpu_project", ios_zip, {"src/gpu/CMakeLists.txt"}, {}),
                ("ios_stale_gpu_project", ios_zip, set(), {"src/gpu/CMakeLists.txt": b"stale"}),
                ("ios_missing_mp3_header", ios_zip, {"third_party/dr_mp3/dr_mp3.h"}, {}),
                ("ios_missing_cgltf_header", ios_zip, {"third_party/cgltf/cgltf.h"}, {}),
                ("ios_missing_cgltf_license", ios_zip, {"content/licenses/cgltf.txt"}, {}),
                ("ios_missing_sdl3_license", ios_zip, {"content/licenses/SDL3.txt"}, {}),
                ("ios_missing_stb_license", ios_zip, {"content/licenses/stb.txt"}, {}),
                (
                    "ios_index_missing_cgltf_license",
                    ios_zip,
                    set(),
                    {"content/index.txt": ("\n".join(sorted(ios_content_keys - {"licenses/cgltf.txt"})) + "\n").encode("utf-8")},
                ),
                ("source_missing_cgltf_header", src_zip, {f"{PACK}/third_party/cgltf/cgltf.h"}, {}),
                ("source_missing_cgltf_license", src_zip, {f"{PACK}/third_party/cgltf/LICENSE"}, {}),
            ]
            for label, target_zip, drop, mutate in negatives:
                with self.subTest(case=label):
                    backup = tmp / f"backup-{label}.zip"
                    backup.write_bytes(target_zip.read_bytes())
                    try:
                        _rewrite_zip_without(backup, target_zip, drop, mutate)
                        with self.assertRaises((ValueError, KeyError)):
                            deliver.inspect(False, False, delivery_dir=delivery_dir, build_dir=build_dir)
                    finally:
                        target_zip.write_bytes(backup.read_bytes())


if __name__ == "__main__":
    unittest.main()
