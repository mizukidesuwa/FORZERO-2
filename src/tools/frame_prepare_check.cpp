#include "race/official_courses.hpp"
#include "render/gate_mesh.hpp"
#include "render/scene_depth.h"
#include "render/ssao_kernel.h"
#include "render/hud_overlay.hpp"
#include "render/mesh_pack.hpp"
#include "render/street_markers.hpp"
#include "render/traffic.hpp"
#include "world/map_library.hpp"
#include "world/map_traffic.hpp"
#include "world/traffic_flow.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <new>

// Count ordinary C++ heap allocations only while the timed work is running.
namespace allocation_probe {
thread_local bool enabled=false;
thread_local std::size_t count=0;
}
void* operator new(std::size_t bytes) {
    if(auto* p=std::malloc(bytes?bytes:1)) {
        if(allocation_probe::enabled) ++allocation_probe::count;
        return p;
    }
    throw std::bad_alloc();
}
void* operator new[](std::size_t bytes) { return ::operator new(bytes); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p,std::size_t) noexcept { std::free(p); }
void operator delete[](void* p,std::size_t) noexcept { std::free(p); }

namespace {
using namespace forzero;
using Clock=std::chrono::steady_clock;
namespace fs=std::filesystem;

void require(bool ok,const char* message) {
    if(!ok) throw std::runtime_error(message);
}
// Use the same float matrix and reconstruction as the scene and its post passes.
// A wall and its trim must remain ordered when the camera is far from the origin.
void check_scene_projection() {
    // For nonnegative normal Z, height*n.z - radius*length(n.xy) is a
    // lower bound for each rotated tap. Verify the shader's entire envelope.
    require(ssao::radiusB > ssao::radiusA, "Invalid SSAO kernel radius interval");
    for (auto tap : ssao::kernel) {
        const double r=std::hypot(tap.x,tap.y);
        const double t=std::max(0.,(r-ssao::radiusA)/(ssao::radiusB-ssao::radiusA));
        require(t<=1. && tap.z>=ssao::heightA+t*(ssao::heightB-ssao::heightA),
                "SSAO kernel escaped near-plane bound");
    }
    for (double near_z : {.08,.2,.56}) {
        CameraFrame cam;
        cam.near_z=near_z;
        cam.far_z=4200.;
        cam.set_projection(1.1,16./9.);
        const auto depth=[&](float x,float z) {
            const auto& m=cam.vp.m;
            return (m[2]*x+m[10]*z+m[14])/(m[3]*x+m[11]*z+m[15]);
        };
        const float n=float(cam.near_z), f=float(cam.far_z);
        require(std::abs(depth(0,-n)-1.f)<1e-6f && std::abs(depth(0,-f))<1e-7f,
                "camera depth endpoints");
        require(std::abs(sceneDistance(0,n,f)-f)<.001f,"cleared depth must be sky");
        for (int i=0;i<40;++i) {
            cam.eye={-1300.+i*.11,3.,900.-i*.19};
            cam.target={cam.eye.x+.6,3.,cam.eye.z-.8};
            cam.view=mat4_look_at(cam.eye,cam.target);
            cam.set_projection(1.1,16./9.);
            const auto sample=[&](double d) {
                return depth(float(cam.eye.x+.6*d),float(cam.eye.z-.8*d));
            };
            for (double d : {1.,38.,220.,380.,1600.,4100.}) {
                const auto front=sample(d), back=sample(d+.028);
                require(front>back && back>0 && front<=1,"lost scene depth separation");
                require(std::abs(sceneDistance(front,n,f)-d)<.002,"post-process depth mismatch");
            }
        }
    }
}

template<class T>
bool exact(const std::vector<T>& a,const std::vector<T>& b) {
    return a.size()==b.size() && (a.empty() || std::memcmp(a.data(),b.data(),a.size()*sizeof(T))==0);
}

// Historical per-frame algorithm, kept here as the independent oracle.
std::vector<RoadArrow> reference_arrows(const CustomRoute& route,int next,Vec3 rider,MapWorldQuery& world,RoadArrowWork* work=nullptr) {
    const auto& line=route.preview;
    if(line.size()<2 || next<0 || size_t(next)>=route.gates.size()) return {};
    // Limit matching to the current leg at crossings. Preview covers one lap.
    const int stride=int(route.gates.size()-1)/std::max(1,route.laps);
    if(!stride) return {};
    const int leg=next ? (next-1)%stride+1 : 0;
    auto nearest=[&](Vec3 p,size_t begin,size_t end) {
        if(work) work->gate_samples+=end-begin+1;
        double best=1e30;
        size_t result=begin;
        for(size_t i=begin;i<=end;++i) {
            const double x=line[i].x-p.x,z=line[i].z-p.z,d=x*x+z*z;
            if(d<best) {best=d;result=i;}
        }
        return result;
    };
    const size_t last=line.size()-1;
    const size_t start=leg<=1?0:nearest(route.gates[next-1].pos,0,last);
    const size_t end=!leg?0:leg==stride?last:nearest(route.gates[next].pos,start,last);
    // Measure the window along the route, including the exit of an upcoming
    // bend. Project onto this leg only, even when another leg crosses it.
    constexpr double spacing=4, behind=6, ahead=112;
    double along=0, best=1e30, here=0;
    for(size_t i=1;i<=end;++i) {
        if(work) ++work->lengths;
        if(work && i>start) ++work->project_segments;
        const auto a=line[i-1],b=line[i];
        const double x=b.x-a.x,z=b.z-a.z,len=std::hypot(x,z);
        if(len<.001) continue;
        if(i>start) {
            const double rx=rider.x-a.x,rz=rider.z-a.z;
            const double t=std::clamp((rx*x+rz*z)/(len*len),0.,1.);
            const double d=(rx-t*x)*(rx-t*x)+(rz-t*z)*(rz-t*z);
            if(d<best) {best=d;here=along+t*len;}
        }
        along+=len;
    }
    if(start==end) here=along;
    std::vector<RoadArrow> out;
    // Anchor spacing to the course so the markings stay still as the bike moves.
    out.reserve(size_t((ahead+behind)/spacing)+1);
    // Move the fade in whole marks so the renderer can reuse the mesh.
    const double anchor=spacing*std::round(here/spacing);
    if(work) ++work->anchors;
    const double limit=anchor+ahead;
    double distance=0,mark=std::max(2.,anchor-behind);
    const bool raised=route.gates[next].rise>0 || (next && route.gates[next-1].rise>0);
    for(size_t i=1;i<=last && mark<=limit;++i) {
        if(work) ++work->lengths;
        const auto a=line[i-1],b=line[i];
        const double len=std::hypot(b.x-a.x,b.z-a.z);
        if(len<.001) continue;
        if(mark>=distance+len) {distance+=len;continue;}
        const double dx=(b.x-a.x)/len,dz=(b.z-a.z)/len;
        for(;mark<distance+len && mark<=limit;mark+=spacing) {
            const double x=a.x+dx*(mark-distance),z=a.z+dz*(mark-distance);
            if(std::hypot(x-rider.x,z-rider.z)>ahead+behind) return out;
            auto height=[&](double px,double pz) {
                if(raised) if(auto deck=world.course_deck_at(px,pz,{dx,0,dz})) return *deck;
                return world.ride_elevation(px,pz)+kRoadY;
            };
            const double slope=height(x+.5*dx,z+.5*dz)-height(x-.5*dx,z-.5*dz);
            const double cross=height(x-.5*dz,z+.5*dx)-height(x+.5*dz,z-.5*dx);
            if(work) ++work->height_marks;
            out.push_back({x,z,dx,dz,height(x,z)+.045,slope,cross,mark-anchor});
        }
        distance+=len;
    }
    return out;
}


struct RouteFrame { int next; Vec3 rider; };
std::vector<RouteFrame> route_frames(const CustomRoute& route,int samples) {
    const auto& line=route.preview;
    if(line.size()<2 || route.gates.size()<2) return {};
    const auto last=line.size()-1;
    const int stride=int(route.gates.size()-1)/std::max(1,route.laps);
    if(!stride) return {};
    auto nearest=[&](Vec3 p,size_t begin) {
        double best=1e30;
        size_t result=begin;
        for(size_t i=begin;i<=last;++i) {
            const double x=line[i].x-p.x,z=line[i].z-p.z,d=x*x+z*z;
            if(d<best) {best=d;result=i;}
        }
        return result;
    };
    std::vector<RouteFrame> frames;
    for(int next=0;next<int(route.gates.size());++next) {
        const int leg=next?(next-1)%stride+1:0;
        const size_t begin=leg<=1?0:nearest(route.gates[next-1].pos,0);
        const size_t end=!leg?0:leg==stride?last:nearest(route.gates[next].pos,begin);
        for(int j=0;j<samples;++j) {
            const double at=begin+(end-begin)*double(j)/std::max(1,samples-1);
            const size_t i=std::min(last,size_t(at));
            auto p=line[i];
            if(i<last) {
                const auto q=line[i+1];
                p.x+= (q.x-p.x)*(at-i);
                p.z+= (q.z-p.z)*(at-i);
            }
            frames.push_back({next,p});
        }
    }
    return frames;
}

void compare_arrows(RoadArrowCache& cache,const CustomRoute& route,std::uint64_t attempt,
                    RouteFrame input,MapWorldQuery& world) {
    auto before=reference_arrows(route,input.next,input.rider,world);
    const auto& after=cache.draw(route,attempt,input.next,input.rider,world);
    require(before==after,"route arrow geometry changed");
    std::vector<float> bv,av;
    std::vector<std::uint32_t> bi,ai;
    for(const auto& mark:before) append_road_arrow(mark,bv,bi);
    for(const auto& mark:after) append_road_arrow(mark,av,ai);
    require(exact(bv,av) && bi==ai,"route arrow mesh changed");
}

std::size_t check_route(const CustomRoute& route,MapWorldQuery& world) {
    RoadArrowCache cache;
    auto frames=route_frames(route,4);
    for(const auto& input:frames) {
        compare_arrows(cache,route,1,input,world);
        auto moved=input;
        moved.rider.x+=.13;
        moved.rider.z-=.09;
        compare_arrows(cache,route,1,moved,world);
    }
    if(!frames.empty()) {
        // Reuse the anchor while the rider leaves and re-enters the radial
        // cutoff, then rewind to an earlier leg.
        auto moved=frames[frames.size()/2];
        for(double z:{0.,118.,118.1,200.,0.}) {
            moved.rider.z=frames[frames.size()/2].rider.z+z;
            compare_arrows(cache,route,1,moved,world);
        }
        compare_arrows(cache,route,1,frames.front(),world);
    }
    compare_arrows(cache,route,1,{-1,{}},world);
    compare_arrows(cache,route,1,{int(route.gates.size()),{}},world);
    return frames.size()*2+(frames.empty()?2:8);
}

void check_replacement(MapWorldQuery& first,MapWorldQuery& second) {
    // Crossed legs, exact segment boundaries, zero and sub-millimetre segments,
    // changed bridge flags at the same anchor, repeat lap and route replacement.
    CustomRoute route;
    route.preview={{0,0,0},{0,0,0},{.0003,0,0},{42.0003,0,0},
                   {102.0003,0,40},{42.0003,0,-40},{0,0,0}};
    route.gates.resize(7);
    for(int i=0;i<7;++i) {
        route.gates[i].pos=route.preview[std::array{0,3,4,6,3,4,6}[i]];
        route.gates[i].rise=(i%2)?.8:0;
    }
    route.laps=2;
    RoadArrowCache cache;
    TimeTrialSession session;
    session.start_route(route,BudgetClass::Open,"day",{},0,false,true);
    const auto* address=&session.active_route();
    const auto attempt=session.attempt_serial();
    for(const auto& f:route_frames(route,120))
        compare_arrows(cache,session.active_route(),attempt,f,first);
    session.retry(BudgetClass::Open,"day",{},0);
    require(session.attempt_serial()!=attempt,"retry did not change generation");
    compare_arrows(cache,session.active_route(),session.attempt_serial(),{1,{30,0,20}},first);
    route.preview[3].z=20;
    route.gates[1].pos=route.preview[3];
    session.start_route(route,BudgetClass::Open,"day",{},0,false,true);
    require(address==&session.active_route(),"route replacement did not exercise same address");
    compare_arrows(cache,session.active_route(),session.attempt_serial(),{1,{30,0,20}},first);
    compare_arrows(cache,session.active_route(),session.attempt_serial(),{1,{30,0,20}},second);
    route.preview.clear();  // legacy manual route, no arrows supplied
    compare_arrows(cache,route,3,{1,{}},second);
    cache.invalidate();
    compare_arrows(cache,route,3,{0,{}},second);
}

bool same_traffic(const std::vector<TrafficDraw>& a,const std::vector<TrafficDraw>& b) {
    return a.size()==b.size() && std::equal(a.begin(),a.end(),b.begin(),[](const auto& p,const auto& q) {
        return p.part==q.part && p.mesh==q.mesh && p.opacity==q.opacity && p.brake==q.brake && p.paint==q.paint &&
               p.spoke_cos==q.spoke_cos && p.spoke_sin==q.spoke_sin &&
               std::memcmp(p.model.m.data(),q.model.m.data(),p.model.m.size()*sizeof(float))==0;
    });
}

void check_egrets() {
    StreetMarkers markers;
    const auto meshes=load_mesh_pack("assets/traffic/vehicles.fzms").submeshes.size();
    markers.load("assets/traffic/markers.json",meshes);
    const auto& birds=markers.egrets;
    require(!birds.circuits.empty(),"missing flight paths");
    std::vector<TrafficDraw> draws;
    draws.reserve(15*birds.circuits.size());
    for(const auto& path:birds.circuits) {
        MapWorldQuery world("assets/maps/"+path.campus+"/world.fzwq");
        require(world.map_revision()==path.revision,"bird placement belongs to an older map");
        CameraFrame camera;
        camera.eye=path.centre;
        SkySample sky;
        auto sample=[&](double time){
            draws.clear();
            birds.append(draws,path.campus,path.revision,camera,sky,time);
        };
        sample(.18);
        const auto initial=draws;
        require(initial.size()>=3,"incomplete flock");
        sample(7.25);
        require(!same_traffic(draws,initial),"stationary birds");
        sample(.18);
        require(same_traffic(draws,initial),"seeking changed bird poses");
        draws.clear();
        birds.append(draws,path.campus,"other map revision",camera,sky,.18);
        birds.append(draws,"other map",path.revision,camera,sky,.18);
        require(draws.empty(),"unrelated scene inherited bird poses");
        sky.rain=1;
        sample(.18);
        require(draws.empty(),"birds in a downpour");
        sky.rain=0;
        sky.minute=1220;
        sample(.18);
        require(draws.empty(),"birds at night");
        sky.minute=720;
        const double lap=2*kPi/std::abs(path.rate);
        bool gliding=false,beating=false;
        for(int i=0;i<600;++i) {
            sample(lap*i/600.);
            int visible=0;
            for(std::size_t j=0;j<draws.size();) {
                ++visible;
                const auto p=mat4_transform_point(draws[j].model,{});
                if(world.in_bounds(p.x,p.z)) {
                    require(p.y>world.ride_elevation(p.x,p.z)+3.5,"flight intersects terrain or riders");
                    require(!world.is_camera_blocked(p.x,p.z,1.,p.y-1.),"flight intersects structures");
                }
                if(draws[j].mesh==birds.model.glide) {
                    gliding=true;
                    ++j;
                    continue;
                }
                require(draws[j].mesh==birds.model.body && j+4<draws.size(),"missing bird body");
                beating=true;
                for(int side=0;side<2;++side) {
                    const auto& arm=draws[j+1+side*2];
                    const auto& hand=draws[j+2+side*2];
                    require(arm.mesh==birds.model.arm[side] && hand.mesh==birds.model.hand[side],"wrong wing");
                    const auto end=mat4_transform_point(arm.model,{0,0,(side?1.:-1.)*birds.model.wrist});
                    const auto start=mat4_transform_point(hand.model,{});
                    require(std::hypot(end.x-start.x,end.y-start.y,end.z-start.z)<.00005,"wing separated");
                }
                j+=5;
            }
            require(visible>=3,"bird disappeared over the circuit");
        }
        require(gliding && beating,"birds did not switch between flapping and gliding");
        allocation_probe::count=0;
        allocation_probe::enabled=true;
        for(int i=0;i<600;++i) sample(lap*i/600.);
        allocation_probe::enabled=false;
        require(allocation_probe::count==0,"sampling allocates in a reserved buffer");
    }
    std::cout<<"[PASS] bird poses, clearance and playback, circuits="<<birds.circuits.size()<<"\n";
}

struct StreetFrame { CameraFrame camera; Rider rider; double time; };
StreetFrame street_frame(MapWorldQuery& world,Vec3 point,double heading,double time) {
    StreetFrame f;
    f.rider.position={point.x,world.ride_elevation(point.x,point.z)+kRoadY,point.z};
    f.rider.heading=heading;
    f.rider.speed=8;
    f.time=time;
    const double x=std::cos(heading),z=std::sin(heading);
    auto& camera=f.camera;
    camera.eye={point.x-8*x,f.rider.position.y+2,point.z-8*z};
    camera.target={point.x+8*x,f.rider.position.y,point.z+8*z};
    camera.back={-x,0,-z};
    camera.near_z=.2;
    camera.far_z=400;
    camera.view=mat4_look_at(camera.eye,camera.target);
    camera.set_projection(1.1,1.78);
    camera.initialized=true;
    return f;
}

std::vector<StreetFrame> street_frames(MapWorldQuery& world,const TrafficSystem& traffic) {
    std::vector<StreetFrame> frames;
    for(const auto& spawn:world.spawns())
        for(int i=0;i<20;++i)
            frames.push_back(street_frame(world,{spawn.x,0,spawn.z},spawn.heading+i*.47,i*31.37-2));
    // Inspect actual actor positions, including invisible returns, reversed
    // trips, work sites and shuttle overlap, rather than only spawn viewpoints.
    for(const auto& a:traffic.actors()) {
        const double time=40+a.index*.61;
        if(auto p=traffic_position(a,time)) {
            frames.push_back(street_frame(world,p->point,std::atan2(p->forward.z,p->forward.x),time));
        }
    }
    return frames;
}

void compare_traffic(MapWorldQuery& world,const TrafficSystem& traffic,
                     const std::vector<StreetFrame>& frames,TrafficDrawWork& before,TrafficDrawWork& after) {
    for(const auto& f:frames) {
        // Vary hint state and exclude a shuttle at nearby positions.
        const bool hints=int(f.time*2)%2==0;
        const auto* shuttle=int(f.time*3)%5==0?&f.rider.position:nullptr;
        auto a=prepare_traffic(traffic,f.time,world,f.camera,f.rider,hints,shuttle,3,10000,&before,11000);
        auto b=prepare_traffic(traffic,f.time,world,f.camera,f.rider,hints,shuttle,3,10000,&after,11000);
        require(same_traffic(a,b),"traffic drawing order or transform changed");
        require(before.cue_visible==after.cue_visible && (hints || !after.cue_visible),
                "oncoming marker visibility mismatch");
    }
}

void check_response(MapWorldQuery& world,const TrafficSystem& traffic) {
    // A vehicle may be knocked well outside its route block. Replaying this
    // response at its recorded location must bypass the spatial shortlist.
    const auto it=std::find_if(traffic.actors().begin(),traffic.actors().end(),[](const auto& a) {
        if(!a.responses || a.role!=TrafficActor::None || a.barrier) return false;
        const auto pose=traffic_position(a,100);
        return pose && pose->opacity>0;
    });
    if(it==traffic.actors().end()) return;
    const auto& actor=*it;
    const auto original=traffic_position(actor,100).value();
    auto data=actor.responses;
    const bool affected=data->affected[actor.index];
    auto samples=data->samples;
    data->affected[actor.index]=true;
    data->samples={{12000,actor.index,900,900,.3,0,0}};
    const auto pose=traffic_position(actor,100).value();
    auto f=street_frame(world,pose.point,0,100);
    f.camera.initialized=false;
    TrafficDrawWork before{0,0,true},after;
    auto a=prepare_traffic(traffic,100,world,f.camera,f.rider,false,nullptr,0,10000,&before);
    auto b=prepare_traffic(traffic,100,world,f.camera,f.rider,false,nullptr,0,10000,&after);
    require(same_traffic(a,b),"displaced historical vehicle culled");
    require(std::any_of(b.begin(),b.end(),[&](const TrafficDraw& d) {
        const auto origin=mat4_transform_point(d.model,{});
        return d.part.key.domain==TrafficVehicle && d.part.key.generation==traffic.generation() &&
               d.part.key.object==std::uint32_t(actor.index) &&
               std::hypot(origin.x-pose.point.x,origin.z-pose.point.z)<.002 &&
               std::hypot(origin.x-original.point.x,origin.z-original.point.z)>1000;
    }),"displaced historical vehicle missing");
    data->affected[actor.index]=affected;
    data->samples=std::move(samples);
}

std::size_t check_traffic(const std::string& id,MapWorldQuery& world,TrafficSystem& traffic,bool racing=false) {
    Rider r;
    if(!world.spawns().empty()) {
        const auto& p=world.spawns().front();
        r.position={p.x,world.ride_elevation(p.x,p.z)+kRoadY,p.z};
        r.heading=p.heading;
    }
    if(racing) traffic.reset_race(3,r.position,r.heading,"j4-check","forward:1:day:none",4951);
    else traffic.reset("rush",r.position,false,r.heading,"j4-check",3,4951,-1,"forward:1:day:none",0,1080);
    auto frames=street_frames(world,traffic);
    TrafficDrawWork before{0,0,true},after;
    compare_traffic(world,traffic,frames,before,after);
    require(before.poses==after.poses+after.outside,"traffic actor skipped twice");
    if(!racing) check_response(world,traffic);
    const auto actors=traffic.actors().size();
    std::cout<<"traffic "<<id<<(racing?" race":" free")<<" actors="<<traffic.actors().size()
             <<" frames="<<frames.size()<<" poses="<<before.poses<<"/"<<after.poses
             <<" rejected="<<after.outside<<"\n";
    traffic.reset("off",r.position,false);
    TrafficDrawWork off;
    require(prepare_traffic(traffic,0,world,CameraFrame{},r,false,nullptr,0,10000,&off).empty()
            && off.poses==0 && off.outside==0,"disabled traffic produced draws");
    return actors;
}

bool same_buttons(const std::vector<UiButton>& a,const std::vector<UiButton>& b) {
    return a.size()==b.size() && std::equal(a.begin(),a.end(),b.begin(),[](const auto& p,const auto& q) {
        return p.action==q.action && p.index==q.index && p.x==q.x && p.y==q.y && p.w==q.w && p.h==q.h;
    });
}
struct HudFrame {
    HudState state;
    int width,height;
    HudMargins margins;
};
std::vector<HudFrame> hud_frames(MapWorldQuery& world,const CustomRoute& route,const JourneyView& view) {
    std::vector<HudFrame> inputs;
    for(auto [width,height]:{std::pair{1600,900},std::pair{844,390},std::pair{390,844}}) {
        for(int page=0;page<8;++page) {
            HudState s;
            s.ride.world=&world;
            s.ride.map_label=world.campus();
            s.ride.position=route.start_pos;
            s.ride.heading=route.start_heading;
            s.ride.speed_kmh=34;
            s.input.touch_ui=width<900;
            s.input.touch_joystick=true;
            s.menu.release="J4";
            if(page==1) {
                s.race.phase=TrialPhase::Racing;
                s.race.route_preview=&route;
                s.race.gates=&route.gates;
                s.race.gate_total=route.timed_gate_count();
                s.race.route_name=route.name;
            }
            if(page>=2 && page<=4) {
                s.menu.open=true;
                s.menu.section=page==2?SettingsPage::Root:page==3?SettingsPage::Sizes:SettingsPage::Guide;
            }
            if(page==5) s.journey.view=&view;
            if(page==6) s.ride.paused=true;
            if(page==7) s.ride.visible=false;
            inputs.push_back({s,width,height,width<900?HudMargins{.03f,.06f,.04f,.02f}:HudMargins{}});
        }
    }
    return inputs;
}

void check_hud(const std::vector<HudFrame>& frames) {
    std::vector<HudVertex> reusable;
    std::vector<UiButton> a,b;
    JourneyLayout x,y;
    for(int pass=0;pass<2;++pass) {
        for(const auto& f:frames) {
            const auto* storage=reusable.data();
            auto before=build_game_hud(f.state,f.width,f.height,&a,f.margins,&x);
            build_game_hud_into(f.state,f.width,f.height,reusable,&b,f.margins,&y);
            require(exact(before,reusable) && same_buttons(a,b),"HUD vertices or hit targets changed");
            require(x.sheets==y.sheets && x.pages==y.pages && x.sheet==y.sheet &&
                    x.focus==y.focus && x.reveal==y.reveal && x.has_scroll==y.has_scroll &&
                    x.valid==y.valid && x.scroll.offset==y.scroll.offset && x.scroll.limit==y.scroll.limit,
                    "HUD journey layout changed");
            if(pass==1) require(storage==reusable.data(),"warm HUD buffer allocated again");
        }
    }
    std::cout<<"hud frames="<<frames.size()*2<<" retained_vertices="<<reusable.capacity()
             <<" retained_bytes="<<reusable.capacity()*sizeof(HudVertex)<<"\n";
}

template<class Run>
void benchmark(const char* label,Run run) {
    for(int pass=0;pass<3;++pass) {
        for(int i=0;i<2;++i) {
            const bool cached=(pass+i)%2;
            allocation_probe::count=0;
            allocation_probe::enabled=true;
            const auto start=Clock::now();
            const auto result=run(cached);
            const auto ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
            allocation_probe::enabled=false;
            std::cout<<label<<" pass="<<pass<<" "<<(cached?"after":"before")<<" ms="<<ms
                     <<" allocations="<<allocation_probe::count<<" checksum="<<result<<"\n";
        }
    }
}

} // namespace

int main(int argc,char** argv) try {
    check_scene_projection();
    if (argc==2 && std::string_view(argv[1])=="--projection") {
        std::cout<<"Scene depth projection and distance reconstruction passed\n";
        return 0;
    }
    check_egrets();
    if (argc==2 && std::string_view(argv[1])=="--flights") return 0;
    bool bench=false;
    std::string player_traffic;
    for(int i=1;i<argc;++i) {
        const std::string arg=argv[i];
        if(arg=="--bench") bench=true;
        else if(arg.starts_with("--player-traffic=")) player_traffic=arg.substr(17);
        else throw std::runtime_error("Unknown frame preparation option");
    }
    std::size_t total=0,peak_count=0;
    std::string peak_map;
    for(const std::string id:{"tai-tam-tuk","bloomsbury","gdut","shunde","shunde2","whut","yuehai","zzu"}) {
        const auto dir="assets/maps/"+id+"/";
        MapWorldQuery world(dir+"world.fzwq");
        const auto courses=load_official_courses(world,dir+"official.json");
        std::size_t count=0;
        for(const auto& c:courses) count+=check_route(c.route,world);
        if(fs::exists(dir+"designed.json")) {
            for(const auto& c:load_designed_courses(world,dir+"designed.json")) count+=check_route(c.route,world);
        }
        std::cout<<"arrows "<<id<<" frames="<<count<<"\n";
        total+=count;
        TrafficSystem traffic;
        traffic.load("assets/traffic",id);
        if(const auto count=check_traffic(id,world,traffic); count>peak_count) {
            peak_map=id;
            peak_count=count;
        }
        if(id=="whut" || id=="yuehai") check_traffic(id,world,traffic,true);
        if(id=="yuehai" && bench) {
            const auto& course=*std::max_element(courses.begin(),courses.end(),[](const auto& a,const auto& b) {
                return a.route.preview.size()<b.route.preview.size();
            });
            const auto frames=route_frames(course.route,12000/int(course.route.gates.size()));
            std::cout<<"arrow benchmark route="<<course.route.id<<" preview="<<course.route.preview.size()
                     <<" frames="<<frames.size()<<"\n";
            RoadArrowWork old_work,new_work;
            RoadArrowCache cache;
            for(const auto& f:frames) {
                auto before=reference_arrows(course.route,f.next,f.rider,world,&old_work);
                auto& after=cache.draw(course.route,1,f.next,f.rider,world,&new_work);
                require(before==after,"benchmark route arrow changed");
            }
            std::cout<<"arrow work lengths="<<old_work.lengths<<"/"<<new_work.lengths
                     <<" gate_samples="<<old_work.gate_samples<<"/"<<new_work.gate_samples
                     <<" projected_segments="<<old_work.project_segments<<"/"<<new_work.project_segments
                     <<" anchors="<<old_work.anchors<<"/"<<new_work.anchors
                     <<" height_marks="<<old_work.height_marks<<"/"<<new_work.height_marks<<"\n";
            require(old_work.project_segments==new_work.project_segments,"projection interval changed");
            benchmark("arrows",[&](bool cached) {
                RoadArrowCache c;
                size_t checksum=0;
                for(const auto& f:frames) {
                    if(cached) checksum+=c.draw(course.route,1,f.next,f.rider,world).size();
                    else checksum+=reference_arrows(course.route,f.next,f.rider,world).size();
                }
                return checksum;
            });
        }
        if(id=="whut") {
            JourneyView journey;
            journey.page.title="HUD 路线检查";
            journey.page.body="路线检查，骑行与菜单";
            for(int i=0;i<15;++i) journey.page.rows.push_back({"行 "+std::to_string(i),"内容"});
            const auto inputs=hud_frames(world,courses.front().route,journey);
            check_hud(inputs);
            if(bench) benchmark("hud",[&](bool cached) {
                std::vector<HudVertex> verts;
                std::vector<UiButton> buttons;
                size_t checksum=0;
                for(int rep=0;rep<120;++rep) for(const auto& f:inputs) {
                    if(cached) build_game_hud_into(f.state,f.width,f.height,verts,&buttons,f.margins);
                    else verts=build_game_hud(f.state,f.width,f.height,&buttons,f.margins);
                    checksum+=verts.size();
                }
                return checksum;
            });
        }
    }
    require(peak_count>0,"official traffic fixtures not loaded");
    if(bench) {
        MapWorldQuery world("assets/maps/"+peak_map+"/world.fzwq");
        TrafficSystem traffic;
        traffic.load("assets/traffic",peak_map);
        Vec3 start;
        if(!world.spawns().empty()) {
            const auto& p=world.spawns().front();
            start={p.x,world.ride_elevation(p.x,p.z)+kRoadY,p.z};
        }
        for(const std::string density:{"rush","sparse"}) {
            traffic.reset(density,start,false,0,"j4-check",3,4951,-1,"forward:1:day:none",0,1080);
            const auto street=street_frames(world,traffic);
            std::cout<<"traffic benchmark map="<<peak_map<<" density="<<density
                     <<" actors="<<traffic.actors().size()<<" samples="<<street.size()<<"\n";
            benchmark("traffic",[&](bool cached) {
                TrafficDrawWork work{0,0,!cached};
                size_t checksum=0;
                for(int rep=0;rep<10;++rep) for(const auto& f:street)
                    checksum+=prepare_traffic(traffic,f.time,world,f.camera,f.rider,true,nullptr,0,10000,&work).size();
                return checksum;
            });
        }
    }
    const fs::path scratch="build/scratch/frame-j4/fixtures";
    MapLibrary library(scratch);
    auto player=library.prepare("tools/map-kit/scripts/fixtures/harbor-ugc.json");
    MapWorldQuery player_world(player->desc.world_path);
    require(!player->courses.empty(),"missing player routes");
    std::size_t player_frames=0;
    for(const auto& c:player->courses) player_frames+=check_route(c.route,player_world);
    require(player_frames>0,"no player route arrow frames");
    auto disabled=ride_traffic(player->desc,player_world,true);
    check_traffic("harbor-player-off",player_world,disabled);
    if(!player_traffic.empty()) {
        auto map=library.prepare(player_traffic);
        MapWorldQuery world(map->desc.world_path);
        auto traffic=ride_traffic(map->desc,world,true);
        check_traffic(world.campus(),world,traffic);
        check_traffic(world.campus(),world,traffic,true);
    }
    MapWorldQuery first("assets/maps/tai-tam-tuk/world.fzwq");
    check_replacement(first,player_world);
    std::cout<<"[PASS] exact arrow vertices, traffic draws and HUD snapshots, official_frames="<<total
             <<" player_frames="<<player_frames<<"\n";
    return 0;
} catch(const std::exception& e) {
    std::cerr<<"[FAIL] "<<e.what()<<"\n";
    return 1;
}
