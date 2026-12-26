#version 450

layout(set = 2, binding = 0) uniform sampler2D atlas;
layout(set = 2, binding = 1) uniform sampler2D views;
layout(location = 1) in vec2 texcoord;
layout(location = 0) in vec4 vColor;
layout(location = 0) out vec4 outColor;

void main() {
    if (texcoord.x < -0.5) {
        outColor = texture(views, texcoord + vec2(2.0, 0.0)) * vColor;
        return;
    }
    // Text uses the atlas. Rounded corners, dots and strokes use a unit
    // circle centred at (4, 0), outside the atlas UV range. The same batch
    // can draw a hairline or a large disc at any display scale.
    float coverage;
    if (texcoord.x > 1.5) {
        vec2 p = texcoord - vec2(4.0, 0.0);
        vec2 dx = dFdx(p), dy = dFdy(p);
        float pixel = max(0.0001, sqrt(max(dx.x*dx.x + dy.x*dy.x, dx.y*dx.y + dy.y*dy.y)));
        coverage = clamp(0.5 + (1.0 - length(p)) / pixel, 0.0, 1.0);
    } else if (texcoord.x < 0.002 && texcoord.y < 0.002) {
        coverage = 1.0;
    } else {
        // A single bilinear sample can miss an entire CJK stroke in small
        // landscape labels. Average the four pixel quadrants on minification.
        vec2 dx = dFdx(texcoord), dy = dFdy(texcoord);
        vec2 footprint = (abs(dx) + abs(dy)) * vec2(textureSize(atlas, 0));
        if (max(footprint.x, footprint.y) > 1.6) {
            vec2 a = (dx + dy) * 0.25, b = (dx - dy) * 0.25;
            coverage = 0.25 * (texture(atlas, texcoord + a).r + texture(atlas, texcoord - a).r
                             + texture(atlas, texcoord + b).r + texture(atlas, texcoord - b).r);
        } else {
            coverage = texture(atlas, texcoord).r;
        }
    }
    outColor = vec4(vColor.rgb, vColor.a * coverage);
}
