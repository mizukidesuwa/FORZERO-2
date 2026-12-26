// Shared by GLSL post-processing and the CPU projection check.
// Finite reversed ZO depth. A cleared sample reconstructs the far plane.
#ifdef __cplusplus
#pragma once
namespace forzero {
inline
#endif
float sceneDistance(float depth, float nearZ, float farZ) {
    return (nearZ * farZ) / (nearZ + depth * (farZ - nearZ));
}
#ifdef __cplusplus
}
#endif
