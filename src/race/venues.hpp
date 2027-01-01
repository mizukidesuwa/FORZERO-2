#pragma once

#include "core/json.hpp"
#include "core/math.hpp"
#include "race/journey_page.hpp"

#include <span>
#include <string_view>
#include <unordered_map>

namespace forzero {
class Phone;
class MapWorldQuery;

struct VenueItem {
    std::string_view id, name, reply;
    double price;
    int minutes;
    unsigned periods;
};

struct Venue {
    std::string_view campus, id, name, category, district, summary;
    double x, z, radius;
    std::span<const VenueItem> items;
    bool arcade;
};
std::span<const Venue> map_venues(std::string_view campus);
const Venue* nearby_venue(const MapWorldQuery& world, Vec3 pos, double speed);
std::string venue_amount(std::string_view campus, double price);

struct VenuePurchase {
    std::string venue_id, venue_name, item_id, item_name;
    double price, minute;
};

struct VenueLedger {
    std::vector<VenuePurchase> purchases;
    double total() const;
    std::string summary(std::string_view campus = "whut") const;
    JsonValue json() const;
    void load(const JsonValue& data);
};

enum class VenueAction { Stay, Close, Library, Sleep, ArcadeFinished };

struct VenueOutcome {
    VenueAction action = VenueAction::Stay;
    bool purchased = false;
    bool open_dialogue = false;
    bool story_dirty = false;
};

// One session per player. Free rides keep separate, in-memory tabs per map.
// Story-mode clock progression, diary settlement, and venue action routing are
// coordinated directly with Phone via the Phone overloads below.
class VenueSession {
public:
    JourneyPage places(std::string_view campus, Vec3 pos, bool can_navigate,
                       const VenueLedger* story = nullptr) const;
    JourneyPage places(std::string_view campus, Vec3 pos, bool can_navigate,
                       const Phone& phone) const;
    std::size_t count(std::string_view campus, const VenueLedger* story = nullptr) const;
    std::size_t count(std::string_view campus, const Phone& phone) const;
    std::string prompt(const MapWorldQuery& world, Vec3 pos, double speed) const;
    bool enter(const MapWorldQuery& world, Vec3 pos, double speed);
    void play_arcade(bool replay);
    std::string_view id() const { return active ? active->id : std::string_view{}; }
    JourneyPage page(double minute, const VenueLedger* story = nullptr) const;
    JourneyPage page(const Phone& phone, double free_minute = 0) const;
    VenueAction choose(std::string_view row_id, double& minute, VenueLedger* story = nullptr);
    VenueOutcome choose(std::string_view row_id, Phone& phone, double free_minute = 0);
    VenueAction tick(double dt, double& minute, VenueLedger* story = nullptr);
    VenueOutcome tick(double dt, Phone& phone, double free_minute = 0);
    VenueOutcome leave(Phone& phone);
    void close();

    double arcade_time() const { return elapsed; }
    double arcade_progress() const;
    bool arcade_replay() const { return replay; }
private:
    const VenueLedger& ledger(std::string_view campus, const VenueLedger* story) const;
    void purchase(const VenueItem& item, double& minute, VenueLedger* story);
    std::unordered_map<std::string_view, VenueLedger> free_tabs;
    const Venue* active = nullptr;
    std::string note;
    bool next_take = false, replay = false, paused = false;
    double elapsed = 0;
};

} // namespace forzero
