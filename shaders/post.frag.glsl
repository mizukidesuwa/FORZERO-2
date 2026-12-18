#version 450

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(set = 2, binding = 0) uniform sampler2D uSource;
layout(set = 2, binding = 1) uniform sampler2D uAo;

layout(set = 3, binding = 0) uniform PostUBO {
    vec4 uParams;   // x = exposure, y = invWidth, z = invHeight, w = fxaaEnabled
    vec4 uAoParams; // x = aoStrength, yzw = 0
};

const mat3 agxMat = mat3(
    0.842479062253094,  0.0423282422610123, 0.0423756549057051,
    0.0784335999999992, 0.878468636469772,  0.0784336,
    0.0792237451477643, 0.0791661274605434, 0.879142973793104
);
const mat3 agxMatInv = mat3(
    1.19687900512017,  -0.0528968517574562, -0.0529716355144438,
   -0.0980208811401368, 1.15190312990417,   -0.0980434501171241,
   -0.0990297440797205,-0.0989611768448433,  1.15107367264116
);

vec3 agxContrast(vec3 x) {
    vec3 x2 = x * x;
    vec3 x4 = x2 * x2;
    return 15.5 * x4 * x2 - 40.14 * x4 * x + 31.96 * x4
         - 6.868 * x2 * x + 0.4298 * x2 + 0.1191 * x - 0.00232;
}

vec3 toneAgx(vec2 uv, vec3 hdr) {
    float ao = texture(uAo, uv).r;
    float lumaHdr = dot(hdr, vec3(0.2126, 0.7152, 0.0722));
    float aoMix = mix(1.0, ao, uAoParams.x * (1.0 - 0.35 * clamp(lumaHdr, 0.0, 1.0)));
    hdr *= aoMix;
    hdr *= uParams.x;
    vec3 val = agxMat * max(hdr, vec3(1e-6));
    val = clamp(log2(val), -12.47393, 4.026069);
    val = (val + 12.47393) / 16.5;
    vec3 display = clamp(agxMatInv * agxContrast(val), 0.0, 1.0);
    float lumaVal = dot(display, vec3(0.2126, 0.7152, 0.0722));
    vec3 grade = (display - 0.48) * 0.38 + (display - lumaVal) * 0.24;
    return clamp(display + display * (1.0 - display) * grade, 0.0, 1.0);
}

float luma(vec3 c) {
    return dot(c, vec3(0.299, 0.587, 0.114));
}

vec3 sampleTone(vec2 uv) {
    return toneAgx(uv, texture(uSource, uv).rgb);
}

void main() {
    vec3 center = sampleTone(vUv);
    if (uParams.w < 0.5) {
        outColor = vec4(center, 1.0);
        return;
    }

    vec2 texel = uParams.yz;
    float m = luma(center);
    float nw = luma(sampleTone(vUv + vec2(-1.0, -1.0) * texel));
    float ne = luma(sampleTone(vUv + vec2( 1.0, -1.0) * texel));
    float sw = luma(sampleTone(vUv + vec2(-1.0,  1.0) * texel));
    float se = luma(sampleTone(vUv + vec2( 1.0,  1.0) * texel));

    float lo = min(m, min(min(nw, ne), min(sw, se)));
    float hi = max(m, max(max(nw, ne), max(sw, se)));
    if (hi - lo < max(0.024, hi * 0.115)) {
        outColor = vec4(center, 1.0);
        return;
    }

    vec2 direction = vec2(nw + sw - ne - se, nw + ne - sw - se);
    float softness = max(0.008, (nw + ne + sw + se) * 0.028);
    direction = clamp(direction / (min(abs(direction.x), abs(direction.y)) + softness), vec2(-6.0), vec2(6.0)) * texel;

    vec3 a = (sampleTone(vUv - direction * 0.162) + sampleTone(vUv + direction * 0.162)) * 0.5;
    vec3 b = a * 0.5 + (sampleTone(vUv - direction * 0.495) + sampleTone(vUv + direction * 0.495)) * 0.25;
    float ba = luma(b);
    outColor = vec4(ba < lo || ba > hi ? a : b, 1.0);
}
