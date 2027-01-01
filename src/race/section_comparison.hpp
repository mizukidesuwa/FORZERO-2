#pragma once

#include "race/practice_session.hpp"

namespace forzero {

// A pair is local to one anchored section. Capture the setup at takeover,
// before the first rider input, not when the result panel happens to draw.
struct SectionAttempt {
    VehicleId vehicle = VehicleId::Bike;
    BikeParts parts;
    DrivingTuning tuning;
    int cost = 0;
    std::string gear;
    PracticeSectionStats stats;
    bool changed_on_road = false;
};

class SectionComparison {
public:
    void begin(VehicleId vehicle, const BikeParts& parts, const DrivingTuning& tuning, int gear);
    void refit() { current_.changed_on_road=true; }
    void finish(const PracticeSectionStats& result);
    void toggle_reference();
    void clear() { *this={}; }

    const SectionAttempt& current() const { return current_; }
    const SectionAttempt* reference() const { return reference_ ? &*reference_ : nullptr; }
    const std::string& changes() const { return changes_; }

private:
    SectionAttempt current_;
    std::optional<SectionAttempt> reference_;
    std::string changes_;
};

} // namespace forzero
