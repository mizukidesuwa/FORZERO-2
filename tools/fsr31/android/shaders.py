"""Build the Android SPIR-V table from AMD's FSR 3.1.4 GLSL and reflection."""
import json
import struct
import subprocess

# AMD CMakeCompileFSR3UpscalerShaders.txt. The mobile port ships a single
# FP32/LDR permutation with render-resolution, jitter-free motion and reversed Z.
OPTIONS = {
    "UPSAMPLE_SAMPLERS_USE_DATA_HALF": 0,
    "ACCUMULATE_SAMPLERS_USE_DATA_HALF": 0,
    "REPROJECT_SAMPLERS_USE_DATA_HALF": 1,
    "POSTPROCESSLOCKSTATUS_SAMPLERS_USE_DATA_HALF": 0,
    "UPSAMPLE_USE_LANCZOS_TYPE": 2,
    "REPROJECT_USE_LANCZOS_TYPE": 0,
    "HDR_COLOR_INPUT": 0,
    "LOW_RESOLUTION_MOTION_VECTORS": 1,
    "JITTERED_MOTION_VECTORS": 0,
    "INVERTED_DEPTH": 1,
}
PASSES = (
    "accumulate", "accumulate_sharpen", "autogen_reactive", "debug_view",
    "luma_instability", "luma_pyramid", "prepare_inputs", "prepare_reactivity",
    "rcas", "shading_change", "shading_change_pyramid",
)
# Field order from FfxShaderBlob. Device support for FP16 / wave size or LUT
# selection never forces their use in the fixed shader table.
PREFIX = """
#include <FidelityFX/host/ffx_fsr3upscaler.h>
#include <ffx_shader_blobs.h>
#include <ffx_fsr3upscaler_private.h>

FfxErrorCode ffxIsWave64(FfxEffect effect, uint32_t, bool& enabled) {
    enabled=false;
    return effect==FFX_EFFECT_FSR3UPSCALER ? FFX_OK : FFX_ERROR_INVALID_ARGUMENT;
}
FfxErrorCode ffxGetPermutationBlobByIndex(FfxEffect effect, FfxPass pass, FfxBindStage stage,
                                         uint32_t flags, FfxShaderBlob* out) {
    constexpr unsigned required = FSR3UPSCALER_SHADER_PERMUTATION_LOW_RES_MOTION_VECTORS |
                                  FSR3UPSCALER_SHADER_PERMUTATION_DEPTH_INVERTED;
    constexpr unsigned mask = required | FSR3UPSCALER_SHADER_PERMUTATION_HDR_COLOR_INPUT |
                              FSR3UPSCALER_SHADER_PERMUTATION_JITTER_MOTION_VECTORS;
    if (effect!=FFX_EFFECT_FSR3UPSCALER || stage!=FFX_BIND_COMPUTE_SHADER_STAGE ||
        !out || (flags & mask)!=required) return FFX_ERROR_INVALID_ARGUMENT;
    switch (pass) {
"""


def blob(name, data, reflection, host):
    case = "generate_reactive" if name == "autogen_reactive" else name
    words = struct.iter_unpack("<I", data)
    lines = ["case FFX_FSR3UPSCALER_PASS_" + case.upper() + ": {",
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


def generate(sdk, work, cross):
    include = sdk / "include/FidelityFX/gpu"
    source = sdk / "src/backends/vk/shaders/fsr3upscaler"
    host = (sdk / "src/components/fsr3upscaler/ffx_fsr3upscaler.cpp").read_text("utf8")
    command = ["glslc", "--target-env=vulkan1.1", "-O", "-g", "-fshader-stage=comp",
               f"-I{work}", f"-I{include}", f"-I{include}/fsr3upscaler",
               "-DFFX_GPU=1", "-DFFX_GLSL=1", "-DFFX_HALF=0"]
    command += [f"-DFFX_FSR3UPSCALER_OPTION_{key}={value}" for key, value in OPTIONS.items()]
    result = [PREFIX]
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
