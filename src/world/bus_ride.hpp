#pragma once

#include "core/math.hpp"
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace forzero {
class MapWorldQuery;

struct BusPose {
    Vec3 position;
    double heading;
};

// The passenger and their vehicle are independent of traffic density.
class BusRide {
  public:
    enum Command { Action, Previous, Next, Cancel, Select = 100 };
    struct Stop {
        std::string name;
        Vec3 position;
    };

    // A dedicated route can use its own bus even with ambient traffic disabled.
    std::optional<std::size_t> model;
    double half_length=0;
    void reset(MapWorldQuery&);
    int nearby(Vec3) const;
    bool choosing() const { return origin_ >= 0 && !active(); }
    bool active() const { return destination_ >= 0; }
    bool onboard() const { return active() && !waiting_; }
    double elapsed() const { return elapsed_; }
    double seconds_left() const;
    bool waiting() const { return waiting_; }
    int origin() const { return origin_; }
    int destination() const { return destination_; }
    int cursor() const { return cursor_; }
    const std::vector<Stop>& stops() const { return stops_; }
    const char* service() const;
    std::string detail(int destination) const;
    std::string hint() const;
    std::string primary() const;
    bool command(int index, Vec3 position);
    void tick(double dt);
    std::optional<BusPose> vehicle() const { return vehicle_; }
    std::optional<BusPose> take_pose() { return std::exchange(pose_, std::nullopt); }

  private:
    struct Network;
    std::shared_ptr<const Network> network_;
    MapWorldQuery* world_ = nullptr;
    std::vector<Stop> stops_;
    int origin_ = -1, destination_ = -1, cursor_ = -1, leg_ = 0;
    bool waiting_ = false, parked_ = false;
    double elapsed_ = 0, remaining_ = 0;
    std::optional<BusPose> pose_, vehicle_;
    void finish(bool cancel);
};
} // namespace forzero
