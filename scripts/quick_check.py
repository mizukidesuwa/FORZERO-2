"""Fast deterministic repo guardrails (<2s, no build or GPU required).

Usage:
    python -X utf8 scripts/quick_check.py
    python -X utf8 scripts/quick_check.py --ctest
"""
from __future__ import annotations

import argparse
import ast
from pathlib import Path
import py_compile
import re
import shutil
import subprocess
import sys

import engine_kit

ROOT = Path(__file__).resolve().parent.parent
STEERING_DOCS = (
    "AGENTS.md",
    "CHANGELOG.md",
    "GLOSSARY.md",
    "README.md",
    "docs/VERIFY.md",
    "docs/ENGINE.md",
    "docs/ENGINE_KIT.md",
    "docs/TRAIL_WORKSHOP.md",
    "docs/CAREER_STORIES.md",
    "platform/ios/README.md",
    "tools/playback/README.md",
    "tools/skin/README.md",
    "plans/PLAN.md",
    "plans/DIRECTIONS.md",
    "plans/directions/FSR-3.1.md",
)
DOC_COMMAND_FILES = (
    "AGENTS.md",
    "docs/VERIFY.md",
    "docs/TRAIL_WORKSHOP.md",
    "docs/CAREER_STORIES.md",
    "tools/playback/README.md",
    "tools/skin/README.md",
)
CPP_SUFFIXES = {".h", ".hpp", ".inl", ".cpp", ".inc"}
PLANS_DEP_SUFFIXES = CPP_SUFFIXES | {
    ".c",
    ".glsl",
    ".cmake",
    ".py",
    ".ps1",
    ".sh",
    ".cmd",
    ".mjs",
    ".js",
    ".json",
    ".java",
    ".xml",
}
INTERNAL_LAYERS = {
    "core",
    "engine",
    "gpu",
    "sim",
    "career",
    "race",
    "online",
    "world",
    "render",
    "platform",
    "app",
}
INCLUDE_RE = re.compile(r'^\s*#\s*include\s*([<"])([^>"]+)[>"]')
BLOCK_COMMENT_RE = re.compile(r"/\*.*?\*/", re.DOTALL)
SHELL_EXEC_RE = re.compile(
    r"(?<![.\w>])(?:std::)?(?:system|popen|_popen|CreateProcess[AW]?|ShellExecute(?:Ex)?[AW]?)\s*\("
)
PLANS_REF_RE = re.compile(r"(?<![A-Za-z0-9_])plans/")


def heading_slug(text: str) -> str:
    slug = text.strip().lower()
    slug = re.sub(r"[^\w\u4e00-\u9fff\s-]", "", slug)
    slug = re.sub(r"\s+", "-", slug)
    return slug


def collect_headings(path: Path) -> set[str]:
    slugs: set[str] = set()
    in_fence = False
    for line in path.read_text(encoding="utf-8").splitlines():
        if line.strip().startswith("```"):
            in_fence = not in_fence
            continue
        if in_fence:
            continue
        m = re.match(r"^\s*#{1,6}\s+(.+?)\s*$", line)
        if m:
            slugs.add(heading_slug(m.group(1)))
    return slugs


def check_ui_copy() -> list[str]:
    cmake = shutil.which("cmake")
    if not cmake:
        return ["cmake not found on PATH; cannot run scripts/check-ui-copy.cmake"]
    proc = subprocess.run(
        [cmake, "-P", str(ROOT / "scripts/check-ui-copy.cmake")],
        cwd=ROOT,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
    )
    if proc.returncode != 0:
        detail = (proc.stdout + proc.stderr).strip()
        return [f"check-ui-copy.cmake failed (exit {proc.returncode}): {detail}"]
    return []


def check_python_syntax(root: Path = ROOT) -> list[str]:
    errors: list[str] = []
    for path in sorted((root / "scripts").glob("*.py")):
        try:
            py_compile.compile(str(path), doraise=True)
        except py_compile.PyCompileError as exc:
            errors.append(f"Python syntax error in {path.relative_to(root)}: {exc}")
            continue
        if not path.name.startswith(("verify", "audit_", "check_")):
            continue
        tree = ast.parse(path.read_bytes(), filename=str(path))
        for node in ast.walk(tree):
            if (isinstance(node, ast.Constant) and isinstance(node.value, str)
                    and node.value.startswith("-lforzero_")):
                errors.append(
                    f"{path.relative_to(root).as_posix()}:{node.lineno}: manual link flag {node.value} "
                    "bypasses the configured toolchain and transitive libraries. Link the target in "
                    "CMakeLists.txt and build it with bake_content.build_host()."
                )
            if isinstance(node, ast.Assert):
                errors.append(
                    f"{path.relative_to(root).as_posix()}:{node.lineno}: Python -O removes assert "
                    "and its checks; use an explicit if and raise RuntimeError or ValueError."
                )
    return errors


def check_docs(root: Path = ROOT) -> list[str]:
    errors: list[str] = []
    root_resolved = root.resolve()
    headings_cache: dict[Path, set[str]] = {}
    link_re = re.compile(r"\[[^\]]+\]\(([^)\s]+)\)")

    for rel in STEERING_DOCS:
        path = root / rel
        if not path.is_file():
            errors.append(f"Missing steering/navigation document: {rel}")
            continue
        in_fence = False
        for lineno, line in enumerate(path.read_text(encoding="utf-8").splitlines(), start=1):
            if line.strip().startswith("```"):
                in_fence = not in_fence
                continue
            if in_fence:
                continue
            if re.match(r"^\s*#{1,6}\s*$", line):
                errors.append(f"{rel}:{lineno}: empty markdown heading")
            if re.match(r"^\s*-\s*$", line):
                errors.append(f"{rel}:{lineno}: empty markdown bullet")
            for match in link_re.finditer(line):
                raw = match.group(1)
                if raw.startswith(("http://", "https://", "mailto:", "file://")):
                    continue
                if raw.startswith("#"):
                    target_part, anchor = "", raw[1:]
                    resolved = path.resolve()
                else:
                    target_part, _, anchor = raw.partition("#")
                    resolved = (path.parent / target_part).resolve()
                    if not resolved.exists():
                        errors.append(f"{rel}:{lineno}: broken relative link -> {raw}")
                        continue
                if anchor and resolved.suffix.lower() == ".md":
                    if resolved not in headings_cache:
                        headings_cache[resolved] = collect_headings(resolved)
                    if heading_slug(anchor) not in headings_cache[resolved]:
                        try:
                            target_rel = resolved.relative_to(root_resolved).as_posix()
                        except ValueError:
                            target_rel = target_part or rel
                        errors.append(
                            f"{rel}:{lineno}: missing anchor #{anchor} in {target_rel}; "
                            f"update link to an existing heading or remove the fragment"
                        )
    return errors


def check_layer_boundaries(root: Path = ROOT) -> list[str]:
    errors: list[str] = []
    src_root = root / "src"
    if src_root.is_dir():
        for layer in ("core", "engine", "gpu", "career", "sim", "race", "online"):
            layer_dir = src_root / layer
            if not layer_dir.is_dir():
                continue
            for path in sorted(layer_dir.rglob("*")):
                if not path.is_file() or path.suffix not in CPP_SUFFIXES:
                    continue
                rel = path.relative_to(root).as_posix()
                for lineno, line in enumerate(
                    _strip_cpp_comments(path.read_text(encoding="utf-8", errors="replace")).splitlines(),
                    start=1,
                ):
                    match = INCLUDE_RE.match(line)
                    if not match:
                        continue
                    delimiter, inc = match.groups()
                    inc = inc.replace("\\", "/")
                    is_sdl = inc.startswith("SDL3")
                    prefix = inc.split("/", 1)[0] if "/" in inc else ""
                    if rel in engine_kit.SOURCE_MODULE and (delimiter == '"' or prefix in INTERNAL_LAYERS):
                        if error := engine_kit.check_dependency(rel, "src/" + inc):
                            errors.append(f"{rel}:{lineno}: {error}")
                            continue
                    if layer == "core":
                        if is_sdl or (prefix in INTERNAL_LAYERS and prefix != "core"):
                            errors.append(
                                f"{rel}:{lineno}: src/core must stay dependency-free "
                                f"(found #include {inc}); keep platform/game coupling out of core/."
                            )
                    elif layer == "engine":
                        if is_sdl or (prefix and prefix not in {"engine", "core"}) or ".." in inc.split("/"):
                            errors.append(
                                f"{rel}:{lineno}: src/engine must depend only on C++ stdlib, core/ and engine/ "
                                f"(found #include {inc})."
                            )
                    elif layer == "gpu":
                        if (prefix and prefix not in {"SDL3", "gpu"}) or ".." in inc.split("/"):
                            errors.append(
                                f"{rel}:{lineno}: src/gpu must depend only on C++ stdlib, SDL3 and gpu/ "
                                f"(found #include {inc})."
                            )
                    elif layer == "career":
                        if is_sdl or (prefix in INTERNAL_LAYERS and prefix != "career"):
                            errors.append(
                                f"{rel}:{lineno}: src/career must depend only on C++ stdlib and career/ "
                                f"(found #include {inc}); pass game facts via adapter code in src/race/."
                            )
                    elif layer == "sim":
                        if is_sdl or prefix in {"platform", "app", "render", "gpu"}:
                            errors.append(
                                f"{rel}:{lineno}: src/sim must stay decoupled from platform/rendering/app "
                                f"(found #include {inc}); move platform or GPU code to src/platform/, src/render/, or src/app/."
                            )
                    elif layer in {"race", "online"}:
                        if (
                            is_sdl
                            or prefix in {"platform", "app", "gpu"}
                            or inc in {"render/gpu_renderer.hpp", "render/mesh_upload.hpp"}
                        ):
                            errors.append(
                                f"{rel}:{lineno}: src/{layer} must not depend on SDL3/platform/app/GPU submission "
                                f"(found #include {inc}); move platform or GPU code to src/platform/, src/render/, or src/app/."
                            )

    cmake_path = root / "CMakeLists.txt"
    if cmake_path.is_file():
        cm_text = _strip_cmake_comments(cmake_path.read_text(encoding="utf-8", errors="replace"))
        for command, args in _iter_cmake_commands(cm_text):
            if command != "target_link_libraries":
                continue
            target, *libs = re.findall(r'[^";\s]+', args) or [""]
            if target == "forzero_sim" and {"forzero_gpu", "forzero::gpu"}.intersection(libs):
                errors.append("CMakeLists.txt: link the GPU extension only in the client.")
            if target == "forzero_sim" and any("SDL3" in lib for lib in libs):
                errors.append(
                    "CMakeLists.txt: forzero_sim must not link SDL3; link SDL3 only on platform/audio/app targets."
                )
            module = target.removeprefix("forzero_")
            if target.startswith("forzero_") and module in engine_kit.MODULE_DEPS:
                allowed = {f"forzero_{dep}" for dep in engine_kit.MODULE_DEPS[module]}
                for lib in libs:
                    if lib.startswith(("forzero_", "SDL3")) and lib not in allowed:
                        errors.append(f"CMakeLists.txt: {target} cannot link {lib}; "
                                      "link game and platform libraries in the consumer instead.")
    return errors


def _strip_cpp_comments(text: str) -> str:
    def _preserve_newlines(match: re.Match[str]) -> str:
        return "\n" * match.group(0).count("\n")

    no_block = BLOCK_COMMENT_RE.sub(_preserve_newlines, text)
    return "\n".join(re.sub(r"//.*", "", line) for line in no_block.splitlines())


def check_file_io_boundaries(root: Path = ROOT) -> list[str]:
    """Catch direct file APIs that bypass the runtime's checked writers and loaders."""
    errors: list[str] = []
    streams = re.compile(r"\b(?:basic_|w)?o?fstream\b")
    loaders = re.compile(r"\bSDL_Load(PNG|WAV)\b")
    for path in sorted((root / "src").rglob("*")):
        if path.suffix not in CPP_SUFFIXES or not path.is_file():
            continue
        rel = path.relative_to(root).as_posix()
        if rel.startswith("src/tools/") or rel == "src/platform/sdl_file.hpp":
            continue
        source = path.read_text(encoding="utf-8")
        saves = rel.startswith("src/race/")
        if not saves and "SDL_Load" not in source:
            continue
        code = _strip_cpp_comments(source)
        for lineno, line in enumerate(code.splitlines(), 1):
            if INCLUDE_RE.match(line):
                continue
            line = re.sub(r'"(?:\\.|[^"\\])*"', '', line)
            if match := loaders.search(line):
                errors.append(
                    f"{rel}:{lineno}: use sdl_file::load_{match[1].lower()} (platform/sdl_file.hpp) "
                    f"instead of {match[0]} so SDL receives an absolute UTF-8 path on Android."
                )
            if saves and (match := streams.search(line)):
                errors.append(
                    f"{rel}:{lineno}: use AtomicFile (core/atomic_file.hpp) and check commit() "
                    f"instead of {match[0]} for saves; use std::ifstream for reads."
                )
    return errors


def check_no_runtime_shell_exec(root: Path = ROOT) -> list[str]:
    errors: list[str] = []
    src_root = root / "src"
    if not src_root.is_dir():
        return errors
    for path in sorted(src_root.rglob("*")):
        if not path.is_file() or path.suffix not in CPP_SUFFIXES:
            continue
        rel_parts = path.relative_to(src_root).parts
        if rel_parts and rel_parts[0] == "tools":
            continue
        rel = path.relative_to(root).as_posix()
        cleaned = _strip_cpp_comments(path.read_text(encoding="utf-8", errors="replace"))
        for lineno, line in enumerate(cleaned.splitlines(), start=1):
            match = SHELL_EXEC_RE.search(line)
            if match:
                errors.append(
                    f"{rel}:{lineno}: runtime C++ must not spawn external shell/Node/browser processes "
                    f"({match.group(0).strip()}); implement runtime logic in native C++ or offline exporters under tools/."
                )
    return errors


def check_generation_boundaries(root: Path = ROOT) -> list[str]:
    """Allow provenance notes and test fixtures, never an implicit sibling checkout."""
    errors = []
    sibling = re.compile(r"""(?:\.\.[\\/]+|['"\x60])FORZERO-6(?:[\\/]|['"\x60])""", re.I)
    baseline = re.compile(r"""(?<!\w)baselines(?:[\\/]|['"\x60])""", re.I)
    web_client = re.compile(r"\b(?:__SIX_READY__|__SIX_FRAME__|import\.meta\.forzeroSix)\b")
    targets = [root/"CMakeLists.txt"]
    for folder in ("src", "scripts", "tools", "platform"):
        targets.extend(p for p in (root/folder).rglob("*") if p.suffix in
                       (CPP_SUFFIXES | {".py",".ps1",".sh",".js",".mjs",".cjs",".cmake"}) and
                       "node_modules" not in p.parts)
    for p in targets:
        if not p.is_file():
            continue
        rel = p.relative_to(root).as_posix()
        if rel in {"scripts/quick_check.py", "scripts/test_quick_check.py"}:
            continue
        client = rel.startswith("src/") and not rel.startswith("src/tools/")
        runtime = client or rel in {"scripts/runtime_content.py", "scripts/prepare_content.py",
                                   "scripts/build.ps1", "scripts/package_windows.py"}
        text = p.read_text(encoding="utf-8", errors="replace")
        if sibling.search(text):
            errors.append(f"{rel}: do not load source or data from the previous game checkout")
        if rel.startswith("tools/") and web_client.search(text):
            errors.append(f"{rel}: offline exporters must not depend on the former browser game")
        if runtime and baseline.search(text):
            errors.append(f"{rel}: runtime assets must be independent of archived test fixtures")
    return errors


def check_no_plans_runtime_dep(root: Path = ROOT) -> list[str]:
    errors: list[str] = []
    skip_rel = {"scripts/quick_check.py", "scripts/test_quick_check.py"}
    candidates: list[Path] = []
    for name in ("CMakeLists.txt", "CMakePresets.json"):
        p = root / name
        if p.is_file():
            candidates.append(p)
    for folder in ("src", "shaders", "platform", "tools", "content", "scripts"):
        base = root / folder
        if not base.is_dir():
            continue
        for p in sorted(base.rglob("*")):
            if p.is_file() and p.suffix in PLANS_DEP_SUFFIXES:
                candidates.append(p)
    for path in candidates:
        rel = path.relative_to(root).as_posix()
        if rel in skip_rel:
            continue
        for lineno, line in enumerate(
            path.read_text(encoding="utf-8", errors="replace").splitlines(),
            start=1,
        ):
            if PLANS_REF_RE.search(line):
                errors.append(
                    f"{rel}:{lineno}: runtime/build/tool file must not reference plans/; "
                    f"place runtime data, fixtures, and tools in assets/, baselines/, content/, tools/, or scripts/."
                )
    return errors


def _cmake_test_names(cmake_path: Path) -> set[str]:
    if not cmake_path.is_file():
        return set()
    cm_text = cmake_path.read_text(encoding="utf-8", errors="replace")
    direct = set(re.findall(r"add_test\s*\(\s*NAME\s+([a-zA-Z0-9_-]+)", cm_text))
    content = set(re.findall(r"add_content_check\s*\(\s*([a-zA-Z0-9_-]+)", cm_text))
    return direct | content


def _extract_verify_suites(verify_path: Path) -> tuple[str, ...]:
    if not verify_path.is_file():
        return ()
    tree = ast.parse(verify_path.read_text(encoding="utf-8", errors="replace"), filename=str(verify_path))
    for node in tree.body:
        if isinstance(node, ast.Assign):
            for target in node.targets:
                if isinstance(target, ast.Name) and target.id == "SUITES":
                    if isinstance(node.value, (ast.Tuple, ast.List)):
                        return tuple(
                            elt.value
                            for elt in node.value.elts
                            if isinstance(elt, ast.Constant) and isinstance(elt.value, str)
                        )
    return ()


def _extract_script_flags(script_path: Path) -> set[str]:
    flags: set[str] = {"--help"}
    tree = ast.parse(script_path.read_text(encoding="utf-8", errors="replace"), filename=str(script_path))
    # Resolve direct registrations like "for flag in VISUAL_FLAGS: p.add_argument(flag, ...)"
    # without importing or executing any of the scripts being checked.
    groups = {
        stmt.targets[0].id: stmt.value.elts
        for stmt in tree.body
        if isinstance(stmt, ast.Assign) and len(stmt.targets) == 1 and isinstance(stmt.targets[0], ast.Name)
        and isinstance(stmt.value, (ast.List, ast.Tuple))
    }

    def registered(call: ast.AST) -> bool:
        return isinstance(call, ast.Call) and isinstance(call.func, ast.Attribute) and call.func.attr == "add_argument"

    for node in ast.walk(tree):
        if registered(node):
            args = node.args
        elif (isinstance(node, ast.For) and isinstance(node.target, ast.Name) and isinstance(node.iter, ast.Name)
              and len(node.body) == 1 and isinstance(node.body[0], ast.Expr) and registered(node.body[0].value)
              and any(isinstance(a, ast.Name) and a.id == node.target.id for a in node.body[0].value.args)):
            args = groups.get(node.iter.id, ())
        else:
            continue
        for arg in args:
            if isinstance(arg, ast.Constant) and isinstance(arg.value, str) and arg.value.startswith("--"):
                flags.add(arg.value)
    return flags


def _strip_cmake_comments(text: str) -> str:
    out_lines: list[str] = []
    for line in text.splitlines():
        in_quote = False
        escaped = False
        cut = len(line)
        for idx, ch in enumerate(line):
            if escaped:
                escaped = False
                continue
            if ch == "\\" and in_quote:
                escaped = True
            elif ch == '"':
                in_quote = not in_quote
            elif ch == "#" and not in_quote:
                cut = idx
                break
        out_lines.append(line[:cut])
    return "\n".join(out_lines)


def _compile_src_name_condition(cond: str):
    """Parse SRC_NAME MATCHES|STREQUAL "..." [OR ...] into a predicate, or None if unsupported."""
    clauses = [c.strip() for c in re.split(r"\bOR\b", cond.strip())]
    if not clauses:
        return None
    clause_re = re.compile(r'^SRC_NAME\s+(MATCHES|STREQUAL)\s+"([^"]+)"$')
    matchers: list[tuple[str, str]] = []
    for clause in clauses:
        m = clause_re.match(clause)
        if not m:
            return None
        op, raw_pat = m.group(1), m.group(2)
        pat = raw_pat if op == "STREQUAL" else raw_pat.replace("\\\\", "\\")
        matchers.append((op, pat))

    def _pred(src_name: str) -> bool:
        for op, pat in matchers:
            if op == "STREQUAL" and src_name == pat:
                return True
            if op == "MATCHES" and re.search(pat, src_name):
                return True
        return False

    return _pred


def _iter_cmake_commands(text: str):
    """Yield (cmd_lower, args_str) for top-level CMake commands using quote/paren-aware scanning."""
    cmd_start_re = re.compile(r"\b([A-Za-z_][A-Za-z0-9_]*)\s*\(")
    pos = 0
    n = len(text)
    while pos < n:
        m = cmd_start_re.search(text, pos)
        if not m:
            break
        cmd = m.group(1).lower()
        i = m.end()
        depth = 1
        in_quote = False
        escaped = False
        while i < n and depth > 0:
            ch = text[i]
            if escaped:
                escaped = False
            elif ch == "\\" and in_quote:
                escaped = True
            elif ch == '"':
                in_quote = not in_quote
            elif not in_quote:
                if ch == "(":
                    depth += 1
                elif ch == ")":
                    depth -= 1
            i += 1
        args = text[m.end() : i - 1] if depth == 0 else text[m.end() :]
        yield cmd, args
        pos = i


def _parse_cmake_shader_deps(cm_text: str):
    """Return list of (predicate(src_name) -> bool, header_rel_path) from foreach(SHADER_SPEC ...)."""
    cleaned = _strip_cmake_comments(cm_text)
    loop_m = re.search(r"\bforeach\s*\(\s*SHADER_SPEC\b(.*?)\bendforeach\s*\(\s*\)", cleaned, re.DOTALL)
    body = loop_m.group(1) if loop_m else cleaned

    prefix = "${CMAKE_CURRENT_SOURCE_DIR}/"
    rules: list[tuple[object, str]] = []
    # Stack entries: (current_branch_pred_or_None, prior_branch_preds_list, prior_all_known)
    stack: list[tuple[object, list[object], bool]] = []

    for cmd, raw_args in _iter_cmake_commands(body):
        args = raw_args.strip()
        if cmd == "if":
            pred = _compile_src_name_condition(args)
            stack.append((pred, [pred] if pred is not None else [], pred is not None))
        elif cmd == "elseif" and stack:
            _, priors, all_known = stack.pop()
            pred = _compile_src_name_condition(args)
            new_priors = priors + ([pred] if pred is not None else [])
            stack.append((pred, new_priors, all_known and pred is not None))
        elif cmd == "else" and stack:
            _, priors, all_known = stack.pop()
            if all_known and priors:
                captured = list(priors)
                else_pred = lambda name, ps=captured: not any(p(name) for p in ps)
            else:
                else_pred = None
            stack.append((else_pred, priors, all_known))
        elif cmd == "endif" and stack:
            stack.pop()
        elif cmd == "list":
            if not re.match(r"^APPEND\s+SHADER_DEPS\b", args):
                continue
            # If any enclosing if-frame has an unknown condition, do not credit any shader.
            if any(frame[0] is None for frame in stack):
                continue
            active_preds = [frame[0] for frame in stack]
            combined = (
                (lambda _name: True)
                if not active_preds
                else (lambda name, ps=list(active_preds): all(p(name) for p in ps))
            )
            for raw_item in re.findall(r'"([^"]+)"', args):
                hdr = raw_item[len(prefix) :] if raw_item.startswith(prefix) else raw_item
                rules.append((combined, hdr))
    return rules


def check_shader_deps(root: Path = ROOT) -> list[str]:
    errors: list[str] = []
    shaders_dir = root / "shaders"
    cmake_path = root / "CMakeLists.txt"
    if not shaders_dir.is_dir() or not cmake_path.is_file():
        return errors

    root_resolved = root.resolve()
    cm_text = _strip_cmake_comments(cmake_path.read_text(encoding="utf-8", errors="replace"))
    cmake_shaders = set(re.findall(r'"([a-zA-Z0-9_.-]+\.glsl):(?:vert|frag):[^"]*"', cm_text))
    disk_shaders = {p.name for p in shaders_dir.glob("*.glsl") if p.is_file()}

    for name in sorted(disk_shaders - cmake_shaders):
        errors.append(
            f"shaders/{name}: shader on disk is missing from CMakeLists.txt SHADER_SPEC; "
            f"add a SHADER_SPEC entry in CMakeLists.txt or remove the unused shader."
        )
    for name in sorted(cmake_shaders - disk_shaders):
        errors.append(
            f"CMakeLists.txt: SHADER_SPEC references missing shader shaders/{name}; "
            f"add shaders/{name} or remove the SHADER_SPEC entry."
        )

    dep_rules = _parse_cmake_shader_deps(cm_text)
    shader_inc_re = re.compile(r'^\s*#include\s+"([^"]+)"')
    for shader_path in sorted(shaders_dir.glob("*.glsl")):
        if not shader_path.is_file():
            continue
        cleaned = _strip_cpp_comments(shader_path.read_text(encoding="utf-8", errors="replace"))
        tracked_deps = {
            hdr
            for pred, hdr in dep_rules
            if pred(shader_path.name)
        }
        for lineno, line in enumerate(cleaned.splitlines(), start=1):
            m = shader_inc_re.match(line)
            if not m:
                continue
            inc = m.group(1)
            resolved = (shader_path.parent / inc).resolve()
            if not resolved.is_file():
                errors.append(
                    f"shaders/{shader_path.name}:{lineno}: #include \"{inc}\" does not exist on disk."
                )
                continue
            try:
                header_rel = resolved.relative_to(root_resolved).as_posix()
            except ValueError:
                header_rel = inc
            if header_rel not in tracked_deps:
                errors.append(
                    f"shaders/{shader_path.name}:{lineno}: #include \"{inc}\" ({header_rel}) is not in "
                    f"CMakeLists.txt SHADER_DEPS for {shader_path.name}; update SHADER_DEPS in CMakeLists.txt."
                )
    return errors


def _split_command_segments(snippet: str) -> list[str]:
    """Split a command snippet on unquoted ;, |, ||, &, && and strip unquoted # comments."""
    segments: list[str] = []
    buf: list[str] = []
    quote: str | None = None
    i = 0
    n = len(snippet)
    while i < n:
        ch = snippet[i]
        if quote:
            buf.append(ch)
            if ch == quote and (quote == "'" or (i == 0 or snippet[i - 1] != "\\")):
                quote = None
            i += 1
            continue
        if ch in ("'", '"'):
            quote = ch
            buf.append(ch)
            i += 1
        elif ch == "#" and (i == 0 or snippet[i - 1].isspace()):
            break
        elif ch in (";", "|", "&"):
            seg = "".join(buf).strip()
            if seg:
                segments.append(seg)
            buf = []
            if i + 1 < n and snippet[i + 1] == ch and ch in ("|", "&"):
                i += 2
            else:
                i += 1
        else:
            buf.append(ch)
            i += 1
    seg = "".join(buf).strip()
    if seg:
        segments.append(seg)
    return segments


def check_doc_commands(root: Path = ROOT) -> list[str]:
    errors: list[str] = []
    cmake_tests = _cmake_test_names(root / "CMakeLists.txt")
    verify_suites = _extract_verify_suites(root / "scripts/verify.py")
    flags_cache: dict[Path, set[str]] = {}

    backtick_re = re.compile(r"`([^`]+)`")
    ctest_r_re = re.compile(r"""\bctest\b[^;\n]*?\s-R\s+(?:'([^']+)'|"([^"]+)"|([^\s;|&]+))""")
    script_re = re.compile(r"(?<![A-Za-z0-9_./-])(?:scripts/([a-zA-Z0-9_-]+\.py)|(verify\.py))\b(.*)")
    suite_re = re.compile(r"--suite(?:=|\s+)")
    flag_re = re.compile(r"(?:^|\s)(--[a-zA-Z0-9][a-zA-Z0-9_-]*)")

    for rel in DOC_COMMAND_FILES:
        doc_path = root / rel
        if not doc_path.is_file():
            continue
        snippets: list[tuple[int, str]] = []
        in_fence = False
        for lineno, line in enumerate(doc_path.read_text(encoding="utf-8", errors="replace").splitlines(), start=1):
            stripped = line.strip()
            if stripped.startswith("```"):
                in_fence = not in_fence
                continue
            if in_fence:
                if stripped and not stripped.startswith("#"):
                    snippets.append((lineno, stripped))
            else:
                for m in backtick_re.finditer(line):
                    snippets.append((lineno, m.group(1).strip()))

        for lineno, snippet in snippets:
            for seg in _split_command_segments(snippet):
                # 1. verify.py --suite <suites...> (handles --suite=foo and repeated --suite)
                if "verify.py" in seg and "--suite" in seg:
                    for sm_suite in suite_re.finditer(seg):
                        after_suite = seg[sm_suite.end() :]
                        for tok in after_suite.split():
                            if tok.startswith("-"):
                                break
                            suite = tok.strip("'\"`,.")
                            if suite and verify_suites and suite not in verify_suites:
                                errors.append(
                                    f"{rel}:{lineno}: unknown verify.py --suite '{suite}' "
                                    f"(valid: {', '.join(verify_suites)}; see verify.py --help)."
                                )

                # 2. ctest ... -R <regex>
                for m in ctest_r_re.finditer(seg):
                    raw_rx = m.group(1) or m.group(2) or m.group(3) or ""
                    rx = raw_rx.replace(r"\|", "|")
                    try:
                        compiled = re.compile(rx)
                    except re.error as exc:
                        errors.append(f"{rel}:{lineno}: invalid ctest -R regex '{rx}': {exc}")
                        continue
                    if cmake_tests and not any(compiled.search(t) for t in cmake_tests):
                        errors.append(
                            f"{rel}:{lineno}: ctest -R '{rx}' matches no test in CMakeLists.txt; "
                            f"update the regex or check CMakeLists.txt."
                        )

                # 3. scripts/<name>.py (or bare verify.py) --<flag>
                sm = script_re.search(seg)
                if sm:
                    script_name = sm.group(1) or sm.group(2)
                    tail = re.split(r"(?:^|\s)--(?:\s|$)", sm.group(3), maxsplit=1)[0]
                    script_path = root / "scripts" / script_name
                    if not script_path.is_file():
                        errors.append(
                            f"{rel}:{lineno}: referenced script 'scripts/{script_name}' does not exist on disk."
                        )
                        continue
                    if script_path not in flags_cache:
                        flags_cache[script_path] = _extract_script_flags(script_path)
                    valid_flags = flags_cache[script_path]
                    for fm in flag_re.finditer(tail):
                        flag = fm.group(1)
                        if flag not in valid_flags:
                            errors.append(
                                f"{rel}:{lineno}: unknown flag '{flag}' for scripts/{script_name} "
                                f"(declared: {', '.join(sorted(valid_flags))})."
                            )
    return errors


def check_contracts_sync() -> list[str]:
    cmake_tests = _cmake_test_names(ROOT / "CMakeLists.txt")

    sys.path.insert(0, str(ROOT / "scripts"))
    import verify  # noqa: E402

    contracts = set(verify.CONTRACTS)
    errors: list[str] = []
    if missing := sorted(cmake_tests - contracts):
        errors.append(f"CMake tests missing from verify.py CONTRACTS: {', '.join(missing)}")
    if extra := sorted(contracts - cmake_tests):
        errors.append(f"verify.py CONTRACTS not found in CMakeLists.txt: {', '.join(extra)}")
    return errors


def check_ctest_ui_copy(build_dir: Path = ROOT / "build") -> list[str]:
    if not (build_dir / "CTestTestfile.cmake").is_file():
        return check_ui_copy()
    ctest = shutil.which("ctest")
    if not ctest:
        return ["ctest not found on PATH"]
    proc = subprocess.run(
        [ctest, "--test-dir", str(build_dir), "-R", "^ui_copy$", "--no-tests=error", "--output-on-failure"],
        cwd=ROOT,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
    )
    if proc.returncode != 0:
        return [f"ctest ui_copy failed:\n{(proc.stdout + proc.stderr).strip()}"]
    return []


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ctest", action="store_true", help="Run ui_copy via CTest if build/ is configured")
    args = parser.parse_args()

    checks = [
        ("ui_copy", check_ctest_ui_copy if args.ctest else check_ui_copy),
        ("py_compile", check_python_syntax),
        ("docs", check_docs),
        ("doc_commands", check_doc_commands),
        ("shader_deps", check_shader_deps),
        ("contracts", check_contracts_sync),
        ("layer_boundaries", check_layer_boundaries),
        ("file_io_boundaries", check_file_io_boundaries),
        ("no_runtime_shell_exec", check_no_runtime_shell_exec),
        ("generation_boundaries", check_generation_boundaries),
        ("no_plans_runtime_dep", check_no_plans_runtime_dep),
    ]

    failures: list[str] = []
    for name, fn in checks:
        errs = fn()
        if errs:
            print(f"[FAIL] {name}")
            for err in errs:
                print(f"  - {err}")
            failures.extend(errs)
        else:
            print(f"[OK] {name}")

    if failures:
        print(f"quick_check failed with {len(failures)} issue(s).")
        return 1
    print("quick_check passed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
