// Golden-angle hemisphere samples pre-scaled to the 1.15 m kernel.
// Each point uses r=sqrt((i+.5)/8), height=.94-.52*r, step=.25+.75*r*r.
#ifdef __cplusplus
#pragma once
namespace forzero::ssao {
struct vec3 { float x,y,z; };
inline constexpr vec3 kernel[] = {
#else
const vec3 kernel[8] = vec3[8](
#endif
    vec3( 0.10068572,  0.00000000, 0.32622172),
    vec3(-0.17161854,  0.15721665, 0.38422322),
    vec3( 0.03177345, -0.36204237, 0.42213693),
    vec3( 0.30050363,  0.39195369, 0.44506975),
    vec3(-0.61354925, -0.10852815, 0.45692083),
    vec3( 0.63317757, -0.40277588, 0.46052467),
    vec3(-0.22736150,  0.84577404, 0.45790049),
    vec3(-0.46055769, -0.88677536, 0.45048595)
#ifdef __cplusplus
};
#else
);
#endif

// Lower envelope of kernel height versus lateral radius. Each sample
// is above this segment, or above and to the left of its first point.
const float radiusA = 0.101f, heightA = 0.326f;
const float radiusB = 1.001f, heightB = 0.450f;
#ifdef __cplusplus
static_assert(sizeof(kernel)/sizeof(kernel[0]) == 8);
} // namespace forzero::ssao
#endif
