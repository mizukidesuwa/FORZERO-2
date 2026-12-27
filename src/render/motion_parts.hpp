#pragma once

#include "gpu/motion.hpp"

namespace forzero {

// These identifiers belong to the renderer. They do not enter a recording,
// saved game or network message. Scene/view continuity is checked separately.
enum MotionDomain : std::uint16_t {
    LocalRider = 1, TimedGhost, RivalRider, NetworkRider, RecordedRider, TrafficVehicle
};

enum class RiderPart : std::uint16_t {
    Frame = 1, Body, Steering, LowerFork, Swing, RearWheel, FrontWheel,
    Ring, Cassette, Chain, Limbs, Grips
};

} // namespace forzero
