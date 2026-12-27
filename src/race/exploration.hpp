#pragma once

#include "race/activities.hpp"
#include "race/speed_challenge.hpp"

namespace forzero {
struct MapDescriptor;
std::string exploration_identity(const std::string& id,const std::string& revision);
std::string exploration_identity(const MapDescriptor& map);
std::string exploration_percent(int found,int total);

// One map's prepared geometry and transient exploration state. Discovery
// records themselves live in ActivityProgress and survive a map switch.
class Exploration {
public:
    struct Section {
        std::string id, name;
        segments::Features features;
        std::vector<RouteGate> gates;
        std::string course_id; // Only when sampled from a specific course.
    };
    void prepare(MapWorldQuery&, const WorkshopNetwork*, const std::vector<OfficialCourse>&);
    // Preview only. Uses the same directed stations without touching progress.
    static bool follows(MapWorldQuery&, const CustomRoute&, const Section&);
    void disable(segments::Status status) { *this = {}; status_ = status; }
    segments::Status status() const { return status_; }
    const auto& sections() const { return sections_; }
    const std::string& record_key() const { return key_; }
    bool discovered(const ActivityProgress& p,const Section& section) const {
        const auto it=p.discovered.find(key_);
        return it!=p.discovered.end() && it->second.contains(section.id);
    }
    int found(const ActivityProgress& p) const {
        if(!p.discovered.contains(key_)) return 0;
        return int(std::count_if(sections_.begin(),sections_.end(),[&](const auto& s){return discovered(p,s);}));
    }
    void reset() { active_.clear(); }
    // More than one directed segment can end on the same physics step.
    struct Discovery {
        const Section* last = nullptr;
        int added = 0;
        // Navigation observes the very same traversal, including repeats.
        // Zero until entry, gates.size() on the one step that crosses the exit.
        std::size_t next = 0;
        bool first_visit = false;
    };
    Discovery step(Vec3 from, Vec3 to, std::uint64_t tick, ActivityProgress&, const Section* watched=nullptr);
    std::string collection(const ActivityProgress&) const;
    std::string awards(const ActivityProgress&) const;
private:
    struct Active { std::size_t index, next; };
    segments::Status status_ = segments::Status::Missing;
    std::string map_, key_;
    std::vector<Section> sections_;
    std::unordered_map<std::uint64_t, std::vector<std::size_t>> entrances_;
    std::vector<Active> active_;
    std::uint64_t expected_{};
    Vec3 previous_{};
};
} // namespace forzero
