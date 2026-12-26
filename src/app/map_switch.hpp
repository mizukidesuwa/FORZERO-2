#pragma once
#include "app/race_prep.hpp"
#include "render/gpu_renderer.hpp"
#include "render/mesh_upload.hpp"
#include "world/bus_ride.hpp"
#include "world/map_traffic.hpp"
#include "world/map_manager.hpp"
#include <chrono>

namespace forzero {

// One request owns the in-flight resources. Its worker never changes the
// active rider or scene. A failed/cancelled request drops this whole object.
struct RideMapSwitch final : MapPreparation {
    using Clock=std::chrono::steady_clock;

    explicit RideMapSwitch(GpuRenderer& renderer,bool traffic_pack,bool measure=false,bool inject_failure=false)
        : renderer(renderer),traffic_pack(traffic_pack),measure(measure),inject_failure(inject_failure) {}

    void prepare(LoadedMapBundle& map,const std::atomic_bool& cancel) override {
        const auto before=Clock::now();
        assets_ms=std::chrono::duration<double,std::milli>(before-start).count();
        if(cancel.load(std::memory_order_relaxed)) return;
        page_bytes=MeshUpload::map_page_bytes(map.mesh,map.props,map.signs);
        prep.set_map(*map.world,std::move(previous));
        if(cancel.load(std::memory_order_relaxed)) return;
        traffic=ride_traffic(map.desc,*map.world,traffic_pack);
        bus.reset(*map.world);
    }

    bool advance(LoadedMapBundle& map) override {
        const auto before=Clock::now();
        if(!staged) {
            upload_start=before;
            staged=renderer.stage_map(map.mesh,&map.props,&map.signs,measure?&stats:nullptr,inject_failure,page_bytes);
        }
        const bool done=staged->advance(measure?&stats:nullptr);
        const auto now=Clock::now();
        stats.active_ms+=std::chrono::duration<double,std::milli>(now-before).count();
        upload_ms=std::chrono::duration<double,std::milli>(now-upload_start).count();
        if(done) stats.last_upload_ms=std::chrono::duration<double,std::milli>(now-before).count();
        return done;
    }

    void install(LoadedMapBundle& map) {
        renderer.install_map(std::move(staged),map.mesh,map.light,measure?&stats:nullptr);
    }

    WorkshopCache previous;
    RacePrep prep;
    TrafficSystem traffic;
    BusRide bus;
    MapUploadStats stats;
    double assets_ms=0,upload_ms=0;
private:
    const Clock::time_point start=Clock::now();
    Clock::time_point upload_start;
    std::size_t page_bytes=MeshUpload::page_limit;
    GpuRenderer& renderer;
    const bool traffic_pack,measure,inject_failure;
    std::unique_ptr<GpuRenderer::StagedMap> staged;
};

} // namespace forzero
