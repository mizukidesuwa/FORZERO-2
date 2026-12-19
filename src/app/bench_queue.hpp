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
    struct Entry { BikeParts parts; DrivingTuning tuning; BikeBenchResult result; };
    std::deque<Entry> cache;
    std::future<Entry> work;
public:
    std::optional<BikeBenchResult> get(const SimParams& params,const BikeParts& parts,const DrivingTuning& t) {
        if (work.valid() && work.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
            cache.push_back(work.get());
            if (cache.size()>48) cache.pop_front();
        }
        for (const auto& entry:cache)
            if (entry.parts==parts && entry.tuning==t) return entry.result;
        if (!work.valid()) {
            work=std::async(std::launch::async,[&params,parts,t] {
                return Entry{parts,t,run_bike_bench(params,parts,t)};
            });
        }
        return {};
    }
};
}
