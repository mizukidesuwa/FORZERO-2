// GLSL, shared by the colour and shadow passes. The up vector is expressed
// in spinning wheel coordinates. Leave hub, spokes and upper sidewall rigid.
vec3 tyreContact(vec3 p, vec4 tyre) {
    if (tyre.w > 0.0) {
        float height = dot(p.xy, tyre.xy) + tyre.z;
        float lift = max(tyre.w - height, 0.0);
        p.xy += tyre.xy * lift;
        p.z *= 1.0 + 0.16 * (1.0 - smoothstep(0.0, 0.035, height))
                     * min(tyre.w / 0.012, 1.0);
    }
    return p;
}
