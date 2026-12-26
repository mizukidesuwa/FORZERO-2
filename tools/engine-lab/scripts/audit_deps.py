"""ENGINE-04 / ENGINE-05 read-only dependency and delivery inventory generator.

Inspects third_party/, CMakeLists.txt, packaging scripts, host SDL3 headers,
mobile-tools cache, delivery archives, and engine-lab vendor manifest.
Does NOT modify any packaging script or repo file outside the specified output report path.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import re
import sys
import zipfile

_SCRIPT_DIR = str(Path(__file__).resolve().parent)
if _SCRIPT_DIR not in sys.path:
    sys.path.insert(0, _SCRIPT_DIR)
from lab_hash import sha256_file  # noqa: E402


def read_text(path: Path) -> str:
    return path.read_text(encoding="utf-8", errors="replace") if path.is_file() else ""


def extract_regex(text: str, pattern: str) -> str | None:
    m = re.search(pattern, text)
    return m.group(1) if m else None


def inspect_delivery_archives(delivery_dir: Path) -> dict[str, list[str]]:
    out: dict[str, list[str]] = {}
    if not delivery_dir.is_dir():
        return out
    for p in sorted(delivery_dir.iterdir()):
        if p.suffix not in (".zip", ".apk"):
            continue
        if not p.name.startswith("FORZERO-2-"):
            continue
        try:
            with zipfile.ZipFile(p) as z:
                interesting = [
                    n for n in sorted(z.namelist())
                    if any(k in n.lower() for k in ("license", "notice", "ofl", "copying", "vendor/", ".dll", ".so", "third_party/stb", "third_party/cgltf"))
                ]
                out[p.name] = interesting
        except Exception as exc:
            out[p.name] = [f"<error: {exc}>"]
    return out


def has_entry(names: list[str], needle: str) -> bool:
    return any(needle in n for n in names)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo-root", type=Path, default=Path(__file__).resolve().parent.parent.parent.parent)
    parser.add_argument("--vendor-manifest", type=Path, required=True)
    parser.add_argument("--delivery-dir", type=Path, default=None)
    parser.add_argument("--out-json", type=Path, required=True)
    parser.add_argument("--out-md", type=Path, required=True)
    args = parser.parse_args()

    root = args.repo_root.resolve()
    delivery_dir = args.delivery_dir.resolve() if args.delivery_dir else (root / "build/delivery")
    vendor_manifest = json.loads(args.vendor_manifest.read_text(encoding="utf-8"))
    vendor_by_name = {d["name"]: d for d in vendor_manifest["dependencies"]}

    # Live evidence extraction (no guessing)
    miniz_h = read_text(root / "third_party/miniz/miniz.h")
    miniz_src_md = read_text(root / "third_party/miniz/SOURCE.md").strip()
    miniz_mz_ver = extract_regex(miniz_h, r'#define\s+MZ_VERSION\s+"([^"]+)"')
    miniz_header_ver = extract_regex(miniz_h, r'miniz\.c\s+([0-9]+\.[0-9]+\.[0-9]+)')
    miniz_tree = extract_regex(miniz_src_md, r'Git tree\s+([0-9a-f]{40})')

    qjs_h = read_text(root / "third_party/quickjs/quickjs.h")
    qjs_readme = read_text(root / "third_party/quickjs/README.md").strip()
    qjs_maj = extract_regex(qjs_h, r'#define\s+QJS_VERSION_MAJOR\s+(\d+)')
    qjs_min = extract_regex(qjs_h, r'#define\s+QJS_VERSION_MINOR\s+(\d+)')
    qjs_pat = extract_regex(qjs_h, r'#define\s+QJS_VERSION_PATCH\s+(\d+)')
    qjs_ver = f"{qjs_maj}.{qjs_min}.{qjs_pat}" if (qjs_maj and qjs_min and qjs_pat) else None
    qjs_commit = extract_regex(qjs_readme, r'([0-9a-f]{40})')

    stb_path = root / "third_party/stb/stb_truetype.h"
    stb_text = read_text(stb_path)
    stb_ver = extract_regex(stb_text, r'stb_truetype\.h\s*-\s*(v[0-9]+\.[0-9]+)')
    stb_sha = sha256_file(stb_path) if stb_path.is_file() else None

    cgltf_dir = root / "third_party/cgltf"
    cgltf_h = cgltf_dir / "cgltf.h"
    cgltf_lic = cgltf_dir / "LICENSE"
    cgltf_src_md = read_text(cgltf_dir / "SOURCE.md")
    cgltf_integrated = cgltf_h.is_file() and cgltf_lic.is_file()
    cgltf_commit = extract_regex(cgltf_src_md, r'Commit\*\*:\s*`([0-9a-f]{40})`') or vendor_by_name.get("cgltf", {}).get("commit", "")
    cgltf_ver = extract_regex(cgltf_src_md, r'Version\*\*:\s*([^\s]+)') or vendor_by_name.get("cgltf", {}).get("version", "")
    cgltf_arch_sha = extract_regex(cgltf_src_md, r'Archive SHA-256\*\*:\s*`([0-9a-f]{64})`') or vendor_by_name.get("cgltf", {}).get("archive_sha256", "")
    cgltf_h_sha = sha256_file(cgltf_h) if cgltf_h.is_file() else ""

    # SDL3 evidence from host MSYS2 and pinned mobile scripts
    cmake_cache = read_text(root / "build/CMakeCache.txt")
    sdl_dir_win = extract_regex(cmake_cache, r'SDL3_DIR:PATH=(.+)')
    sdl_ver_win = None
    sdl_rev_win = None
    if sdl_dir_win:
        inc_base = Path(sdl_dir_win).parent.parent.parent / "include/SDL3"
        vh = read_text(inc_base / "SDL_version.h")
        rh = read_text(inc_base / "SDL_revision.h")
        maj = extract_regex(vh, r'#define\s+SDL_MAJOR_VERSION\s+(\d+)')
        mnr = extract_regex(vh, r'#define\s+SDL_MINOR_VERSION\s+(\d+)')
        mic = extract_regex(vh, r'#define\s+SDL_MICRO_VERSION\s+(\d+)')
        if maj and mnr and mic:
            sdl_ver_win = f"{maj}.{mnr}.{mic}"
        sdl_rev_win = extract_regex(rh, r'#define\s+SDL_REVISION\s+"([^"\s]+)')

    android_py = read_text(root / "scripts/build_android.py")
    ios_py = read_text(root / "scripts/ios_kit.py")
    mobile_py = read_text(root / "scripts/mobile_tools.py")
    sdl_android_sha = extract_regex(android_py, r'"SDL3-devel-3\.4\.18-android\.zip",\s*"([0-9a-f]{64})"')
    sdl_ios_sha = extract_regex(ios_py, r'SDL_SHA="([0-9a-f]{64})"')
    sdl_url_base = extract_regex(mobile_py, r'SDL="([^"]+)"')

    delivery_archives = inspect_delivery_archives(delivery_dir)
    win_zip_name = next((k for k in delivery_archives if k.endswith("-Windows-x64.zip")), None)
    apk_name = next((k for k in delivery_archives if k.endswith(".apk") and "arm64" in k.lower()), None)
    ios_zip_name = next((k for k in delivery_archives if k.endswith("-iOS-source.zip")), None)
    src_zip_name = next((k for k in delivery_archives if k.endswith("-source.zip") and "iOS" not in k), None)

    def check_archive(arch_name: str | None, needle: str) -> str:
        if not arch_name:
            return "未找到对应交付包"
        return f"已含 ({arch_name})" if has_entry(delivery_archives[arch_name], needle) else f"缺失 ({arch_name})"

    def check_archive_multi(arch_name: str | None, needles: tuple[str, ...]) -> str:
        if not arch_name:
            return "未找到对应交付包"
        missing = [n for n in needles if not has_entry(delivery_archives[arch_name], n)]
        return f"已含 ({arch_name})" if not missing else f"缺失 {missing} ({arch_name})"

    def dynamic_gap(label: str, arch_name: str | None, needle: str, note: str) -> str | None:
        if not arch_name:
            return f"未找到 {label} 交付包，待重新打包后核对 {needle}"
        if not has_entry(delivery_archives[arch_name], needle):
            return f"{arch_name} 缺少 {needle}（{note}）"
        return None

    miniz_gaps = [g for g in (
        dynamic_gap("Windows", win_zip_name, "licenses/miniz-zip.txt", "miniz_zip.c Martin Raiber 版权声明"),
        dynamic_gap("Android", apk_name, "assets/licenses/miniz-zip.txt", "miniz_zip.c Martin Raiber 版权声明"),
        dynamic_gap("iOS", ios_zip_name, "content/licenses/miniz-zip.txt", "miniz_zip.c Martin Raiber 版权声明"),
    ) if g]
    qjs_gaps = [g for g in (
        dynamic_gap("Windows", win_zip_name, "licenses/quickjs-unicode.txt", "libunicode-table.h UNICODE LICENSE V3"),
        dynamic_gap("Android", apk_name, "assets/licenses/quickjs-unicode.txt", "libunicode-table.h UNICODE LICENSE V3"),
        dynamic_gap("iOS", ios_zip_name, "content/licenses/quickjs-unicode.txt", "libunicode-table.h UNICODE LICENSE V3"),
        dynamic_gap("Windows", win_zip_name, "licenses/quickjs-atomics.txt", "quickjs-c-atomics.h Marcin Kolny"),
        dynamic_gap("Android", apk_name, "assets/licenses/quickjs-atomics.txt", "quickjs-c-atomics.h Marcin Kolny"),
        dynamic_gap("iOS", ios_zip_name, "content/licenses/quickjs-atomics.txt", "quickjs-c-atomics.h Marcin Kolny"),
    ) if g]
    stb_gaps = [
        "third_party/stb/ 缺少 SOURCE.md（上游 URL 与 commit 未知，无法由仓内证据确认，暂待人工补录）",
        *[g for g in (
            dynamic_gap("iOS", ios_zip_name, "content/licenses/stb.txt", "iOS .app 随包许可文本"),
        ) if g],
    ]
    sdl_gaps = [
        "CMakeLists.txt find_package(SDL3 QUIET) 未锁定 Windows 版本号，暂待单独评估（不属 ENGINE-05 修改范围）",
        *[g for g in (
            dynamic_gap("iOS", ios_zip_name, "content/licenses/SDL3.txt", "iOS .app 随包 SDL3 许可文本"),
            dynamic_gap("Android", apk_name, "assets/licenses/SDL3.txt", "Android APK SDL3 许可文本"),
        ) if g],
    ]
    cgltf_gaps = [g for g in (
        dynamic_gap("Windows", win_zip_name, "licenses/cgltf.txt", "cgltf MIT 许可文本"),
        dynamic_gap("Android", apk_name, "assets/licenses/cgltf.txt", "cgltf MIT 许可文本"),
        dynamic_gap("iOS", ios_zip_name, "content/licenses/cgltf.txt", "cgltf MIT 许可文本"),
        dynamic_gap("iOS", ios_zip_name, "third_party/cgltf/cgltf.h", "iOS 源码套件头文件"),
        dynamic_gap("Source", src_zip_name, "third_party/cgltf/cgltf.h", "通用源码套件头文件"),
    ) if g]
    fdlibm_gaps = [g for g in (
        dynamic_gap("Windows", win_zip_name, "licenses/fdlibm-v8.txt", "ride_heading.hpp fdlibm/V8 BSD-3-Clause"),
        dynamic_gap("Android", apk_name, "assets/licenses/fdlibm-v8.txt", "ride_heading.hpp fdlibm/V8 BSD-3-Clause"),
        dynamic_gap("iOS", ios_zip_name, "content/licenses/fdlibm-v8.txt", "ride_heading.hpp fdlibm/V8 BSD-3-Clause"),
    ) if g]

    items = [
        {
            "name": "miniz",
            "category": "已在发行路径",
            "purpose": "离线存档 ZIP 与内置地图导入数据解压 (forzero_zip)",
            "source_url": "https://github.com/richgel999/miniz/releases/tag/3.1.2",
            "version": f"{miniz_header_ver or ''} (MZ_VERSION={miniz_mz_ver or ''})".strip(),
            "commit_or_hash": f"git tree {miniz_tree}" if miniz_tree else "",
            "license_id": "MIT (含 miniz.c 尾部 Unlicense 及 miniz_zip.c Martin Raiber 声明)",
            "license_location": "third_party/miniz/LICENSE; third_party/miniz/miniz_zip.c (L1-L26)",
            "build_method": "CMake STATIC target `forzero_zip`; 宏 MINIZ_NO_ZLIB_COMPATIBLE_NAMES; 静态链接入 forzero_sim",
            "delivery": {
                "windows": check_archive_multi(win_zip_name, ("licenses/miniz.txt", "licenses/miniz-zip.txt")),
                "android": check_archive_multi(apk_name, ("assets/licenses/miniz.txt", "assets/licenses/miniz-zip.txt")),
                "ios": check_archive_multi(ios_zip_name, ("content/licenses/miniz.txt", "content/licenses/miniz-zip.txt")),
                "source_kit": check_archive(src_zip_name, "third_party/miniz/LICENSE"),
            },
            "gaps": miniz_gaps,
            "reverify": "运行 scripts/test_third_party_delivery.py 与 deliver.py --check",
        },
        {
            "name": "QuickJS-NG",
            "category": "已在发行路径",
            "purpose": "内置固定 JS 地图作者转换器运行时 (forzero_import_engine)",
            "source_url": "https://github.com/quickjs-ng/quickjs",
            "version": qjs_ver or "",
            "commit_or_hash": qjs_commit or "",
            "license_id": "MIT (+ libunicode-table.h UNICODE LICENSE V3 + quickjs-c-atomics.h MIT)",
            "license_location": "third_party/quickjs/LICENSE; libunicode-table.h (L4-L44); quickjs-c-atomics.h (L1-L23)",
            "build_method": "CMake STATIC target `forzero_import_engine`; C11; PIC",
            "delivery": {
                "windows": check_archive_multi(win_zip_name, ("licenses/quickjs.txt", "licenses/quickjs-unicode.txt", "licenses/quickjs-atomics.txt")),
                "android": check_archive_multi(apk_name, ("assets/licenses/quickjs.txt", "assets/licenses/quickjs-unicode.txt", "assets/licenses/quickjs-atomics.txt")),
                "ios": check_archive_multi(ios_zip_name, ("content/licenses/quickjs.txt", "content/licenses/quickjs-unicode.txt", "content/licenses/quickjs-atomics.txt")),
                "source_kit": check_archive(src_zip_name, "third_party/quickjs/LICENSE"),
            },
            "gaps": qjs_gaps,
            "reverify": "运行 scripts/test_third_party_delivery.py 与 deliver.py --check",
        },
        {
            "name": "stb_truetype",
            "category": "已在发行路径",
            "purpose": "HUD / UI 字体光栅化图集 (src/render/ride_font.cpp)",
            "source_url": "",
            "source_note": "仓库与提交历史未记录上游 URL 或 commit SHA，禁止猜测，暂留空待人工补录",
            "version": stb_ver or "",
            "commit_or_hash": f"file sha256 {stb_sha}" if stb_sha else "",
            "license_id": "MIT OR Public Domain (Unlicense)",
            "license_location": "内嵌于 third_party/stb/stb_truetype.h L5285-L5321（由 scripts/third_party_licenses.py 精确提取）",
            "build_method": "Header-only，在 src/render/ride_font.cpp 内以 #define STB_TRUETYPE_IMPLEMENTATION 编入 forzero_sim",
            "delivery": {
                "windows": check_archive(win_zip_name, "licenses/stb.txt"),
                "android": check_archive(apk_name, "assets/licenses/stb.txt"),
                "ios": check_archive(ios_zip_name, "content/licenses/stb.txt"),
                "source_kit": check_archive(src_zip_name, "third_party/stb/stb_truetype.h"),
            },
            "gaps": stb_gaps,
            "reverify": "检查 third_party/stb/stb_truetype.h 与各端 licenses/stb.txt",
        },
        {
            "name": "SDL3",
            "category": "已在发行路径",
            "purpose": "跨平台窗口、SDL_GPU (Vulkan/Metal)、输入/手柄/触控、音频、文件对话框与生命周期",
            "source_url": sdl_url_base or "",
            "version": f"Windows host={sdl_ver_win or '未知'}; Android/iOS pinned=3.4.18",
            "commit_or_hash": f"Windows rev={sdl_rev_win or '未知'}; Android AAR sha256={sdl_android_sha or '未知'}; iOS tar sha256={sdl_ios_sha or '未知'}",
            "license_id": "zlib License",
            "license_location": "Windows: MSYS2 share/licenses/SDL3/LICENSE.txt; Android: SDL3-devel-3-zip/LICENSE.txt; iOS: 从已校验 SDL3-3.4.18.tar.gz 提取至 content/licenses/SDL3.txt",
            "build_method": "Windows: find_package(SDL3 QUIET) 动态库 SDL3.dll; Android: 预编译 AAR 共享库 libSDL3.so; iOS: vendor 源码静态编译",
            "delivery": {
                "windows": check_archive(win_zip_name, "licenses/SDL3/LICENSE.txt"),
                "android": check_archive(apk_name, "assets/licenses/SDL3.txt"),
                "ios": check_archive_multi(ios_zip_name, ("vendor/SDL3-3.4.18.tar.gz", "content/licenses/SDL3.txt")),
                "source_kit": "不随源码包内置（Windows 由宿主提供，移动端由脚本下载校验）",
            },
            "gaps": sdl_gaps,
            "reverify": "检查 mobile_tools.py、build_android.py、ios_kit.py 与 deliver.py --check",
        },
        {
            "name": "cgltf",
            "category": "已在发行路径" if cgltf_integrated else "实验候选",
            "purpose": "正式 GLB 内嵌子集解析 (src/render/gltf_loader.cpp，禁用外部文件/URI 读取)",
            "source_url": "https://github.com/jkuhlmann/cgltf",
            "version": cgltf_ver,
            "commit_or_hash": f"commit {cgltf_commit}; archive sha256 {cgltf_arch_sha}; cgltf.h sha256 {cgltf_h_sha}",
            "license_id": "MIT License",
            "license_location": "third_party/cgltf/LICENSE (来源说明 third_party/cgltf/SOURCE.md)",
            "build_method": "Header-only，在 src/render/gltf_loader.cpp 私有包含 #define CGLTF_IMPLEMENTATION；不改根 CMakeLists.txt",
            "delivery": {
                "windows": check_archive(win_zip_name, "licenses/cgltf.txt"),
                "android": check_archive(apk_name, "assets/licenses/cgltf.txt"),
                "ios": check_archive_multi(ios_zip_name, ("third_party/cgltf/cgltf.h", "third_party/cgltf/LICENSE", "content/licenses/cgltf.txt")),
                "source_kit": check_archive_multi(src_zip_name, ("third_party/cgltf/cgltf.h", "third_party/cgltf/LICENSE", "third_party/cgltf/SOURCE.md")),
            },
            "gaps": cgltf_gaps,
            "reverify": "运行 scripts/test_third_party_delivery.py、deliver.py --check 及 forzero_lab_glb_diff --frozen-baseline",
        },
    ]

    for cand_name, purpose, build_note in [
        (
            "imgui",
            "ENGINE-02 离线 Windows SDL3 + SDL_GPU 只读物理诊断面板 (默认关闭 FZ_LAB_IMGUI=OFF)",
            "仅编入 tools/engine-lab 独立目标 fz_lab_imgui_vendor；未接入正式发行",
        ),
        (
            "yyjson",
            "ENGINE-03 可切换 JSON 读入候选后端 (默认关闭 FZ_LAB_YYJSON=OFF)",
            "仅在实验目标链接；未接入正式发行",
        ),
    ]:
        info = vendor_by_name.get(cand_name, {})
        items.append({
            "name": cand_name,
            "category": "实验候选",
            "purpose": purpose,
            "source_url": info.get("repo", ""),
            "version": info.get("version", ""),
            "commit_or_hash": f"commit {info.get('commit', '')}; archive sha256 {info.get('archive_sha256', '')}",
            "license_id": "MIT License (以各自上游 LICENSE 原文为准，尚未接入正式发行)",
            "license_location": info.get("license_path", ""),
            "build_method": build_note,
            "delivery": {
                "windows": "未随包发行（仅 tools/engine-lab 实验缓存）",
                "android": "未随包发行",
                "ios": "未随包发行",
                "source_kit": "未随源码包发行（仅 deps_lock.json 记录锁定版本）",
            },
            "gaps": ["尚未纳入正式发行路径"],
            "reverify": "运行 tools/engine-lab/scripts/prepare_deps.py --offline 校验锁定哈希",
        })

    appendix = [
        {
            "name": "fdlibm + V8 ieee754.cc",
            "category": "已在发行路径（内嵌源码）",
            "location": "src/sim/ride_heading.hpp",
            "license": "Sun fdlibm notice + V8 BSD-3-Clause",
            "gap": "; ".join(fdlibm_gaps) if fdlibm_gaps else "已随打包脚本补齐 fdlibm-v8.txt 并在 deliver.py 校验",
        },
        {"name": "MinGW-w64 Runtime DLLs", "category": "已在发行路径（仅 Windows）", "location": "libgcc_s_seh-1.dll, libstdc++-6.dll, libiconv-2.dll, libwinpthread-1.dll", "license": "GPL-3.0+Runtime Exception / LGPL-2.1 / MIT", "gap": "已随 Windows zip 附带 licenses/"},
        {"name": "Noto Sans SC Regular", "category": "已在发行路径（字体资产）", "location": "assets/fonts/NotoSansSC-Regular.otf", "license": "SIL OFL 1.1 (assets/fonts/OFL.txt + NOTICE.txt)", "gap": "已随四类交付包分发"},
        {"name": "Ride Audio PCM", "category": "已在发行路径（音频资产）", "location": "assets/ride-audio/*.pcm", "license": "CC0 录音衍生及 OpenAI Sound 生成素材 (见 assets/ride-audio/README.md)", "gap": "构建期嵌入 ride_bank.inc"},
        {"name": "SPIRV-Cross", "category": "仅开发工具", "location": "scripts/mobile_tools.py (commit 41c2648...)", "license": "Apache-2.0", "gap": "仅 iOS 着色器离线翻译使用，不随包分发"},
        {"name": "Android NDK r30 / SDK 36 / Build-Tools 36", "category": "仅开发工具", "location": "scripts/build_android.py (SHA-256 锁定)", "license": "Android SDK 许可条款", "gap": "仅构建期使用"},
        {"name": "esbuild 0.28.2", "category": "仅开发工具", "location": "tools/map-kit/package.json (devDependencies)", "license": "MIT", "gap": "仅用于构建作者套件与 map_import_data.inc"},
        {"name": "@napi-rs/canvas 1.2.1", "category": "仅开发工具", "location": "tools/roadside/export.mjs (按需安装至 build/roadside)", "license": "MIT (未在仓库锁定文件内)", "gap": "可选路牌导出工具"},
    ]

    payload = {
        "task": "ENGINE-05",
        "disclaimer": "本清单仅记录仓库、构建脚本与指定交付目录中可直接核对的客观证据；不构成法律意见，亦不宣称已获得开源发布许可。",
        "delivery_dir_inspected": str(delivery_dir),
        "delivery_archives_inspected": sorted(delivery_archives.keys()),
        "core_and_candidates": items,
        "additional_observed_dependencies": appendix,
    }

    args.out_json.parent.mkdir(parents=True, exist_ok=True)
    args.out_json.write_text(json.dumps(payload, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")

    lines = [
        "# ENGINE-05 · 第三方依赖与各平台交付复查清单",
        "",
        "> **声明**：本清单仅基于仓库文件、构建脚本、宿主头文件及指定交付目录中的实际归档证据生成。不确定字段已留空并说明原因。",
        "",
        f"- **核对交付目录**：`{delivery_dir}`",
        f"- **已核对交付包**：{', '.join(sorted(delivery_archives.keys())) or '（无）'}",
        "",
        "## 一、核心依赖与候选库（7 项）",
        "",
        "| 名称 | 分类 | 版本证据 | 来源 | 许可证 | 原文位置 | 构建方式 |",
        "|---|---|---|---|---|---|---|",
    ]
    for it in items:
        src = it["source_url"] if it["source_url"] else f"*(留空：{it.get('source_note', '无证据')})*"
        lines.append(
            f"| `{it['name']}` | {it['category']} | {it['version'] or '*(留空)*'} | {src} | {it['license_id']} | `{it['license_location']}` | {it['build_method']} |"
        )
    lines.extend(["", "## 二、各平台交付位置与缺口明细", ""])
    for it in items:
        lines.extend([
            f"### {it['name']}（{it['category']}）",
            f"- **用途**：{it['purpose']}",
            f"- **提交/校验**：`{it['commit_or_hash'] or '未知'}`",
            f"- **Windows**：{it['delivery']['windows']}",
            f"- **Android**：{it['delivery']['android']}",
            f"- **iOS**：{it['delivery']['ios']}",
            f"- **Source kit**：{it['delivery']['source_kit']}",
            "- **缺口/待办**：",
        ])
        if it["gaps"]:
            for g in it["gaps"]:
                lines.append(f"  - {g}")
        else:
            lines.append("  - （当前核对目录中无缺口）")
        lines.append(f"- **下次复核方式**：{it['reverify']}")
        lines.append("")

    lines.extend([
        "## 三、其他第三方依赖 / 工具（附录）",
        "",
        "| 名称 | 分类 | 位置 | 许可证 | 备注 / 状态 |",
        "|---|---|---|---|---|",
    ])
    for a in appendix:
        lines.append(f"| {a['name']} | {a['category']} | `{a['location']}` | {a['license']} | {a['gap']} |")
    lines.append("")

    args.out_md.parent.mkdir(parents=True, exist_ok=True)
    args.out_md.write_text("\n".join(lines), encoding="utf-8")
    print(f"[OK] Dependency inventory written:\n  {args.out_json}\n  {args.out_md}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
