#include "race/rivals.hpp"
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <set>

using namespace forzero;
namespace {
void require(bool ok,const char* label) {
    if (!ok) throw std::runtime_error(label);
}
void ghost_check(MapWorldQuery& world) {
    RunRecord record;
    record.time_ms=100;
    record.vehicle=VehicleId::Trail;
    record.samples={{0,-174,0,45,0,4,0,0,{.1,.2,.3,.4,6.25,.06,.04,.8}},
                    {100,-173.6,0,45,0,4,.4,0,{.3,.1,.5,.2,.05,.02,.08,.2}}};
    const std::string path="build/drive-ghost.json";
    require(save_record_json(record,path),"save ghost");
    auto read=load_record_json(path);
    require(bool(read),"load ghost");
    auto pose=sample_ghost_at(*read,50,world);
    require(pose && pose->vehicle==VehicleId::Trail,"trail ghost");
    auto& m=pose->motion;
    auto eq=[](double a,double b){return std::abs(a-b)<1e-10;};
    require(eq(m.front,.04) && eq(m.rear,.06) && eq(m.foot,.5) && eq(m.pitch,.15) && eq(m.lean,.2)
        && eq(m.stand,.4) && eq(m.tuck,.3) && eq(m.pedal,3.15+std::acos(-1.)),"ghost interpolation");
    std::ifstream input(path);
    std::string json((std::istreambuf_iterator<char>(input)),{});
    input.close();
    json.resize(json.find("\"samples\""));
    std::ofstream(path)<<json<<R"("samples":[[0,-174,0,45,0,4,0,0],[100,-173.6,0,45,0,4,0.4,0]]})";
    read=load_record_json(path);
    require(read && read->samples.back().motion.front==0 && read->samples.back().travel==.4,"legacy ghost");
}
void contacts() {
    PeerRide race;
    Rider rider;
    rider.speed=10;
    RivalPose target;
    target.seat=2;
    target.position={2.01,0,0};
    target.speed=4;
    race.poses={&target,1};
    auto road=[](double,double){return true;};
    double x=.10,z=0;
    Vec3 sent;
    race.send=[&](int id,double a,double b){require(id==2,"seat"); sent={a,0,b};};
    race.resolve(rider,x,z,10,road);
    require(std::abs(x-.015)<1e-12 && std::abs(rider.speed-6.34)<1e-12 &&
            std::abs(sent.x-3.66)<1e-12 && rider.rival_impacts==1,"rear-end transfer");
    require(!race.impulse(rider,2,{-1,0,0},709.9) && race.impulse(rider,2,{0,0,2},710)
            && rider.rival_drift.z==2 && !race.impulse(rider,3,{0,0,7},710),"pair cooldown and drift");
    target.pose_age_ms=651;
    x=.10;
    race.resolve(rider,x,z,1500,road);
    require(x==.1 && rider.rival_impacts==2,"stale pose");
    target.pose_age_ms=0;
    race.resolve(rider,x,z,1510,[](double,double){return false;});
    require(x==0,"separation blocked by curb");
    rider.speed=8;
    target.position={6,0,0};
    for (int k=0;k<180;++k) race.player_draft(rider,1./120,true);
    require(rider.draft_charge==.9999999999999974 && rider.drafting,"wake step 180");
    race.player_draft(rider,1./120,true);
    require(rider.draft_charge==1 && rider.drafting,"wake step 181");
    target.position.z=1.6;
    require(race.player_draft(rider,1./120,true).thrust==1.3 && rider.draft_burst>0,"slingshot");
    race={};
    race.chasing=true;
    target.position.z=0;
    race.poses={&target,1};
    race.player_draft(rider,1./120,true);
    require(!rider.drafting && !rider.draft_burst,"chase has no race wake");
}
}
int main() try {
    contacts();
    auto params=load_sim_params("baselines/hk-dam-r5/params.json");
    MapWorldQuery world("assets/maps/tai-tam-tuk/world.fzwq",params.flyover_clearance);
    ghost_check(world);
    auto fixture=parse_json_file("build/drive-v8.json");
    const auto collision=parse_json_file("baselines/hk-dam-r5/drive-collision.json");
    int revised=0;
    int failures=0,total=0;
    std::set<std::string> coverage;
    for (auto& test:fixture.as_array()) {
        const auto name=test.at("name").as_string();
        const auto vehicle=test.at("vehicle").as_string()=="bike"?VehicleId::Bike:VehicleId::Trail;
        const auto& weather=params.weather_for(test.at("weather").as_string());
        auto mode=parse_ride_mode(test.at("rideMode").as_string());
        params.course.spawn.x=test.at("x").as_number();
        params.course.spawn.z=test.at("z").as_number();
        params.course.heading=test.at("angle").as_number();
        auto r=make_vehicle_rider(vehicle,build_vehicle_tuning(vehicle,{}),params,world);
        r.speed=test.at("speed").as_number();
        bool failed=false;
        std::map<std::string,double> maxima;
        int tick=0;
        // v8 supplies every input and unchanged field. Only the rotated parapet
        // slide and the smaller cliff hull have reviewed post-contact overrides.
        const auto& steps=test.at("steps").as_array();
        const int first=name=="sprint-pro" ? 624 : name=="wall-trail" ? 19 : -1;
        const auto* changes=first<0 ? nullptr : &collision.at(name).as_array();
        if (changes) {
            require(first+changes->size()==steps.size(),"collision suffix length");
            ++revised;
        }
        for (const auto& row:steps) {
            DriveInput in{};
            in.tick=tick; in.t_ms=tick*params.clock.step_ms;
            in.gas_pressure=row.at("gas").as_number();
            in.brake_pressure=row.at("brake").as_number();
            in.gas=in.gas_pressure>0;
            in.digital_brake=in.brake=in.brake_pressure>0;
            in.brake_press=row.at("serial").as_int();
            in.has_steering=true;
            in.steering=row.at("steer").as_number();
            in.left=in.steering<0;
            in.right=in.steering>0;
            in.sprint=row.at("sprint").as_int()!=0;
            const auto before=r.position;
            move_cyclist(r,in,params.clock.physics_step,false,tick*params.clock.physics_step,in.t_ms,weather,mode,true,world,params);
            // Geometry checks independent of recorded state values.
            if (name=="sprint-pro" && tick==624) {
                const double dx=r.position.x-before.x, dz=r.position.z-before.z;
                require(dx>0 && std::abs(std::atan2(dz,dx)-.37615)<=1e-11,"parapet tangent");
            }
            if (name=="wall-trail" && tick>=19 && tick<=24) {
                const double dx=r.position.x-before.x, dz=r.position.z-before.z;
                if (tick<24) require(dx>0 && std::abs(std::atan2(dz,dx)-1.3)<=1e-11,"empty cliff corner");
                else require(r.speed==0 && dx==0 && dz==0,"solid cliff face");
            }
            auto expected_field=[&](const char* key) -> const JsonValue& {
                if (changes && tick>=first) {
                    if (auto* field=changes->at(tick-first).find(key)) return *field;
                }
                return row.at(key);
            };
            auto compare=[&](const char* key,double value,double expected) {
                const auto err=std::abs(value-expected);
                maxima[key]=std::max(maxima[key],err);
                if (!(err<=1e-11) && !failed) {
                    std::cerr<<std::setprecision(16)<<name<<" tick "<<tick<<" "<<key<<" got "<<value
                             <<" expected "<<expected<<" abs "<<err<<"\n";
                    failed=true;
                }
            };
            auto number=[&](const char* key,double value) {
                compare(key,value,expected_field(key).as_number());
                if (value>0) coverage.insert(key);
            };
            const auto& p=expected_field("p").as_array();
            compare("x",r.position.x,p[0].as_number());
            compare("y",r.position.y,p[1].as_number());
            compare("z",r.position.z,p[2].as_number());
            number("speed",r.speed); number("heading",r.heading); number("energy",r.energy);
            number("lean",r.lean); number("slip",r.slip); number("stand",r.stand); number("tuck",r.tuck);
            number("crash",r.crash_time); number("air",r.airtime); number("wall",std::max(0.,r.wall_until));
            number("pitch",r.terrain_contact.pitch);
            number("front",r.suspension.front.travel); number("rear",r.suspension.rear.travel);
            compare("puddle",r.in_puddle,expected_field("puddle").as_bool());
            compare("surface",r.surface_kind==expected_field("surface").as_string(),1);
            compare("hazard",r.hazard.value_or("")==expected_field("hazard").as_string(),1);
            coverage.insert(r.surface_kind);
            if (r.in_puddle) coverage.insert("puddle");
            if (r.hazard && coverage.insert("hazard").second) {
                // Keep the uninterrupted oracle run intact. Exercise the game boundary on a copy.
                Rider recovered=r;
                TimeTrialSession session;
                require(session.recover_hazard(recovered,world,params),"unhandled hazard");
                const auto p=recovered.position;
                require(!recovered.hazard && !recovered.speed && world.safe_to_ride(p.x,p.z,true,false)
                        && recovered.energy==r.energy && recovered.travel==r.travel,"unsafe rejoin");
                CustomRoute route;
                route.start_pos=p;
                route.gates={RouteGate{p,{1,0,0}},RouteGate{{p.x+10,p.y,p.z},{1,0,0}}};
                session.start_route(route,BudgetClass::Open,"day",{},0,false,true);
                recovered=r;
                recovered.hazard="cliff";
                recovered.drop_origin=p;
                require(!session.recover_hazard(recovered,world,params) && !session.elapsed_ms(),"premature cliff reset");
                recovered.drop_origin.reset();
                recovered.hazard="cliff";
                require(session.recover_hazard(recovered,world,params) && session.elapsed_ms()==2000 &&
                        session.next_gate()==1 && !recovered.speed,"race rejoin penalty or gate");
            }
            ++tick;
        }
        double maxerr=0;
        for(auto& [_,err]:maxima) maxerr=std::max(err,maxerr);
        std::cout<<name<<" steps "<<tick<<" max "<<maxerr<<" position "
                 <<std::max({maxima["x"],maxima["y"],maxima["z"]})<<" speed "<<maxima["speed"]<<'\n';
        failures+=failed;
        total+=tick;
    }
    for(auto id:{"gravel","grass","paved","air","wall","crash","puddle","stand","tuck","hazard"})
        require(coverage.contains(id),id);
    require(revised==2 && total==4970,"drive coverage");
    require(failures==0,"v8 divergence");
    std::cout<<"[PASS] v8 "<<total<<" steps and multiplayer contacts\n";
    return 0;
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
