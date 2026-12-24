#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <map>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace forzero::career {

// Separate reproducible streams for authors. Preserve unsigned 32-bit wrap.
struct Random {
    uint32_t key;
    double operator()() {
        key = key * 1664525u + 1013904223u;
        return key / 4294967296.;
    }
    static Random stream(uint32_t seed, unsigned epoch, unsigned stream, unsigned bucket = 0) {
        uint32_t k = seed ^ ((epoch + 1u) * 0x9e3779b9u) ^ ((stream + 1u) * 0x85ebca6bu) ^ bucket;
        k = (k ^ (k >> 16)) * 0x7feb352du;
        return {k ^ (k >> 15)};
    }
};
// A timeline has one unit chosen by its owner. Absolute deadlines are exclusive.
// Responses record intent. Outcomes record what actually happened independently.
enum class Phase { Info, Pending, Accepted, Declined, Expired };
enum class Outcome { None, Completed, Failed, Cancelled };
using Facts = std::map<std::string, std::string, std::less<>>;

struct Event {
    std::string id;
    double at = 0, expires = 0;
    Phase status = Phase::Info;
    bool read = false;
    std::string reply = {}, scope = {};
    Outcome outcome = Outcome::None;
    bool pending() const { return status == Phase::Pending; }
    void expire() { if (pending()) status = Phase::Expired; }
};

struct Scheduled {
    Event event;
    Facts when = {}, effects = {};
};

class Timeline {
    double now_ = 0, carry_ = 0;
    std::vector<Scheduled> queue_;
    std::vector<Event> entries_;
    Facts facts_;
public:
    double now() const { return now_; }
    const auto& waiting() const { return queue_; }
    const auto& entries() const { return entries_; }
    const auto& facts() const { return facts_; }
    bool matches(const Facts& conditions) const {
        for (const auto& [key,value] : conditions) {
            auto it = facts_.find(key);
            if (it == facts_.end() || it->second != value) return false;
        }
        return true;
    }
    void apply(const Facts& changes) {
        for (const auto& [key,value] : changes) facts_[key] = value;
    }
    const Event* find(std::string_view id) const {
        for (const auto& e : entries_) if (e.id == id) return &e;
        return nullptr;
    }
    Event* find(std::string_view id) {
        return const_cast<Event*>(static_cast<const Timeline&>(*this).find(id));
    }
    bool known(std::string_view id) const {
        return find(id) || std::any_of(queue_.begin(),queue_.end(),[&](const auto& q){return q.event.id == id;});
    }
    void forget(std::string_view id) {
        std::erase_if(entries_,[&](const auto& e){return e.id == id;});
        std::erase_if(queue_,[&](const auto& q){return q.event.id == id;});
    }
    void close_scope(std::string_view scope) {
        for (auto& e : entries_) if (e.scope == scope) e.expire();
        std::erase_if(queue_,[&](const auto& q){return q.event.scope == scope;});
    }
    // Restore snapshots without replaying effects.
    void restore(Event e) {
        if (known(e.id) || e.id.empty() || !std::isfinite(e.at) || e.at < 0 ||
            !std::isfinite(e.expires) || e.expires < 0)
            throw std::runtime_error("Invalid career event");
        if (e.expires && e.expires <= now_) e.expire();
        entries_.push_back(std::move(e));
    }
    // Chronological order, with declaration order as a stable tie breaker.
    // A jump visits each scheduled instant, not just the final clock reading.
    bool advance(double to) {
        if (!std::isfinite(to) || to < now_) throw std::runtime_error("Invalid career time");
        if (to!=now_) carry_=0;
        now_ = to;
        bool posted = false;
        while (!queue_.empty() && queue_.front().event.at <= now_) {
            auto row = std::move(queue_.front());
            queue_.erase(queue_.begin());
            if (!matches(row.when)) continue;
            apply(row.effects);
            restore(std::move(row.event));
            posted = true;
        }
        for (auto& e : entries_) if (e.expires && e.expires <= now_) e.expire();
        return posted;
    }
    // Keep fractional fixed steps from drifting across exact authored deadlines.
    bool tick(double dt) {
        if (!(dt>=0) || !std::isfinite(dt)) throw std::runtime_error("Invalid career step");
        if (!dt) return false;
        const double increment=dt-carry_;
        const double end=now_+increment;
        const double error=(end-now_)-increment;
        bool posted=advance(end);
        carry_=error;
        return posted;
    }
    bool schedule(Event e, Facts when = {}, Facts effects = {}) {
        if (known(e.id)) return false;
        if (!std::isfinite(e.at) || e.at < 0 || !std::isfinite(e.expires) || e.expires < 0)
            throw std::runtime_error("Invalid event deadline");
        auto it = std::upper_bound(queue_.begin(),queue_.end(),e.at,
            [](double t,const Scheduled& row){return t < row.event.at;});
        queue_.insert(it,{std::move(e),std::move(when),std::move(effects)});
        return advance(now_);
    }
    bool respond(std::string_view id, std::string choice, bool decline) {
        auto e = find(id);
        if (!e || !e->pending() || choice.empty()) return false;
        e->status = decline ? Phase::Declined : Phase::Accepted;
        e->read = true;
        e->reply = std::move(choice);
        return true;
    }
    bool finish(std::string_view id, Outcome result) {
        auto e = find(id);
        if (!e || result == Outcome::None || e->outcome != Outcome::None) return false;
        e->expire();
        e->outcome = result;
        return true;
    }
    template<class Predicate> void expire_if(Predicate invalid) {
        for (auto& e : entries_) if (e.pending() && invalid(e)) e.expire();
    }
    template<class Predicate> void mark_read(Predicate matches) {
        for (auto& e : entries_) if (matches(e)) e.read = true;
    }
    int unread() const {
        return int(std::count_if(entries_.begin(),entries_.end(),[](const auto& e){return !e.read;}));
    }
};

// A short interruption, boarding or switching targets clears prior dwell credit.
struct Arrival {
    std::string target;
    double held = 0, carry = 0;
    void reset() { target.clear(); held = carry = 0; }
    bool observe(std::string_view id, bool inside, double speed, double dt,
                 double duration = .65, double max_speed = 1.15) {
        if (id.empty() || !inside || !(std::abs(speed) <= max_speed) || !(dt >= 0)) {
            reset();
            return false;
        }
        if (target != id) { reset(); target = id; }
        const double delta=dt-carry;
        const double end=held+delta;
        carry=(end-held)-delta;
        held=end;
        return held >= duration;
    }
};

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
