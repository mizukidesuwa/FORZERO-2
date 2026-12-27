// Instance kind 3 carries the nearby crown deflection in the phase slot.
// Keep the trunk planted and use identical deformation for depth, colour
// and the moving near shadow. The distant envelope and cached shadow stay still.
vec2 crownBend(vec3 pos, float scale, vec4 meta, vec2 wind) {
    if (meta.w != 3.0 || meta.y == 0.0) return vec2(0.0);
    float weight = smoothstep(2.4, 11.8, pos.y);
    vec2 push = clamp(wind, vec2(-10.0), vec2(10.0)) * 0.004;
    return (vec2(0.055, 0.028) + push) * (weight * meta.y * scale);
}
