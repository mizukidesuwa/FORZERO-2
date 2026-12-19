#version 450

layout(location = 0) in vec4 aPosition; // xyz, age
layout(location = 1) in vec4 aVelocity; // xyz, life
layout(location = 2) in vec4 aStyle;    // kind, groundY, radius, seed

layout(set = 1, binding = 0) uniform ParticleUBO {
    mat4 uVp;
    vec4 uRight;
    vec4 uUp;
    vec4 uEye;
};

layout(location = 0) out vec2 vCorner;
layout(location = 1) out float vFade;
layout(location = 2) flat out float vKind;
layout(location = 3) flat out float vSeed;

const int kCornerIdx[6] = int[6](0, 1, 2, 1, 3, 2);

void main() {
    int cid = kCornerIdx[gl_VertexIndex % 6];
    float t = aPosition.w / max(aVelocity.w, 0.001);
    vCorner = vec2(float(cid & 1), float(cid >> 1)) * 2.0 - 1.0;
    vKind = aStyle.x;
    vSeed = aStyle.w;
    vFade = (1.0 - smoothstep(0.42, 1.0, t)) * (1.0 - smoothstep(18.0, 38.0, distance(aPosition.xyz, uEye.xyz)));
    if (t >= 1.0) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        return;
    }
    float dust = 1.0 - step(1.5, vKind);
    float mist = step(1.5, vKind) * (1.0 - step(2.5, vKind));
    float drop = step(3.5, vKind);
    float r = aStyle.z * (1.0 + t * (dust * 1.45 + mist * 0.55));
    // Soft spray (matches FORZERO-6 forzeroSix softSpray=true)
    vFade *= 1.0 - (mist + drop) * (0.62 + 0.38 * smoothstep(0.14, 0.58, t));
    r *= 1.0 - 0.23 * mist;
    float height = r * (1.0 + drop * 0.25);
    vec3 world = aPosition.xyz + uRight.xyz * (vCorner.x * r) + uUp.xyz * (vCorner.y * height);
    gl_Position = uVp * vec4(world, 1.0);
}
