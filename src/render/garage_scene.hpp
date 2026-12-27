#pragma once

#include "sim/params.hpp"
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace forzero {

// A preview borrows the active vehicle buffers by part name. The HUD lays
// out the projection, then the renderer consumes it before the next frame.
struct GarageModel {
    struct Part {
        std::string name;
        Vec3 mount;
        std::uint32_t indices;
    };
    std::vector<Part> parts;
    bool stock_paint = false;
    bool empty() const { return parts.empty(); }
    std::size_t triangle_count() const {
        std::size_t result = 0;
        for (const auto& p : parts) result += p.indices / 3;
        return result;
    }
};

struct GaragePreview {
    const GarageModel* model = nullptr;
    VehicleId vehicle{};
    unsigned width{}, height{};
    std::array<float,16> projection{};
    std::array<float,4> paint{};
    float angle{};
};
} // namespace forzero
