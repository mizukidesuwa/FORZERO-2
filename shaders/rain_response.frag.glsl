#version 450
layout(location=0) in float vAlpha;
layout(location=0) out vec4 response;
void main() {
    // A streak crosses several pixels in one frame. Fade the response at its
    // ends and keep a small contribution from history even at peak opacity.
    response=vec4(1.,0.,0.,min(.9,8.*vAlpha));
}
