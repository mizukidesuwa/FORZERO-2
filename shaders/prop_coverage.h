// Keep stochastic near/far coverage identical in the depth and colour passes.
float ign(vec2 xy) {
    return fract(52.9829189 * fract(dot(xy, vec2(0.06711056, 0.00583715))));
}

bool propCovered(float coverage, vec2 pixel) {
    if (coverage >= 1.0) return true;
    float d = ign(pixel);
    return coverage < 0.0 ? d >= 1.0 + coverage : d < coverage;
}
