#version 450
#extension GL_GOOGLE_include_directive : require
#include "../src/render/map_vertex.h"

layout(location = 0) in vec3 aPos;
#ifdef MAP_TABLE
layout(location = 1) in uint aEntry;
layout(set = 0, binding = 0, std430) readonly buffer MapAttributes { vec2 attributes[]; };
#else
layout(location = 1) in vec3 aNorm;
layout(location = 2) in vec3 aCol;
layout(location = 3) in vec2 aUv;
#endif
#ifdef PROP_INSTANCES
layout(location = 4) in vec4 aPropPos;  // xyz = world pos, w = scale
layout(location = 5) in vec4 aPropMeta; // x = yaw, y = phase, z = tint, w = kind
#endif

layout(set = 1, binding = 0) uniform FieldUBO {
    vec4 uDomain; // xyz = origin, w = 1.0 / span (256.0)
};

layout(location = 0) out vec4 vValue;

void main() {
#ifdef PROP_INSTANCES
    float c = cos(aPropMeta.x);
    float s = sin(aPropMeta.x);
    vec3 localPos = aPos * aPropPos.w;
    vec3 worldPos = aPropPos.xyz + vec3(localPos.x * c - localPos.z * s, localPos.y, localPos.x * s + localPos.z * c);
#else
    vec3 worldPos = aPos;
#endif
    vec3 p = worldPos - uDomain.xyz;
    float height = clamp(p.y / 128.0 + 0.5, 0.008, 0.998);
    // Vulkan Y-down framebuffer space: -p.z so uv = rel.xz * domain.w + 0.5 aligns +x->+u, +z->+v.
    // Taller surfaces write smaller z (1 - height) so LESS depth test keeps topmost surface.
    gl_Position = vec4(p.x * uDomain.w * 2.0, -p.z * uDomain.w * 2.0, 1.0 - height, 1.0);
#ifdef MAP_TABLE
    uint offset = (aEntry / FZ_MAP_UVS)*3u;
    vec3 aCol = vec3(attributes[offset+1u].y,attributes[offset+2u]);
#endif
    vValue = vec4(aCol, height);
}
