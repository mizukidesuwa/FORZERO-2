#version 450
#extension GL_EXT_samplerless_texture_functions : require
layout(local_size_x=8, local_size_y=8) in;
layout(set=0, binding=0) uniform texture2D source;
layout(set=0, binding=1, rgba8) writeonly uniform image2D target;

void main()
{
    ivec2 p = ivec2(gl_GlobalInvocationID.xy);
    if (any(greaterThanEqual(p, imageSize(target)))) return;
    vec4 color = texelFetch(source, p, 0);
    imageStore(target, p, vec4(color.b, color.r, color.g, 1.0));
}
