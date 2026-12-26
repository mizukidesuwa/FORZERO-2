#include "app/garage.hpp"
#include "app/trail_mesh.hpp"
#include "race/practice_session.hpp"
#include "sim/bike_bench.hpp"
#include "world/map_world_query.hpp"
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>

using namespace forzero;
namespace {
constexpr auto moto=VehicleId::Trail;
using B=BudgetClass;
void check(bool ok,const std::string& why) {
    if(!ok) throw std::runtime_error(why);
}
BikeComponent& part(BikeAssembly& kit,std::string_view mount) {
    for(auto& item:kit.items) if(item.mount==mount) return item;
    throw std::runtime_error(std::string(mount));
}
void detach(BikeAssembly& kit,std::string_view mount) {
    std::erase_if(kit.items,[&](const auto& i){return i.mount==mount;});
}
DrivingTuning setup(const BikeAssembly& kit,double share=0) {
    check(valid_assembly(kit),"invalid fixture");
    DrivingTuning t;
    t.assembly=kit;
    t.front_brake_share=share;
    project_assembly(t);
    return t;
}

void catalogue() {
    int n=0;
    for(auto& tyre:slot_option_keys(moto,0))
    for(auto& drive:slot_option_keys(moto,1))
    for(auto& suspension:slot_option_keys(moto,2))
    for(auto& brake:slot_option_keys(moto,3))
    for(auto& boost:slot_option_keys(moto,4)) {
        const BikeParts parts{tyre,drive,suspension,brake,boost};
        auto kit=split_vehicle_assembly(moto,parts);
        auto t=setup(kit);
        const auto m=resolve_assembly(kit);
        check(m.parts==parts && m.rideable && m.chain && m.sprint &&
              validate_build_projection(moto,parts,t),"round-trip five slots");
        for(auto budget:{B::Cap400,B::Cap700,B::Open,B::Party}) {
            const auto a=summarize_budget(moto,parts,budget),b=summarize_build(moto,parts,budget,t);
            check(a.total_price==b.total_price && a.valid==b.valid && a.illegal==b.illegal && a.over==b.over,"split changed price");
        }
        ++n;
    }
    std::cout<<"[PASS] "<<n<<" quick builds split, rejoined and priced on four budgets\n";
}

struct Track {
    SimParams params=load_sim_params("baselines/hk-dam-r5/params.json");
    MapWorldQuery world{"baselines/hk-dam-r5/world-tai-tam-tuk-r5.json",params.flyover_clearance};
    Rider make(const BikeParts& p,const DrivingTuning& t) {
        return make_vehicle_rider(moto,build_tuned_vehicle(moto,p,t,params.cornering.landing_stability_cap),params,world);
    }
    void step(Rider& r,DriveInput in,int tick,const char* weather="day",RideMode mode=RideMode::Advanced) {
        in.tick=tick;
        in.t_ms=tick*params.clock.step_ms;
        const auto dt=params.clock.physics_step;
        move_cyclist(r,in,dt,false,tick*dt,in.t_ms,params.weather_for(weather),mode,true,world,params);
    }
};

void equivalent(const Rider& a,const Rider& b,int tick,const std::string& name) {
    auto compare=[&](const char* key,double x,double y) {
        if(x!=y || !std::isfinite(x)) throw std::runtime_error(name+" tick "+std::to_string(tick)+" "+key+
            " delta="+std::to_string(x-y));
    };
#define COMPARE(field) compare(#field,a.field,b.field)
    COMPARE(position.x);COMPARE(position.y);COMPARE(position.z);COMPARE(heading);COMPARE(speed);
    COMPARE(steering);COMPARE(lean);COMPARE(gear);COMPARE(shift);COMPARE(rpm);COMPARE(brake);
    COMPARE(throttle);COMPARE(front_grip);COMPARE(rear_grip);COMPARE(front_slip);COMPARE(rear_slip);
    COMPARE(suspension.front.travel);COMPARE(suspension.rear.travel);COMPARE(energy);COMPARE(boost_bonus);
    COMPARE(crash_time);
    check(a.hazard==b.hazard && a.skill==b.skill,"hazard or boost diverged at "+std::to_string(tick));
#undef COMPARE
}
void parity(Track& road) {
    int steps=0;
    auto builds=vehicle_presets(moto);
    builds.push_back({"used","",{"usedSlick","climb","usedFrame","linked","quickEngage"}});
    builds.push_back({"party","",{"glue","rocket","gravity","frontDisc","longDrive"}});
    builds.push_back({"power","",{"stock","capacitor","stiff","linked","stock"}});
    for(const auto& preset:builds)
    for(auto weather:{"day","rain"})
    for(auto mode:{RideMode::Standard,RideMode::Advanced,RideMode::Pro}) {
        DrivingTuning old;
        if(mode==RideMode::Pro) old={-.25,.5,.25,-.5};
        auto custom=old;
        custom.assembly=trail::split(preset.parts);
        project_assembly(custom);
        auto a=road.make(preset.parts,old),b=road.make({},custom);
        for(int i=0;i<600;++i) {
            DriveInput input;
            input.gas=i<370 || i>510;
            input.sprint=i>=95 && i<310;
            input.brake=input.digital_brake=i>=370 && i<490;
            input.brake_press=input.brake?1:0;
            input.left=i>=220 && i<255;
            input.right=i>=286 && i<328;
            road.step(a,input,i,weather,mode);
            road.step(b,input,i,weather,mode);
            equivalent(a,b,i,preset.id);
            ++steps;
        }
    }
    std::cout<<"[PASS] "<<steps<<" paired fixed steps, 8 builds x dry/wet x 3 modes, exact match\n";
}
void mechanical(Track& track) {
    auto bench=[&](const auto& kit){return run_vehicle_bench(track.params,moto,{},setup(kit));};
    const auto stock=trail::split({});
    const auto base=bench(stock);
    check(base==run_vehicle_bench(track.params,moto,{},{}),"unchanged stock bench");
    auto low=stock,rev=stock;
    part(low,"engine").key="torque";
    part(rev,"engine").key="rev";
    const auto a=bench(low),b=bench(rev);
    std::cout<<"0-20 s, flat km/h: stock "<<base.accel_0_20_s<<", "<<base.flat_kmh
        <<" torque "<<a.accel_0_20_s<<", "<<a.flat_kmh<<" rev "<<b.accel_0_20_s<<", "<<b.flat_kmh<<"\n";
    check(a.accel_0_20_s<base.accel_0_20_s && base.accel_0_20_s<b.accel_0_20_s &&
          a.flat_kmh<base.flat_kmh && base.flat_kmh<b.flat_kmh,"engine tradeoff");
    for(auto missing:{"engine","chain","gearbox","final"}) {
        auto kit=low;
        detach(kit,missing);
        check(resolve_trail(kit).rideable && !resolve_trail(kit).chain,"roller");
        const auto result=bench(kit);
        check(result.accel_0_20_s<0 && result.flat_kmh<0 && result.sprint_peak_kmh<0 && result.brake_30_m>0,"roller bench");
        auto rider=track.make({},setup(kit));
        rider.throttle=1;
        rider.rocket_time=1;
        rider.boost_bonus=1;
        DriveInput gas;gas.gas=gas.sprint=true;
        track.step(rider,gas,0);
        check(!rider.throttle && !rider.boost_bonus && !rider.rocket_time && rider.skill.empty(),"residual throttle or boost");
    }
    for(auto missing:{"chassis","fork","shock","frontTyre","rearTyre"}) {
        auto kit=stock;detach(kit,missing);
        check(!resolve_trail(kit).rideable && bench(kit)==BikeBenchResult{},"draft on road");
    }
    auto kit=stock;
    detach(kit,"boost");
    check(bench(kit).sprint_peak_kmh<0 && bench(kit).flat_kmh==base.flat_kmh,"boost bypass");
    detach(kit,"frontBrake");
    const auto rear=bench(kit);
    check(rear.brake_30_m>base.brake_30_m,"rear brake only");
    detach(kit,"rearBrake");
    check(bench(kit).brake_30_m<0 && bench(kit).wet_brake_30_m<0,"no brake");
    kit=stock;
    part(kit,"rearTyre").key="mud";
    part(kit,"fork").key="soft";
    part(kit,"shock").key="stiff";
    part(kit,"frontBrake").key="frontDisc";
    auto rider=track.make({},setup(kit,.65));
    const auto& bike=rider.bike;
    check(bike.rear_tyre && bike.rear_tyre->gravel_grip!=bike.gravel_grip &&
          bike.independent_brakes && bike.independent_brakes->front.power!=bike.independent_brakes->rear.power &&
          bike.front_brake_share==.65,"independent contacts");
    rider.has_front_load=true;
    rider.front_load=.75;
    auto paired=rider;
    paired.bike.trail.rear_spring=TrailDrive::Paired;
    update_suspension(rider,.01,"soft",nullptr,track.params);
    update_suspension(paired,.01,"soft",nullptr,track.params);
    check(rider.suspension.front.travel==paired.suspension.front.travel &&
          rider.suspension.rear.travel!=paired.suspension.rear.travel,"rear spring controls front");
    auto short_final=stock,long_final=stock;
    part(short_final,"final").teeth=51;
    part(long_final,"final").teeth=39;
    const auto quick=bench(short_final),fast=bench(long_final);
    check(quick.accel_0_20_s<fast.accel_0_20_s && quick.flat_kmh<fast.flat_kmh,"final drive");
    for(int g=0;g<5;++g) {
        auto custom=stock;
        custom.items.push_back({trail::gear_mount[g],"stock",trail::stock_teeth[g]+1});
        auto r=track.make({},setup(custom));
        for(int n=0;n<5;++n) check((r.bike.trail.reduction[n]>1)==(g==n),"wrong gear");
        auto ref=track.make({},{});
        r.speed=ref.speed=trail_gear_speed(r.bike,g,track.params);
        r.gear=ref.gear=g;
        transmission(r,.01,track.params);
        transmission(ref,.01,track.params);
        check(r.rpm>ref.rpm,"gear did not change RPM");
        r.speed=ref.speed+=.01;
        transmission(r,.01,track.params);
        transmission(ref,.01,track.params);
        check(r.gear==std::min(4,g+1) && ref.gear==g,"auto shift boundary");
    }
    std::cout<<"[PASS] engine curves, five gear thresholds, sprockets, split brakes, tyres, springs, missing parts\n";
}

void spring_response(Track& track) {
    const auto& params=track.params;
    auto stock=trail::split({});
    int cases=0;
    for(auto rate:{"stock","soft","stiff"}) {
        part(stock,"fork").key=rate;
        part(stock,"shock").key=rate;
        auto response=[&](const BikeAssembly& kit) {
            auto r=track.make({},setup(kit));
            r.has_front_load=true;
            std::array<double,2> travel{};
            for(int i=0;i<180;++i) {
                r.front_load=i<45?.75:i<90?.3:params.chassis_for(moto).front;
                update_suspension(r,params.clock.physics_step,r.bike.suspension_part,nullptr,params);
                const auto& a=r.suspension;
                for(const auto* axle:{&a.front,&a.rear})
                    check(std::isfinite(axle->travel) && std::abs(axle->travel)<.16 && std::isfinite(axle->rate) &&
                          std::isfinite(axle->contact),"unstable spring");
                travel[0]+=std::abs(a.front.travel);
                travel[1]+=std::abs(a.rear.travel);
            }
            return travel;
        };
        const auto reference=response(stock);
        for(int axle:{0,1}) for(int k=-20;k<=20;k+=5) for(int d=-20;d<=20;d+=5) {
            auto kit=stock;
            kit.suspension[axle]={k,d};
            auto moved=response(kit);
            check(moved[1-axle]==reference[1-axle],"trim on wrong axle");
            check((moved[axle]==reference[axle])==(!k && !d),"stiffness or damping ignored");
            check(resolve_trail(kit).price==resolve_trail(stock).price,"spring trim changes price");
            ++cases;
        }
    }
    for(int k:{-25,25,-4,7}) {
        auto invalid=stock;
        invalid.suspension[0].stiffness=k;
        check(!valid_assembly(invalid),"accepted invalid stiffness");
    }
    auto orphan=stock;
    orphan.suspension[1].damping=10;
    detach(orphan,"shock");
    check(!valid_assembly(orphan),"missing shock carries damping");
    auto bike=split_bike({},{});
    bike.suspension[0].stiffness=5;
    check(!valid_assembly(bike),"motorcycle trim leaked onto bicycle");
    PracticeSetup history;
    auto key=[&](const DrivingTuning& t) {
        return history.key("road",t.assembly->vehicle,SkyMode::Clear,RideMode::Advanced,{},t);
    };
    const auto previous=key(setup(stock));
    check(key(setup(stock))==previous,"fresh practice key every tick");
    stock.suspension[1]={5,10};
    check(key(setup(stock))!=previous,"practice ignored suspension");
    bike=split_bike({},{});
    bike.items.push_back({"cog","stock",17});
    const auto before=key(setup(bike));
    bike.engaged=17;
    check(before==key(setup(bike)),"bicycle shift erased practice");
    std::cout<<"[PASS] "<<cases<<" front/rear suspension responses, damping ranges, practice setup changes\n";
}

void shifts(Track& track) {
    auto kit=trail::split({});
    kit.engaged=2;
    kit.items.push_back({"gear2","stock",27});
    auto rider=track.make({},setup(kit));
    check(rider.gear==1,"manual launch");
    auto& p=track.params;
    auto shift=[&](int dir) {return shift_trail(rider,dir,p);};
    check(shift(-1) && !shift(1) && rider.gear==0,"shift lock");
    DriveInput gas;
    gas.gas=true;
    // The height is relative to the unrounded position. Only the heading
    // has four decimal places. Motion channels are kept at full precision.
    const double x=-.12361, z=2.34521;
    const auto frame=make_ghost_sample(83.333333, {
        {x,track.world.ride_elevation(x,z)+.45678,z},-.12346,2.45678,3.98765,-.31261,
        moto,{.1234567}},track.world);
    check(frame.t_ms==83.333 && frame.x==-.124 && frame.y_rel==.457 && frame.z==2.345 &&
          frame.heading==-.1235 && frame.speed==2.457 && frame.travel==3.988 &&
          frame.steering==-.313 && frame.motion.lean==.1234567,"ghost recording precision");
    PracticeSession practice;
    std::vector<Rider> samples;
    for(int i=0;i<=480;++i) {
        if(i==130 || i==144 || i==240) check(shift(1),"upshift blocked");
        if(i==200) check(shift(-1),"downshift blocked");
        if(i==125) check(!rider.gear,"manual auto-shifted");
        if(i>=144 && i<=240) samples.push_back(rider);
        practice.record_pre_step(i,i*p.clock.physics_step,i*p.clock.step_ms,rider,gas,"trail-test");
        track.step(rider,gas,i);
    }
    const auto& weather=p.weather_for("day");
    check(practice.anchor_section_from_history(2.,.8,rider,track.world,weather,RideMode::Advanced,p),"anchor");
    for(int attempt=0;attempt<2;++attempt) {
        if(attempt) check(practice.restart_section(rider,track.world,weather,RideMode::Advanced,p),"retry");
        for(int i=144;i<=240;++i) {
            if(i>144) practice.step_lead_in(rider,track.world,weather,RideMode::Advanced,p);
            equivalent(samples[i-144],rider,i,"manual takeover");
        }
        check(practice.phase()==PracticePhase::Active,"no takeover");
        const auto ghost=practice.practice_ghost(track.world);
        const auto& start=samples.back();
        check(ghost && ghost->vehicle==moto && ghost->motion.pedal==0 &&
              std::abs(ghost->position.x-start.position.x)<=.000501 &&
              std::abs(ghost->position.z-start.position.z)<=.000501 &&
              std::abs(ghost->heading-start.heading)<=.000051 &&
              std::abs(ghost->travel-start.travel)<=.000501,"section ghost at takeover");
    }
    std::cout<<"[PASS] manual start, lockout, shifts on snapshot and takeover boundaries, retry\n";
}

void geometry() {
    const auto source=load_mesh_pack("assets/vehicles/trail.fzmesh");
    const auto original=source.find("trail_wheel")->vertices;
    const auto paint=vehicle_paint(moto,"bay");
    TrailStylePack styled;
    GarageModels view;
    const BikeStyle look{2,2,1,3,2};
    auto project=[&](const BikeAssembly& kit) {
        const auto m=resolve_trail(kit);
        check(styled.select(source,look,paint,m.parts,kit),"mesh change skipped");
        check(!styled.select(source,look,paint,m.parts,kit),"mesh rebuilt on identical hardware");
        const auto& model=styled.model;
        for(auto& mesh:model.submeshes) {
            check(mesh.vertices.size()==mesh.vertex_count*11 && mesh.indices.size()==mesh.index_count &&
                  mesh.index_count%3==0 && mesh.index_count,"invalid mesh "+mesh.name);
            for(auto coord:mesh.vertices) check(std::isfinite(coord),"invalid component position");
            for(auto index:mesh.indices) check(index<mesh.vertex_count,"invalid component index");
        }
        view.project(moto,model,.43f,true);
        check(view.trail_front==m.front_wheel && view.trail_rear==m.rear_wheel,"wheel contact mask");
        return view.trail.size();
    };
    const auto stock=trail::split({});
    const auto complete=project(stock);
    check(complete>0 && styled.model.find("trail_front_wheel") && styled.model.find("trail_rear_wheel"),
          "unavailable split wheels");
    for(auto mount:GarageState::trail_mounts) {
        auto kit=stock;
        detach(kit,mount);
        check(project(kit)<complete,"removed part still visible "+std::string(mount));
    }
    auto kit=stock;
    kit.items.clear();
    check(!project(kit),"empty draft");
    for(auto mount:GarageState::trail_mounts) {
        auto single=stock;
        single.items={part(single,mount)};
        project(single);
    }
    kit=stock;
    part(kit,"frontTyre").key="road";
    part(kit,"rearTyre").key="mud";
    part(kit,"engine").key="rev";
    part(kit,"frontBrake").key="frontDisc";
    part(kit,"rearBrake").key="linked";
    part(kit,"final").teeth=54;
    project(kit);
    check(styled.model.find("trail_front_wheel")->index_count<styled.model.find("trail_rear_wheel")->index_count &&
          source.find("trail_wheel")->vertices==original,"stock wheel mutated or no tread difference");
    std::cout<<"[PASS] motorcycle meshes, detached mounts, tyre contact, cache and geometry bounds\n";
}

void editor_history() {
    using G=GarageState;
    G garage;
    PlayerProfile profile;
    int row=0;
    auto cmd=[&](int code) {
        auto res=garage.command(code,moto,row,profile.trail_parts,B::Open,profile.trail_paint_id,profile);
        if(res.install) {
            profile.trail_parts=*res.install;
            profile.trail_tuning=*res.tuning;
            profile.trail_draft.reset();
        } else garage.save_draft(profile,moto,profile.trail_parts,profile.trail_tuning);
        return res;
    };
    cmd(G::asm_open);
    cmd(G::asm_trail_next+5);
    cmd(G::asm_trail_next+4);
    cmd(G::asm_spring_more+1);
    cmd(G::asm_spring_less+2);
    cmd(G::asm_trail_detach+3);
    check(garage.draft->assembly->suspension[0]==SpringTrim{} &&
          garage.draft->assembly->suspension[1].stiffness==-5,"wrong trim cleared on detach");
    check(garage.can_undo(profile.trail_tuning),"staged undo available");
    cmd(G::undo_setup);
    check(garage.draft->assembly->suspension[0].damping==5,"front damper not restored");
    cmd(G::asm_mode_more);
    cmd(G::asm_select_gear+2);
    cmd(G::asm_tooth_more);
    auto custom=garage.draft;
    check(profile.trail_draft && custom==profile.trail_draft->tuning && !profile.trail_tuning.assembly,"preview installed");
    auto rejected=garage.command(G::asm_install,moto,row,profile.trail_parts,B::Open,profile.trail_paint_id,profile,10);
    check(!rejected.install && !rejected.toast.empty() && garage.draft==custom,"room budget bypass");
    cmd(G::stock);
    cmd(G::cancel);
    check(garage.draft==custom,"factory preview discarded edits");
    cmd(G::library_page);
    garage.edit_style(G::open_style,profile,profile.trail_paint_id,moto);
    garage.edit_style(G::cancel_style,profile,profile.trail_paint_id,moto);
    check(garage.in_library && garage.draft==custom,"library preview discarded edits");
    cmd(G::library_page);
    cmd(G::asm_trail_detach+7);
    check(!garage.draft->assembly->engaged && !find_component(*garage.draft->assembly,"gear3"),"orphaned gearbox");
    cmd(G::undo_setup);
    check(custom==garage.draft && cmd(G::asm_install).install && profile.trail_tuning==custom,"install after undo");
    cmd(G::asm_trail_page+3);
    check(!garage.draft && garage.can_undo(profile.trail_tuning) &&
          cmd(G::asm_undo).install && profile.trail_tuning.is_neutral(),"undo installed");
    check(garage.can_redo(profile.trail_tuning) &&
          cmd(G::redo_setup).install && profile.trail_tuning==custom,"redo installed");
    cmd(G::asm_save_copy);
    auto& saved=profile.loadouts.trail.back();
    saved.look={1,2,1,1,2};
    saved.paint_id="red";
    cmd(G::library_page);
    cmd(G::asm_open);
    cmd(G::asm_trail_next+5);
    garage.reset();
    garage.resume_draft(profile,moto);
    check(garage.donor && garage.donor->look==saved.look && garage.donor->paint_id==saved.paint_id,
          "resumed draft lost paint");
    check(cmd(G::asm_install).install && profile.trail_look==saved.look && profile.trail_paint_id=="red" &&
          profile.paint_id=="classic" && profile.look==BikeStyle{},"vehicle style bleed");
    std::cout<<"[PASS] editor gearbox detach, part undo, install, build undo/redo and draft appearance\n";
}

void contracts() {
    auto kit=split_vehicle_assembly(moto,{});
    kit.engaged=1;
    part(kit,"engine").key="torque";
    part(kit,"rearTyre").key="mud";
    part(kit,"fork").key="soft";
    part(kit,"shock").key="stiff";
    part(kit,"frontBrake").key="frontDisc";
    kit.suspension[0]={5,-15};
    kit.suspension[1]={-15,20};
    part(kit,"final").teeth=46;
    kit.items.push_back({"gear2","stock",27});
    auto t=setup(kit,.6);
    const auto p=canonicalize_build(moto,{},t);
    auto cost=summarize_build(moto,p,B::Cap400,t);
    check(cost.over==230 && cost.total_price==630 && !cost.valid && summarize_build(moto,p,B::Cap700,t).valid,"630 build");
    check(build_within_limits(moto,p,t,630,false) && !build_within_limits(moto,p,t,629,false),"canonical trail room cap");
    check(!budget_swap(moto,p,0,B::Cap400,t),"automatic strip");
    check(!summarize_build(VehicleId::Bike,p,B::Party,t).valid,"cross-vehicle cost");
    auto illegal=kit;
    part(illegal,"rearTyre").key="glue";
    const auto magic=setup(illegal);
    check(!summarize_build(moto,p,B::Open,magic).valid && summarize_build(moto,p,B::Party,magic).valid,"rear glue bypass");
    for(auto malformed:std::vector<BikeComponent>{{"ring","stock",45},{"fork","stock"},{"gear1","stock",54},
        {"gear5","stock",14},{"gear2","stock",25},{"extra","stock"}}) {
        auto copy=kit;
        copy.items.push_back(malformed);
        if(malformed.mount=="gear1") check(valid_assembly(copy),"gear1 range");
        else check(!valid_assembly(copy),"bad part accepted "+malformed.mount);
    }
    auto cross=kit;cross.vehicle=VehicleId::Bike;
    check(!valid_assembly(cross),"bike accepts engine");
    auto invalid=kit;invalid.engaged=6;
    check(!valid_assembly(invalid),"gear 6");
    invalid=kit;detach(invalid,"gearbox");
    check(!valid_assembly(invalid),"orphan gear");
    GarageLoadout build{"林道试装",p,"red",{1,2,1,3,1},t};
    auto text=share_loadout(moto,build);
    auto copy=read_shared_loadout(text);
    check(copy && copy->vehicle==moto && copy->build==build,"loadout sharing");
    text.replace(text.find("torque"),6,"unknown");
    check(!read_shared_loadout(text),"silently accepted invalid engine");
    RideFeedback feedback;
    feedback.gravel=450;
    auto offroad=feedback.advice(moto,p,1000,t);
    check(offroad && offroad->tuning.assembly && offroad->parts.tyres=="mud" && offroad->tuning.rear_tyre=="mud" &&
          part(*offroad->tuning.assembly,"engine").key=="torque","mixed tyres advice");
    feedback.climb=500;
    auto climb=feedback.advice(moto,p,1000,t);
    check(climb && climb->parts.gears=="climb" && part(*climb->tuning.assembly,"gear2").teeth==27 &&
          climb->tuning.assembly->engaged==1 && build_cost(moto,climb->parts,B::Cap700,climb->tuning).over==90,"climb advice");
    auto path=std::filesystem::temp_directory_path()/("fz-trail-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".json");
    RunRecord rec;
    rec.vehicle=moto;rec.parts=p;rec.tuning=t;
    rec.campus="test";rec.route_id="test";rec.budget_class="cap700";
    rec.weather="day";rec.time_ms=5200;
    rec.samples={{0,0,0,0,0,0,0,0},{5200,5,0,0,0,0,0,0}};
    rec.splits_ms={5200};
    check(save_record_json(rec,path.string()),"write PB");
    auto restored=load_record_json(path.string());
    std::filesystem::remove(path);
    check(restored && restored->parts==p && restored->tuning==t,"PB lost setup");
    std::cout<<"[PASS] price, malformed parts, party, room limits, sharing, suggestions and PB\n";
}
} // namespace

int main() try {
    Track track;
    catalogue();
    parity(track);
    mechanical(track);
    spring_response(track);
    shifts(track);
    geometry();
    editor_history();
    contracts();
    return 0;
} catch(const std::exception& e) {
    std::cerr<<"[FAIL] "<<e.what()<<"\n";
    return 1;
}
