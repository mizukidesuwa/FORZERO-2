"""Pinned FSR 3.1.4 optical flow and frame interpolation shader permutations."""
from pathlib import Path
import json
import subprocess

OF = "opticalflow"
FI = "frameinterpolation"
# Relative Vulkan GLSL stems and the SDK's host pass identifiers.
KERNELS = {
    OF: {
        "prepare_luma_pass": "PREPARE_LUMA",
        "compute_luminance_pyramid_pass": "GENERATE_OPTICAL_FLOW_INPUT_PYRAMID",
        "generate_scd_histogram_pass": "GENERATE_SCD_HISTOGRAM",
        "compute_scd_divergence_pass": "COMPUTE_SCD_DIVERGENCE",
        "compute_optical_flow_advanced_pass_v5": "COMPUTE_OPTICAL_FLOW_ADVANCED_V5",
        "filter_optical_flow_pass_v5": "FILTER_OPTICAL_FLOW_V5",
        "scale_optical_flow_advanced_pass_v5": "SCALE_OPTICAL_FLOW_ADVANCED_V5",
    },
    FI: {
        "reconstruct_and_dilate_pass": "RECONSTRUCT_AND_DILATE",
        "setup_pass": "SETUP",
        "reconstruct_previous_depth_pass": "RECONSTRUCT_PREV_DEPTH",
        "game_motion_vector_field_pass": "GAME_MOTION_VECTOR_FIELD",
        "optical_flow_vector_field_pass": "OPTICAL_FLOW_VECTOR_FIELD",
        "disocclusion_mask_pass": "DISOCCLUSION_MASK",
        "pass": "INTERPOLATION",
        "compute_inpainting_pyramid_pass": "INPAINTING_PYRAMID",
        "inpainting_pass": "INPAINTING",
        "compute_game_vector_field_inpainting_pyramid_pass": "GAME_VECTOR_FIELD_INPAINTING_PYRAMID",
        "debug_view_pass": "DEBUG_VIEW",
    },
}
FG_PASSES = tuple(f"{effect}_{stem}" for effect, kernels in KERNELS.items() for stem in kernels)
COUNTERS = {"FrameInterpolationCounters_t": "r_counters", "FrameInterpolationRWCounters_t": "rw_counters"}


def callback_path(effect):
    return Path(effect) / f"ffx_{effect}_callbacks_glsl.h"


def callbacks(sdk, effect):
    text = (sdk / "include/FidelityFX/gpu" / callback_path(effect)).read_text("utf8")
    if effect == FI:
        # Match the actual SDR output and avoid StorageImageReadWithoutFormat.
        # The host creates point and linear immutable samplers at 1000 and 1001.
        for old, new in (("/* app controlled format */", ", rgba8"),
                         ("binding = 1000) uniform sampler s_LinearClamp",
                          "binding = 1001) uniform sampler s_LinearClamp")):
            if text.count(old) != 1:
                raise ValueError(f"Missing frame interpolation declaration: {old}")
            text = text.replace(old, new)
    return text


def tile_extent(effect, stem):
    # SPD and optical flow use the whole group. Other interpolation
    # dispatches must not scatter padded lanes into a valid pixel.
    if effect != FI or stem.startswith("compute_"):
        return None
    if stem in ("pass", "inpainting_pass", "debug_view_pass"):
        return "DisplaySize()"
    if stem == "optical_flow_vector_field_pass":
        return "GetOpticalFlowSize2()"
    return "RenderSize()"


def compile_pass(sdk, work, cross, effect, stem):
    include = sdk / "include/FidelityFX/gpu"
    source = sdk / "src/backends/vk/shaders" / effect / f"ffx_{effect}_{stem}.glsl"
    if effect == FI and stem == "setup_pass":
        # A single invocation resets the SPD counter. Otherwise all lanes
        # race to store zero, or contend on one atomic in Metal.
        setup = callback_path(effect).with_name("ffx_frameinterpolation_setup.h")
        original = (include / setup).read_text("utf8")
        reset = "StoreCounter(COUNTER_SPD, 0);"
        if original.count(reset) != 1:
            raise ValueError("Unexpected setup reset")
        (work / setup).write_text(original.replace(reset, "if (all(equal(iPxPos, ivec2(0)))) " + reset),
                                  encoding="utf8")
    extent = tile_extent(effect, stem)
    if extent:
        original = source.read_text("utf8")
        begin = "void main()\n{"
        if original.count(begin) != 1:
            raise ValueError(f"Unexpected shader entry: {source}")
        guard = f"\n    if (any(greaterThanEqual(gl_GlobalInvocationID.xy, uvec2({extent})))) return;"
        source = work / source.name
        source.write_text(original.replace(begin, begin + guard), encoding="utf8")
    binary = work / f"{effect}_{stem}.spv"
    subprocess.run(["glslc", "--target-env=vulkan1.1", "-O", "-g", "-fshader-stage=comp",
                    f"-I{work}", f"-I{include}", f"-I{include/effect}", f"-I{include}/fsr3upscaler",
                    "-DFFX_GPU=1", "-DFFX_GLSL=1", "-DFFX_HALF=0",
                    "-DFFX_FRAMEINTERPOLATION_OPTION_LOW_RES_MOTION_VECTORS=1",
                    "-DFFX_FRAMEINTERPOLATION_OPTION_INVERTED_DEPTH=1",
                    "-DFFX_FRAMEINTERPOLATION_OPTION_JITTERED_MOTION_VECTORS=0",
                    source, "-o", binary], check=True)
    subprocess.run(["spirv-val", "--target-env", "vulkan1.1", binary], check=True)
    reflection = json.loads(subprocess.check_output([cross, binary, "--reflect"]))
    return binary, reflection
