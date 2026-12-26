// GLSL. A single world-space density field for visible sky and direct light.
// Mirror texture edges to keep the projection continuous outside the bake.
vec2 cloudDeckUv(vec3 origin, vec3 direction, vec4 projection) {
    vec2 p = origin.xz + direction.xz * (max(200.0-origin.y, 0.0) / max(direction.y, .05));
    return 1.0 - abs(mod(p * projection.xy + projection.zw, 2.0) - 1.0);
}
float cloudDeckMask(float density, float threshold) {
    return smoothstep(threshold, threshold+.127, density);
}
