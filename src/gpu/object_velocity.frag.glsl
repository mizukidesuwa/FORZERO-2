#version 450
layout(location=0) in vec3 currentClip;
layout(location=1) in vec3 previousClip;
layout(location=2) flat in vec2 scale;
layout(location=0) out vec2 velocity;

void main() {
    // Divide after perspective interpolation. A point behind the previous
    // camera has no useful reprojection, so leave the original sample alone.
    if (previousClip.z <= 0.0 || currentClip.z <= 0.0) discard;
    vec2 delta = previousClip.xy / previousClip.z - currentClip.xy / currentClip.z;
    velocity = clamp(delta,vec2(-2.0),vec2(2.0)) * scale;
}
