#pragma once
#include "sim/bike_bench.hpp"
#include <chrono>
#include <future>
#include <optional>
#include <deque>

namespace forzero {
// Keep only one test in flight. Scrubbing through options cannot enqueue a
// backlog. A result always belongs to its full input, never to a UI row.
class BenchQueue {
    struct Entry { VehicleId vehicle; BikeParts parts; DrivingTuning tuning; BikeBenchResult result; };
    std::deque<Entry> cache;
    std::future<Entry> work;
public:
    std::optional<BikeBenchResult> get(const SimParams& params,VehicleId vehicle,const BikeParts& parts,const DrivingTuning& t) {
        if (work.valid() && work.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
            cache.push_back(work.get());
            if (cache.size()>48) cache.pop_front();
        }
        for (const auto& entry:cache)
            if (entry.vehicle==vehicle && entry.parts==parts && entry.tuning==t) return entry.result;
        if (!work.valid()) {
            work=std::async(std::launch::async,[&params,vehicle,parts,t] {
                return Entry{vehicle,parts,t,run_vehicle_bench(params,vehicle,parts,t)};
            });
        }
        return {};
    }
};
}
