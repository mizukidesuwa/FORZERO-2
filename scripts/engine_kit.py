"""Create and independently verify the local engine source candidate."""
from __future__ import annotations

import argparse
from datetime import datetime, timedelta, timezone
from hashlib import sha256
from io import BytesIO
import json
import os
from pathlib import Path, PurePosixPath
import re
import subprocess
from tempfile import TemporaryDirectory
from zipfile import ZipFile, ZIP_DEFLATED, ZipInfo

from storage_policy import is_local, write_keep
from third_party_licenses import extract_fdlibm_v8_notice

ROOT = Path(__file__).resolve().parents[1]
VERSION = "0.2.0"  # Candidate C++ source interface, independent of game releases.

# Review every addition. No file globs, git worktree export or recursive copy.
MODULES = {
    "core": (
        "src/core/atomic_file.hpp", "src/core/binary_reader.hpp", "src/core/path_utf8.hpp",
        "src/core/math.hpp", "src/core/json.hpp", "src/core/json.cpp",
        "src/core/read_only_file.hpp", "src/core/read_only_file.cpp", "src/core/staged_load.hpp",
        "src/engine/segments.hpp", "src/engine/world_events.hpp", "src/engine/view_history.hpp",
        "src/engine/lighting.hpp", "src/engine/transfer.hpp",
        "src/sim/traffic_clearance.hpp", "src/sim/planar_contact.hpp", "src/sim/swept_box.hpp", "src/sim/rigid_contact.hpp",
        "src/sim/light_body.hpp", "src/sim/breakable.hpp",
    ),
    "terrain": ("src/sim/terrain_contact.hpp", "src/sim/terrain_contact.cpp"),
    "motion": (
        "src/sim/params.hpp", "src/sim/params.cpp", "src/sim/control_state.hpp", "src/sim/control_state.cpp",
        "src/sim/input.hpp", "src/sim/wheel_contact.hpp", "src/sim/wheel_contact.cpp",
        "src/sim/dynamics.hpp", "src/sim/dynamics.cpp", "src/sim/rider_motion.hpp", "src/sim/rider.cpp",
        "src/sim/road_query.hpp", "src/sim/wind.hpp", "src/sim/ride_heading.hpp",
    ),
    "core checks": (
        "src/tools/atomic_file_check.cpp", "src/tools/binary_reader_check.cpp",
        "src/tools/staged_load_check.cpp", "src/tools/segments_check.cpp", "src/tools/world_events_check.cpp",
        "src/tools/view_history_check.cpp", "src/tools/lighting_check.cpp", "src/tools/transfer_check.cpp",
        "src/tools/traffic_clearance_check.cpp", "src/tools/planar_contact_check.cpp", "src/tools/light_body_check.cpp", "src/tools/breakable_check.cpp",
    ),
    "terrain checks": ("src/tools/engine_check.cpp",),
    "motion checks": ("src/tools/motion_check.cpp",),
}
MODULE_DEPS = {"core": (), "terrain": ("core",), "motion": ("core", "terrain")}
SOURCE_MODULE = {name: group.split()[0] for group, sources in MODULES.items() for name in sources}


def check_dependency(name: str, dependency: str) -> str | None:
    module = SOURCE_MODULE[name]
    target = SOURCE_MODULE.get(dependency)
    if not dependency.startswith("src/tools/") and (target == module or target in MODULE_DEPS[module]):
        return None
    return (f"{dependency} is outside the standalone {module} module; "
            "pass game data through an adapter or review the engine kit module manifest.")


CORE_TESTS = {
    "atomic_file", "binary_reader",
    "staged_load", "segments", "world_events", "view_history_check", "lighting_check", "transfer_check",
    "planar_contact", "traffic_clearance", "light_body", "breakable", "kit_example",
}


def read_source(name: str) -> bytes:
    path = ROOT / name
    if not is_local(path, ROOT) or not path.is_file():
        raise ValueError(f"Missing or non-local source: {name}")
    return path.read_bytes()


def candidate_cmake() -> bytes:
    # Copy only the bounded static target declaration block. The parent project
    # remains the sole source of target inputs and tests. A changed boundary,
    # source list or command set requires reviewing the candidate's scope.
    root_cmake = read_source("CMakeLists.txt").decode("utf-8").replace("\r\n", "\n")
    start = "# No dependency on game configuration, third-party imports or the renderer.\n"
    end = "if(FORZERO_ENGINE_ONLY)\n    return()\nendif()\n"
    if root_cmake.count(start) != 1 or root_cmake.count(end) != 1:
        raise ValueError("Review the changed engine CMake boundaries")
    block = root_cmake.split(start, 1)[1].split(end, 1)[0]
    expected = {name for entries in MODULES.values() for name in entries if name.endswith(".cpp")}
    referenced = set(re.findall(r"\bsrc/[\w./-]+", block))
    if referenced != expected:
        raise ValueError(f"Review changed CMake inputs: added {referenced - expected}, missing {expected - referenced}")
    commands = set(re.findall(r"^\s*([a-zA-Z_]+)\(", block, re.MULTILINE))
    permitted = {"function", "endfunction", "if", "else", "endif", "target_compile_options", "add_library",
                 "target_include_directories", "target_compile_features", "forzero_warnings", "option",
                 "target_link_libraries", "add_executable", "add_test"}
    if commands - permitted or ".." in block or re.search(r"(?i)(?:[a-z]:[/\\]|https?://)", block):
        raise ValueError("Review the new engine CMake dependency or command")
    targets = {"forzero_core", "forzero_terrain", "forzero_motion"}
    if set(re.findall(r"add_library\((\w+)\b", block)) != targets:
        raise ValueError("Review changed engine static targets")
    return (f"""cmake_minimum_required(VERSION 3.20)
project(forzero_engine_kit VERSION {VERSION} LANGUAGES CXX)
set(FORZERO_ENGINE_ONLY ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
include(CTest)
# Declare motion even when terrain is disabled, so the OFF setting remains
# a recognized public option in every candidate configuration.
option(FORZERO_BUILD_MOTION "Build the rider motion extension" ON)

""" + block + """
# The header-only asynchronous loader uses the toolchain's system threads.
find_package(Threads REQUIRED)
target_link_libraries(forzero_core PUBLIC Threads::Threads)
add_library(forzero::core ALIAS forzero_core)
if(TARGET forzero_terrain)
    add_library(forzero::terrain ALIAS forzero_terrain)
endif()
if(TARGET forzero_motion)
    add_library(forzero::motion ALIAS forzero_motion)
endif()

option(FORZERO_KIT_BUILD_EXAMPLE "Build the engine source usage example" ON)
if(FORZERO_KIT_BUILD_EXAMPLE)
    add_executable(forzero_kit_example examples/contact.cpp)
    target_link_libraries(forzero_kit_example PRIVATE forzero::core)
    forzero_warnings(forzero_kit_example)
    if(BUILD_TESTING)
        add_test(NAME kit_example COMMAND forzero_kit_example)
    endif()
endif()
""").encode("utf-8")


def version_header() -> bytes:
    major, minor, patch = VERSION.split(".")
    return f"""#pragma once

namespace forzero::engine_kit {{
inline constexpr int major = {major}, minor = {minor}, patch = {patch};
inline constexpr const char* version = "{VERSION}";
// During the candidate series, require the exact source-interface version.
constexpr bool compatible(int wanted_major, int wanted_minor, int wanted_patch) {{
    return wanted_major == major && wanted_minor == minor && wanted_patch == patch;
}}
}}
""".encode("utf-8")


def json_bytes(value) -> bytes:
    return (json.dumps(value, ensure_ascii=False, indent=2, sort_keys=True) + "\n").encode("utf-8")


def assemble() -> dict[str, bytes]:
    files: dict[str, bytes] = {}
    manifest = {}

    def add(name, data, origin, module, provenance, dependencies=()):
        if name in files or not PurePosixPath(name).is_relative_to(".") or ".." in PurePosixPath(name).parts:
            raise ValueError(f"Invalid or duplicate candidate path: {name}")
        files[name] = data
        license_text = "Current project LICENSE (PolyForm Noncommercial 1.0.0); provenance and rights review pending"
        if name in ("src/sim/ride_heading.hpp", "notices/fdlibm-v8.txt"):
            license_text = "fdlibm and V8 notices in the source header and notices/fdlibm-v8.txt; retain project LICENSE"
        elif name == "LICENSE":
            license_text = "Verbatim project license and attribution notices"
        manifest[name] = {"origin": origin, "module": module, "provenance": provenance,
                          "license": license_text, "sha256": sha256(data).hexdigest(), "bytes": len(data),
                          "includes": list(dependencies)}

    project = "Repository project code; original upstream/individual contribution audit pending; retain LICENSE"
    fdlibm = "fdlibm and V8 adaptation from Node v22.23.3; upstream notices preserved in header and notices/fdlibm-v8.txt"
    for module, entries in MODULES.items():
        for name in entries:
            data = read_source(name)
            dependencies = []
            for header in re.findall(rb'^\s*#\s*include\s+"([^"]+)"', data, re.MULTILINE):
                dependency = "src/" + header.decode("utf-8")
                if error := check_dependency(name, dependency):
                    raise ValueError(f"{name}: {error}")
                dependencies.append(dependency)
            if re.search(rb'^\s*#\s*include\s+<(?:core|engine|sim|world|race|app|render)/', data, re.MULTILINE):
                raise ValueError(f"Review non-system angle-bracket include in {name}")
            add(name, data, name, module, fdlibm if name.endswith("ride_heading.hpp") else project, dependencies)
    add("LICENSE", read_source("LICENSE"), "LICENSE", "notices", "Verbatim current project license and required notices")
    add("notices/fdlibm-v8.txt", extract_fdlibm_v8_notice(ROOT), "src/sim/ride_heading.hpp", "notices", fdlibm)
    add("README.md", read_source("docs/ENGINE_KIT.md"), "docs/ENGINE_KIT.md", "documentation", project)
    add("examples/contact.cpp", read_source("tools/engine-kit/example.cpp"), "tools/engine-kit/example.cpp", "example",
        project, ("src/engine/kit_version.hpp", "src/sim/planar_contact.hpp"))
    add("src/engine/kit_version.hpp", version_header(), "scripts/engine_kit.py", "version", "Generated source-interface version declaration")
    add("CMakeLists.txt", candidate_cmake(), "CMakeLists.txt + scripts/engine_kit.py", "build", "Bounded static target block and candidate wrapper")
    files["SOURCE_MANIFEST.json"] = json_bytes({"api_version": VERSION, "files": manifest})
    # A package is portable and must contain no developer path or unreviewed binary.
    root_text = str(ROOT).replace("\\", "/").lower()
    for name, data in files.items():
        content = data.decode("utf-8")
        if root_text in content.replace("\\", "/").lower() or re.search(r"(?i)\b[A-Z]:[/\\]", content):
            raise ValueError(f"Absolute developer path leaked into {name}")
    return files


def zip_bytes(files: dict[str, bytes]) -> bytes:
    raw = BytesIO()
    with ZipFile(raw, "w", compression=ZIP_DEFLATED, compresslevel=9) as archive:
        for name, data in sorted(files.items()):
            info = ZipInfo(name, date_time=(1980, 1, 1, 0, 0, 0))
            info.create_system = 3
            info.external_attr = 0o100644 << 16
            archive.writestr(info, data, compress_type=ZIP_DEFLATED, compresslevel=9)
    return raw.getvalue()


def run(command, cwd, report, name, env):
    prefix = (subprocess.list2cmdline(command) + "\n").encode("utf-8")
    log = report / f"{name}.log"
    try:
        result = subprocess.run(command, cwd=cwd, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=600)
    except subprocess.TimeoutExpired as error:
        log.write_bytes(prefix + (error.stdout or b"") + b"\nTimed out.\n")
        raise
    log.write_bytes(prefix + result.stdout)
    if result.returncode:
        raise RuntimeError(f"{name} failed; see {report / (name + '.log')}")
    return result.stdout


def verify_consumer(archive_path, report, parallel, env):
    with TemporaryDirectory(prefix="forzero-engine-consumer-") as temporary:
        base = Path(temporary)
        if base.resolve().is_relative_to(ROOT):
            raise ValueError("The clean consumer must be outside the source repository")
        with ZipFile(archive_path) as archive:
            archive.extractall(base / "candidate")
        base.joinpath("CMakeLists.txt").write_text("""cmake_minimum_required(VERSION 3.20)
project(engine_consumer LANGUAGES CXX)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(FORZERO_KIT_BUILD_EXAMPLE OFF CACHE BOOL "" FORCE)
set(FORZERO_BUILD_TERRAIN OFF CACHE BOOL "" FORCE)
set(FORZERO_BUILD_MOTION OFF CACHE BOOL "" FORCE)
add_subdirectory(candidate)
if(TARGET forzero::terrain OR TARGET forzero::motion OR TARGET forzero_kit_example)
    message(FATAL_ERROR "Disabled candidate modules or example were built")
endif()
add_executable(consumer candidate/examples/contact.cpp)
target_link_libraries(consumer PRIVATE forzero::core)
""", encoding="utf-8")
        build = base / "build"
        run(["cmake", "-S", str(base), "-B", str(build), "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release"],
            base, report, "consumer-configure", env)
        run(["cmake", "--build", str(build), "--parallel", str(parallel)], base, report, "consumer-build", env)
        example = build / ("consumer.exe" if os.name == "nt" else "consumer")
        run([str(example)], base, report, "consumer-run", env)
        print("consumer: add_subdirectory and core-only public alias passed", flush=True)


def verify(archive_path: Path, report: Path, parallel: int):
    env = dict(os.environ)
    for key in ("CPATH", "CPLUS_INCLUDE_PATH", "C_INCLUDE_PATH", "LIBRARY_PATH", "CMAKE_PREFIX_PATH", "CMAKE_TOOLCHAIN_FILE"):
        env.pop(key, None)
    summary = {}
    for mode, terrain, motion in (("all", True, True), ("terrain-only", True, False), ("core-only", False, False)):
        with TemporaryDirectory(prefix="forzero-engine-kit-") as temporary:
            base = Path(temporary)
            if base.resolve().is_relative_to(ROOT):
                raise ValueError("The clean build must be outside the source repository")
            source, build = base / "source", base / "build"
            with ZipFile(archive_path) as archive:
                if bad := archive.testzip():
                    raise ValueError(f"Invalid archive member: {bad}")
                archive.extractall(source)
            try:
                run(["cmake", "-S", str(source), "-B", str(build), "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
                     "-DBUILD_TESTING=ON", "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON",
                     f"-DFORZERO_BUILD_TERRAIN={'ON' if terrain else 'OFF'}",
                     f"-DFORZERO_BUILD_MOTION={'ON' if motion else 'OFF'}"], base, report, f"{mode}-configure", env)
                run(["cmake", "--build", str(build), "--parallel", str(parallel)], base, report, f"{mode}-build", env)
                commands = json.loads(build.joinpath("compile_commands.json").read_text(encoding="utf-8"))
                for command in commands:
                    if not Path(command["file"]).resolve().is_relative_to(source.resolve()):
                        raise ValueError(f"Non-candidate compilation unit: {command['file']}")
                    if str(ROOT).replace("\\", "/").lower() in str(command).replace("\\\\", "/").replace("\\", "/").lower():
                        raise ValueError("Original checkout leaked into compiler invocation")
                compiled = {Path(command["file"]).resolve().relative_to(source.resolve()).as_posix() for command in commands}
                expected = {path for group, entries in MODULES.items()
                            if (terrain or not group.startswith("terrain")) and (motion or not group.startswith("motion"))
                            for path in entries if path.endswith(".cpp")}
                expected.add("examples/contact.cpp")
                if compiled != expected:
                    raise ValueError(f"Unexpected {mode} compiler inputs: {compiled ^ expected}")
                tests = json.loads(run(["ctest", "--test-dir", str(build), "--show-only=json-v1"], base, report,
                                       f"{mode}-registration", env))
                names = {test["name"] for test in tests["tests"]}
                wanted = CORE_TESTS | ({"engine_standalone"} if terrain else set()) | ({"motion_standalone"} if motion else set())
                if names != wanted:
                    raise ValueError(f"Unexpected {mode} CTest registration: {names ^ wanted}")
                run(["ctest", "--test-dir", str(build), "--no-tests=error", "--output-on-failure", "--verbose"],
                    base, report, f"{mode}-tests", env)
                summary[mode] = {"passed": sorted(names), "compiled_sources": sorted(compiled)}
                print(f"{mode}: {len(names)}/{len(names)} tests passed", flush=True)
            except Exception:
                # Export diagnostics before TemporaryDirectory releases the clean build.
                for name in ("CMakeCache.txt", "compile_commands.json", "CMakeFiles/CMakeConfigureLog.yaml",
                             "Testing/Temporary/LastTest.log"):
                    path = build / name
                    if path.is_file():
                        report.joinpath(mode + "-" + path.name).write_bytes(path.read_bytes())
                raise
    verify_consumer(archive_path, report, parallel, env)
    return summary


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--verify", action="store_true", help="Rebuild the exact archive in three clean temporary directories")
    parser.add_argument("--parallel", type=int, default=2)
    args = parser.parse_args()
    if args.parallel < 1:
        parser.error("--parallel must be at least 1")
    now = datetime.now(timezone.utc)
    report = ROOT / "build" / "scratch" / f"engine-kit-{now:%Y%m%d-%H%M%S-%f}"
    if not is_local(report, ROOT):
        raise ValueError("Candidate output is not a local path")
    report.mkdir(parents=True, exist_ok=False)
    write_keep(report, reason="Local engine source candidate and independent build evidence",
               expires=(now + timedelta(days=30)).date())
    files = assemble()
    data = zip_bytes(files)
    if data != zip_bytes(files):
        raise ValueError("Non-reproducible archive")
    archive_path = report / f"engine-kit-{VERSION}.zip"
    archive_path.write_bytes(data)
    with ZipFile(archive_path) as archive:
        if archive.namelist() != sorted(files) or any(archive.read(name) != value for name, value in files.items()):
            raise ValueError("Candidate archive differs from the reviewed manifest")
    summary = {"api_version": VERSION, "archive": archive_path.name, "sha256": sha256(data).hexdigest(),
               "bytes": len(data), "files": len(files), "reproducible": True, "modes": {}}
    report.joinpath("report.json").write_bytes(json_bytes(summary))
    report.joinpath("SOURCE_MANIFEST.json").write_bytes(files["SOURCE_MANIFEST.json"])
    print(archive_path, summary["sha256"], flush=True)
    if args.verify:
        summary["modes"] = verify(archive_path, report, args.parallel)
        summary["consumer"] = "add_subdirectory, version check and core-only public alias passed"
        report.joinpath("report.json").write_bytes(json_bytes(summary))


if __name__ == "__main__":
    main()
