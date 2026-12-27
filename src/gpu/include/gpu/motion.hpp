#pragma once

#include <array>
#include <cstdint>

namespace forzero::gpu {

// Scoped to one scene and view. The producer increments generation on
// replacement, even when reusing an object number or the same mesh.
struct MotionKey {
    std::uint64_t generation = 0;
    std::uint32_t object = 0;
    std::uint16_t domain = 0; // zero denotes untracked geometry
    std::uint16_t part = 0;
    bool operator==(const MotionKey&) const = default;
};

enum class Deformation : std::uint8_t { Rigid, VertexShader, Generated };

struct MotionPart {
    MotionKey key{};
    std::uint32_t source = 0; // mesh revision, independent of its upload slot
    Deformation deformation = Deformation::Rigid;
    bool corresponding_vertices = true;
    bool operator==(const MotionPart&) const = default;
};

// Both column-major matrices are borrowed. Keep their storage alive until
// the final draw or match using these inputs, including any history lookup.
// No storage or extra pass is allocated for a missing history sample.
using MotionMatrix = std::array<float,16>;
struct MotionInput {
    MotionPart part{};
    const MotionMatrix* current = nullptr;
    const MotionMatrix* previous = nullptr;
};

// Only the caller knows whether the preceding submitted view was valid.
// A compatible previous transform alone does not reconstruct deformation.
inline MotionInput motion_input(MotionPart part, const MotionMatrix& current,
                                const MotionInput* candidate = nullptr, bool view_reusable = false) {
    const bool match = view_reusable && candidate && part.key.domain &&
                       part.corresponding_vertices && part == candidate->part;
    return {part, &current, match ? candidate->current : nullptr};
}

MotionInput motion_input(MotionPart, const MotionMatrix&&, const MotionInput* = nullptr,
                         bool = false) = delete;

} // namespace forzero::gpu
