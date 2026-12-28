"""Shared mobile compile options for the FSR 3.1.4 upscaler."""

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
