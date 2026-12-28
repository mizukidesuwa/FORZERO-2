"""Shared mobile shader sources and compile options for the FSR 3.1.4 upscaler."""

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
CACHED_EXPOSURE = ("accumulate", "accumulate_sharpen", "rcas", "shading_change_pyramid")


def _shading_pyramid(sdk, work):
    # In 3.1.4 this reduction is component-wise and only .xy leaves the
    # pyramid. Avoid exchanging the unused two channels through group memory.
    # The separate auto-exposure pyramid also consumes depth; leave it intact.
    path = "fsr3upscaler/ffx_fsr3upscaler_shading_change_pyramid.h"
    text = (sdk / "include/FidelityFX/gpu" / path).read_text("utf8")
    if ("StorePyramid(pix, outValue.xy, index);" not in text or
            "return (v0 + v1 + v2 + v3) * 0.25f;" not in text):
        raise ValueError("Unexpected FSR shading change reduction")
    for channel, component in (("B", "z"), ("A", "w")):
        array = f"spdIntermediate{channel}"
        for old, new in ((f"FFX_GROUPSHARED FfxFloat32 {array}[16][16];", ""),
                         (f"{array}[x][y] = value.{component};", ""),
                         (f"{array}[x][y]", "0.0f")):
            if text.count(old) != 1:
                raise ValueError(f"Unexpected FSR shading change intermediate: {old}")
            text = text.replace(old, new)
    target = work / path
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(text, encoding="utf8")


def upscaler_shader(sdk, work, name):
    stem = name.removesuffix("_sharpen")
    shader = sdk / "src/backends/vk/shaders/fsr3upscaler" / f"ffx_fsr3upscaler_{stem}_pass.glsl"
    if name not in CACHED_EXPOSURE:
        return shader
    if stem == "shading_change_pyramid":
        _shading_pyramid(sdk, work)

    # These passes always need the same read-only 1x1 input. Evaluate AMD's
    # FP32 callback (including its zero fallback) once per invocation, outside
    # the sampling loops. No workgroup sharing or additional barriers.
    text = shader.read_text("utf8")
    include = '#include "fsr3upscaler/ffx_fsr3upscaler_callbacks_glsl.h"'
    entry = "void main()\n{"
    if text.count(include) != 1 or text.count(entry) != 1:
        raise ValueError(f"Unexpected FSR exposure entry in {name}")
    text = text.replace(include, include + "\nFfxFloat32 fzExposure;\n#define Exposure() fzExposure")
    text = text.replace(entry, "#undef Exposure\n" + entry + "\n    fzExposure = Exposure();")
    target = work / shader.name
    target.write_text(text, encoding="utf8")
    return target
