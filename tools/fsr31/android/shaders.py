"""Build the Android SPIR-V table from AMD's FSR 3.1.4 GLSL and reflection."""
import json
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from shader_options import OPTIONS, PASSES
import fg_shaders as fg

# Field order from FfxShaderBlob. Device support for FP16 / wave size or LUT
# selection never forces their use in the fixed shader table.
HEADERS = """
#include <FidelityFX/host/ffx_fsr3upscaler.h>
#include <ffx_shader_blobs.h>
#include <ffx_fsr3upscaler_private.h>
"""

DISPATCH = """
FfxErrorCode ffxIsWave64(FfxEffect effect, uint32_t, bool& enabled) {
    enabled=false;
#ifdef FZ_FFX31_FG
    if (effect==FFX_EFFECT_OPTICALFLOW || effect==FFX_EFFECT_FRAMEINTERPOLATION) return FFX_OK;
#endif
    return effect==FFX_EFFECT_FSR3UPSCALER ? FFX_OK : FFX_ERROR_INVALID_ARGUMENT;
}
FfxErrorCode ffxGetPermutationBlobByIndex(FfxEffect effect, FfxPass pass, FfxBindStage stage,
                                         uint32_t flags, FfxShaderBlob* out) {
    if (!out || stage!=FFX_BIND_COMPUTE_SHADER_STAGE) return FFX_ERROR_INVALID_ARGUMENT;
#ifdef FZ_FFX31_FG
    if (effect==FFX_EFFECT_OPTICALFLOW) return opticalflow_blob(pass, out);
    if (effect==FFX_EFFECT_FRAMEINTERPOLATION) {
        constexpr unsigned required = FRAMEINTERPOLATION_SHADER_PERMUTATION_LOW_RES_MOTION_VECTORS |
                                      FRAMEINTERPOLATION_SHADER_PERMUTATION_DEPTH_INVERTED;
        constexpr unsigned mask = required | FRAMEINTERPOLATION_SHADER_PERMUTATION_JITTER_MOTION_VECTORS;
        if ((flags & mask)!=required) return FFX_ERROR_INVALID_ARGUMENT;
        return frameinterpolation_blob(pass, out);
    }
#endif
    constexpr unsigned required = FSR3UPSCALER_SHADER_PERMUTATION_LOW_RES_MOTION_VECTORS |
                                  FSR3UPSCALER_SHADER_PERMUTATION_DEPTH_INVERTED;
    constexpr unsigned mask = required | FSR3UPSCALER_SHADER_PERMUTATION_HDR_COLOR_INPUT |
                              FSR3UPSCALER_SHADER_PERMUTATION_JITTER_MOTION_VECTORS;
    if (effect!=FFX_EFFECT_FSR3UPSCALER || (flags & mask)!=required) return FFX_ERROR_INVALID_ARGUMENT;
    switch (pass) {
"""


def blob(name, data, reflection, host, pass_enum=None):
    case = "generate_reactive" if name == "autogen_reactive" else name
    words = struct.iter_unpack("<I", data)
    pass_enum = pass_enum or "FFX_FSR3UPSCALER_PASS_" + case.upper()
    lines = ["case " + pass_enum + ": {",
             "static const uint32_t code[]={" + ",".join(str(w) for w, in words) + "};"]
    counts, fields = [], []
    for key in ("ubos", "separate_images", "images", "ssbos", "rwssbos", "separate_samplers", "as"):
        items = sorted(reflection.get(key, []), key=lambda x: x["binding"])
        counts.append(str(len(items)))
        if not items:
            fields.extend(["nullptr"] * 4)
            continue
        for item in items:
            if item.get("set") != 0 or "array" in item:
                raise ValueError(f"Unexpected binding in {name}: {item}")
            if key == "ubos":
                item["name"] = item["name"].removesuffix("_t").replace("FSR3UPSCALER", "FSR3Upscaler")
            if key != "separate_samplers" and json.dumps(item["name"]) not in host:
                raise ValueError(f"Missing SDK binding in {name}: {item}")
            item["count"] = 1
        for field in ("name", "binding", "count", "set"):
            type_name = "char*" if field == "name" else "uint32_t"
            variable = key + "_" + field
            fields.append(variable)
            values = ",".join(json.dumps(x[field]) for x in items)
            lines.append(f"static const {type_name} {variable}[]={{{values}}};")
    lines.extend(["static const FfxShaderBlob data={reinterpret_cast<const uint8_t*>(code),"
                  "sizeof(code)," + ",".join(counts + fields) + "};",
                  "memcpy(out,&data,sizeof(data));return FFX_OK;}"])
    return "\n".join(lines)


def frame_tables(sdk, work, cross):
    lines = ["#define FZ_FFX31_FG 1",
             "#include <FidelityFX/host/ffx_opticalflow.h>",
             "#include <FidelityFX/host/ffx_frameinterpolation.h>",
             "#include <../frameinterpolation/ffx_frameinterpolation_private.h>"]
    size = 0
    for effect, kernels in fg.KERNELS.items():
        dest = work / fg.callback_path(effect)
        dest.parent.mkdir(exist_ok=True, parents=True)
        dest.write_text(fg.callbacks(sdk, effect), encoding="utf8")
        host = (sdk / "src/components" / effect / f"ffx_{effect}.cpp").read_text("utf8")
        lines += [f"static FfxErrorCode {effect}_blob(FfxPass pass, FfxShaderBlob* out) {{", "switch (pass) {"]
        for stem, enum in kernels.items():
            binary, reflection = fg.compile_pass(sdk, work, cross, effect, stem)
            subprocess.run(["spirv-opt", "--strip-debug", binary, "-o", binary], check=True)
            subprocess.run(["spirv-val", "--target-env", "vulkan1.1", binary], check=True)
            # Cross reports both read-only and writable storage buffers as SSBOs.
            for item in reflection.pop("ssbos", []):
                item["name"] = fg.COUNTERS[item["name"]]
                key = "ssbos" if item.get("readonly") else "rwssbos"
                reflection.setdefault(key, []).append(item)
            data = binary.read_bytes()
            size += len(data)
            lines.append(blob(stem, data, reflection, host, f"FFX_{effect.upper()}_PASS_{enum}"))
        lines.append("default: return FFX_ERROR_INVALID_ARGUMENT;}}")
    print(f"{len(fg.FG_PASSES)} frame generation SPIR-V pipelines, {size} bytes")
    return "\n".join(lines)


def generate(sdk, work, cross, *, frame_generation=False):
    include = sdk / "include/FidelityFX/gpu"
    source = sdk / "src/backends/vk/shaders/fsr3upscaler"
    host = (sdk / "src/components/fsr3upscaler/ffx_fsr3upscaler.cpp").read_text("utf8")
    command = ["glslc", "--target-env=vulkan1.1", "-O", "-g", "-fshader-stage=comp",
               f"-I{work}", f"-I{include}", f"-I{include}/fsr3upscaler",
               "-DFFX_GPU=1", "-DFFX_GLSL=1", "-DFFX_HALF=0"]
    command += [f"-DFFX_FSR3UPSCALER_OPTION_{key}={value}" for key, value in OPTIONS.items()]
    result = [HEADERS]
    if frame_generation:
        result.append(frame_tables(sdk, work, cross))
    result.append(DISPATCH)
    size = 0
    for name in PASSES:
        sharpen = name == "accumulate_sharpen"
        shader = source / f"ffx_fsr3upscaler_{name.removesuffix('_sharpen')}_pass.glsl"
        binary = work / (name + ".spv")
        subprocess.run([*command, f"-DFFX_FSR3UPSCALER_OPTION_APPLY_SHARPENING={int(sharpen)}",
                        shader, "-o", binary], check=True)
        reflection = json.loads(subprocess.check_output([cross, binary, "--reflect"]))
        subprocess.run(["spirv-opt", "--strip-debug", binary, "-o", binary], check=True)
        subprocess.run(["spirv-val", "--target-env", "vulkan1.1", binary], check=True)
        data = binary.read_bytes()
        size += len(data)
        result.append(blob(name, data, reflection, host))
    result.append("default: return FFX_ERROR_INVALID_ARGUMENT;}}")
    output = work / "blobs.cpp"
    output.write_text("\n".join(result), encoding="utf8")
    print(f"{len(PASSES)} SPIR-V pipelines, {size} bytes")
    return output
