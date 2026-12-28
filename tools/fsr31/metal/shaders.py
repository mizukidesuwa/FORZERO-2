"""Translate AMD's Vulkan FSR 3.1.4 upscaler to iOS MSL and emit native binding tables."""
from collections import Counter
import json
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory

from shader_options import OPTIONS, PASSES

DEPTH_READ = "r_reconstructed_previous_nearest_depth"
DEPTH_WRITE = "rw_reconstructed_previous_nearest_depth"
COUNTER = "rw_spd_global_atomic"


def callbacks(sdk, work):
    # SPIRV-Cross emulates image atomics with a second buffer on MSL 2.4.
    # Use a single packed uint buffer for *every* access instead, including
    # later depth reads and the SPD counter reset. The SDK still sees the
    # original logical SRV/UAV names. All dispatches use a fixed render size.
    relative = Path("fsr3upscaler/ffx_fsr3upscaler_callbacks_glsl.h")
    text = (sdk / "include/FidelityFX/gpu" / relative).read_text("utf8")
    changes = [
        ("LUMA_HISTORY, rgba8)", "LUMA_HISTORY, rgba16f)"),
        (f") uniform utexture2D {DEPTH_READ};",
         f", std430) readonly buffer {DEPTH_READ} {{ uint previousDepth[]; }};"),
        (f"return uintBitsToFloat(texelFetch({DEPTH_READ}, iPxPos, 0).r);",
         "if (any(greaterThanEqual(uvec2(iPxPos), uvec2(RenderSize())))) return 0.0;\n"
         "    return uintBitsToFloat(previousDepth[iPxPos.y * RenderSize().x + iPxPos.x]);"),
        (f", r32ui) uniform uimage2D  {DEPTH_WRITE};",
         f", std430) buffer {DEPTH_WRITE} {{ uint nextDepth[]; }};"),
        (f", r32ui) coherent uniform uimage2D  {COUNTER};",
         f", std430) coherent buffer {COUNTER} {{ uint spdCounterValue; }};"),
        (f"imageAtomicAdd({COUNTER}, ivec2(0, 0), 1)", "atomicAdd(spdCounterValue, 1u)"),
        (f"imageStore({COUNTER}, ivec2(0, 0), uvec4(0))", "atomicExchange(spdCounterValue, 0u)"),
    ]
    # Unsigned comparison rejects negative coordinates too. Check the
    # reprojected pixel independently of the source thread's coordinates.
    for signature in ("StoreReconstructedDepth(FfxInt32x2 iPxSample, FfxFloat32 fDepth)",
                      "SetReconstructedDepth(FfxInt32x2 iPxSample, FfxUInt32 uValue)"):
        begin = "void " + signature + "\n{"
        changes.append((begin, begin +
                        "\n    if (any(greaterThanEqual(uvec2(iPxSample), uvec2(RenderSize())))) return;"))
    depth = "nextDepth[iPxSample.y * RenderSize().x + iPxSample.x]"
    for op in ("Max", "Min"):
        changes.append((f"imageAtomic{op}({DEPTH_WRITE}, iPxSample, uDepth)", f"atomic{op}({depth}, uDepth)"))
    changes.append((f"imageStore({DEPTH_WRITE}, iPxSample, uvec4(uValue, 0, 0, 0))",
                    f"atomicExchange({depth}, uValue)"))
    for before, after in changes:
        if text.count(before) != 1:
            raise ValueError(f"Unexpected AMD callback: {before}")
        text = text.replace(before, after)
    target = work / relative
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(text, encoding="utf8")


def compile_pass(sdk, work, cross, name):
    include = sdk / "include/FidelityFX/gpu"
    source = sdk / "src/backends/vk/shaders/fsr3upscaler"
    shader = source / f"ffx_fsr3upscaler_{name.removesuffix('_sharpen')}_pass.glsl"
    if name in ("prepare_inputs", "prepare_reactivity"):
        # These two kernels use no group barriers. Reject padded lanes before
        # they can scatter into a valid texel on the edge of the target.
        src = shader.read_text("utf8")
        begin = "void main()\n{"
        if src.count(begin) != 1:
            raise ValueError(f"Unexpected entry point in {name}")
        shader = work / shader.name
        shader.write_text(src.replace(begin, begin +
                          "\n    if (any(greaterThanEqual(gl_GlobalInvocationID.xy, uvec2(RenderSize())))) return;"),
                          encoding="utf8")
    binary = work / (name + ".spv")
    options = dict(OPTIONS, APPLY_SHARPENING=int(name == "accumulate_sharpen"))
    defines = [f"-DFFX_FSR3UPSCALER_OPTION_{k}={v}" for k, v in options.items()]
    subprocess.run(["glslc", "--target-env=vulkan1.1", "-O", "-g", "-fshader-stage=comp",
                    f"-I{work}", f"-I{include}", f"-I{include}/fsr3upscaler",
                    "-DFFX_GPU=1", "-DFFX_GLSL=1", "-DFFX_HALF=0", *defines,
                    shader, "-o", binary], check=True)
    subprocess.run(["spirv-val", "--target-env", "vulkan1.1", binary], check=True)
    reflection = json.loads(subprocess.check_output([cross, binary, "--reflect"]))
    msl = subprocess.check_output([cross, binary, "--msl", "--msl-ios", "--msl-version", "20400",
                                   "--msl-decoration-binding"], text=True, encoding="utf8")
    # Preserve Vulkan binding numbers in the texture and buffer namespaces.
    # The SDK reserves bindings 1000/1001 for its two clamp samplers.
    for slot in (0, 1):
        msl = msl.replace(f"[[sampler({1000 + slot})]]", f"[[sampler({slot})]]")
    if name == "prepare_inputs":
        # SPIR-V samplerless fetch reflects a color texture. Depth32Float is
        # exposed by the host as a depth texture and read() returns a scalar.
        old = "texture2d<float> r_input_depth "
        if msl.count(old) != 1:
            raise ValueError("Missing depth texture in prepare_inputs")
        msl = msl.replace(old, "depth2d<float, access::read> r_input_depth ")
        msl, reads = re.subn(r"(r_input_depth\.read\([^;\n]+\))\.x", r"\1", msl)
        if not reads or reads != msl.count("r_input_depth.read("):
            raise ValueError("Unexpected depth fetch")
    return reflection, msl


HEADER = """#pragma once
#include <bit>
#include <stdint.h>
#include <FidelityFX/host/ffx_fsr3upscaler.h>

struct Ffx31Binding {
    const wchar_t* name;
    uint32_t slot;
    bool buffer;
};

struct Ffx31Shader {
    const char* source;
    uint32_t threadsX, threadsY, threadsZ;
    const Ffx31Binding *srv, *uav, *cb;
    uint32_t srvCount, uavCount, cbCount;
};

// Each source is compiled independently, with the entry point main0.
inline const Ffx31Shader* ffx31_shader(uint32_t pass) {
    switch (pass) {
"""


def metadata(name, reflection, msl, host):
    entries = reflection["entryPoints"]
    if len(entries) != 1 or entries[0]["mode"] != "comp" or msl.count("kernel void main0(") != 1:
        raise ValueError(f"Invalid compute entry in {name}")
    threads = entries[0]["workgroup_size"]
    if threads not in ([8, 8, 1], [256, 1, 1], [64, 1, 1]):
        raise ValueError(f"Unexpected thread group in {name}")
    groups = {"srv": [], "uav": [], "cb": []}
    slots = []
    for key in ("separate_images", "images", "ubos", "ssbos", "separate_samplers"):
        for item in reflection.get(key, []):
            symbol, slot = item["name"], item["binding"]
            if item.get("set") != 0 or "array" in item:
                raise ValueError(f"Invalid binding in {name}: {item}")
            if key == "separate_samplers":
                if {"s_PointClamp": 1000, "s_LinearClamp": 1001}.get(symbol) != slot:
                    raise ValueError(f"Unexpected sampler in {name}: {item}")
                if f"sampler {symbol} [[sampler({slot - 1000})]]" not in msl:
                    raise ValueError(f"MSL sampler mismatch in {name}: {symbol}")
                slots.append(("sampler", slot - 1000))
                continue
            if key == "ssbos":
                group = {DEPTH_READ: "srv", DEPTH_WRITE: "uav", COUNTER: "uav"}[symbol]
                if bool(item.get("readonly")) != (group == "srv"):
                    raise ValueError(f"Unexpected buffer access in {name}: {item}")
                member, = reflection["types"][item["type"]]["members"]
                if (member["type"] != "uint" or member["offset"] != 0 or
                        (item["block_size"] != 4 if symbol == COUNTER else member["array_stride"] != 4)):
                    raise ValueError(f"Unexpected R32_UINT layout in {name}: {member}")
            elif key == "ubos":
                group = "cb"
                symbol = symbol.removesuffix("_t").replace("FSR3UPSCALER", "FSR3Upscaler")
            else:
                group = "srv" if key == "separate_images" else "uav"
            if f'L"{symbol}"' not in host:
                raise ValueError(f"Unknown AMD resource in {name}: {item}")
            buffer = key in ("ssbos", "ubos")
            kind = "buffer" if buffer else "texture"
            # SSBO variables are unnamed in the Vulkan shader. Check the
            # block type in Metal instead of SPIRV-Cross's temporary name.
            variable = rf"{symbol}&\s+\w+" if key == "ssbos" else symbol
            if not re.search(rf"\b{variable}\s+\[\[{kind}\({slot}\)\]\]", msl):
                raise ValueError(f"MSL resource mismatch in {name}: {symbol}")
            slots.append((kind, slot))
            groups[group].append((slot, symbol, buffer))
    actual = [(kind, int(number)) for kind, number in
              re.findall(r"\[\[(buffer|texture|sampler)\((\d+)\)\]\]", msl)]
    if len(slots) != len(set(slots)) or Counter(actual) != Counter(slots):
        raise ValueError(f"MSL bindings changed in {name}: {actual} vs {slots}")
    if "spvImage2DAtomicCoord" in msl or "texture2d<uint" in msl:
        raise ValueError(f"Texture and buffer aliasing in {name}")
    if name in ("prepare_inputs", "prepare_reactivity") and "threadgroup_barrier(" in msl:
        raise ValueError(f"Padded thread guard conflicts with a group barrier in {name}")
    required = {
        "prepare_inputs": ("atomic_fetch_max_explicit", ".nextDepth["),
        "prepare_reactivity": (".previousDepth[",),
        "luma_pyramid": ("atomic_fetch_add_explicit", "atomic_exchange_explicit"),
        "shading_change_pyramid": ("atomic_fetch_add_explicit", "atomic_exchange_explicit"),
    }
    if any(token not in msl for token in required.get(name, ())):
        raise ValueError(f"Missing MSL buffer operation in {name}")
    case = "generate_reactive" if name == "autogen_reactive" else name
    lines = ["    case FFX_FSR3UPSCALER_PASS_" + case.upper() + ": {"]
    for group, items in groups.items():
        if not items:
            raise ValueError(f"Missing {group} bindings in {name}")
        lines.append(f"        static constexpr Ffx31Binding {group}[] = {{")
        for slot, symbol, buffer in sorted(items):
            lines.append(f'            {{L"{symbol}", {slot}, {str(buffer).lower()}}},')
        lines.append("        };")
    shape = ", ".join(map(str, threads))
    counts = ", ".join(str(len(items)) for items in groups.values())
    if ')FZMSL"' in msl:
        raise ValueError("MSL raw string delimiter collision")
    lines += ['        static constexpr Ffx31Shader shader = {', 'R"FZMSL(' + msl + ')FZMSL",',
              f"            {shape}, srv, uav, cb, {counts}", "        };", "        return &shader;", "    }"]
    return "\n".join(lines)


def generate(sdk: Path, out: Path, cross: Path):
    """Write independent .metal units for the Apple compiler and an embedded C++ header."""
    out.mkdir(parents=True, exist_ok=True)
    host = (sdk / "src/components/fsr3upscaler/ffx_fsr3upscaler.cpp").read_text("utf8")
    result = [HEADER]
    with TemporaryDirectory(prefix="spirv-", dir=out) as folder:
        work = Path(folder)
        try:
            callbacks(sdk, work)
            for name in PASSES:
                reflection, msl = compile_pass(sdk, work, cross, name)
                result.append(metadata(name, reflection, msl, host))
                (out / (name + ".metal")).write_text(msl, encoding="utf8", newline="\n")
        except BaseException:
            shutil.copytree(work, out / ("failed-" + work.name))
            raise
    result.append("    default: return nullptr;\n    }\n}\n")
    target = out / "ffx31_msl.h"
    target.write_text("\n".join(result), encoding="utf8", newline="\n")
    print(f"Generated {len(PASSES)} MSL 2.4 kernels, {target.stat().st_size} bytes including bindings")
    return target
