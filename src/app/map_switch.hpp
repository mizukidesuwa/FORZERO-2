#pragma once
#include "app/race_prep.hpp"
#include "render/gpu_renderer.hpp"
#include "world/bus_ride.hpp"
#include "world/traffic.hpp"
#include "world/map_manager.hpp"
#include <chrono>

namespace forzero {

// One request owns the in-flight resources. Its worker never changes the
// active rider or scene. A failed/cancelled request drops this whole object.
struct RideMapSwitch final : MapPreparation {
    using Clock=std::chrono::steady_clock;

    explicit RideMapSwitch(GpuRenderer& renderer,bool traffic_pack,bool measure=false,bool inject_failure=false)
        : renderer(renderer),traffic_pack(traffic_pack),measure(measure),inject_failure(inject_failure) {}

    static TrafficSystem load_traffic(const MapWorldQuery& map,bool traffic_pack) {
        TrafficSystem result;
        if(traffic_pack && std::filesystem::is_regular_file("assets/traffic/"+map.campus()+".json"))
            result.load("assets/traffic",map.campus());
        return result;
    }

    void prepare(LoadedMapBundle& map,const std::atomic_bool& cancel) override {
        const auto before=Clock::now();
        assets_ms=std::chrono::duration<double,std::milli>(before-start).count();
        if(cancel.load(std::memory_order_relaxed)) return;
        prep.set_map(*map.world);
        if(cancel.load(std::memory_order_relaxed)) return;
        traffic=load_traffic(*map.world,traffic_pack);
        bus.reset(*map.world);
    }

    bool advance(LoadedMapBundle& map) override {
        const auto before=Clock::now();
        if(!staged) {
            upload_start=before;
            staged=renderer.stage_map(map.mesh,&map.props,&map.signs,measure?&stats:nullptr,inject_failure);
        }
        const bool done=staged->advance(measure?&stats:nullptr);
        const auto now=Clock::now();
        stats.active_ms+=std::chrono::duration<double,std::milli>(now-before).count();
        upload_ms=std::chrono::duration<double,std::milli>(now-upload_start).count();
        return done;
    }

    void install(LoadedMapBundle& map) {
        renderer.install_map(std::move(staged),map.mesh,map.light,measure?&stats:nullptr);
    }

    RacePrep prep;
    TrafficSystem traffic;
    BusRide bus;
    MapUploadStats stats;
    double assets_ms=0,upload_ms=0;
private:
    const Clock::time_point start=Clock::now();
    Clock::time_point upload_start;
    GpuRenderer& renderer;
    const bool traffic_pack,measure,inject_failure;
    std::unique_ptr<GpuRenderer::StagedMap> staged;
};

} // namespace forzero
