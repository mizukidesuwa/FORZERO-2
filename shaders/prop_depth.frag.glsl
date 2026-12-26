#version 450
#extension GL_GOOGLE_include_directive : require
#include "prop_coverage.h"

layout(location = 8) flat in vec2 vPropInfo;

void main() {
    if (!propCovered(vPropInfo.x, gl_FragCoord.xy)) discard;
}
