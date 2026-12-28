#version 450
layout(set=2, binding=0) uniform sampler2D grid;
layout(set=2, binding=1) uniform sampler2D floorMap;
layout(set=2, binding=2) uniform sampler2D visibility;
layout(set=3, binding=0) uniform Pass { vec4 params; };
layout(location=0) out vec4 direct;
layout(location=1) out vec4 diffuse;
void main() {
    direct = texture(grid, vec2(0.5)) * texture(visibility, vec2(0.5));
    diffuse = texture(floorMap, vec2(0.5)) + params;
}
