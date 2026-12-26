#pragma once

#include "core/math.hpp"
#include "race/journey_page.hpp"
#include <memory>
#include <optional>
#include <string_view>

namespace forzero {
struct VenueLedger;
class BusRide;
class VenueSession;
enum class VenueAction;

// Phone owns the WHUT journal, separate from free ride, even across map changes.
// A page is a snapshot. Commands apply only to the current page and story day.
class Phone {
public:
    Phone();
    ~Phone();
    Phone(Phone&&) noexcept;
    Phone& operator=(Phone&&) noexcept;
    bool load(const std::string& path);
    bool save(const std::string& path) const;
    void open(bool story = false);
    bool home() const;
    bool dialogue() const;
    bool story_home() const;
    JourneyPage page(std::string_view map, double speed, double travel) const;
    // Empty refreshes the page. Other commands belong to the app shell.
    std::string select(std::string_view id);
    std::string back();
    // True requests a story dialogue. dt is simulation time including bus skips.
    bool step(double dt, Vec3 pos, double heading, double speed, double travel,
              bool bus = false, double road_speed = 0);
    void suspend();
    bool active() const;
    bool rain() const;
    int minute() const;
    double exact_minute() const;
    double spending_total() const;
    int unread() const;
    std::optional<Vec3> target() const;
    std::optional<Vec3> preview() const;
    std::string hint() const;
    std::string alert(bool include_messages=true) const;
    Vec3 position() const;
    double heading() const;
    void track_bus(const BusRide& bus);
    bool resume_bus(BusRide& bus);
    void skip_bus(double dt);
private:
    friend class VenueSession;
    const VenueLedger* active_ledger() const;
    VenueLedger* mutable_ledger();
    double* mutable_minute();
    bool apply_venue_action(VenueAction action);
    struct Impl;
    std::unique_ptr<Impl> state_;
};
} // namespace forzero
