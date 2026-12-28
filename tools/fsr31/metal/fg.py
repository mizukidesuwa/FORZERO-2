"""Map FSR 3.1 optical flow and interpolation R32Uint images to packed Metal buffers."""
import re
import subprocess

import fg_shaders as fg

# The image descriptors still carry the SDK's texture IDs. Only the Metal
# binding type changes. The two genuine structured counters remain separate.
PLANES = ("reconstructed_depth_previous_frame", "reconstructed_depth_interpolated_frame",
          "game_motion_vector_field_x", "game_motion_vector_field_y",
          "optical_flow_motion_vector_field_x", "optical_flow_motion_vector_field_y")
EXTENTS = {prefix + plane: "RenderSize()" for prefix in ("r_", "rw_") for plane in PLANES}
# Preserve fixed-size arrays in Metal, where SPIRV-Cross represents a
# runtime array as [1]. Avoid constant indexing beyond the declared size.
SCD_LENGTHS = {
    "rw_optical_flow_scd_histogram": 256 * 3 * 3,
    "rw_optical_flow_scd_temp": 3,
    "rw_optical_flow_scd_output": 3,
    "r_optical_flow_scd": 3,
}
EXTENTS.update({name: f"ivec2({count}, 1)" for name, count in SCD_LENGTHS.items()})
GROUPS = {k: "uav" if k.startswith("rw_") else "srv" for k in EXTENTS}


def accessors(binding, name):
    # Signed-to-unsigned conversion also excludes negative reprojections.
    # The compiler can remove the unused operations for each individual pass.
    readonly = GROUPS[name] == "srv"
    qualifier = "readonly " if readonly else ""
    guard = f"if (any(greaterThanEqual(uvec2(p), uvec2({EXTENTS[name]})))) return 0u;"
    index = f"{name}_data[p.y * {EXTENTS[name]}.x + p.x]"
    length = SCD_LENGTHS.get(name, "")
    lines = [f"layout(set=0, binding={binding}, std430) {qualifier}buffer {name} {{ uint {name}_data[{length}]; }};",
             f"uint load_{name}(ivec2 p) {{ {guard} return {index}; }}"]
    if not readonly:
        for op in ("Add", "Max", "Min", "Exchange"):
            lines.append(f"uint {op}_{name}(ivec2 p, uint v) {{ {guard} return atomic{op}({index}, v); }}")
    return "\n".join(lines)


def remap(text, name):
    pattern = (r"layout\s*\(set = 0, binding = (\w+)(?:, r32ui)?\)\s+"
               rf"uniform (?:utexture2D|uimage2D)\s+{name};")
    text, count = re.subn(pattern, lambda m: accessors(m[1], name), text)
    if count != 1:
        raise ValueError(f"Unexpected image declaration for {name}")
    # These pinned callbacks take a pixel variable or an integer pair for
    # the SCD textures. Never allow an unconverted image access to survive.
    pixel = r"(\w+\([\w, ]+\)|\w+)"
    text = re.sub(rf"texelFetch\({name}, {pixel}, 0\)\.x", rf"load_{name}(\1)", text)
    text = re.sub(rf"imageLoad\({name}, {pixel}\)\.x", rf"load_{name}(\1)", text)
    text = re.sub(rf"imageStore\({name}, {pixel}, FfxUInt32x4\((\w+), 0, 0, 0\)\)",
                  rf"Exchange_{name}(\1, uint(\2))", text)
    text = re.sub(rf"imageAtomic(Max|Min|Add)\({name}, ", rf"\1_{name}(", text)
    if re.search(rf"\b(?:image\w+|texelFetch)\({name},", text):
        raise ValueError(f"Unconverted R32Uint operation on {name}")
    return text


def prepare(sdk, work, effect):
    text = fg.callbacks(sdk, effect)
    for name in EXTENTS:
        if (effect == fg.OF) == name.startswith("rw_optical_flow_scd_"):
            text = remap(text, name)
    if effect == fg.FI:
        # The SDK's inpainting counters contain exactly two uints. Guard
        # their indexes separately from the texture-derived buffer accesses.
        if text.count("FfxUInt32 data[];") != 2:
            raise ValueError("Unexpected frame interpolation counter declaration")
        text = text.replace("FfxUInt32 data[];", "FfxUInt32 data[2];")
        for prefix in ("r", "rw"):
            src = f"return {prefix}_counters.data[iPxPos];"
            text = text.replace(src, "if (uint(iPxPos) >= 2u) return 0u; " + src)
        text = text.replace("rw_counters.data[iPxPos] = counter;",
                            "if (uint(iPxPos) < 2u) atomicExchange(rw_counters.data[iPxPos], counter);")
        text = text.replace("oldVal = atomicAdd(rw_counters.data[iPxPos], 1);",
                            "oldVal = uint(iPxPos) < 2u ? atomicAdd(rw_counters.data[iPxPos], 1u) : 0u;")
    dest = work / fg.callback_path(effect)
    dest.parent.mkdir(parents=True, exist_ok=True)
    dest.write_text(text, encoding="utf8")


def compile_pass(sdk, work, cross, effect, stem):
    binary, reflection = fg.compile_pass(sdk, work, cross, effect, stem)
    msl = subprocess.check_output([cross, binary, "--msl", "--msl-ios", "--msl-version", "20400",
                                   "--msl-decoration-binding", "--msl-ios-use-simdgroup-functions"],
                                  text=True, encoding="utf8")
    msl = msl.replace("[[sampler(1001)]]", "[[sampler(1)]]")
    if fg.tile_extent(effect, stem) and "threadgroup_barrier(" in msl:
        raise ValueError(f"Unexpected barrier in {stem}")
    return reflection, msl
