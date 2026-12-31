"""Run with python -B -X utf8 scripts/test_quick_check.py. Uses only isolated fixtures."""
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

import quick_check as qc


class QuickCheckTests(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name).resolve()

    def write(self, rel: str, content: str) -> Path:
        path = self.root / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding="utf-8")
        return path

    def test_save_streams(self):
        self.write("src/race/record.cpp", '#include <fstream>\nstd::ifstream in(path);\n'
                   'AtomicFile out(path); // formerly std::ofstream\n'
                   'out.stream() << "fstream"; return out.commit();\n')
        self.write("src/tools/fixture.cpp", 'std::ofstream out(path);\n')
        self.assertEqual(qc.check_file_io_boundaries(self.root), [])
        self.write("src/race/player_profile.cpp", 'std::ofstream ofs(path, std::ios::trunc);\n')
        self.write("src/race/playback.cpp", '#include <fstream>\n'
                   'std::ofstream out(temp,std::ios::binary|std::ios::trunc);\n')
        errors = qc.check_file_io_boundaries(self.root)
        self.assertEqual(len(errors), 2, errors)
        self.assertTrue(all("AtomicFile" in error for error in errors))
        self.assertIn("src/race/playback.cpp:2:", "\n".join(errors))

    def test_sdl_local_loaders(self):
        self.write("src/platform/sdl_file.hpp", 'return SDL_LoadPNG(file.c_str());\n')
        self.write("src/platform/doc.cpp", 'SDL_IOFromFile(uri.c_str(),"rb");\n')
        self.write("src/render/view.cpp", 'sdl_file::load_png("assets/ui/views.png");\n')
        self.assertEqual(qc.check_file_io_boundaries(self.root), [])
        self.write("src/render/view.cpp", 'UiSurface png(SDL_LoadPNG("assets/ui/views.png"),SDL_DestroySurface);\n')
        self.write("src/platform/audio.cpp", 'if (!SDL_LoadWAV(path.c_str(), &src_spec, &wav_buf, &wav_len)) {\n')
        errors = qc.check_file_io_boundaries(self.root)
        self.assertEqual(len(errors), 2, errors)
        self.assertIn("sdl_file::load_png", "\n".join(errors))
        self.assertIn("sdl_file::load_wav", "\n".join(errors))

    def test_configured_build_must_register_ui_copy(self):
        build = self.root / "build"
        self.write("build/CTestTestfile.cmake", "")
        self.assertTrue(qc.check_ctest_ui_copy(build))
        self.write("build/CTestTestfile.cmake", 'add_test(ui_copy "cmake" "-E" "true")\n')
        self.assertEqual(qc.check_ctest_ui_copy(build), [])

    def test_verifiers_use_configured_native_targets(self):
        self.write("scripts/verify_navigation.py", 'build_host("forzero_whut_route_inputs", build=build)\n')
        self.assertEqual(qc.check_python_syntax(self.root), [])
        self.write("scripts/verify_navigation.py",
                   'subprocess.run(["g++", "scripts/whut_route_inputs.cpp", "-lforzero_sim"])\n')
        errors = qc.check_python_syntax(self.root)
        self.assertEqual(len(errors), 1, errors)
        self.assertIn("verify_navigation.py:1:", errors[0])
        self.assertIn("bake_content.build_host", errors[0])

    def test_verification_survives_python_optimization(self):
        self.write("scripts/verify_library_android.py", 'assert device.read_bytes(path)==raw.encode()\n')
        self.write("scripts/audit_collision.py", 'assert magic == b"FZWQ"\n')
        self.write("scripts/check_client_launch.py", 'if not ok:\n    raise RuntimeError("check failed")\n')
        errors = qc.check_python_syntax(self.root)
        self.assertEqual(len(errors), 2, errors)
        self.assertTrue(all("Python -O" in error for error in errors))

    def test_layer_boundaries_clean_and_violations(self):
        self.write("src/core/local.hpp", '#pragma once\n#include <cmath>\n#include "core/crc32.hpp"\n')
        self.write("src/career/runtime.hpp", '#pragma once\n#include <string>\n#include "career/itinerary.hpp"\n')
        self.write("src/sim/game.cpp", '#include "core/math.hpp"\n#include "world/traffic.hpp"\n')
        self.write("src/race/skin.cpp", '#include "render/skin_geometry.hpp"\n#include "sim/params.hpp"\n')
        self.write("src/online/friends.cpp", '#include "race/time_trial.hpp"\n')
        self.write("CMakeLists.txt", "target_link_libraries(forzero_sim PRIVATE forzero_zip)\n")
        self.assertEqual(qc.check_layer_boundaries(self.root), [])

        self.write("src/core/bad.hpp", '#include "sim/params.hpp"\n')
        self.write("src/career/bad.hpp", '#include "race/phone.hpp"\n')
        self.write("src/sim/bad.cpp", '#include <SDL3/SDL.h>\n#include "render/gpu_renderer.hpp"\n')
        self.write("src/race/bad.cpp", '#include "platform/input_actions.hpp"\n#include "render/gpu_renderer.hpp"\n')
        self.write("src/online/bad.cpp", "#include <SDL3/SDL.h>\n")
        self.write("CMakeLists.txt", "target_link_libraries(forzero_sim PRIVATE forzero_zip SDL3::SDL3)\n")

        errs = qc.check_layer_boundaries(self.root)
        joined = "\n".join(errs)
        self.assertEqual(len(errs), 8, joined)
        self.assertIn("src/core/bad.hpp:1", joined)
        self.assertIn("src/career/bad.hpp:1", joined)
        self.assertIn("src/sim/bad.cpp:1", joined)
        self.assertIn("src/sim/bad.cpp:2", joined)
        self.assertIn("src/race/bad.cpp:1", joined)
        self.assertIn("src/race/bad.cpp:2", joined)
        self.assertIn("src/online/bad.cpp:1", joined)
        self.assertIn("CMakeLists.txt: forzero_sim must not link SDL3", joined)

    def test_engine_dependencies(self):
        self.write("src/engine/road.hpp", '#include <span>\n#include "core/math.hpp"\n#include "engine/segment.hpp"\n')
        self.assertEqual(qc.check_layer_boundaries(self.root), [])
        self.write("src/core/bad.hpp", '#include "engine/road.hpp"\n')
        self.write("src/engine/bad.hpp", '#include "race/story.hpp"\n#include <SDL3/SDL.h>\n#include "../world/map.hpp"\n')
        self.assertEqual(len(qc.check_layer_boundaries(self.root)), 4)

    def test_optional_gpu_boundary(self):
        self.write("src/gpu/device.cpp", '#include "gpu/device.hpp"\n#include <SDL3/SDL.h>\n#include <memory>\n')
        self.write("CMakeLists.txt", "target_link_libraries(forzero_app PRIVATE forzero::gpu)\n")
        self.assertEqual(qc.check_layer_boundaries(self.root), [])
        self.write("src/gpu/bad.cpp", '#include "render/camera.hpp"\n#include "../race/phone.hpp"\n')
        self.write("src/core/bad.hpp", '#include "gpu/device.hpp"\n')
        self.write("src/sim/bad.cpp", '#include "gpu/upload.hpp"\n')
        self.write("src/race/bad.hpp", '#include "gpu/device.hpp"\n')
        self.write("CMakeLists.txt", "target_link_libraries(forzero_sim PRIVATE forzero::gpu)\n")
        errors = qc.check_layer_boundaries(self.root)
        self.assertEqual(len(errors), 6, errors)

    def test_optional_modules_stay_independent(self):
        self.write("src/sim/terrain_contact.cpp", '#include "core/math.hpp"\n')
        self.write("src/sim/rider.cpp", '#include "sim/terrain_contact.hpp"\n')
        self.write("CMakeLists.txt", "target_link_libraries(forzero_motion PUBLIC forzero_terrain)\n"
                                    "# target_link_libraries(forzero_core PRIVATE forzero_app)\n")
        self.assertEqual(qc.check_layer_boundaries(self.root), [])
        self.write("src/sim/terrain_contact.cpp", '# include "sim/rider_motion.hpp"\n')
        self.write("src/sim/planar_contact.hpp", '#include "world/map.hpp"\n')
        self.write("src/sim/rider.cpp", '#include <race/story.hpp>\n')
        self.write("src/core/math.hpp", '# include "../app/input.hpp"\n')
        self.write("CMakeLists.txt", 'TARGET_LINK_LIBRARIES(forzero_terrain\n PRIVATE "forzero_sim")\n'
                                    'target_link_libraries(forzero_core PRIVATE SDL3::SDL3)\n')
        errors = qc.check_layer_boundaries(self.root)
        for name in ("sim/rider_motion.hpp", "world/map.hpp", "race/story.hpp", "../app/input.hpp",
                     "forzero_sim", "SDL3::SDL3"):
            with self.subTest(name=name):
                self.assertTrue(any(name in e for e in errors), errors)

    def test_no_runtime_shell_exec(self):
        self.write(
            "src/app/clean.cpp",
            '// system("node foo.mjs")\n'
            '/* popen("ls") \n CreateProcessA(0) */\n'
            "void f() { obj.system(); ptr->popen(); }\n",
        )
        self.write("src/tools/helper.cpp", 'int main() { return std::system("echo ok"); }\n')
        self.assertEqual(qc.check_no_runtime_shell_exec(self.root), [])

        self.write(
            "src/app/bad.cpp",
            'void a() { std::system("node foo.mjs"); }\n'
            'void b() { popen("cmd", "r"); }\n'
            "void c() { CreateProcessA(nullptr, nullptr, nullptr, nullptr, 0, 0, nullptr, nullptr, nullptr, nullptr); }\n",
        )
        errs = qc.check_no_runtime_shell_exec(self.root)
        joined = "\n".join(errs)
        self.assertEqual(len(errs), 3, joined)
        self.assertIn("src/app/bad.cpp:1", joined)
        self.assertIn("src/app/bad.cpp:2", joined)
        self.assertIn("src/app/bad.cpp:3", joined)

    def test_generation_boundaries(self):
        self.write("src/app/clean.cpp", '// Ported from FORZERO-6/src/ride/models.js\n')
        self.write("src/tools/check.cpp", 'const auto s = "baselines/touch-v8/contacts.jsonl";\n')
        self.write("CMakeLists.txt", 'add_test(NAME example COMMAND test "baselines/test")\n')
        self.assertEqual(qc.check_generation_boundaries(self.root), [])
        self.write("tools/export.mjs", "import '../../../FORZERO-6/src/world.js';\n")
        self.write("scripts/compile.py", 'root = Path("..") / "FORZERO-6"\n')
        self.write("src/app/bad.cpp", 'auto name = "baselines/hk-dam-r5/params.json";\n')
        self.write("scripts/runtime_content.py", 'yield "baselines/old.json"\n')
        self.write("tools/smoke.mjs", "await wait('globalThis.__SIX_READY__');\n")
        self.write("tools/map-kit/src/render/test.js", "draw(import.meta.forzeroSix);\n")
        errors = qc.check_generation_boundaries(self.root)
        self.assertEqual(len(errors), 6, errors)

    def test_no_plans_runtime_dep(self):
        self.write("CMakeLists.txt", "project(forzero2)\n")
        self.write("src/app/clean.cpp", 'const char* p = "assets/maps/yuehai/world.fzwq";\n')
        self.write("scripts/quick_check.py", 'PLAN = "plans/PLAN.md"\n')
        self.write("tools/clean.mjs", 'export const x = "baselines/hk-dam-r5/params.json";\n')
        self.assertEqual(qc.check_no_plans_runtime_dep(self.root), [])

        self.write("CMakeLists.txt", 'file(READ "plans/data.json" x)\n')
        self.write("src/app/bad.cpp", 'const char* p = "plans/data.json";\n')
        self.write("tools/bad.mjs", 'const p = "plans/data.json";\n')
        self.write("scripts/bad.py", 'p = "plans/data.json"\n')

        errs = qc.check_no_plans_runtime_dep(self.root)
        joined = "\n".join(errs)
        self.assertEqual(len(errs), 4, joined)
        self.assertIn("CMakeLists.txt:1", joined)
        self.assertIn("src/app/bad.cpp:1", joined)
        self.assertIn("tools/bad.mjs:1", joined)
        self.assertIn("scripts/bad.py:1", joined)

    def test_check_docs_links_and_anchors(self):
        self.write(
            "AGENTS.md",
            "See [Plan](plans/PLAN.md#current-stage) and [Verify](docs/VERIFY.md#maps-and-assets).\n",
        )
        self.write("CHANGELOG.md", "# Changelog\n\nSee [README](README.md).\n")
        self.write("GLOSSARY.md", "# Glossary\n")
        self.write("README.md", "See [Agents](AGENTS.md) and [Workshop](docs/TRAIL_WORKSHOP.md#复验).\n")
        self.write(
            "docs/VERIFY.md",
            "# Verify\n\n## Maps and Assets\n\nSee [README](../README.md) and [Maps](#maps-and-assets).\n",
        )
        self.write("docs/TRAIL_WORKSHOP.md", "# Trail\n\n## 复验\n")
        self.write("docs/CAREER_STORIES.md", "# Stories\n")
        self.write("platform/ios/README.md", "# iOS\n")
        self.write("tools/playback/README.md", "# Playback\n")
        self.write("tools/skin/README.md", "# Skin\n")
        self.write("plans/PLAN.md", "# Plan\n\n## Current Stage\n")
        self.write("plans/DIRECTIONS.md", "[Start](PLAN.md#current-stage) · [FSR](directions/FSR-3.1.md)\n")
        self.write("plans/directions/FSR-3.1.md", "[Changes](../../CHANGELOG.md#changelog)\n")
        self.write("docs/ENGINE.md", "[Kit](ENGINE_KIT.md)\n")
        self.write("docs/ENGINE_KIT.md", "# Kit\n")
        self.assertEqual(qc.check_docs(self.root), [])
        self.write("CHANGELOG.md", "# Renamed\n")
        self.assertIn("plans/directions/FSR-3.1.md:1: missing anchor #changelog", "\n".join(qc.check_docs(self.root)))
        self.write("CHANGELOG.md", "# Changelog\n\nSee [README](README.md).\n")

        self.write(
            "AGENTS.md",
            "Bad [missing](docs/NOPE.md), [plan](plans/PLAN.md#missing-anchor), "
            "and [verify](docs/VERIFY.md#no-such-section).\n",
        )
        self.write("docs/VERIFY.md", "# Verify\n\nBad [self](#no-such-heading).\n")
        errs = qc.check_docs(self.root)
        joined = "\n".join(errs)
        self.assertEqual(len(errs), 4, joined)
        self.assertIn("broken relative link -> docs/NOPE.md", joined)
        self.assertIn("missing anchor #missing-anchor in plans/PLAN.md", joined)
        self.assertIn("missing anchor #no-such-section in docs/VERIFY.md", joined)
        self.assertIn("docs/VERIFY.md:3: missing anchor #no-such-heading in docs/VERIFY.md", joined)

    def test_check_shader_deps(self):
        self.write("src/render/map_vertex.h", "// shared vertex layout\n")
        self.write("src/render/extra.h", "// extra header\n")
        self.write("shaders/world.vert.glsl", '#version 450\n#include "../src/render/map_vertex.h"\n#include "../src/render/extra.h"\n')
        self.write("shaders/field_depth.vert.glsl", '#version 450\n#include "../src/render/map_vertex.h"\n')
        self.write("shaders/sky.vert.glsl", "#version 450\nvoid main() {}\n")
        self.write(
            "CMakeLists.txt",
            'foreach(SHADER_SPEC\n'
            '    "world.vert.glsl:vert:world.vert.spv:"\n'
            '    "field_depth.vert.glsl:vert:field_depth.vert.spv:"\n'
            '    "sky.vert.glsl:vert:sky.vert.spv:"\n'
            ')\n'
            '    if(SRC_NAME STREQUAL "world.vert.glsl" OR SRC_NAME STREQUAL "field_depth.vert.glsl")\n'
            '        list(APPEND SHADER_DEPS "${CMAKE_CURRENT_SOURCE_DIR}/src/render/map_vertex.h" "${CMAKE_CURRENT_SOURCE_DIR}/src/render/extra.h")\n'
            '    endif()\n'
            'endforeach()\n',
        )
        self.assertEqual(qc.check_shader_deps(self.root), [])

        # Regression: commented-out SHADER_DEPS & SHADER_SPEC, opaque if() not crediting sky.vert.glsl, unregistered shader
        self.write("shaders/orphan.frag.glsl", "#version 450\nvoid main() {}\n")
        self.write("shaders/sky.vert.glsl", '#version 450\n#include "../src/render/extra.h"\n')
        self.write(
            "CMakeLists.txt",
            'foreach(SHADER_SPEC\n'
            '    "world.vert.glsl:vert:world.vert.spv:"\n'
            '    "field_depth.vert.glsl:vert:field_depth.vert.spv:"\n'
            '    "sky.vert.glsl:vert:sky.vert.spv:"\n'
            '    # "orphan.frag.glsl:frag:orphan.frag.spv:"\n'
            ')\n'
            '    if(SRC_NAME STREQUAL "world.vert.glsl" OR SRC_NAME STREQUAL "field_depth.vert.glsl")\n'
            '        list(APPEND SHADER_DEPS "${CMAKE_CURRENT_SOURCE_DIR}/src/render/map_vertex.h")\n'
            '        # list(APPEND SHADER_DEPS "${CMAKE_CURRENT_SOURCE_DIR}/src/render/extra.h")\n'
            '    elseif(SOME_UNKNOWN_FLAG)\n'
            '        list(APPEND SHADER_DEPS "${CMAKE_CURRENT_SOURCE_DIR}/src/render/extra.h")\n'
            '    endif()\n'
            'endforeach()\n',
        )
        errs = qc.check_shader_deps(self.root)
        joined = "\n".join(errs)
        self.assertEqual(len(errs), 3, joined)
        self.assertIn("shaders/orphan.frag.glsl", joined)
        self.assertIn("shaders/world.vert.glsl:3", joined)
        self.assertIn("shaders/sky.vert.glsl:2", joined)

    def test_check_doc_commands(self):
        self.write(
            "CMakeLists.txt",
            "add_test(NAME ui_copy COMMAND true)\n"
            "add_content_check(drive build/drive-physics.json)\n"
            "add_content_check(grades build/drive-grades.json)\n",
        )
        self.write(
            "scripts/verify.py",
            'import argparse\n'
            'SUITES = ("core", "launch", "maps")\n'
            'p = argparse.ArgumentParser()\n'
            'p.add_argument("--build", action="store_true")\n'
            'p.add_argument("--full", action="store_true")\n'
            'p.add_argument("--suite", nargs="+")\n',
        )
        self.write(
            "docs/VERIFY.md",
            '| a | `verify.py --suite launch maps` | `ctest -R "drive\\|grades"` |\n'
            "```powershell\n"
            "python -X utf8 scripts/verify.py --build\n"
            "python -X utf8 scripts/verify.py --suite=core\n"
            "python -X utf8 scripts/verify.py --suite core launch\n"
            "python -X utf8 scripts/verify.py --help -- --passthrough-arg\n"
            "ctest --test-dir build -R 'ui_copy|drive' --output-on-failure\n"
            "```\n",
        )
        self.assertEqual(qc.check_doc_commands(self.root), [])

        self.write(
            "docs/VERIFY.md",
            "| a | `verify.py --no-such-flag` |\n"
            "```powershell\n"
            "python -X utf8 scripts/verify.py --suite core --suite bogus\n"
            "python -X utf8 scripts/verify.py --help; python -X utf8 scripts/verify.py --bogus\n"
            "python -X utf8 scripts/does_not_exist.py --check\n"
            "ctest --test-dir build -R 'no_such_test'\n"
            "```\n",
        )
        errs = qc.check_doc_commands(self.root)
        joined = "\n".join(errs)
        self.assertEqual(len(errs), 5, joined)
        self.assertIn("docs/VERIFY.md:1: unknown flag '--no-such-flag' for scripts/verify.py", joined)
        self.assertIn("unknown verify.py --suite 'bogus'", joined)
        self.assertIn("unknown flag '--bogus' for scripts/verify.py", joined)
        self.assertIn("scripts/does_not_exist.py", joined)
        self.assertIn("ctest -R 'no_such_test' matches no test", joined)


if __name__ == "__main__":
    unittest.main()
