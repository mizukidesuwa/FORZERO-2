#pragma once

#include <span>
#include <string_view>

namespace forzero::career {

// The work supplies ordered, non-overlapping stops in its own clock units.
// Gaps represent transit. A target is not evidence of physical presence.
struct Stop {
    std::string_view place;
    int from, until;
};
struct Itinerary {
    std::span<const Stop> stops;
    const Stop* next(double now) const {
        for (const auto& stop : stops) if (now < stop.until) return &stop;
        return nullptr;
    }
    const Stop* present(double now) const {
        auto* stop=next(now);
        return stop && now>=stop->from ? stop : nullptr;
    }
    int next_change(double now) const {
        auto* stop=next(now);
        if (!stop) return 0;
        return now<stop->from ? stop->from : stop->until;
    }
};

} // namespace forzero::career
