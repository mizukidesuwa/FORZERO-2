#version 450

layout(location = 0) out vec4 outColor;

layout(set = 2, binding = 0) uniform sampler2D uIncoming;
layout(set = 2, binding = 1) uniform sampler2D uMaterial;

layout(set = 3, binding = 0) uniform RadTransferUBO {
    vec4 uParams; // x = second (0 or 1)
};

const int N = 64;
const int H = 16;
const int C = 4;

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

const ivec3 kSteps[6] = ivec3[6](
    ivec3( 1, 0, 0), ivec3(-1, 0, 0),
    ivec3( 0, 0, 1), ivec3( 0, 0,-1),
    ivec3( 0, 1, 0), ivec3( 0,-1, 0)
);

void main() {
    ivec3 p = probe();
    bool second = (uParams.x > 0.5);
    vec3 energy = vec3(0.0);
    float shelter = 0.0;
    for (int i = 0; i < 6; ++i) {
        float visibility = 1.0;
        for (int j = 1; j <= 4; ++j) {
            ivec3 q = p + kSteps[i] * j;
            vec4 source = readCell(uIncoming, q);
            vec4 surface = second ? readCell(uMaterial, q) : source;
            float cover = surface.a * visibility;
            vec3 outgoing = source.rgb * source.rgb * 2.0;
            if (second) outgoing *= surface.rgb * surface.rgb;
            energy += outgoing * (cover / (0.76 + 0.24 * float(j * j)));
            visibility *= 1.0 - surface.a;
        }
        if (i < 5) shelter += (1.0 - visibility) * ((i == 4) ? 0.48 : 0.13);
    }
    energy *= (1.0 / 6.0);
    if (second) {
        vec4 previous = readCell(uIncoming, p);
        energy += previous.rgb * previous.rgb * 2.0;
        shelter = previous.a;
    }
    outColor = vec4(sqrt(max(vec3(0.0), energy * 0.5)), shelter);
}
