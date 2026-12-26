#version 450

layout(location = 0) out vec4 outDirect;
layout(location = 1) out vec4 outDiffuse;

layout(set = 2, binding = 0) uniform sampler2D uGrid;
layout(set = 2, binding = 1) uniform sampler2D uGround;
#ifdef TRANSFER_LIGHTING
layout(set = 2, binding = 2) uniform sampler2D uVisibility;
#endif

layout(set = 3, binding = 0) uniform RadInjectUBO {
    vec4 uSun;    // xyz = sun dir
    vec4 uKey;    // rgb = sunColor
    vec4 uSky;    // rgb = fillHigh
    vec4 uParams; // x = floorOffset, y = windows, z = lamps, w = blackout
};

const int N = 64;
const int H = 16;
const int C = 4;
const float kPitch = 4.0;

ivec2 atlasPixel(ivec3 p) {
    return p.xz + ivec2(p.y % C, p.y / C) * N;
}

ivec3 probe() {
    ivec2 xy = ivec2(gl_FragCoord.xy);
    return ivec3(xy.x % N, (xy.x / N) + (xy.y / N) * C, xy.y % N);
}

vec4 readCell(sampler2D tex, ivec3 p) {
    if (any(lessThan(p, ivec3(0))) || any(greaterThanEqual(p, ivec3(N, H, N)))) {
        return vec4(0.0);
    }
    return texelFetch(tex, atlasPixel(p), 0);
}

void main() {
    ivec3 p = probe();
    vec4 surface = readCell(uGrid, p);
    vec4 soil = textureLod(uGround, (vec2(p.xz) + 0.5) / float(N), 0.0);
    float height = (soil.a - 0.5) * 128.0 + uParams.x;
    bool road = (soil.a > 0.0 && int(floor(height / kPitch)) == p.y);
    if (surface.a == 0.0 && !road) {
        outDirect = vec4(0.0);
        outDiffuse = vec4(0.0);
        return;
    }
    bool lamp = surface.a > 0.95;
    float alpha = (surface.a == 0.0) ? 1.0 : (lamp ? 0.12 : (surface.a < 0.42 ? 0.42 : 0.91));
    vec3 color = (surface.a == 0.0) ? soil.rgb : surface.rgb;
    vec3 albedo = color * color;
    vec3 sunDir = uSun.xyz;
    float shade = 1.0;
    for (int i = 1; i <= 5; ++i) {
        ivec3 q = p + ivec3(round(sunDir * float(i) * 1.4));
        float k = readCell(uGrid, q).a;
        shade *= (k > 0.42) ? 0.19 : ((k > 0.0) ? 0.74 : 1.0);
    }
    float open = 1.0 - 0.76 * step(0.42, readCell(uGrid, p + ivec3(0, 1, 0)).a);
#ifdef TRANSFER_LIGHTING
    // The cache stores visibility in the four horizontal directions. Keep
    // the vertical sky sample for steep sun angles and absent cells.
    vec4 packed=readCell(uVisibility,p);
    if (all(greaterThan(packed,vec4(0.)))) {
        vec4 visibility=clamp((packed*255.-1.)/254.,0.,1.);
        vec4 dir=max(vec4(sunDir.x,-sunDir.x,sunDir.z,-sunDir.z),0.);
        float light=dot(visibility,dir)/max(.001,dot(dir,vec4(1.)));
        float horizon=1.-clamp(sunDir.y,0.,1.);
        shade*=mix(1.,light,.76*horizon);
        // Horizontal blockers on an otherwise exposed road occupy little
        // of the sky hemisphere. Increase their weight inside a canyon.
        float side=dot(visibility,vec4(.25));
        open*=mix(1.,side,.54*(1.-smoothstep(.18,.75,side)));
    }
#endif
    float facing = road ? sunDir.y : (0.19 + 0.45 * length(sunDir.xz));
    vec3 reflected = albedo * (uSky.rgb * (0.22 + 0.59 * open) + uKey.rgb * shade * facing);
    float room = (surface.a > 0.72) ? uParams.y * ((surface.a > 0.85) ? (1.0 - uParams.w) : 1.0) : 0.0;
    vec3 emission = lamp ? (vec3(1.0, 0.52, 0.18) * uParams.z) : (vec3(0.48, 0.23, 0.08) * room);
    outDirect = vec4(sqrt(clamp((reflected + emission) * 0.5, 0.0, 1.0)), alpha);
    outDiffuse = vec4(color, alpha);
}
