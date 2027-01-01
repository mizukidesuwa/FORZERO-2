#include "core/json.hpp"
#include "race/practice_session.hpp"
#include "render/mesh_pack.hpp"
#include "render/traffic.hpp"
#include "render/traffic_cars.hpp"
#include "render/place_dressing.hpp"
#include "world/map_world_query.hpp"
#include "world/traffic_flow.hpp"

#include <filesystem>
#include <chrono>
#include <iostream>
#include <set>
#include <stdexcept>

using namespace forzero;

static void require(bool ok, const std::string& context) {
    if (!ok) throw std::runtime_error(context);
}

static double max_error = 0;

static void verify_car_models() {
    MeshPack pack;
    require(append_car_meshes(pack)==0 && pack.submeshes.size()==2*cars::Count,"car pack layout");
    std::size_t bytes=0;
    for (std::size_t i=0;i<pack.submeshes.size();++i) {
        const auto& m=pack.submeshes[i];
        const bool large=i>=cars::Count;
        require(m.vertex_count*11==m.vertices.size() && m.indices.size()==m.index_count &&
                !m.indices.empty() && *std::max_element(m.indices.begin(),m.indices.end())<m.vertex_count,"car buffers");
        unsigned wheels=0,materials=0;
        for(std::size_t j=0;j<m.vertices.size();j+=11) {
            auto p=m.vertices.data()+j;
            require(std::abs(p[0])<=(large?2.25:2.) && std::abs(p[2])<=(large?.96:.84) &&
                    p[1]>=0 && p[1]<2,"outside footprint "+m.name);
            require(std::abs(p[3]*p[3]+p[4]*p[4]+p[5]*p[5]-1)<1e-5,"invalid car normal");
            require(std::isfinite(p[10]) && p[10]>=0 && p[10]<9,"car surface tag");
            materials|=1u<<(p[10]>7?6:int(p[10]));
            if(p[1]<.0001 && p[10]==3) wheels|=1u<<((p[0]>0)*2+(p[2]>0));
        }
        require(wheels==15 && materials==127,"missing contact, spoke or lens "+m.name);
        bytes+=m.vertices.size()*sizeof(float)+m.indices.size()*sizeof(std::uint32_t);
    }
    for(auto& weights:{cars::local,cars::campus,cars::arterial,cars::london}) {
        unsigned total=0;
        for(auto w:weights) total+=w;
        require(total==100,"traffic weights");
    }
    std::cout<<"[Cars] meshes="<<pack.submeshes.size()<<" buffer_bytes="<<bytes<<"\n";
}

static void verify_motor_visuals() {
    TrafficActor a;
    auto path=std::make_shared<TrafficPath>();
    path->length=120;
    a.path=path;
    a.start=60;
    a.speed=4;
    auto sample=[&](double t) {
        TrafficDraw d{};
        sample_motor_visuals(d,a,t,5,.32);
        return d;
    };
    for (double sign:{-1.,1.}) {
        a.direction=sign;
        const auto first=sample(0),next=sample(.01),back=sample(0);
        require(first.spoke_cos==back.spoke_cos && first.spoke_sin==back.spoke_sin &&
                !first.brake && !next.brake,"wheel seek");
        const double turn=first.spoke_cos*next.spoke_sin-first.spoke_sin*next.spoke_cos;
        require(std::abs(turn-std::sin(4*.04/.32))<1e-5,"local forward rotation on both carriageways");
    }
    a.direction=1;
    a.start=0;
    a.schedule=std::make_shared<TrafficSchedule>(TrafficSchedule{{{0,0},{2,8},{4,8},{6,16}},8});
    const auto braking=sample(2.07),held=sample(3),moving=sample(4.2);
    require(braking.brake==1 && !held.brake && !moving.brake &&
            braking.spoke_cos==held.spoke_cos && braking.spoke_sin==held.spoke_sin &&
            held.spoke_cos!=moving.spoke_cos,"scheduled stop, hold and release");
    a.schedule.reset();
    a.motion=std::make_shared<TrafficMotion>();
    a.motion->change(5,0);
    a.motion->change(13,100);
    require(sample(1.03).brake==1 && !sample(2).brake && !sample(3).brake &&
            sample(1.55).spoke_sin==sample(2.3).spoke_sin,"decision clock braking");
}

static void verify_special_draws(const TrafficSystem& traffic,MapWorldQuery& world,const MeshPack& meshes) {
    int checked=0;
    for (const auto& a:traffic.actors()) {
        if (a.kind=="car" && a.half_l>=2) continue;
        if (a.role==TrafficActor::Cone) continue;
        const auto& m=meshes.submeshes.at(a.model);
        if (a.half_w>=.5) {
            unsigned lamps=0;
            for(std::size_t j=10;j<m.vertices.size();j+=11) {
                if(m.vertices[j]==4) lamps|=1;
                if(m.vertices[j]==5) lamps|=2;
            }
            require(lamps==3,"missing lamps "+a.kind+" "+m.name);
        }
        const auto p=traffic_position(a,2);
        if(!p || p->opacity<.99) continue;
        for(double distance:{6.,46.,73.,94.,147.}) {
            CameraFrame camera;
            camera.eye={p->point.x-distance,2,p->point.z};
            auto draws=prepare_traffic(traffic,2,world,camera,Rider{},false,nullptr,0,10000,nullptr,11000);
            auto matches=std::count_if(draws.begin(),draws.end(),[&](const auto& draw) {
                auto v=mat4_transform_point(draw.model,{});
                return draw.mesh==std::size_t(p->mesh) && std::hypot(v.x-p->point.x,v.z-p->point.z)<.001;
            });
            require(matches==1,"lost source vehicle or pedal/signal phase "+a.kind);
        }
        ++checked;
    }
    if(!traffic.actors().empty()) require(checked>0,"missing special vehicle samples");
    std::cout<<"[Transit] "<<world.campus()<<" checked="<<checked<<"\n";
}

static auto car_finishes(const TrafficSystem& traffic,const std::string& city) {
    std::vector<std::pair<int,unsigned>> result;
    for (const auto& a:traffic.actors()) {
        const auto c=cars::finish(a,result.size(),city);
        if(a.kind!="car" || city=="shunde") require(c.mesh==-1 && !c.paint,"special vehicle changed");
        else require(c.mesh>=0 && c.mesh<2*cars::Count && c.paint,"missing road car");
        result.emplace_back(c.mesh,c.paint);
    }
    return result;
}

static void verify_car_distance(TrafficSystem& traffic,MapWorldQuery& world) {
    const auto& actors=traffic.actors();
    bool small=false,large=false;
    for(const auto& a:actors) {
        const auto car=cars::finish(a,&a-actors.data(),world.campus());
        if(car.mesh<0 || (a.schedule?small:large)) continue;
        auto pose=traffic_position(a,10);
        if(!pose || pose->opacity<.99) continue;
        const int limit=a.schedule?226:232;
        for(int distance:{9,60,72,81,94,104,191,limit,81,9}) {
            CameraFrame camera;
            camera.eye={pose->point.x+distance,1,pose->point.z};
            const auto draws=prepare_traffic(traffic,10,world,camera,Rider{},false,nullptr,0,10000,nullptr,11000);
            int matches=0;
            for(const auto& d:draws) {
                auto p=mat4_transform_point(d.model,{});
                if(!d.paint || std::hypot(p.x-pose->point.x,p.z-pose->point.z)>.001) continue;
                require(d.mesh==std::size_t(11000+car.mesh) && d.paint==car.paint &&
                        d.opacity>0 && ((d.opacity<1)==(distance==191)),"changed car across distance");
                ++matches;
            }
            require(matches==(distance<limit?1:0),"car draw count or culling");
        }
        (a.schedule?small:large)=true;
    }
    require(small && large,"missing commute or arterial sample");
}
static int checks = 0;
static void compare(double x, double y, const std::string& context) {
    double error = std::abs(x - y);
    require(error < 1e-8, context + " expected=" + std::to_string(y) + " got=" + std::to_string(x));
    max_error = std::max(max_error, error);
    ++checks;
}

static void verify_response_record(TrafficSystem& traffic, MapWorldQuery& world, const SimParams& params) {
    const auto opening=traffic.race_record();
    auto spectator=traffic;
    auto it=std::find_if(traffic.actors().begin(),traffic.actors().end(),[](const auto& car) {
        auto p=traffic_position(car,1);
        return p && !p->entering && p->opacity==1 && traffic_speed(car,1)>1;
    });
    require(it!=traffic.actors().end(),"no moving vehicle for playback");
    const auto& a=*it;
    const auto pose=*traffic_position(a,1);
    auto r=make_vehicle_rider(VehicleId::Bike, build_vehicle_tuning(VehicleId::Bike, {}), world);
    const double fx=pose.forward.x*a.direction,fz=pose.forward.z*a.direction;
    const double edge=a.half_l+r.traffic_radius()-.02;
    r.position={pose.point.x+edge*fx-.25*fz,traffic_elevation(world,pose)+kRoadY,pose.point.z+edge*fz+.25*fx};
    r.heading=std::atan2(-fz,-fx);
    r.speed=6;
    const int id=a.index;
    double x=r.position.x,z=r.position.z;
    for (int tick=120;tick<=150;++tick) {
        traffic.resolve(r,x,z,tick/120.,world,params,[](double,double){return true;});
        if (tick==120) {
            require(r.traffic.constraint.id==id && r.traffic.constraint.impulse>0,"missing real pair");
            require(std::abs(r.traffic.bodies[0].spin)>.01,"off-centre hit lost yaw");
        }
        x=r.position.x+30;
    }
    const auto saved=traffic.race_record();
    require(saved.find(" P1 ")!=std::string::npos && spectator.race_record()==saved,"contact history not shared");
    require(!traffic.restore_race(saved+" 0") && !traffic.restore_race(opening+" P1 1 0 0 0 0 500000 0 0"),
            "invalid pose accepted");
    require(traffic.restore_race(saved) && traffic.race_record()==saved,"contact playback round trip");
    for (double t:{1.25,.99,1.1,1.2,1.}) {
        const auto& copy=traffic.actors()[id];
        auto replay=*traffic_position(copy,t),live=*traffic_position(spectator.actors()[id],t);
        require(std::hypot(replay.point.x-live.point.x,replay.point.z-live.point.z)<1e-5 &&
                std::hypot(replay.forward.x-live.forward.x,replay.forward.z-live.forward.z)<1e-5 &&
                std::abs(traffic_speed(copy,t)-traffic_speed(spectator.actors()[id],t))<1e-5,"contact seek drift");
        if (t==1.1) {
            const auto baseline=*traffic_route_pose(copy,t);
            require(std::hypot(replay.point.x-baseline.point.x,replay.point.z-baseline.point.z)>.01,
                    "schedule erased collision");
        }
    }
    require(traffic.restore_race(opening) && traffic.race_record()==opening,"old opening retained contact");
    std::cout<<"contact recording, shared playback, seek and invalid samples passed\n";
}

static void verify_positions(TrafficSystem& traffic, const std::string& ref, const std::string& map) {
    const auto data = parse_json_file(ref + "/" + map + ".json");
    // The frozen fixtures cover three densities, seven commute bands
    // and two races. An empty road still needs all the reference cases.
    std::set<std::pair<std::string,int>> seen;
    for (const auto& test : data.as_array()) {
        int tide = test.at("tide").as_int();
        const auto& spawn = test.at("spawn").as_array();
        auto mode = test.at("mode").as_string();
        std::string label = map + " " + mode + " tide=" + std::to_string(tide);
        require((mode=="sparse" || mode=="standard" || mode=="rush") && tide>=-2 && tide<=6 &&
                seen.emplace(mode,tide).second, label+" invalid or duplicate reference");
        const auto& times = test.at("times").as_array();
        require(spawn.size()==3 && times.size()>=7, label+" incomplete spawn or time samples");
        for (size_t j=1;j<times.size();++j)
            require(times[j-1].as_number()<times[j].as_number(), label+" unordered sample times");
        Vec3 start = tide < 0 ? Vec3{spawn[0].as_number(), 0, spawn[2].as_number()} : Vec3{1e6, 0, 1e6};
        traffic.reset(mode, start, tide < 0, 0, test.string_or("course", "course"), 3, 1234, tide,
                      tide == -2 ? "reverse:3:day:none" : "forward:1:day:none");
        const auto& actors = test.at("actors").as_array();
        compare(traffic.actors().size(), actors.size(), label + " actor count");
        for (std::size_t i = 0; i < actors.size(); i++) {
            auto& a = traffic.actors()[i];
            const auto& samples = actors[i].as_array();
            require(samples.size()==times.size(),label+" incomplete actor samples");
            for (std::size_t j = 0; j < times.size(); j++) {
                auto p = traffic_position(a, times[j].as_number());
                const auto& expected = samples[j];
                auto where = label + " actor=" + std::to_string(i) + " " + a.kind +
                             " time=" + std::to_string(times[j].as_number());
                require(bool(p) != expected.is_null(), where + " visibility");
                if (!p) continue;
                double actual[] = {p->point.x, p->point.z,          p->forward.x,   p->forward.z,
                                   p->opacity, double(p->entering), double(p->mesh)};
                require(expected.as_array().size()==std::size(actual),where+" incomplete position");
                for (std::size_t k = 0; k < std::size(actual); k++)
                    compare(actual[k], expected.as_array()[k].as_number(), where + " field=" + std::to_string(k));
            }
        }
    }
    require(seen.size()==3*9, map+" incomplete traffic reference in "+ref);
}

static void verify_impacts(const std::string& ref) {
    auto cases = parse_json_file(ref + "/impacts.json");
    std::set<std::string> bike,trail;
    for (auto& test : cases.as_array()) {
        Rider r;
        const auto& vehicle=test.at("vehicle").as_string();
        require(vehicle=="bike" || vehicle=="trail", "unknown impact vehicle "+vehicle);
        r.vehicle = vehicle == "trail" ? VehicleId::Trail : VehicleId::Bike;
        r.speed = 5;
        auto kind = test.at("kind").as_string();
        require((vehicle=="trail" ? trail : bike).insert(kind).second, "duplicate impact "+vehicle+" "+kind);
        require(test.at("step").as_array().size()==3, "incomplete impact step "+kind);
        require(traffic_impact(r, kind, -7, 4, -1, 0, true), "approaching " + kind);
        double x = 0, z = 0;
        advance_traffic_impact(r, x, z, 1. / 120, true);
        compare(r.speed, test.at("speed").as_number(), kind + " speed");
        compare(r.lift_velocity, test.at("lift").as_number(), kind + " lift");
        compare(r.traffic.kick_x, test.at("x").as_number(), kind + " kick x");
        compare(r.traffic.kick_z, test.at("z").as_number(), kind + " kick z");
        compare(x, test.at("step").as_array()[0].as_number(), kind + " dx");
        compare(z, test.at("step").as_array()[2].as_number(), kind + " dz");
    }
    require(bike.size()>=9 && bike==trail,"incomplete bike/trail impact reference in "+ref+"/impacts.json");
}

static void verify_calendar(TrafficSystem& traffic,const std::string& id,const std::string& directory) {
    auto load=[&](double minute){ traffic.reset("auto",{},false,0,"course",3,1234,-1,"day",10,minute); };
    load(1439.9);
    if (id=="tai-tam-tuk") {
        require(traffic.commute_band(10)==-1 && traffic.site_events().empty() && traffic.actors().empty(),"quiet");
        return;
    }
    require(traffic.density()==1 && traffic.commute_band(10)==6,id+" late");
    traffic.sync_events(11,0);
    traffic.sync_events(11,0);
    require(traffic.commute_band(11)==0 && traffic.commute_band(10)==6,id+" midnight and paused");
    auto clip=traffic;
    traffic.fork_contacts();
    traffic.sync_events(12,460);
    require(traffic.commute_band(12)==1 && clip.commute_band(12)==0,id+" practice isolate");
    traffic.sync_events(10.5,1439.9);
    require(traffic.commute_band(12)==6 && clip.commute_band(11)==0,id+" rewind and clip");
    load(460);
    require(traffic.density()==3 && traffic.commute_band(10)==1,id+" morning");
    int n=0;
    for (auto& a:traffic.actors()) if (a.departure_band==1) {
        auto t=-a.start;
        while (t<11) t+=a.schedule->period;
        traffic.sync_events(t+1,1260);
        require(traffic_position(a,t+3).has_value() && !traffic_position(a,t+3+a.schedule->period),
            id+" change only at departure");
        traffic.sync_events(t,460);
        require(traffic_position(a,t+3+a.schedule->period).has_value(),id+" retry branch");
        ++n;
        break;
    }
    if (id=="whut" || id=="gdut" || id=="bloomsbury") require(n==1,id+" trip sample");
    const auto file=std::filesystem::path(directory).parent_path()/"maps"/id/"world.fzwq";
    if (!std::filesystem::exists(file) || map_venues(id).empty()) return;
    MapWorldQuery world(file.string());
    if(id=="whut") verify_car_distance(traffic,world);
    BusRide bus;
    bus.reset(world);
    PlaceDressing set;
    set.prepare(world,bus,map_venues(id),{});
    require(!set.instances.empty(),id+" missing place compositions");
    std::array<int,3> counts{};
    for (const auto& i:set.instances) {
        ++counts[std::size_t(i.model)];
        const auto p=i.position;
        require(std::hypot(i.source.x-p.x,i.source.z-p.z)<=18,id+" too far from entrance");
        const auto venues=map_venues(id);
        require(world.clear_of_roads(p.x,p.z,2.6) && std::none_of(venues.begin(),venues.end(),
            [&](const Venue& v){ return std::hypot(p.x-v.x,p.z-v.z)<=v.radius; }),id+" obstructed approach");
        for (const auto& j:set.instances) if (&i!=&j)
            require(std::hypot(p.x-j.position.x,p.z-j.position.z)>2.6,id+" overlapping compositions");
    }
    std::cout<<"[Places] "<<id<<" racks="<<counts[0]<<" entries="<<counts[1]<<" seats="<<counts[2]<<'\n';
    if (id=="whut") require(counts[0] && counts[1] && counts[2],"missing place type");
}

static void verify_shuttle(TrafficSystem& traffic, const std::string& directory) {
    namespace fs = std::filesystem;
    auto assets = fs::path(directory).parent_path();
    auto file = assets / "maps/whut/world.fzwq";
    auto config = assets / "physics/ride.json";
    if (!fs::exists(file) || !fs::exists(config)) {
        std::cout << "WHUT world or params unavailable, ride check skipped\n";
        return;
    }
    auto params = load_sim_params(config.string());
    MapWorldQuery world(file.string(), params.flyover_clearance);
    traffic.reset("sparse", {}, false, 0, "course", 3, 1234, 3);
    auto it = std::find_if(traffic.actors().begin(), traffic.actors().end(),
                           [](const auto& a) { return a.kind == "shuttle" && a.role == TrafficActor::None; });
    require(it != traffic.actors().end(), "No scheduled shuttle");
    const auto& actor = *it;
    constexpr double time = 5.6;
    auto pose = traffic_position(actor, time);
    require(pose && !pose->entering && pose->opacity == 1, "No active WHUT shuttle");
    bool dwell = false, return_leg = false;
    double stop_time=0;
    for (double t = 0; t < 600; t += .5) {
        auto p = traffic_position(actor, t);
        if (!p) {
            return_leg = true;
            continue;
        }
        auto next = traffic_position(actor, t + 3);
        if (!dwell && next && p->point.x == next->point.x && p->point.z == next->point.z) {dwell=true;stop_time=t;}
    }
    require(dwell && return_leg, "Shuttle missed the stop or the invisible return");
    double fx = pose->forward.x * actor.direction, fz = pose->forward.z * actor.direction;
    double heading = std::atan2(fz, fx);
    auto start = pose->point;
    start.x += fx * (actor.half_l + .4);
    start.z += fz * (actor.half_l + .4);
    start.y = world.ride_elevation(start.x, start.z) + kRoadY;
    CameraFrame camera;
    camera.eye = {start.x - 8 * fx, start.y + 2, start.z - 8 * fz};
    camera.target = start;
    camera.near_z = .2;
    camera.far_z = 400;
    camera.view = mat4_look_at(camera.eye, start);
    camera.set_projection(1.1, 1.78);
    camera.initialized = true;
    for (auto vehicle : {VehicleId::Bike, VehicleId::Trail}) {
        auto r = make_vehicle_rider(vehicle, build_vehicle_tuning(vehicle, {}), world);
        relocate_rider(r, start, heading, params);
        auto draws = prepare_traffic(traffic, time, world, camera, r);
        require(std::any_of(draws.begin(), draws.end(),
                            [&](auto& d) {
                                auto origin = mat4_transform_point(d.model, {});
                                return d.mesh == std::size_t(actor.model) && d.opacity == 1 &&
                                       std::hypot(origin.x - pose->point.x, origin.z - pose->point.z) < 1e-4;
                            }),
                "Camera missed shuttle");
        auto step = [&](Rider& rider, int tick, bool collision) {
            move_cyclist(rider, {}, params.clock.physics_step, false, 0, 0, params.weather_for("day"),
                         RideMode::Standard, collision, world, params, &traffic,
                         time + tick * params.clock.physics_step);
        };
        auto disabled = r, empty = r;
        step(disabled, 0, false);
        move_cyclist(empty, {}, params.clock.physics_step, false, 0, 0, params.weather_for("day"), RideMode::Standard,
                     true, world, params);
        require(!disabled.traffic.impacts && disabled.speed == empty.speed &&
                    disabled.position.x == empty.position.x && disabled.position.z == empty.position.z,
                "Collision disabled should match the unobstructed ride");
        PracticeSession practice;
        practice.set_traffic(&traffic);
        auto record = [&](int tick) {
            double clock = time + (tick - 1) * params.clock.physics_step;
            practice.record_pre_step(tick, clock+42, (clock+42)*1000, r, {}, "whut", {}, clock);
        };
        record(0);
        step(r, 0, true);
        require(r.traffic.impacts == 1 && r.speed > 0, "Shuttle failed to push rider");
        auto copied = r;
        for (int tick = 1; tick <= 120; tick++) {
            record(tick);
            step(r, tick, true);
            step(copied, tick, true);
            require(r.position.x == copied.position.x && r.position.z == copied.position.z &&
                        r.speed == copied.speed && r.traffic.impacts == 1,
                    "Rewind or immunity divergence");
        }
        const auto& weather = params.weather_for("day");
        require(practice.start_quick_rewind(.4, .6, r, world, weather, RideMode::Standard, params),
                "Rewind unavailable");
        while (practice.phase() == PracticePhase::LeadInReplay) {
            const auto* cursor=practice.recorded_tick_at_cursor();
            compare(practice.traffic_time(999),cursor->clock_sec-42,"anchored traffic time");
            practice.step_lead_in(r, world, weather, RideMode::Standard, params);
        }
        auto at = practice.anchored_takeover_tick();
        require(at && r.traffic.impacts == 1, "Shuttle contact lost during practice replay");
        require(practice.history_ticks()==std::size_t(at->sim_tick),"abandoned traffic retained");
        compare(r.position.x, at->pos.x, "rewound x");
        compare(r.position.z, at->pos.z, "rewound z");
        compare(r.speed, at->speed, "rewound speed");
        // Repeat with the actual three-second shortcut, keeping a live
        // traffic body at takeover and comparing the abandoned future.
        PracticeSession longer;
        longer.set_traffic(&traffic);
        r=make_vehicle_rider(vehicle, build_vehicle_tuning(vehicle, {}), world);
        relocate_rider(r,start,heading,params);
        Rider takeover;
        for (int tick=0;tick<=480;++tick) {
            double clock=time+(tick-1)*params.clock.physics_step;
            longer.record_pre_step(tick,clock,clock*1000,r,{},"whut",{},clock);
            if (tick==120) takeover=r;
            step(r,tick,true);
        }
        const auto finish=r;
        require(longer.start_quick_rewind(3.,.8,r,world,weather,RideMode::Standard,params),"3s rewind");
        while (longer.phase()==PracticePhase::LeadInReplay)
            longer.step_lead_in(r,world,weather,RideMode::Standard,params);
        require(r.traffic.active && r.traffic.active==takeover.traffic.active,"missing vehicle on rewind");
        auto& restored=r.traffic.bodies[0];
        auto& saved=takeover.traffic.bodies[0];
        require(restored.id==saved.id && restored.velocity.x==saved.velocity.x && restored.velocity.z==saved.velocity.z &&
                restored.spin==saved.spin && restored.yaw==saved.yaw && restored.offset.x==saved.offset.x &&
                restored.offset.z==saved.offset.z,"traffic body diverged at takeover");
        for (int tick=120;tick<=480;++tick) step(r,tick,true);
        require(r.position.x==finish.position.x && r.position.z==finish.position.z &&
                r.speed==finish.speed && r.traffic.contacts==finish.traffic.contacts,"3s continuation drift");
        std::cout<<vehicle_id_name(vehicle)<<" 3s rewind and continuation identical\n";
    }
    // Hold full throttle into a stationary shuttle, long past impact immunity.
    const auto parked=traffic_position(actor,stop_time).value();
    const double dx=parked.forward.x*actor.direction, dz=parked.forward.z*actor.direction;
    for (auto vehicle:{VehicleId::Bike,VehicleId::Trail}) {
        for (bool side:{false,true}) {
            auto rider=make_vehicle_rider(vehicle,build_vehicle_tuning(vehicle,{}), world);
            const double ux=side?-dz:dx, uz=side?dx:dz;
            const double gap=(side?actor.half_w:actor.half_l)+(vehicle==VehicleId::Bike?.46:.52);
            const double x=parked.point.x-ux*gap, z=parked.point.z-uz*gap;
            relocate_rider(rider,{x,world.ride_elevation(x,z)+kRoadY,z},std::atan2(uz,ux),params);
            DriveInput gas{};
            gas.gas=true; gas.gas_pressure=1;
            double peak=0;
            for (int tick=1;tick<=240;++tick) {
                const double clock=stop_time+tick*params.clock.physics_step;
                move_cyclist(rider,gas,params.clock.physics_step,false,clock,clock*1000,
                    params.weather_for("day"),RideMode::Standard,true,world,params,&traffic,clock);
                peak=std::max(peak,std::abs(rider.speed)*3.6);
            }
            const double moved=std::hypot(rider.position.x-x,rider.position.z-z);
            std::cout<<vehicle_id_name(vehicle)<<(side?" side":" rear")<<" against shuttle: peak km/h "
                     <<peak<<" distance "<<moved<<" travel "<<rider.travel<<'\n';
            require(peak<.05 && moved<.001 && std::abs(rider.travel)<.001,"false speed or distance at parked shuttle");
            rider.heading+=kPi;
            for (int tick=241;tick<=300;++tick) {
                const double clock=stop_time+tick*params.clock.physics_step;
                move_cyclist(rider,gas,params.clock.physics_step,false,clock,clock*1000,
                    params.weather_for("day"),RideMode::Standard,true,world,params,&traffic,clock);
            }
            require(rider.speed>0 && rider.travel>0,"cannot ride away after contact");
        }
    }
    auto index = std::distance(traffic.actors().begin(), it);
    traffic.reset("sparse", pose->point, false, 0, "course", 3, 1234, 3, "forward:1:day:none", time);
    auto& entering = traffic.actors().at(index);
    auto first = traffic_position(entering, time), middle = traffic_position(entering, time + .825),
         visible = traffic_position(entering, time + 2), active = traffic_position(entering, time + 5.5);
    require(first && first->entering && first->opacity == 0 && middle && middle->entering && visible &&
                visible->opacity == 1 && visible->entering && active && !active->entering,
            "Shuttle reveal and collision grace at nonzero scene time");
    compare(middle->opacity, .5, "entry fade");
    std::cout << "WHUT shuttle passed dwell, reentry, camera, rewind and both rider contact checks\n";
}

static void benchmark(TrafficSystem& traffic, MapWorldQuery& world, const SimParams& params,
                      Vec3 start,double heading,const std::string& course,int seed) {
    // Synthetic out-and-back load. Time the traffic subsystem alone, excluding
    // scene loading, rider integration, UI, driver and GPU work.
    using Clock=std::chrono::steady_clock;
    for (int rep=0;rep<3;++rep) for (int mode:{0,-1,2,3,-2}) {
        Rider r;
        r.position=start;
        auto now=Clock::now();
        const bool free=mode==-2;
        if (free) traffic.reset("rush",start,false,heading,course,3,seed,3,"day",0,720);
        else if (mode<0) traffic.reset("standard",start,true,heading,course);
        else traffic.reset_race(mode,start,heading,course,"forward:1:day:none",seed);
        auto us=[&] { return std::chrono::duration<double,std::micro>(Clock::now()-now).count(); };
        double form=us();
        std::vector<double> times;
        for (int tick=0;tick<120*120;++tick) {
            const double speed=free?32.:10.;
            double t=tick/120., phase=std::fmod(speed*t,300.),d=150-std::abs(phase-150);
            r.heading=heading+(phase>150?kPi:0);
            r.position={start.x+d*std::cos(heading),.041,start.z+d*std::sin(heading)};
            r.speed=speed;
            auto [x,y,z]=r.position;
            now=Clock::now();
            if (free) {
                traffic.sync_events(t,720);
                traffic.advance_free(t,r,world);
            } else traffic.advance(t,r,world);
            traffic.resolve(r,x,z,t,world,params,[](double,double){return true;});
            times.push_back(us());
        }
        std::sort(times.begin(),times.end());
        std::cout<<"[bench] mode="<<mode<<" actors="<<traffic.actors().size()<<" setup_us="<<form
                 <<" p50_us="<<times[times.size()/2]<<" p95_us="<<times[times.size()*95/100]
                 <<" p99_us="<<times[times.size()*99/100]<<" max_us="<<times.back()
                 <<" course="<<course<<" record_bytes="<<traffic.race_record().size()
                 <<" peak_active="<<r.traffic.peak<<" peak_cones="<<r.traffic.objects.peak
                 <<" peak_parts="<<r.traffic.work.peak<<" retired="<<r.traffic.retired<<'\n';
    }
}

// Prime a single moving slot on the approach to an unmodified neighbour.
// Both actors retain their official clocks and the recorded plan must be
// sufficient to reconstruct the two resulting poses without this fixture.
static void verify_pair_record(TrafficSystem& traffic,MapWorldQuery& world,const SimParams& params) {
    const auto opening=traffic.race_record();
    constexpr double now=1.;
    const double dt=params.clock.physics_step;
    for (const auto& lead:traffic.actors()) {
        auto p=traffic_route_pose(lead,now);
        if (!p || p->entering || p->opacity<1) continue;
        for (const auto& rear:traffic.actors()) {
            if (rear.index==lead.index) continue;
            auto q=traffic_route_pose(rear,now-dt);
            if (!q || q->entering || q->opacity<1 || std::hypot(p->point.x-q->point.x,p->point.z-q->point.z)>60)
                continue;
            auto r=make_cyclist(world);
            auto& s=r.traffic;
            s.bind(traffic.generation());
            s.active=1;
            auto& b=s.bodies[0];
            b.id=rear.index;
            const auto f=p->forward;
            const double d=lead.half_l+rear.half_l+.05;
            b.offset={p->point.x-q->point.x-d*f.x,p->point.z-q->point.z-d*f.z};
            b.yaw=std::atan2(q->forward.x*f.z-q->forward.z*f.x,q->forward.x*f.x+q->forward.z*f.z);
            b.velocity={24*f.x,24*f.z};
            b.last_contact=now-dt;
            r.position={p->point.x+12*f.z,traffic_elevation(world,*p)+kRoadY,p->point.z-12*f.x};
            double x=r.position.x,z=r.position.z;
            traffic.resolve(r,x,z,now,world,params,[](double,double){return true;});
            if (!s.exchanges || s.contacts || s.active!=2 || s.bodies[1].id!=lead.index) continue;
            auto replay=traffic;
            const auto record=traffic.race_record();
            require(record.find(" P1 2 ")!=std::string::npos && replay.restore_race(record) &&
                    replay.race_record()==record,"pair replay round trip");
            for (int id:{lead.index,rear.index}) {
                auto a=traffic_position(traffic.actors()[id],now);
                auto b=traffic_position(replay.actors()[id],now);
                require(a && b && std::hypot(a->point.x-b->point.x,a->point.z-b->point.z)<1e-5 &&
                        std::abs(traffic_speed(traffic.actors()[id],now)-traffic_speed(replay.actors()[id],now))<1e-5,
                        "pair replay state");
            }
            std::cout<<"race pair "<<rear.index<<" -> "<<lead.index<<" recorded and restored\n";
            require(traffic.restore_race(opening),"pair reset");
            return;
        }
    }
    throw std::runtime_error("no race pair");
}

static void verify_races(TrafficSystem& traffic, const std::string& directory, bool bench) {
    auto assets=std::filesystem::path(directory).parent_path();
    auto map=assets/"maps/whut/world.fzwq";
    auto config=assets / "physics/ride.json";
    if (!exists(map) || !exists(config)) {
        std::cout<<"WHUT race world unavailable, skipped\n";
        return;
    }
    auto params=load_sim_params(config.string());
    MapWorldQuery world(map.string(),params.flyover_clearance);
    constexpr Vec3 start{-857.099,.041,78.3243};
    constexpr double heading=.20176234;
    auto reset=[&](int seed,int tier=2) {
        traffic.reset_race(tier,start,heading,"morning","forward:1:day:none",seed);
    };
    if (bench) benchmark(traffic,world,params,start,heading,"morning",1);
    reset(1,0);
    require(traffic.actors().empty() && !traffic.dynamic() && traffic.race_record().empty(),"off has no AI or history");
    reset(1);
    verify_pair_record(traffic,world,params);
    reset(1);
    verify_response_record(traffic,world,params);
    reset(1);
    auto queued=traffic.actors().front();
    queued.motion=std::make_shared<TrafficMotion>();
    queued.motion->change(0,0);
    queued.direction=1;
    queued.start=queued.speed*2;
    queued.grace=true;
    queued.fade=18;
    require(traffic_position(queued,0)->entering && !traffic_position(queued,4)->entering &&
            traffic_position(queued,4)->opacity==1,"grace stalled behind queue");
    require(!traffic.restore_race("R4"),"unbound R4 accepted");
    int opposing=0, wide=0;
    int stops=0, crossings=0, merges=0, departures=0, reactions=0;
    for (int seed=1;seed<=24;++seed) {
        reset(seed);
        const auto count=traffic.actors().size();
        auto initial=traffic.race_record();
        require(initial.starts_with("R4 "),"new race must identify its formation version");
        bool station=false, cross=false, merge=false, depart=false, inbound=false;
        int target=-1;
        for (std::size_t i=0;i<count;++i) {
            const auto& a=traffic.actors()[i];
            require(a.role!=TrafficActor::Cone,"timed cone on race path");
            for (int n=-30;n<=20;++n) {
                auto p=traffic_position(a,n*.1);
                if (!p) continue;
                require(std::hypot(p->point.x-start.x,p->point.z-start.z)>27.9,"unsafe start");
                auto near=traffic_position(a,n*.1,&p->point);
                require(near && near->point.x==p->point.x && near->point.z==p->point.z,"broad phase missed car");
            }
            auto p=traffic_position(a,3);
            if (a.role==TrafficActor::Pilot && p && std::hypot(p->point.x+808,p->point.z-88)<8) {
                station=true;
                require(traffic_speed(a,3)==0 && p->signal,"stop and signal");
            }
            if (a.role==TrafficActor::Depart) {
                depart=true;
                target=int(i);
                if (a.offset+a.shift<.6) ++wide;
                require(a.offset+a.shift>0,"departure crossed into opposing lane");
            }
            if (a.role==TrafficActor::Through && p && p->forward.x*a.direction<-.85 &&
                std::hypot(p->point.x+808,p->point.z-88)<30) inbound=true;
            if (a.role==TrafficActor::Yield && a.kind=="ebike") {
                auto point=a.path->along(a.at);
                if (std::hypot(point.x+691,point.z-108)<15)
                    (a.direction<0 ? cross : merge)=true;
            }
        }
        Rider rider;
        rider.position=start;
        rider.heading=heading;
        auto simulate=[&] {
            for (int n=-15;n<=125;++n) traffic.advance(n*.2,rider,world);
        };
        simulate();
        auto live=traffic;
        auto saved=live.race_record();
        require(!saved.empty(),"missing race record");
        reset(seed);
        require(traffic.race_record()==initial,"formation drift");
        simulate();
        require(traffic.race_record()==saved,"same input drift");
        require(!traffic.restore_race(saved+" x") && traffic.race_record()==saved,"truncated replay isolation");
        require(traffic.restore_race(saved),"race restore");
        for (double t:{21.,5.4,17.81,-1.,8.2}) for (std::size_t i=0;i<count;++i) {
            auto a=traffic_position(traffic.actors()[i],t), b=traffic_position(live.actors()[i],t);
            require(bool(a)==bool(b) && (!a || (a->point.x==b->point.x && a->point.z==b->point.z &&
                a->signal==b->signal)),"reaction seek mismatch");
            if(a && live.actors()[i].half_w>=.5) {
                TrafficDraw read{},original{};
                sample_motor_visuals(read,traffic.actors()[i],t,10,.32);
                sample_motor_visuals(original,live.actors()[i],t,10,.32);
                require(read.brake==original.brake && read.spoke_cos==original.spoke_cos &&
                        read.spoke_sin==original.spoke_sin,"restored wheel or stop light diverged");
            }
        }
        if (target>=0) {
            reset(seed);
            // Compare the very same departure and player position. Only
            // sustained alignment after the merge should slow this vehicle.
            const auto& bike=live.actors()[target];
            auto at=traffic_position(bike,8).value();
            rider.position={at.point.x,kRoadY,at.point.z};
            rider.heading=std::atan2(at.forward.z*bike.direction,at.forward.x*bike.direction);
            simulate();
            auto free=traffic_position(bike,10).value();
            auto held=traffic_position(traffic.actors()[target],10).value();
            if (free.point.x>held.point.x+3) {
                ++reactions;
                const auto record=traffic.race_record();
                require(traffic.restore_race(record) &&
                    traffic_position(traffic.actors()[target],10)->point.x==held.point.x,"leader replay drift");
            }
            reset(seed);
            rider.heading+=1.5707963267948966;
            rider.speed=4;
            simulate();
            const auto crossing=traffic.race_record();
            reset(seed);
            rider.position.y+=8;
            simulate();
            require(traffic.race_record()==crossing,"race yielded to a crossing rider");
        }
        stops+=station; crossings+=cross; merges+=merge; departures+=depart; opposing+=inbound;
        std::cout<<"WHUT seed="<<seed<<" count="<<count<<" stop="<<station<<" depart="<<depart
                 <<" cross="<<cross<<" merge="<<merge<<" bytes="<<saved.size()<<'\n';
    }
    std::cout<<"WHUT race stops="<<stops<<" cross="<<crossings<<" merge="<<merges
             <<" departures="<<departures<<" responses="<<reactions
             <<" opposing="<<opposing<<" wide="<<wide<<'\n';
    require(opposing && opposing<24 && wide && wide<departures,"station arrival or passing gaps lost");
    require(stops && stops<24 && crossings && merges && reactions,"missing race variations or rider response");
    TimeTrialSession trial;
    trial.set_save_root("");
    trial.set_traffic_density(2);
    CustomRoute route;
    route.gates={make_gate_from_pose(start,heading),make_gate_from_pose({-810,.041,88},heading)};
    trial.start_route(route,BudgetClass::Open,"day",{},360,true);
    auto nonce=trial.traffic_nonce();
    trial.retry(BudgetClass::Open,"day",{},360);
    require(trial.traffic_nonce()==nonce,"retry rerolled");
    trial.start_route(route,BudgetClass::Open,"day",{},360,true);
    require(trial.traffic_nonce()!=nonce,"new race reused nonce");
}

// Independently identify the real stop and junction on the GDUT course.
// In particular the shuttle must already be ahead of the kerbside bike.
static void verify_gdut(TrafficSystem& traffic) {
    int stop=0,depart=0,opposing=0,cross=0,merge=0,quiet=0;
    for (int seed=1;seed<=64;++seed) {
        traffic.reset_race(2,{381.6,.041,257.48},-kTau/4,"tuanknot","forward:1:day:none",seed);
        const auto plan=traffic.race_record();
        require(plan.starts_with("R4 ") && traffic.restore_race(plan) && plan==traffic.race_record(),"GDUT replay");
        bool pilot=false,parked=false;
        for (const auto& a:traffic.actors()) {
            if (a.role==TrafficActor::None) continue;
            const auto pos=a.path->along(a.at);
            const auto f=a.path->forward(a.at);
            if (a.role==TrafficActor::Yield && std::hypot(pos.x-381.6,pos.z-6.36)<14 && std::abs(f.x)>.95)
                (a.direction<0 ? cross : merge)++;
            if (std::hypot(pos.x-381.6,pos.z-108.33)>20) continue;
            if (a.role==TrafficActor::Through && f.z>.95) ++opposing;
            if (a.role==TrafficActor::Pilot && f.z<-.95) {
                require(std::abs(pos.z-108.33)<2 && a.offset+a.shift+a.half_w<7,"GDUT station envelope");
                const auto p=traffic_position(a,7);
                pilot=p && std::abs(p->point.z-108.33)<2 && !traffic_speed(a,7);
            }
            if (a.role==TrafficActor::Depart) {
                auto p=traffic_position(a,7);
                require(p && p->point.z>119 && !traffic_speed(a,7) && a.shift<0,"GDUT waiting position");
                parked=true;
            }
        }
        stop+=pilot;
        depart+=parked && pilot;
        quiet+=!pilot && !parked;
    }
    require(stop && depart && opposing && cross && merge && quiet,"GDUT station coverage");
    std::cout<<"GDUT stopped="<<stop<<" departures behind shuttle="<<depart<<" inbound actors="<<opposing
             <<" cross="<<cross<<" merge="<<merge<<" no early stop/departure="<<quiet<<" /64\n";
}

static void verify_active_exit(TrafficSystem& traffic,const std::string& directory) {
    namespace fs=std::filesystem;
    const auto assets=fs::path(directory).parent_path();
    const auto map=assets/"maps/gdut/world.fzwq";
    const auto cfg=assets / "physics/ride.json";
    if (!fs::exists(map) || !fs::exists(cfg)) {
        std::cout<<"GDUT world or params unavailable, active exit skipped\n";
        return;
    }
    const auto params=load_sim_params(cfg.string());
    MapWorldQuery world(map.string(),params.flyover_clearance);
    const double dt=params.clock.physics_step;
    const int start=int(std::lround(13.8/dt)),delay=int(std::lround(1./dt));
    const auto tuning=build_tuned_vehicle(VehicleId::Trail,{},{},params.cornering.landing_stability_cap);
    for (double side:{-1.,1.}) for (double turn:{-1.,0.,1.}) {
        auto r=make_vehicle_rider(VehicleId::Trail,tuning, world);
        const Vec3 origin{381.6,.041,257.48};
        relocate_rider(r,origin,-kTau/4,params);
        traffic.reset_race(2,origin,-kTau/4,"tuanknot","forward:1:day:none",2);
        for (int k=0;k<start;++k) traffic.advance(k*dt,r,world);
        auto it=std::find_if(traffic.actors().begin(),traffic.actors().end(),[](const auto& a) {
            return a.role==TrafficActor::Pilot && std::abs(a.path->along(a.at).z-108.33)<2;
        });
        require(it!=traffic.actors().end(),"GDUT approach has no shuttle");
        const auto& bus=*it;
        const auto pose=traffic_position(bus,start*dt);
        require(bool(pose),"GDUT shuttle absent");
        const double fx=pose->forward.x*bus.direction, fz=pose->forward.z*bus.direction;
        const double behind=bus.half_l+r.traffic_radius()+.04;
        const double x=pose->point.x-behind*fx-side*.95*fz,z=pose->point.z-behind*fz+side*.95*fx;
        relocate_rider(r,{x,world.ride_elevation(x,z)+kRoadY,z},std::atan2(fz,fx),params);
        r.speed=11.85;
        int clear=0,exit_step=-1;
        // Mirror both approaches. Hold one second before turning, with a straight control.
        for (int k=0;k<=delay+int(6/dt);++k) {
            const double now=(start+k)*dt;
            traffic.advance(now,r,world);
            DriveInput in;
            in.gas=true;
            if (k>delay) in.steering=turn;
            move_cyclist(r,in,dt,false,now,now*1000,params.weather_for("day"),RideMode::Standard,
                         true,world,params,&traffic,now+dt);
            if (!k) require(r.traffic.constraint.id==bus.index,"missed offset impact");
            if (k==delay) require(std::abs(r.speed)<.13 && r.traffic.drive_blocked,"no stalled contact");
            if (k<=delay) continue;
            const auto p=traffic_position(bus,now+dt);
            require(bool(p),"shuttle disappeared during exit");
            const double dx=r.position.x-p->point.x,dz=r.position.z-p->point.z;
            const double along=std::abs(dx*p->forward.x+dz*p->forward.z)-bus.half_l;
            const double across=std::abs(dz*p->forward.x-dx*p->forward.z)-bus.half_w;
            const bool free=r.traffic.constraint.id<0 && r.speed>=.25 && std::max(along,across)>=r.traffic_radius()+.05;
            clear=free ? clear+1 : 0;
            if (clear*dt>=.25) {
                exit_step=k-delay-clear+1;
                break;
            }
        }
        std::cout<<"GDUT exit side="<<side<<" steering="<<turn<<" exit_step="<<exit_step
                 <<" impacts="<<r.traffic.impacts<<'\n';
        require(r.traffic.impacts==1,"repeated impact at shuttle corner");
        if (turn) require(exit_step>0,"failed sustained exit from shuttle corner");
        else require(exit_step<0,"unexpected uncommanded exit from parked shuttle");
    }
}


int main(int argc, char** argv) try {
    require(argc >= 2, "usage: forzero_traffic_check assets/traffic [build/traffic-reference [--bench]]");
    const std::string directory = argv[1];
    auto meshes = load_mesh_pack(directory + "/vehicles.fzms");
    verify_car_models();
    verify_motor_visuals();
    TrafficSystem traffic;
    for (std::string id : {"tai-tam-tuk", "shunde", "shunde2", "bloomsbury", "yuehai", "whut", "gdut", "zzu"}) {
        traffic.load(directory, id);
        verify_calendar(traffic,id,directory);
        if (argc >= 3) verify_positions(traffic, argv[2], id);
        for (int tier=1;tier<=3;++tier) {
            traffic.reset_race(tier,{},0,"course","reverse:3:rain:none",2026);
            if (id=="tai-tam-tuk") {
                require(!traffic.dynamic() && traffic.actors().empty(),"empty map stays quiet");
                continue;
            }
            auto plan=traffic.race_record();
            auto finishes=car_finishes(traffic,id);
            require(!plan.empty() && traffic.restore_race(plan) && traffic.race_record()==plan,id+" race formation");
            require(finishes==car_finishes(traffic,id),id+" restored car appearance");
            for (auto& a:traffic.actors()) {
                if (id=="bloomsbury")
                    require(a.offset*a.direction<0 && (a.offset+a.shift)*a.direction<0,"London left-hand flow");
                if (id!="whut" && id!="gdut") require(a.role!=TrafficActor::Depart,"Unauthored station");
                for (double t:{-3.,0.,7.,39.,130.,512.}) {
                    auto p=traffic_position(a,t);
                    if (!p) continue;
                    require(p->mesh>=0 && std::size_t(p->mesh)<meshes.submeshes.size(),id+" race mesh");
                    auto b=traffic_position(a,t,&p->point);
                    require(b && b->point.x==p->point.x && b->point.z==p->point.z,id+" race bounds");
                }
            }
        }
        traffic.reset("off", {}, false);
        require(traffic.actors().empty() && traffic.site_events().empty() && traffic.commute_band(0)==-1, id + " off");
        int last = 0;
        for (auto mode : {"sparse", "standard", "rush"}) {
            traffic.reset(mode, {}, false, 0, "course", 3, 1234, 3);
            auto count = int(traffic.actors().size());
            require(id == "tai-tam-tuk" ? count == 0 : count > last, id + " density");
            last = count;
        }
        if (id == "tai-tam-tuk") continue;
        const auto terrain=std::filesystem::path(directory).parent_path()/"maps"/id/"world.fzwq";
        if(std::filesystem::exists(terrain)) {
            MapWorldQuery world(terrain.string());
            verify_special_draws(traffic,world,meshes);
        }
        int shuttles = 0;
        for (const auto& a : traffic.actors()) {
            require(a.model >= 0, id + " model");
            for (int model : {a.model, a.signal, a.pedal, a.lod}) {
                if (model >= 0) require(std::size_t(model) < meshes.submeshes.size(), id + " mesh index");
            }
            shuttles += a.kind == "shuttle";
        }
        if (id == "whut" || id == "gdut" || id == "zzu") require(shuttles > 0, id + " shuttle");
        std::cout << id << " rush=" << last << " shuttles=" << shuttles << "\n";
        if (id == "gdut") {
            verify_gdut(traffic);
            verify_active_exit(traffic,directory);
            if (argc==4 && std::string_view(argv[3])=="--bench") {
                const auto params=load_sim_params("assets/physics/ride.json");
                MapWorldQuery world("assets/maps/gdut/world.fzwq",params.flyover_clearance);
                benchmark(traffic,world,params,{381.6,.041,257.48},-kTau/4,"tuanknot",2);
            }
        }
        if (id == "whut") {
            verify_shuttle(traffic, directory);
            verify_races(traffic, directory, argc==4 && std::string_view(argv[3])=="--bench");
        }
    }
    if (argc >= 3) verify_impacts(argv[2]);
    std::cout << "traffic meshes=" << meshes.submeshes.size() << " reference comparisons=" << checks
              << " max error=" << max_error << "\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << "traffic failed: " << e.what() << "\n";
    return 1;
}
