#include "race/activities.hpp"
#include "race/playback.hpp"
#include "world/map_library.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace forzero {
// The runner position must stay hidden during countdown and after line of sight is lost.
struct ActivityProbe {
    static GhostPose runner(const ActivitySession& s) { return s.runner_.value(); }
};
}

namespace {
using namespace forzero;
using Phase = ActivityPhase;
constexpr double dt = 1./120;
double max_position_error = 0, max_guide_error = 0, max_rejoin_error = 0;
int samples = 0, legs = 0, recoveries = 0, instructions = 0;
void check(bool condition, const std::string& label) {
    if (!condition) throw std::runtime_error(label);
}
void near(double x, double y, const std::string& label, double eps = 1e-8) {
    if (!(std::abs(x-y) <= eps))
        throw std::runtime_error(label + " expected " + std::to_string(y) + ", got " + std::to_string(x));
}
Vec3 at(const RoadsideLandmark* site) { return {site->x, site->y, site->z}; }

void settlement(MapWorldQuery& world, const OfficialCourse& course, const WorkshopNetwork* network) {
    const auto id = world.campus();
    Rider rider;
    ActivityProgress progress;
    ActivitySession s;
    const auto step = [&](double seconds) { return s.step(seconds,rider,world,progress,network); };
    const auto start = [&](bool unranked = false) {
        rider.position = course.route.start_pos;
        check(s.start_chase(world,course,VehicleId::Bike,false,431,"day",progress,network,nullptr,unranked),
              id + " restart");
        check(!s.rejoin(rider,world) && step(3).go, id + " wait for start");
    };
    start();
    rider.position = ActivityProbe::runner(s).position;
    check(step(dt).finished && s.phase()==Phase::Caught && s.new_best(),id + " contact");
    const auto first = s.best_ms();
    check(progress.wins==1 && progress.attempts==1 && progress.best_ms.size()==1 && !step(dt).save,
          id + " first win");
    start();
    near(s.best_ms(), first, id + " restore best");
    rider.position.y += 100;
    check(!step(1).finished && !s.visible_runner(),id + " hidden");
    rider.position = ActivityProbe::runner(s).position;
    check(step(dt).finished && s.phase()==Phase::Caught && !s.new_best(),id + " slower second win");
    near(s.best_ms(), first,id + " keep record");
    start(true);
    rider.position = ActivityProbe::runner(s).position;
    check(!step(dt).save && s.phase()==Phase::Caught && progress.wins==2 && progress.attempts==2,
          id + " unranked");
    start();
    rider.position.y += 100;
    Playback playback;
    TimeTrialSession trial;
    playback.bind("",world);
    playback.record(dt,rider,0,0,trial,s,world);
    const auto elapsed = (course.loop ? 2 : 1) * course.bike.gold_ms / 1000 + 20;
    const auto event = step(elapsed);
    playback.record(elapsed,rider,elapsed,elapsed,trial,s,world);
    check(playback.open_result() && playback.data().finish=="已逃脱" && playback.comparing(),
          id+" pursuit replay lost runner or outcome");
    near(playback.duration_ms(),s.elapsed_ms(),id+" pursuit duration");
    check(s.chase_review() && !s.chase_review()->sight_ms && !s.chase_review()->last_break,
          id+" no sighting should be inferred from replay");
    check(event.finished && event.save && s.phase()==Phase::Escaped && progress.wins==2 && progress.attempts==3,
          id + " escape");
}

void pursuit_replay() {
    // The return road passes two metres from the stationary hunter. The
    // target leaves lock range before the final sighting, then escapes.
    const auto stamp=std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    MapLibrary library(std::filesystem::path("build/scratch/explore-check")/stamp);
    library.load();
    const auto map=library.prepare("tools/activities/pursuit-pass.json");
    check(library.install(map) && !map->courses.empty(),"pass-by course");
    std::vector<MapDescriptor> catalog;
    library.publish(catalog);
    MapWorldQuery world(map->desc.world_path);
    const auto& course=map->courses.front();
    Rider hunter;
    hunter.position=course.route.start_pos;
    ActivitySession session;
    ActivityProgress progress;
    check(session.start_chase(world,course,VehicleId::Bike,true,42,"day",progress,nullptr),"pass-by start");
    TimeTrialSession trial;
    Playback playback;
    playback.bind("",world);
    double sight=0,lost=0;
    for (int tick=0;session.running() && tick<120*60;++tick) {
        const double lock=session.lock_ms();
        session.step(dt,hunter,world,progress,nullptr);
        if (session.visible_runner()) sight=session.elapsed_ms();
        if (lock && !session.lock_ms()) lost=session.elapsed_ms();
        playback.record(dt,hunter,tick*dt,tick*dt,trial,session,world);
    }
    const auto* review=session.chase_review();
    check(session.phase()==Phase::Escaped && review && review->sight_ms==sight && review->last_break &&
          review->last_break->at_ms==lost && review->last_break->reason==ChaseReview::Reason::Distance &&
          lost>0 && lost<sight && sight<session.elapsed_ms(),"expected two distinct pursuit moments");
    for (double at:{lost,sight}) {
        check(playback.has_pursuit_result() && playback.open_result(),"missing pursuit replay");
        playback.seek(at/playback.duration_ms());
        near(playback.time_ms(),at,"pursuit time");
        check(!playback.playing() && playback.comparing(),"moment should open paused");
        playback.stop();
    }
    std::cout<<"[PASS] pursuit held "<<review->last_break->held_ms<<" ms, lost "<<lost<<" ms, sight "<<sight
             <<" ms, finish "<<session.elapsed_ms()<<" ms\n";
    session.stop();
    check(!session.chase_review(),"review survived leaving result");
}

void contact_and_save(MapWorldQuery& world, const OfficialCourse& course) {
    // A stationary reference lets us test the strict distance, height and lock thresholds.
    Rider rider;
    rider.position = course.route.start_pos;
    const Vec3 pos = rider.position;
    RunRecord pb;
    pb.campus = world.campus();
    pb.route_id = course.route.id;
    pb.map_revision = world.map_revision();
    pb.time_ms = course.bike.author_ms;
    pb.splits_ms.resize(course.route.gates.size(),0);
    pb.splits_ms.back() = pb.time_ms;
    const double y = pos.y - world.ride_elevation(pos.x,pos.z);
    pb.samples = {{0,pos.x,y,pos.z}, {pb.time_ms,pos.x,y,pos.z}};
    ActivitySession s;
    ActivityProgress progress;
    for (const auto& revision : {"","obsolete"}) {
        ActivitySession stale, benchmark;
        auto old=pb;
        old.map_revision=revision;
        check(stale.start_chase(world,course,VehicleId::Bike,true,8,"rain",progress,nullptr,&old) &&
              benchmark.start_chase(world,course,VehicleId::Bike,true,8,"rain",progress,nullptr),
              "old PB chase fallback");
        for (double dt : {3., .1}) {
            stale.step(dt,rider,world,progress,nullptr);
            benchmark.step(dt,rider,world,progress,nullptr);
        }
        check(benchmark.distance()>1 && stale.distance()==benchmark.distance(),"old PB used as runner");
    }
    check(s.start_chase(world,course,VehicleId::Bike,true,8,"rain",progress,nullptr,&pb),"PB target");
    const auto step = [&](double seconds) { return s.step(seconds,rider,world,progress,nullptr); };
    check(step(3).go,"PB launch");
    rider.position.x += 3.1;
    step(.1);
    check(s.visible_runner() && !s.lock_ms() && !s.ping(), "strong lock radius");
    rider.position.x = pos.x + 2;
    check(!step(.649).finished && s.lock_ms()==649 && !s.chase_review(), "lock before threshold");
    const auto held=s;
    auto verify_break=[&](ActivitySession copy,Rider hunter,ChaseReview::Reason reason) {
        ActivityProgress ignored;
        const double sight=copy.elapsed_ms();
        copy.step(.01,hunter,world,ignored,nullptr);
        check(!copy.lock_ms() && !copy.chase_review(),"review leaked while live");
        hunter.position.y+=100;
        for (int n=0;copy.running() && n<60;++n) copy.step(10,hunter,world,ignored,nullptr);
        const auto* review=copy.chase_review();
        check(review && review->sight_ms && review->last_break && review->last_break->reason==reason &&
              review->last_break->held_ms==649 && copy.phase()==Phase::Escaped,"lost lock details");
        near(review->last_break->at_ms,sight+10,"first step without lock");
        near(*review->sight_ms,sight+(reason==ChaseReview::Reason::Distance?10:0),"last visible sample");
    };
    auto gap=rider;gap.position.x+=2;
    verify_break(held,gap,ChaseReview::Reason::Distance);
    gap=rider;gap.position.y+=1.61;
    verify_break(held,gap,ChaseReview::Reason::Height);
    world.add_obstacle_footprint(pos.x+1,pos.z,1.5,2,0,pos.y+4);
    verify_break(held,rider,ChaseReview::Reason::Obstructed);
    step(.01);
    check(!s.visible_runner() && s.ping() && !s.lock_ms(), "building occlusion breaks lock");
    world.clear_dynamic_obstacles();
    rider.position.y += 1.61;
    step(4.19);
    check(!s.visible_runner() && !s.ping(), "height and ping expiry");
    rider.position.y = pos.y;
    step(.1);
    const auto before = s.elapsed_ms();
    check(s.rejoin(rider,world) && !s.lock_ms(), "rejoin");
    near(s.elapsed_ms(),before+2000,"rejoin penalty");
    rider.position = pos;
    rider.position.x += 2;
    check(!step(.649).finished && step(.001).finished && s.phase()==Phase::Caught, "continuous lock");
    const auto* review=s.chase_review();
    check(review && review->last_break && review->last_break->reason==ChaseReview::Reason::Rejoin &&
          review->last_break->held_ms==100 && review->last_break->at_ms==before &&
          review->sight_ms==s.elapsed_ms(),"rejoin must mark the break before adding its penalty");
    progress.discovered[world.campus()].insert(std::string(roadside_landmarks(world.campus()).front().id));
    progress.total_deliveries = 5;
    progress.best_streak = 3;
    const std::string path = "build/activities-check/progress.json";
    check(progress.save(path),"write progress");
    ++progress.attempts;
    check(progress.save(path),"replace progress");
    ActivityProgress copy;
    check(copy.load(path) && copy==progress,"progress round trip");
    check(!copy.load("tools/activities/reference.json") && copy==progress,"reject invalid save without reset");
    const std::string damaged = "build/activities-check/damaged.json";
    std::ofstream(damaged) << "{\"schema\":\"forzero-activities-v1\"}";
    check(!copy.load(damaged) && copy==progress && !copy.save(damaged), "preserve damaged file");
    check(parse_json_file(damaged).as_object().size()==1,"damaged content retained");
}

void recover(MapWorldQuery& world, const OfficialCourse& course, const WorkshopNetwork* network, const JsonValue& data) {
    ActivitySession session;
    ActivityProgress progress;
    Rider rider;
    check(session.start_chase(world,course,VehicleId::Bike,false,1,"",progress,network), "rejoin start");
    check(session.step(3,rider,world,progress,network).go,"rejoin launch");
    for (const auto& sample : data.at("samples").as_array()) {
        const auto& p = sample.as_array();
        const auto label = world.campus() + " recovery " + std::to_string(recoveries);
        rider.position = {p[0].as_number(),p[1].as_number(),p[2].as_number()};
        rider.speed = 10;
        check(session.rejoin(rider,world) && !rider.speed,label);
        const auto actual = rider.position;
        const double error = std::hypot(actual.x-p[3].as_number(),actual.y-p[4].as_number(),actual.z-p[5].as_number());
        near(error,0,label + " position");
        near(wrap_angle(rider.heading-p[6].as_number()),0,label + " heading");
        max_rejoin_error = std::max(max_rejoin_error,error);
        ++recoveries;
    }
}

void workshop_chase(MapWorldQuery& world, const WorkshopNetwork& network) {
    const auto layout = network.build({"towerE","yuanN","yuanNW","core","coreN","eastHedgeE","suiE",
        "shoreNW","shoreN","wen","artsN","artsS","yu","towerE"});
    check(layout.status==WorkshopRoute::Status::Ready,"workshop loop");
    const auto designed = load_designed_courses(world,"assets/maps/zzu/designed.json");
    ActivityProgress progress;
    for (const auto vehicle : {VehicleId::Bike,VehicleId::Trail}) for (bool reverse : {false,true}) {
        const int laps = reverse ? 2 : 1;
        const auto route = layout.make_trial(world,"workshop","workshop",reverse,laps);
        const auto* compiled = find_official_course(designed,"clocktower-bay",reverse,laps);
        Rider rider;
        rider.vehicle = vehicle;
        rider.position = route.start_pos;
        for (bool strong : {false,true}) {
            ActivitySession live, expected;
            check(compiled && live.start_chase(world,route,vehicle,strong,32,"day",progress,&network) &&
                  expected.start_chase(world,*compiled,vehicle,strong,32,"day",progress,&network), "workshop benchmark");
            for (int i=0; i<1200; ++i) {
                live.step(dt,rider,world,progress,&network);
                expected.step(dt,rider,world,progress,&network);
                const auto a = ActivityProbe::runner(live), b = ActivityProbe::runner(expected);
                near(std::hypot(a.position.x-b.position.x,a.position.y-b.position.y,a.position.z-b.position.z),
                     0, "workshop chase trajectory");
            }
            check(live.running(),"workshop running");
            rider.position = ActivityProbe::runner(live).position;
            check(live.step(dt,rider,world,progress,&network).save && live.new_best(), "workshop catch");
            rider.position = route.start_pos;
        }
    }
    check(progress.best_ms.size()==8, "workshop direction, laps, difficulty and vehicle keys");
    auto stale = parse_json_file("assets/maps/zzu/workshop.json");
    stale.set("mapRevision",JsonValue::make_string("stale"));
    const WorkshopNetwork wrong(stale);
    Rider rider;
    ActivitySession session;
    check(!session.start_courier(world,rider,progress,&wrong), "stale courier graph");
    check(!session.start_chase(world,designed.front(),VehicleId::Bike,false,32,"day",progress,&wrong),
          "stale chase graph");
    check(session.start_courier(world,rider,progress,&network), "start with selected map");
    check(!session.step(dt,rider,world,progress,&wrong).save && !session.active(), "discard stale navigation");
}

void check_final_straight(MapWorldQuery& world, const WorkshopNetwork& network) {
    const auto route = network.build({"circle","portal","mouth","main","eastGate"});
    check(route.status == WorkshopRoute::Status::Ready, "navigation approach route");
    const auto& end = route.path.back();
    const auto approach = std::find_if(route.path.rbegin(), route.path.rend(), [&](const auto& p) {
        return end.distance - p.distance >= 45;
    });
    check(approach != route.path.rend(), "navigation approach length");
    const Vec3 goal = end.p;
    Rider rider;
    rider.position = approach->p;
    rider.speed = 10;
    ActivitySession session;
    session.guide_to(rider,world,&network,goal);
    const auto& g = session.guide();
    check(g.line.size() > 2 && g.distance > 44 && g.distance < 47, "straight route to on-road pin");
    check(g.turn == 0 && g.turn_distance == 0 && !g.turn_now, "false turn at on-road destination");
    session.guide_to(rider,world,&network,{goal.x,goal.y,goal.z+6});
    check(g.turn > 1 && g.turn_distance > 44, "preserve turn to off-road pin");
}

void check_guidance(MapWorldQuery& world, const WorkshopNetwork* network, const JsonValue& guides) {
    Rider rider;
    ActivitySession s;
    const auto sites = roadside_landmarks(world.campus(),world.map_revision());
    for (std::size_t i = 0; i < sites.size(); ++i) {
        const auto& site = sites[i];
        const auto& values = guides.as_array();
        const auto row = std::find_if(values.begin(), values.end(), [&](const JsonValue& v) {
            return v.at("campus").as_string() == world.campus() && v.at("id").as_string() == site.id;
        });
        check(row != values.end(), "missing navigation fixture");
        auto update = [&](int index, Vec3 pos, double speed) {
            const auto& g = s.guide();
            rider.position = pos;
            rider.speed = speed;
            s.guide_to(rider,world,network,at(&site));
            const auto& p = row->at("values").as_array().at(index).as_array();
            const auto label = world.campus() + " " + std::string(site.id) + " update " + std::to_string(index);
            near(g.distance, p[0].as_number(), label + " distance");
            max_guide_error = std::max(max_guide_error,std::abs(g.distance-p[0].as_number()));
            near(wrap_angle(g.heading-p[1].as_number()), 0, label + " heading");
            check(int(g.line.size()) == p[2].as_int(), label + " line");
            near(g.turn, p[3].as_number(), label + " turn");
            near(g.turn_distance, p[4].as_number(), label + " turn distance");
            check(g.turn_now == p[5].as_bool(),label + " turn timing");
            ++instructions;
        };
        const auto start = at(&sites[(i+1)%sites.size()]);
        update(0,start,4);
        update(1,start,16);
        update(2,s.guide().line.empty() ? start : s.guide().line.at(1),9);
        update(3,at(&sites[(i+2)%sites.size()]),10);
    }
}

void courier_reentry(MapWorldQuery& world, const WorkshopNetwork* network) {
    const auto id = world.campus();
    const auto& site = roadside_landmarks(id,world.map_revision()).front();
    Rider rider;
    rider.position = at(&site);
    ActivityProgress progress;
    ActivitySession session;
    auto step = [&] { return session.step(dt,rider,world,progress,network); };
    auto fixed = [&] { return session.start_courier(world,rider,progress,network,site.id); };
    check(!fixed() && !step().save && !session.active() && progress==ActivityProgress{},id+" reject initial self-order");
    rider.position.x += 8;
    check(fixed(),id+" outside order");
    rider.position = at(&site);
    check(step().delivered && progress.total_deliveries==1,id+" first arrival");
    const auto saved = progress;
    for (int retry=0; retry<3; ++retry)
        check(!fixed() && session.phase()==Phase::Delivered && !step().save && progress==saved,id+" retry in place");
    session.stop();
    check(!fixed() && !step().save && progress==saved,id+" stop and restart");
    const auto path = "build/activities-check/"+id+"-courier.json";
    check(progress.save(path),id+" save first order");
    progress = {};
    check(progress.load(path) && progress==saved && !fixed() && !step().save && progress==saved,id+" reload in place");
    rider.position.x += 8;
    check(fixed(),id+" legitimate return order");
    rider.position = at(&site);
    check(step().delivered && !step().save && progress.total_deliveries==2 && progress.best_streak==1,
          id+" count return once");
    check(session.start_courier(world,rider,progress,network) && !session.orders().empty(),id+" continuous order");
    for (const auto* stop : session.orders())
        check(!at_courier_stop(rider.position,*stop),id+" exclude current stop");
    check(!step().delivered && progress.total_deliveries==2,id+" no stationary continuous delivery");
    rider.position = at(session.target());
    check(step().delivered && !step().delivered && progress.total_deliveries==3,id+" replenish outside arrival");
    session.stop();

    ActivityProgress story;
    rider.position = at(&site);
    check(!session.start_story_courier(world,rider,story,network,{}),id+" no random story fallback");
    check(session.start_story_courier(world,rider,story,network,site.id) && session.target()==&site &&
          session.must_leave_stop(),id+" story retains assigned stop");
    auto story_step = [&] { return session.step(dt,rider,world,story,network); };
    check(!story_step().save && session.must_leave_stop() && story==ActivityProgress{},id+" stationary story order");
    rider.position.x += 8;
    check(!story_step().save && !session.must_leave_stop(),id+" arm story after departure");
    rider.position = at(&site);
    check(story_step().delivered && !story_step().save && story.total_deliveries==1 && progress.total_deliveries==3,
          id+" story return and isolation");
    rider.position.y += 3;
    check(session.start_story_courier(world,rider,story,network,site.id) && !session.must_leave_stop() &&
          !story_step().delivered,id+" story starts on other deck");
    rider.position = at(&site);
    check(story_step().delivered && story.total_deliveries==2,id+" story from other deck");
}

void compare(MapWorldQuery& world, const OfficialCourse& course, const WorkshopNetwork* network, const JsonValue& row) {
    const auto id = world.campus();
    Rider rider;
    rider.position = course.route.start_pos;
    rider.bike.road_speed = row.at("roadSpeed").as_number();
    ActivityProgress progress;
    ActivitySession s;
    for (const auto& run : row.at("chase").as_array()) {
        const bool strong = run.at("difficulty").as_string() == "strong";
        const auto vehicle = run.at("vehicle").as_string() == "bike" ? VehicleId::Bike : VehicleId::Trail;
        check(s.start_chase(world, course, vehicle, strong, 431, "day", progress, network), id + " start");
        check(!s.visible_runner() && !s.ping() && s.countdown(), id + " hidden start");
        int tick = 0, signals = 0, go = 0;
        for (const auto& sample : run.at("samples").as_array()) {
            const auto& p = sample.as_array();
            while (tick < p[0].as_int()) {
                auto e = s.step(dt,rider,world,progress,network);
                signals += e.countdown_tick;
                go += e.go;
                ++tick;
            }
            const auto runner = ActivityProbe::runner(s);
            const std::string label = id + " " + run.at("vehicle").as_string() + " tick " + std::to_string(tick);
            check(runner.vehicle == vehicle, label + " vehicle");
            const double error = std::hypot(runner.position.x-p[1].as_number(), runner.position.y-p[2].as_number(),
                                            runner.position.z-p[3].as_number());
            max_position_error = std::max(max_position_error,error);
            near(error, 0, label + " position");
            near(wrap_angle(runner.heading-p[4].as_number()), 0, label + " heading");
            near(runner.speed, p[5].as_number(), label + " speed");
            near(runner.travel, p[6].as_number(), label + " travel");
            near(runner.steering, p[7].as_number(), label + " steering");
            ++samples;
        }
        check(signals == 2 && go == 1 && !s.countdown(), id + " countdown sounds");
        s.stop();
    }
    check(progress == ActivityProgress{}, id + " cancellation isolated");
    check(s.start_courier(world, rider, progress, network), id + " start courier");
    check(!s.start_chase(world, course, VehicleId::Bike, false, 1, "", progress, network), id + " conflict");
    ActivitySession free_guide;
    for (const auto& order : row.at("orders").as_array()) {
        const auto label = id + " order " + std::to_string(s.deliveries());
        check(s.orders().size() == order.at("stops").as_array().size(), label + " size");
        for (std::size_t i=0; i<s.orders().size(); ++i)
            check(s.orders()[i]->id == order.at("stops").as_array()[i].as_string(), label + " selection");
        check(s.target()->id == order.at("target").as_string(), label + " nearest");
        near(s.remaining_sec(),order.at("remaining").as_number(),label + " allowance");
        const auto& g = s.guide();
        free_guide.guide_to(rider,world,network,at(s.target()));
        check(!free_guide.active() && free_guide.guide().line.size()==g.line.size(),label + " free guide");
        near(free_guide.guide().distance,g.distance,label + " free guide distance");
        near(g.distance, order.at("distance").as_number(),label + " distance");
        max_guide_error = std::max(max_guide_error,std::abs(g.distance-order.at("distance").as_number()));
        near(g.heading, order.at("heading").as_number(),label + " heading");
        near(g.turn, order.at("turn").as_number(),label + " turn");
        check(int(g.line.size()) == order.at("line").as_int(), label + " line");
        const auto* last = s.orders().back();
        rider.position = at(last);
        const auto event = s.step(dt,rider,world,progress,network);
        check(event.save && event.delivered && event.stop == last && !event.finished, label + " delivery");
        ++legs;
    }
    check(progress.best_streak == 4 && progress.total_deliveries == 4 &&
          (progress.discovered.contains(id) == (id != "bloomsbury")), id + " discovery");
    s.stop();

    check(!s.start_courier(world,rider,progress,network,"missing"), id + " reject missing stop");
    const auto& target = roadside_landmarks(id).front();
    rider.position = at(&target);
    rider.position.y += 3;
    check(s.start_courier(world,rider,progress,network,target.id),id + " fixed");
    rider.traffic.impacts++;
    rider.contact_impulse = 1;
    const auto contact = s.step(dt,rider,world,progress,network);
    check(!contact.delivered && !contact.penalty_sec && s.fixed_target(), id + " deck and fixed-order penalties");
    rider.position = at(&target);
    const auto fixed = s.step(s.remaining_sec(),rider,world,progress,network);
    check(fixed.delivered && fixed.finished && fixed.save && s.phase() == Phase::Delivered &&
          !s.target() && s.orders().empty(), id + " deliver at deadline");
    check(!s.step(dt,rider,world,progress,network).save && progress.total_deliveries==5,id + " no repeat");

    check(s.start_courier(world,rider,progress,network), id + " retry courier");
    rider.traffic.impacts++;
    near(s.step(dt,rider,world,progress,network).penalty_sec, 3, id + " collision precedes jolt");
    near(s.step(1.,rider,world,progress,network).penalty_sec, 0, id + " cooldown");
    near(s.step(1.,rider,world,progress,network).penalty_sec, 1.5, id + " jolt");
    rider.contact_impulse = 0;
    const auto timeout = s.step(s.remaining_sec(),rider,world,progress,network);
    check(timeout.finished && !timeout.save && s.phase() == Phase::Timeout && !s.target(), id + " timeout");
}

void courier_priority(MapWorldQuery& world,const WorkshopNetwork* graph) {
    ActivitySession automatic,manual;
    ActivityProgress a,b;
    auto rider=make_cyclist(world);
    const auto id=world.campus();
    check(automatic.start_courier(world,rider,a,graph) && manual.start_courier(world,rider,b,graph) &&
          manual.can_prioritize() && automatic.orders()==manual.orders(),id+" comparable courier run");
    const auto* normal=automatic.target();
    const auto index=std::size_t(normal==manual.orders()[0]);
    const auto* chosen=manual.orders().at(index);
    const auto timer=manual.remaining_sec();
    auto pick=[&](std::size_t i){return manual.prioritize(i,rider,world,graph);};
    check(!pick(manual.orders().size()) && pick(index) && manual.target()==chosen &&
          manual.priority()==chosen && manual.remaining_sec()==timer && b==a,id+" pick without reward");
    check(pick(index) && !manual.priority() && manual.target()==normal && pick(index),id+" restore automatic");
    manual.step(dt,rider,world,b,graph);
    automatic.step(dt,rider,world,a,graph);
    check(manual.target()==chosen && automatic.target()==normal,id+" priority did not stick");
    rider.position=at(normal);
    check(manual.step(dt,rider,world,b,graph).delivered && automatic.step(dt,rider,world,a,graph).delivered &&
          manual.priority()==chosen && manual.target()==chosen && a==b && manual.orders()==automatic.orders() &&
          manual.remaining_sec()==automatic.remaining_sec(),id+" incidental delivery or free time");
    rider.position=at(chosen);
    check(manual.step(dt,rider,world,b,graph).delivered && automatic.step(dt,rider,world,a,graph).delivered &&
          !manual.priority() && manual.target()==automatic.target() && a==b &&
          manual.remaining_sec()==automatic.remaining_sec(),id+" delivered priority did not clear");
    check(pick(0),id+" prioritize again");
    manual.stop();
    check(!manual.priority() && !pick(0) && manual.start_courier(world,rider,b,graph,normal->id) &&
          !pick(0) && manual.target()==normal,id+" priority leak into fixed delivery");
}

// Optional report, only when requested. Use normal order generation and the
// in-game planner. A guide without a road path is not a riding distance.
void survey_orders(MapWorldQuery& world,const WorkshopNetwork* graph) {
    const auto sites=roadside_landmarks(world.campus(),world.map_revision());
    auto rider=make_cyclist(world);
    for (const auto& from:sites) {
        rider.position=at(&from);
        for(int seed=0;seed<4;++seed) {
            ActivitySession task,preview;
            if(!task.start_courier(world,rider,{},graph,{},std::to_string(seed))) continue;
            const auto begin=std::chrono::steady_clock::now();
            double shortest=INFINITY,normal=INFINITY;
            std::string_view nearest;
            bool complete=true;
            for(const auto* site:task.orders()) {
                preview.guide_to(rider,world,graph,at(site));
                const auto& guide=preview.guide();
                if(guide.line.empty()) {complete=false;break;}
                if(guide.distance<shortest) {
                    shortest=guide.distance;
                    nearest=site->id;
                }
                if(task.target()==site) normal=guide.distance;
            }
            const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
            const auto* goal=task.target();
            const double direct=std::hypot(goal->x-from.x,goal->z-from.z);
            std::cout<<world.campus()<<'\t'<<from.id<<'\t'<<seed<<'\t'<<goal->id<<'\t'<<direct<<'\t'
                     <<(complete?normal:-1)<<'\t'<<(complete?nearest:"-")<<'\t'<<(complete?shortest:-1)
                     <<'\t'<<task.remaining_sec()<<'\t'<<ms<<'\n';
        }
    }
}
} // namespace

int main(int argc,char** argv) try {
    const bool survey=argc==2 && std::string_view(argv[1])=="--order-routes";
    check(argc==1 || survey,"usage: forzero_activities_check [--order-routes]");
    if(survey) std::cout<<"map\tfrom\tseed\tauto\tdirect_m\tauto_m\tshortest\tshortest_m\tlimit_s\tplan_ms\n";
    const auto fixture = parse_json_file("tools/activities/reference.json");
    const auto rejoin = parse_json_file("tools/activities/rejoin.json");
    const auto guides = parse_json_file("tools/activities/guides.json");
    check(fixture.as_array().size()==8, "expected eight maps");
    if (!survey) pursuit_replay();
    for (const auto& row : fixture.as_array()) {
        const std::string path = "assets/maps/" + row.at("campus").as_string() + "/";
        MapWorldQuery world(path + "world.fzwq");
        const auto courses = load_official_courses(world,path+"official.json");
        const auto* course = find_official_course(courses,row.at("id").as_string(),false,1);
        check(course!=nullptr, path + " fixture course");
        std::optional<WorkshopNetwork> network;
        if (std::filesystem::exists(path+"workshop.json")) network.emplace(parse_json_file(path+"workshop.json"));
        if(survey) {
            survey_orders(world,network ? &*network : nullptr);
            continue;
        }
        compare(world,*course,network ? &*network : nullptr,row);
        settlement(world,*course,network ? &*network : nullptr);
        courier_reentry(world,network ? &*network : nullptr);
        courier_priority(world,network ? &*network : nullptr);
        for (const auto& data : rejoin.as_array())
            if (data.at("id").as_string()==world.campus()) recover(world,*course,network ? &*network : nullptr,data);
        if (world.campus()=="shunde") contact_and_save(world,*course);
        if (world.campus()=="zzu") workshop_chase(world,network.value());
        if (world.campus()=="whut") check_final_straight(world,network.value());
        check_guidance(world,network ? &*network : nullptr,guides);
    }
    if(survey) return 0;
    check(recoveries == 104 && samples == 80 && legs == 32 && instructions == 404, "fixture coverage");
    std::cout << "8 maps with courier retry, reload, return and story checks, " << samples << " chase poses, " << legs << " courier legs, " << recoveries
              << " rejoin poses, " << instructions << " navigation updates. Max errors in metres: " << max_position_error << " position, "
              << max_guide_error << " navigation, " << max_rejoin_error << " rejoin\n";
    return 0;
} catch(const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
