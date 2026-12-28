"""Translate AMD's FSR 3.1.4 Vulkan shaders to iOS MSL and emit native binding tables."""
from collections import Counter
import json
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory

from shader_options import CACHED_EXPOSURE, OPTIONS, PASSES, upscaler_shader
import fg_shaders as fg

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
    shader = upscaler_shader(sdk, work, name)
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
    return reflection, msl


def adapt_depth(name, msl):
    if name in ("prepare_inputs", "frameinterpolation_reconstruct_and_dilate_pass"):
        # SPIR-V samplerless fetch reflects a color texture. Depth32Float is
        # exposed by the host as a depth texture and read() returns a scalar.
        old = "texture2d<float> r_input_depth "
        if msl.count(old) != 1:
            raise ValueError(f"Missing depth texture in {name}")
        msl = msl.replace(old, "depth2d<float, access::read> r_input_depth ")
        msl, reads = re.subn(r"(r_input_depth\.read\([^;\n]+\))\.x", r"\1", msl)
        if not reads or reads != msl.count("r_input_depth.read("):
            raise ValueError("Unexpected depth fetch")
    return msl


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
    const Ffx31Binding *srvBuffer, *uavBuffer;
    uint32_t srvBufferCount, uavBufferCount;
};

// Each source is compiled independently, with the entry point main0.
inline const Ffx31Shader* ffx31_shader(uint32_t pass) {
    switch (pass) {
"""


def metadata(name, reflection, msl, host, *, pass_enum=None, buffer_roles=None):
    entries = reflection["entryPoints"]
    if len(entries) != 1 or entries[0]["mode"] != "comp" or msl.count("kernel void main0(") != 1:
        raise ValueError(f"Invalid compute entry in {name}")
    threads = entries[0]["workgroup_size"]
    if threads not in ([8, 8, 1], [256, 1, 1], [64, 1, 1], [32, 8, 1],
                       [16, 16, 1], [16, 4, 1], [4, 4, 4]):
        raise ValueError(f"Unexpected thread group in {name}")
    groups = {"srv": [], "uav": [], "cb": [], "srvBuffer": [], "uavBuffer": []}
    roles = buffer_roles or {DEPTH_READ: "srv", DEPTH_WRITE: "uav", COUNTER: "uav"}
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
                if symbol in fg.COUNTERS:
                    symbol = fg.COUNTERS[symbol]
                    group = "srvBuffer" if symbol == "r_counters" else "uavBuffer"
                else:
                    group = roles[symbol]
                if bool(item.get("readonly")) != group.startswith("srv"):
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
            variable = rf"{symbol}&\s+\w+" if symbol in roles else symbol
            if not re.search(rf"\b{variable}\s+\[\[{kind}\({slot}\)\]\]", msl):
                raise ValueError(f"MSL resource mismatch in {name}: {symbol}")
            slots.append((kind, slot))
            groups[group].append((slot, symbol, buffer))
    actual = [(kind, int(number)) for kind, number in
              re.findall(r"\[\[(buffer|texture|sampler)\((\d+)\)\]\]", msl)]
    if len(slots) != len(set(slots)) or Counter(actual) != Counter(slots):
        raise ValueError(f"MSL bindings changed in {name}: {actual} vs {slots}")
    if "spvImage2DAtomicCoord" in msl or ("texture2d<uint" in msl and not name.startswith("opticalflow_")):
        raise ValueError(f"Texture and buffer aliasing in {name}")
    if name in ("prepare_inputs", "prepare_reactivity") and "threadgroup_barrier(" in msl:
        raise ValueError(f"Padded thread guard conflicts with a group barrier in {name}")
    if name in CACHED_EXPOSURE and msl.count("r_input_exposure.read(") != 1:
        raise ValueError(f"Expected one exposure fetch in {name}")
    if name == "shading_change_pyramid" and re.search(r"\bspdIntermediate[BA]\b", msl):
        raise ValueError("Unexpected unused shading change channels in group memory")
    spd = ("atomic_fetch_add_explicit", "atomic_exchange_explicit")
    scatter = ("atomic_fetch_max_explicit",)
    required = {
        "prepare_inputs": ("atomic_fetch_max_explicit", ".nextDepth["),
        "prepare_reactivity": (".previousDepth[",),
        "luma_pyramid": spd,
        "shading_change_pyramid": spd,
        "frameinterpolation_reconstruct_and_dilate_pass": scatter,
        "frameinterpolation_reconstruct_previous_depth_pass": scatter,
        "frameinterpolation_game_motion_vector_field_pass": scatter,
        "frameinterpolation_optical_flow_vector_field_pass": scatter,
        "frameinterpolation_setup_pass": ("atomic_exchange_explicit", "uint data[2];"),
        "frameinterpolation_compute_game_vector_field_inpainting_pyramid_pass": spd,
        "frameinterpolation_compute_inpainting_pyramid_pass": spd,
        "opticalflow_generate_scd_histogram_pass": ("atomic_fetch_add_explicit",),
        "opticalflow_compute_scd_divergence_pass": ("atomic_fetch_add_explicit", "atomic_exchange_explicit"),
    }
    if any(token not in msl for token in required.get(name, ())):
        raise ValueError(f"Missing MSL buffer operation in {name}")
    case = "generate_reactive" if name == "autogen_reactive" else name
    pass_enum = pass_enum or "FFX_FSR3UPSCALER_PASS_" + case.upper()
    lines = [f"    case {pass_enum}: {{"]
    for group, items in groups.items():
        if not items:
            if group in ("srv", "uav", "cb") and not name.startswith("opticalflow_"):
                raise ValueError(f"Missing {group} bindings in {name}")
            continue
        lines.append(f"        static constexpr Ffx31Binding {group}[] = {{")
        for slot, symbol, buffer in sorted(items):
            lines.append(f'            {{L"{symbol}", {slot}, {str(buffer).lower()}}},')
        lines.append("        };")
    shape = ", ".join(map(str, threads))
    fields = []
    for names in (("srv", "uav", "cb"), ("srvBuffer", "uavBuffer")):
        fields.extend(key if groups[key] else "nullptr" for key in names)
        fields.extend(str(len(groups[key])) for key in names)
    if ')FZMSL"' in msl:
        raise ValueError("MSL raw string delimiter collision")
    lines += ['        static constexpr Ffx31Shader shader = {', 'R"FZMSL(' + msl + ')FZMSL",',
              f"            {shape}, {', '.join(fields)}", "        };", "        return &shader;", "    }"]
    return "\n".join(lines)


def frame_tables(sdk, out, work, cross):
    from . import fg as metal_fg
    lines = ["#include <FidelityFX/host/ffx_opticalflow.h>",
             "#include <FidelityFX/host/ffx_frameinterpolation.h>",
             "inline const Ffx31Shader* ffx31_shader(uint32_t effect, uint32_t pass) {",
             "    if (effect == FFX_EFFECT_FSR3UPSCALER) return ffx31_shader(pass);"]
    for effect, kernels in fg.KERNELS.items():
        host = (sdk / "src/components" / effect / f"ffx_{effect}.cpp").read_text("utf8")
        metal_fg.prepare(sdk, work, effect)
        lines.append(f"    if (effect == FFX_EFFECT_{effect.upper()}) switch (pass) {{")
        for stem, enum in kernels.items():
            name = f"{effect}_{stem}"
            reflection, msl = metal_fg.compile_pass(sdk, work, cross, effect, stem)
            msl = adapt_depth(name, msl)
            lines.append(metadata(name, reflection, msl, host, pass_enum=f"FFX_{effect.upper()}_PASS_{enum}",
                                  buffer_roles=metal_fg.GROUPS))
            (out / (name + ".metal")).write_text(msl, encoding="utf8", newline="\n")
        lines.append("    default: return nullptr;\n    }")
    lines.append("    return nullptr;\n}\n")
    return lines


def generate(sdk: Path, out: Path, cross: Path, *, frame_generation=False):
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
                msl = adapt_depth(name, msl)
                result.append(metadata(name, reflection, msl, host))
                (out / (name + ".metal")).write_text(msl, encoding="utf8", newline="\n")
            result.append("    default: return nullptr;\n    }\n}\n")
            if frame_generation:
                result.extend(frame_tables(sdk, out, work, cross))
        except BaseException:
            shutil.copytree(work, out / ("failed-" + work.name))
            raise
    target = out / "ffx31_msl.h"
    target.write_text("\n".join(result), encoding="utf8", newline="\n")
    total = len(PASSES) + (len(fg.FG_PASSES) if frame_generation else 0)
    print(f"Generated {total} MSL 2.4 kernels, {target.stat().st_size} bytes including bindings")
    return target
