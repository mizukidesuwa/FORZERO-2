#include "app/section_editor.hpp"
#include "race/official_courses.hpp"
#include "race/rivals.hpp"
#include "race/route_store.hpp"
#include "tools/course_guide.hpp"

#include <chrono>
#include <cmath>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace {
using namespace forzero;
namespace fs = std::filesystem;

void require(bool pass, std::string_view reason) {
    if (!pass) throw std::runtime_error(std::string(reason));
}

// Recompute the crossing time from the two actual rider positions, independently
// of the session clock. Crossings must be on the correct deck and in the arch.
double split(const RouteGate& gate, Vec3 prev, Vec3 next, MapWorldQuery& world, int tick, double step_ms) {
    const auto project = [&](Vec3 p, Vec3 axis) {
        return (p.x - gate.pos.x)*axis.x + (p.z - gate.pos.z)*axis.z;
    };
    const double a = project(prev, gate.forward), b = project(next, gate.forward);
    require(a <= 0 && b > 0, "Wrong crossing direction");
    const double t = -a / (b - a);
    const Vec3 hit{mix(prev.x, next.x, t), mix(prev.y, next.y, t), mix(prev.z, next.z, t)};
    require(std::abs(project(hit, gate.side)) <= gate.half_width, "Outside gate");
    const double road = world.ride_elevation(hit.x, hit.z) + kRoadY;
    require(std::abs(hit.y - road - gate.rise) <= .95, "Wrong level");
    return (tick + t)*step_ms;
}

// Record just the normal retry of one qualifying long race per vehicle.
// Only this comparison vector is synthetic. Neither lap, the PB, nor the
// benchmark used by the driver is changed to produce a loss.
struct LongSection {
    PracticeSession history;
    SectionEditor edit;
    int gate = -1;

    explicit LongSection(const RunRecord& first) {
        auto reference = first.splits_ms;
        for (int i=1; i<int(reference.size()); ++i) {
            if (reference[i-1] >= 1000 && reference[i]-reference[i-1] > 4000 &&
                first.time_ms-reference[i] > 30000) {
                gate=i;
                break;
            }
        }
        require(gate>0, "No early gate pair in long ride");
        for (int i=gate; i<int(reference.size()); ++i) reference[i]-=3000;
        edit.reset_course(nullptr,&reference);
    }

    void check(TimeTrialSession& trial, Rider rider, MapWorldQuery& world, const SimParams& params, int ticks) {
        const auto run=*trial.last_record();
        const auto serial=trial.attempt_serial();
        const auto step=params.clock.physics_step;
        const auto& day=params.weather_for("day");
        constexpr auto mode=RideMode::Standard;
        history.finish_timed_history();
        require(trial.can_practice_result() && history.source_size()==std::size_t(ticks) &&
                edit.has_result_section(history), "Long timed history missing");
        for (int i=0; i<ticks; ++i)
            require(history.source(i).sim_tick==i, "Missing timed input");
        edit.review(run);
        require(edit.slowest_gate==gate && edit.range(history,gate) && edit.suggested(history,run)==gate &&
                edit.begin(history,step) && edit.choose(history,trial.active_route(),run,gate),
                "Early three-second loss not available for practice");
        require(edit.first==edit.gate_ticks[gate-1] && edit.last==edit.gate_ticks[gate] &&
                (ticks-edit.last)*step>30 && edit.split_delta_ms && std::abs(*edit.split_delta_ms-3000)<1e-6,
                "Wrong early gate interval");
        const auto match=[&](const Rider& r,int index) {
            const auto& t=history.source(index);
            require(r.position.x==t.pos.x && r.position.y==t.pos.y && r.position.z==t.pos.z &&
                    r.speed==t.speed && r.travel==t.travel && r.heading==t.heading &&
                    r.steering==t.steering && r.lean==t.lean, "Practice diverged from original ride");
        };
        match(edit.preview(history,rider),edit.first);
        edit.toggle();
        edit.update((edit.last-edit.first+1)*step);
        require(!edit.playing && edit.cursor==edit.last, "Preview did not stop at exit");
        match(edit.preview(history,rider),edit.last);

        using Clock=std::chrono::steady_clock;
        const auto start=Clock::now();
        require(history.select_section(edit.first,edit.last,rider,world,day,mode,params), "Restore early section");
        const auto restore=Clock::now()-start;
        trial.practice_result();
        require(trial.phase()==TrialPhase::ResultPractice, "Missing read-only result practice");
        auto takeover=[&] {
            for(int i=edit.first-SectionEditor::lead; i<edit.first; ++i) {
                match(rider,i);
                require(history.step_lead_in(rider,world,day,mode,params).lead_in_finished==(i+1==edit.first),
                        "Wrong lead-in duration");
            }
            require(history.phase()==PracticePhase::Active && history.takeover_sim_tick()==edit.first &&
                    history.traffic_time(-1)==edit.first*step && history.timed_sky(), "Wrong takeover clock");
            match(rider,edit.first);
        };
        takeover();
        // Use the real retry's inputs through the practice finish plane.
        for(int i=edit.first; i<=edit.last; ++i) {
            match(rider,i);
            const auto& t=history.source(i);
            const auto prev=rider.position;
            move_cyclist(rider,t.input,step,false,t.clock_sec,t.now_ms,day,mode,true,world,params);
            require(history.step_active(prev,rider,params.clock.step_ms).section_finished==(i==edit.last),
                    "Wrong practice finish tick");
        }
        require(history.stats().attempt_count==1 &&
                std::abs(history.stats().section_ms-history.stats().orig_section_ms)<1e-6,
                "Practice time mismatch");
        const auto retry=Clock::now();
        require(history.restart_section(rider,world,day,mode,params), "Restart early section");
        const auto restart=Clock::now()-retry;
        takeover();
        history.exit_practice();
        require(trial.return_to_result() && trial.can_practice_result() && trial.attempt_serial()==serial &&
                trial.last_finish_ms()==run.time_ms && trial.last_record()->splits_ms==run.splits_ms &&
                trial.pb_record() && trial.pb_record()->time_ms==run.time_ms && !trial.last_was_new_pb() &&
                history.source_size()==std::size_t(ticks) && edit.range(history,gate),
                "Practice changed result or lost history");
        // Payload only, excluding allocator overhead and dynamic rider data.
        const auto snapshots=(ticks-1)/PracticeSession::kSnapshotIntervalTicks+1;
        const auto bytes=ticks*sizeof(RecordedTick)+snapshots*sizeof(RiderSnapshot);
        std::cout << "Long practice " << trial.active_route().route_code << " synthetic comparison +3000 ms, gate "
                  << gate << ", exit " << (ticks-edit.last)*step << " s before finish, " << ticks
                  << " ticks, estimated history payload " << bytes << " bytes, restore "
                  << std::chrono::duration<double,std::milli>(restore).count() << " ms, restart "
                  << std::chrono::duration<double,std::milli>(restart).count() << " ms" << std::endl;
    }
};

int attempt(TimeTrialSession& session, const WorkshopRoute& layout,
            MapWorldQuery& world, const SimParams& params, VehicleId vehicle, bool retry, LongSection* drill=nullptr) {
    const auto& route = session.active_route();
    WorkshopDriver driver(layout);
    require(session.phase() == TrialPhase::Countdown && session.next_gate() == 0 && session.elapsed_ms() == 0
            && session.pb_record().has_value() == retry, "Bad attempt reset or PB collision");
    auto rider = make_vehicle_rider(vehicle, build_vehicle_tuning(vehicle, {}), world);
    relocate_rider(rider, route.start_pos, route.start_heading, params);
    rider.bike = build_tuned_vehicle(vehicle, {}, {}, params.cornering.landing_stability_cap);
    const auto& weather = params.weather_for("day");
    const auto step_ms = params.clock.step_ms;
    for (int i = 1; i <= 360; ++i) {
        const auto event = session.step(rider.position, rider, world, step_ms);
        require(event.go_signal == (i == 360) && !event.gate_crossed, "Wrong countdown");
    }
    std::vector<double> times;
    int tick = 0;
    const int limit = static_cast<int>(120 * (std::ceil(route.length_m / 5) + 40));
    for (; session.phase() == TrialPhase::Racing; ++tick) {
        const auto prev = rider.position;
        if (tick >= limit)
            throw std::runtime_error("Timeout before gate " + std::to_string(times.size()) + " at "
                + std::to_string(layout.path[driver.nearest].distance) + " m, XZ "
                + std::to_string(prev.x) + ", " + std::to_string(prev.z));
        const auto input=driver.controls(rider, 10.8);
        if (drill) {
            const auto clock=tick*params.clock.physics_step;
            drill->history.record_pre_step(tick,clock,tick*step_ms,rider,input,route.route_code,SkySample{},clock,0,true);
            drill->history.set_timed_wind({},session.elapsed_ms());
        }
        move_cyclist(rider, input, params.clock.physics_step, false,
            tick * params.clock.physics_step, tick * step_ms, weather, RideMode::Standard,
            true, world, params);
        const auto next = rider.position;
        if (rider.hazard || !(std::hypot(next.x - prev.x, next.z - prev.z) < 1))
            throw std::runtime_error("Interrupted ride at tick " + std::to_string(tick));
        const auto event = session.step(prev, rider, world, step_ms);
        if (session.gate_miss()!=GateMiss::None)
            throw std::runtime_error("Unexpected gate warning at "+std::to_string(session.next_gate())+
                                     ", tick "+std::to_string(tick));
        if (!event.gate_crossed) continue;
        if (drill) drill->edit.crossing(event.gate_index,tick);
        const auto index = static_cast<int>(times.size());
        require(event.gate_index == index && session.next_gate() == index + 1, "Wrong gate order");
        try {
            times.push_back(split(route.gates.at(index), prev, next, world, tick, step_ms));
        } catch (const std::exception& e) {
            throw std::runtime_error(std::string(e.what()) + " at gate " + std::to_string(index)
                                     + ", tick " + std::to_string(tick));
        }
        require(event.finished == (times.size() == route.gates.size()), "Wrong finish event");
        if (retry) {
            require(event.split_delta_ms == 0., "Retry split drift at gate " + std::to_string(index));
            if (!event.finished) {
                const auto ghost = session.current_ghost(world);
                require(ghost && ghost->vehicle == vehicle
                        && std::hypot(ghost->position.x - next.x, ghost->position.z - next.z) < 1,
                        "Retry ghost missing or off course");
            }
        }
    }
    require(session.phase() == TrialPhase::Finished && session.last_record() && session.last_was_new_pb() == !retry
            && times.size() == route.gates.size(), "Incomplete race or wrong PB decision");
    const auto& record = *session.last_record();
    require(record.splits_ms.size() == times.size() && record.splits_ms.back() == record.time_ms
            && record.time_ms == session.last_finish_ms() && record.time_ms == session.elapsed_ms(),
            "Missing splits or wrong finish time");
    for (std::size_t i = 0; i < times.size(); ++i) {
        require(times[i] > (i ? times[i-1] : 0) && std::abs(times[i] - record.splits_ms[i]) < .00001,
                "Wrong fractional time at gate " + std::to_string(i));
    }
    if (drill) drill->check(session,rider,world,params,tick);
    return tick;
}

// Personal best JSON uses four decimal places. Ghost sample times are rounded to .001 ms.
bool same_motion(const GhostMotion& a, const GhostMotion& b) {
    auto same = [](double x, double y) { return std::abs(x - y) < .000051; };
    return same(a.lean, b.lean) && same(a.pitch, b.pitch) && same(a.stand, b.stand) && same(a.tuck, b.tuck)
        && same(a.pedal, b.pedal) && same(a.front, b.front) && same(a.rear, b.rear) && same(a.foot, b.foot);
}

void verify_ghost(const RunRecord& saved, const RunRecord& run) {
    require(saved.samples.size() == run.samples.size() && saved.samples.size() >= 2
            && saved.samples.front().t_ms == 0 && std::abs(saved.samples.back().t_ms - run.time_ms) <= .0005,
            "Incomplete saved ghost");
    double previous = -1;
    for (std::size_t i = 0; i < run.samples.size(); ++i) {
        const auto& a = saved.samples[i];
        const auto& b = run.samples[i];
        require(a.t_ms > previous && a.t_ms == b.t_ms && a.x == b.x && a.z == b.z && a.y_rel == b.y_rel
                && a.heading == b.heading && a.speed == b.speed && a.travel == b.travel && a.steering == b.steering
                && same_motion(a.motion, b.motion),
                "Saved ghost mismatch at sample " + std::to_string(i));
        previous = a.t_ms;
    }
}

int ride(const OfficialCourse& course, MapWorldQuery& world, const SimParams& params, const std::string& root, VehicleId vehicle, bool& practiced) {
    const auto& route = course.route;
    const auto layout = course_guide(course, vehicle);
    TimeTrialSession session;
    session.set_save_root(root);
    session.set_vehicle(vehicle);
    session.start_route(route, BudgetClass::Open, "day", {}, 360);
    const int ticks = attempt(session, layout, world, params, vehicle, false);
    std::optional<LongSection> drill;
    if (!practiced && course.awards_medals() && session.last_finish_ms()>120000 && session.last_finish_ms()<=175000)
        drill.emplace(*session.last_record());
    session.retry(BudgetClass::Open, "day", {}, 360);
    require(attempt(session, layout, world, params, vehicle, true, drill ? &*drill : nullptr) == ticks && session.last_finish_delta_ms() == 0.,
            "Retry finish mismatch");
    const auto& run = *session.last_record();
    const auto saved = RouteStore(root).load_best(route, BudgetClass::Open, "day", vehicle);
    require(saved && saved->route_id == route.id && saved->map_revision == route.map_revision
            && saved->campus == route.campus && saved->weather == "day" && saved->vehicle == vehicle
            && saved->budget_class == budget_class_name(BudgetClass::Open)
            && saved->parts == BikeParts{} && saved->tuning == DrivingTuning{}
            && saved->splits_ms.size() == run.splits_ms.size() && saved->time_ms == saved->splits_ms.back(),
            "Wrong saved record");
    for (std::size_t i = 0; i < run.splits_ms.size(); ++i)
        require(std::abs(saved->splits_ms[i] - run.splits_ms[i]) < .000051, "Saved split mismatch");
    verify_ghost(*saved, run);
    const auto medal = course.targets(vehicle).medal(run.time_ms);
    const bool earned = !route.reversed && route.laps == 1 && run.time_ms > 4000 && run.time_ms <= course.targets(vehicle).bronze_ms;
    require(medal == course.targets(vehicle).medal(saved->time_ms) && earned == !medal.empty(),
            "Medal mismatch");
    std::cout << route.route_code << " " << run.splits_ms.size() << " gates " << std::fixed << std::setprecision(3)
              << run.time_ms << " ms " << (medal.empty() ? "-" : medal) << std::endl;
    if (drill) practiced=true;
    return 2*ticks;
}
} // namespace

int main(int argc, char** argv) try {
    bool all = false;
    auto vehicle = VehicleId::Bike;
    for (int i=1;i<argc;++i) {
        const std::string_view arg=argv[i];
        if (arg=="--all") all=true;
        else if (arg=="--trail") vehicle=VehicleId::Trail;
        else throw std::runtime_error("Usage: forzero_official_bike_check [--all] [--trail]");
    }
    std::cout << "Official " << vehicle_id_name(vehicle) << " rides" << std::endl;
    const auto params = load_sim_params("assets/physics/ride.json");
    require(params.clock.physics_step == 1. / 120., "Expected 120 Hz");
    const auto root = fs::temp_directory_path() / ("forzero-bike-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    require(fs::create_directory(root), "Could not create temporary save directory");
    bool practiced=false;
    int done = 0, gates = 0, steps = 0;
    for (const std::string campus : {"bloomsbury","gdut","shunde","shunde2","tai-tam-tuk","whut","yuehai","zzu"}) {
        const auto dir = "assets/maps/" + campus + "/";
        MapWorldQuery world(dir + "world.fzwq", params.flyover_clearance);
        for (const auto& course : load_official_courses(world, dir + "official.json")) {
            if (!all && !course.awards_medals()) continue;
            try {
                steps += ride(course, world, params, root.string(), vehicle, practiced);
                gates += course.route.timed_gate_count();
                ++done;
            } catch (const std::exception& e) {
                std::cerr << course.route.route_code << " failed " << e.what() << std::endl;
            }
        }
    }
    fs::remove_all(root);
    std::cout << done << " routes, " << gates << " gates per pass, " << steps << " steps including retry\n";
    require(practiced, "No long official ride practiced");
    require(done == (all ? 164 : 50) && gates == (all ? 2396 : 441), "Incomplete catalog");
    return 0;
} catch (const std::exception& e) {
    std::cerr << "Official bike check failed: " << e.what() << '\n';
    return 1;
}
