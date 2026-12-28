#pragma once
#include "app/journey.hpp"
#include "app/verify_ride_ui.hpp"
#include "render/gpu_renderer.hpp"
#include "world/map_manager.hpp"
#include <chrono>
#include <iomanip>
#include <iostream>

namespace forzero {

void prepare_phone_fixture(Phone& phone,const std::string& dir,const Rider& rider);

// The two fixtures use the normal client loop and isolated profiles. Keep
// per-frame records in memory until the last swap, including warm-up frames.
struct PerformanceCheck : RideUiCheck {
    using Clock=std::chrono::steady_clock;
    struct Frame {
        int frame,tick;
        double interval,work,x,z;
        const char* event;
        FrameGpuStats gpu;
        double input_submit_ms;
    };
    bool trace=false;
    const char* event="ride";
    std::vector<Frame> frames;

    void record(int frame,int tick,double interval,double work,const Rider& rider,const FrameGpuStats& gpu,
                double input_submit_ms) {
        frames.push_back({frame,tick,interval,work,rider.position.x,rider.position.z,event,gpu,input_submit_ms});
    }
    void report() const {
        if(frames.empty()) return;
        std::cout<<"[FIELDS] frame,tick,interval,work,x,z,event,glyphs,font_bytes,font_wait,swap,field,shadow,"
                    "reflection,field_draws,field_tris,main_draws,main_tris,shadow_draws,shadow_tris,sign_draws,"
                    "sign_tris,gate_bytes,props,indirect_ms,shadow_ms,prop_grown_buffers,gates_reused,"
                    "transfer_bytes,history_bytes,history_reused,"
                    "scene_pre_wet_ms,ssao_ms,ssao_raw_ms,ssao_blur_ms,reflect_ms,reflected_sign_faces,reflect_draws,reflect_tris,input_submit_ms\n"<<std::fixed<<std::setprecision(5);
        for(const auto& f:frames) {
            const auto& s=f.gpu;
            std::cout<<"[FRAME] "<<f.frame<<','<<f.tick<<','<<f.interval<<','<<f.work<<','<<f.x<<','<<f.z
                <<','<<f.event<<','<<s.glyphs<<','<<s.font_bytes<<','<<s.font_wait_ms<<','<<s.swapchain_wait_ms
                <<','<<s.field_refresh<<','<<s.shadow_refresh<<','<<s.reflect_refreshed
                <<','<<s.field_draws<<','<<s.field_tris<<','<<s.draw_calls_main<<','<<s.tris_main
                <<','<<s.draw_calls_shadow<<','<<s.tris_shadow<<','<<s.sign_draws<<','<<s.sign_tris
                <<','<<s.gate_bytes<<','<<s.prop_instances_drawn<<','<<s.indirect_ms<<','<<s.shadow_ms
                <<','<<s.prop_grown_buffers<<','<<s.gates_reused
                <<','<<s.transfer_bytes<<','<<s.history_bytes<<','<<s.history_reused
                <<','<<s.scene_pre_wet_ms<<','<<s.ssao_ms<<','<<s.ssao_raw_ms<<','<<s.ssao_blur_ms
                <<','<<s.reflect_ms<<','<<s.reflected_sign_faces<<','<<s.reflect_draws<<','<<s.reflect_tris<<','<<f.input_submit_ms<<'\n';
        }
    }
    void advance(const RideNavigation& nav,const Journey& j,int w,int h,int frame,const std::string& dir) {
        capture.clear();
        event=frame<120?"warmup":frame<280?"idle":"avenue";
        auto expect=[&](bool ok) {
            if (!ok) throw std::runtime_error("Phone performance fixture failed at frame "+std::to_string(frame)+
                                             " "+j.view.page.title+" "+std::to_string(j.phone.unread())+" unread");
        };
        auto shot=[&](const char* name) {
            event=name;
            if(!dir.empty()) capture=(std::filesystem::path(dir)/(std::string(name)+".bmp")).string();
        };
        const auto& page=j.view.page;
        switch(frame) {
        case 140: case 210:
            expect(!j.open()); key(SDL_SCANCODE_I);
            shot(frame==140?"home":"home_again"); break;
        case 155: case 225: {
            expect(j.phone.home());
            const auto& rows=page.rows;
            const auto row=std::find_if(rows.begin(),rows.end(),[](const auto& r){return r.id=="messages";});
            expect(row!=rows.end());
            click(nav,UiAction::JourneyPick,true,w,h,int(row-rows.begin()));
            shot(frame==155?"messages":"messages_again"); break;
        }
        case 156: case 226: expect(page.phone.app==HandsetContent::Inbox); break;
        case 170: case 240: key(SDL_SCANCODE_ESCAPE); event="back"; break;
        case 180: case 250: expect(j.phone.home()); key(SDL_SCANCODE_ESCAPE); event="close"; break;
        case 280: expect(!j.open()); key(SDL_SCANCODE_W,true); break;
        case 500: case 720: case 960: case 1200: case 1440: case 1680:
            if(!dir.empty()) capture=(std::filesystem::path(dir)/("avenue-"+std::to_string(frame)+".bmp")).string();
            break;
        case 1800:
            std::cout<<"[AVENUE] travel="<<frames.back().z-frames.front().z<<"\n";
            expect(!j.open() && std::count_if(frames.begin(),frames.end(),[](const auto& f){
                return f.frame>280 && f.gpu.field_refresh;
            })>=2);
            passed=true; break;
        }
    }

    int hop=0,next=90;
    bool pending=false,committed=false;
    Clock::time_point start;
    double ctrl=0,release=0,worker=0,upload=0,assets_ms=0,profile_ms=0;
    std::string target;
    ProcessMemoryStats before;
    MapUploadStats gpu;
    struct Load {
        double io,world,decode,check,chunks,grid,extras;
        std::size_t file,world_file,vertices,indices;
    } load{};

    double elapsed() const { return std::chrono::duration<double,std::milli>(Clock::now()-start).count(); }
    template<class Request>
    void maps(int frame,int loops,const GpuRenderer& renderer,const std::string& current,Request&& request) {
        if (pending) {
            event="loading";
            if(elapsed()>20000) {
                std::cerr<<"[TIMEOUT] frame="<<frame<<" commit="<<committed<<" elapsed="<<elapsed()
                    <<" ready="<<worker<<" release="<<release<<" ctrl="<<ctrl<<" current="<<current
                    <<" tick="<<(frames.empty()?0:frames.back().tick)<<'\n';
                throw std::runtime_error("Timed out loading "+target);
            }
            if(committed) {
                if(current!=target) throw std::runtime_error("Wrong map after commit");
                key(SDL_SCANCODE_W,true);
                event="commit";
            }
            return;
        }
        event="settle";
        if (frame<next) return;
        if (hop==loops*2) { passed=true; return; }
        target=hop%2?"bloomsbury":"yuehai";
        if(current!=(hop%2?"yuehai":"bloomsbury")) throw std::runtime_error("Unexpected map before switch");
        before=query_process_memory(renderer.device_name());
        gpu={};
        profile_ms=0;
        event="request";
        pending=true;
        start=Clock::now();
        request(target);
    }
    void ready(const LoadedMapBundle& b) {
        worker=elapsed();
        const auto& m=b.mesh;
        load={b.read_ms,b.world_ms,b.decode_ms,m.check_ms,m.chunks_ms,b.grid_ms,b.extras_ms,
              m.file_bytes,b.world->file_bytes(),0,0};
        for (const auto& sm:m.submeshes) {
            load.vertices+=sm.vertices.size()*sizeof(float)+sm.view.vertices.size()+sm.view.attributes.size();
            load.indices+=sm.indices.size()*sizeof(std::uint32_t)+sm.view.indices.size();
        }
    }
    void swapped(double upload_ms) {
        release=elapsed();
        upload=upload_ms;
        committed=true;
        ctrl=0;
    }
    void visible(int frame,const GpuRenderer& renderer) {
        if(!committed || ctrl==0) return;
        const auto first=elapsed();
        const auto after=query_process_memory(renderer.device_name());
        const auto& m=gpu.overlap;
        std::cout<<"[HOP] map="<<target<<" visit="<<(hop/2+1)<<" frame="<<frame<<std::fixed<<std::setprecision(3)
            <<" ready="<<worker<<" assets="<<assets_ms<<" read="<<load.io<<" world="<<load.world<<" decode="<<load.decode
            <<" mesh_crc="<<load.check<<" chunks="<<load.chunks<<" grid="<<load.grid<<" extras="<<load.extras
            <<" upload="<<upload<<" textures="<<gpu.textures_ms<<" finish="<<gpu.finish_ms<<" retire="<<gpu.retire_ms
            <<" upload_blocks="<<gpu.upload_blocks<<" page_bytes="<<gpu.page_bytes<<" moved_bytes="<<gpu.moved_bytes
            <<" last_upload="<<gpu.last_upload_ms
            <<" upload_frames="<<gpu.upload_frames<<" upload_active="<<gpu.active_ms
            <<" old_released="<<release<<" profile="<<profile_ms<<" ctrl="<<ctrl<<" first_submit="<<first
            <<" mesh_file="<<load.file<<" world_file="<<load.world_file<<" vertices="<<load.vertices
            <<" indices="<<load.indices<<" old_static="<<gpu.old_bytes<<" staging="<<gpu.staging_bytes
            <<" new_static="<<renderer.gpu_static_mesh_bytes()<<" geometry="<<gpu.geometry_bytes
            <<" signs="<<gpu.signs_bytes<<" cover="<<gpu.cover_bytes
            <<" before_priv="<<before.private_mb<<" before_ws="<<before.working_set_mb
            <<" overlap_priv="<<m.private_mb<<" overlap_ws="<<m.working_set_mb
            <<" after_priv="<<after.private_mb<<" after_ws="<<after.working_set_mb
            <<" peak_commit="<<after.peak_commit_mb<<" peak_ws="<<after.peak_working_set_mb
            <<" local_before="<<before.gpu_local_mb<<" nonlocal_before="<<before.gpu_nonlocal_mb
            <<" local_overlap="<<m.gpu_local_mb<<" nonlocal_overlap="<<m.gpu_nonlocal_mb
            <<" local_after="<<after.gpu_local_mb<<" nonlocal_after="<<after.gpu_nonlocal_mb<<'\n';
        key(SDL_SCANCODE_W);
        next=frame+90;
        pending=committed=false;
        ++hop;
    }
};
} // namespace forzero
