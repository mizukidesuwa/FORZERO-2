#include "core/json.hpp"
#include "app/section_editor.hpp"
#include "race/official_courses.hpp"
#include "race/route_store.hpp"
#include "render/gate_mesh.hpp"

#include <cmath>
#include <filesystem>
#include <iostream>
#include <limits>
#include <set>
#include <stdexcept>

namespace {
using namespace forzero;

void check(bool ok, const std::string& label) {
    if (!ok) throw std::runtime_error(label);
}

void check_result_sections() {
    SectionEditor edit;
    PracticeSession history;
    Rider rider;
    for(int i=0;i<=1200;++i) {
        rider.travel=i*.08;
        history.record_pre_step(i,i/120.,i*1000./120,rider,{},"timed");
    }
    RunRecord run,previous;
    run.splits_ms={1000,4000,6500,9500};
    previous.splits_ms={900,3400,5850,9000};
    std::vector<double> reference{1000,4000,5850,9100};
    auto gates=[&] {
        edit.crossing(0,120);
        edit.crossing(1,480);
        edit.crossing(2,780);
        edit.crossing(3,1140);
    };
    edit.reset_course(&previous,&reference);
    gates();
    previous.splits_ms=run.splits_ms;
    // Largest cumulative loss is gate 2. The largest individual loss is
    // gate 0 to 1. Replacing a PB on the final step cannot erase this.
    check(edit.personal && edit.suggested(history,run)==1 && edit.difference(run,1)==500 &&
          edit.difference(run,2)==50 && edit.difference(run,3)==-150,"individual split selection");
    edit.review(run);
    check(edit.slowest_gate==1,"result banner compared cumulative times");
    CustomRoute route;
    route.starts_before_gate=true;
    route.gate_names={"A","B","C","D"};
    check(edit.begin(history,1./120) && edit.choose(history,route,run,2) && edit.selected_split=="B → C" &&
          edit.first==480 && edit.last==780 && edit.split_delta_ms==50,"manual split choice");
    edit.set(edit.first+1);
    check(!edit.split_delta_ms && edit.selected_split.empty(),"manual trim still claims exact gates");
    edit.reset_course(nullptr,&reference);
    gates();
    edit.review(run);
    check(!edit.personal && edit.slowest_gate==2 && edit.suggested(history,run)==2,"official reference fallback");
    RunRecord faster=run;
    faster.splits_ms={1000,3500,5300,8550.001};
    edit.review(faster);
    check(edit.slowest_gate<0,"sub-millisecond noise shown as a loss");
    edit.reset_course(nullptr,nullptr);
    gates();
    edit.review(run);
    check(edit.slowest_gate<0 && !edit.difference(run,1) && edit.suggested(history,run)==3,"no reference fallback");
    for(int i=1201;i<=2100;++i)
        history.record_pre_step(i,i/120.,i*1000./120,rider,{},"timed");
    check(!history.has_ride_segment() && edit.has_result_section(history) && edit.suggested(history,run)==3,
          "a stop close to the exit hid completed intervals");
    check(edit.begin(history,1./120) && edit.distance(history)<1,"expected stopped tail");
    edit.extend_to_ride(history);
    check(edit.distance(history)>=1 && edit.first==edit.cursor,"stopped tail selected for practice");
    history.clear_history();
    check(!edit.has_result_section(history),"empty practice result");
    for(int i=690;i<=1200;++i) {
        rider.travel=i*.08;
        history.record_pre_step(i,i/120.,i*1000./120,rider,{},"after recovery");
    }
    edit.replay_segments=true;
    edit.reset_course(nullptr,&reference);
    check(!edit.replay_segments,"new result inherited previous replay selection");
    gates();
    edit.review(run);
    check(edit.slowest_gate==2 && !edit.range(history,edit.slowest_gate),"expired interval must remain review-only");
    check(edit.suggested(history,run)<0,"expired section or insufficient lead-in suggested");
}

// Fixed samples from the FORZERO 6 route resolver and vehicleBenchmark, in milliseconds.
struct Sample {
    std::string campus, id;
    int base_count, variants, laps;
    double gate_x, bike_author, trail_gold;
};
const Sample samples[] = {
    {"bloomsbury", "grays-inn", 12, 40, 1, 1446.245786233833, 109600, 101050},
    {"gdut", "grove-crossing", 6, 16, 1, 35.40884136819491, 24370, 17340},
    {"shunde", "shunde-endurance", 4, 16, 3, 229.07177548765532, 480110, 380940},
    {"shunde2", "shunde2-grand", 4, 16, 3, 73.0536366576615, 803280, 727760},
    {"tai-tam-tuk", "pumping-station-flyover", 4, 12, 1, 113.99999990074329, 14500, 13470},
    {"whut", "bole", 6, 16, 1, -341.748184472944, 25290, 20060},
    {"yuehai", "endurance", 8, 28, 3, -298.9609151627417, 1092310, 955210},
    {"zzu", "houshan-trail", 6, 20, 1, 92.28024769176673, 40160, 28330},
};

void check_medals(const MedalTargets& t, const CustomRoute& route) {
    if (route.reversed || route.laps > 1) {
        check(t.medal(t.author_ms).empty() && t.medal(t.bronze_ms).empty() &&
              !t.next_medal_ms(t.bronze_ms+1), route.route_code + " unranked medal");
        return;
    }
    check(t.medal(4000).empty() && t.medal(4000.001) == "紫牌"
        && t.medal(t.author_ms) == "紫牌" && t.medal(t.author_ms + .001) == "金牌"
        && t.medal(t.gold_ms) == "金牌" && t.medal(t.gold_ms + .001) == "银牌"
        && t.medal(t.silver_ms) == "银牌" && t.medal(t.silver_ms + .001) == "铜牌"
        && t.medal(t.bronze_ms) == "铜牌" && t.medal(t.bronze_ms + .001).empty()
        && t.medal(std::numeric_limits<double>::quiet_NaN()).empty(), route.route_code + " medal boundaries");
    check(!t.next_medal_ms(4000) && !t.next_medal_ms(t.author_ms)
        && !t.next_medal_ms(std::numeric_limits<double>::infinity())
        && !t.next_medal_ms(std::numeric_limits<double>::quiet_NaN())
        && t.next_medal_ms(t.author_ms+.001)==t.author_ms && t.next_medal_ms(t.gold_ms)==t.author_ms
        && t.next_medal_ms(t.silver_ms)==t.gold_ms && t.next_medal_ms(t.bronze_ms)==t.silver_ms
        && t.next_medal_ms(t.bronze_ms+.001)==t.bronze_ms, route.route_code + " next medal boundaries");
}

// Supply synthetic poses immediately before and after each gate. This tests the
// timer at the original fractional split times, without simulating a rider.
void check_clock(const OfficialCourse& course, MapWorldQuery& world, VehicleId vehicle, bool team=false,
                 std::optional<BudgetClass> entertainment=std::nullopt) {
    const auto& route = course.route;
    const auto& targets = course.targets(vehicle);
    check_medals(targets, route);
    TimeTrialSession session;
    session.set_save_root("build/official-check");
    session.set_vehicle(vehicle);
    const auto budget=entertainment.value_or(BudgetClass::Open);
    const auto sky=entertainment?"unranked":"day";
    const BikeParts parts=entertainment?BikeParts{.tyres="glue"}:BikeParts{};
    session.start_route(route, budget, sky, parts, 0,team);
    if (team) {
        session.retry(BudgetClass::Open,"day",{},0);
        check(session.team() && !session.pb_record(), "team retry loaded solo PB");
    }
    Rider rider;
    rider.vehicle = vehicle;
    for (std::size_t i = 0; i < route.gates.size(); ++i) {
        const auto& g = route.gates[i];
        const auto p = g.pos, f = g.forward;
        const auto label = route.route_code + " gate " + std::to_string(i);
        const Vec3 before{p.x - .1 * f.x, p.y + g.rise, p.z - .1 * f.z};
        const Vec3 after{p.x + .1 * f.x, p.y + g.rise, p.z + .1 * f.z};
        rider.position = before;
        check(!session.step(after, rider, world, targets.splits_ms[i] - session.elapsed_ms() - 5).gate_crossed,
            label + " accepted wrong direction");
        if (g.rise > .85) {
            rider.position = {after.x, p.y, after.z};
            check(!session.step({before.x, p.y, before.z}, rider, world, 0).gate_crossed,
                label + " accepted lower level");
        }
        rider.position = after;
        const auto event = session.step(before, rider, world, 10);
        check(event.gate_crossed && event.gate_index == static_cast<int>(i), label + " missed");
    }
    if (team) {
        check(!session.pb_record() && !session.last_was_new_pb() && !session.last_finish_delta_ms(), "team changed solo record");
        RunRecord jump;
        jump.time_ms=2300;
        jump.samples={{0,10,0,5},{2300,45,0,8}};
        auto gap=sample_ghost_at(jump,1000,world), end=sample_ghost_at(jump,2300,world);
        check(gap && gap->position.x==10 && end && end->position.x==45,"ghost interpolated across a rejoin");
    }
    const auto& run = session.last_record();
    if (entertainment) {
        check(run && run->parts==parts && run->budget_class==budget_class_name(budget) && !session.pb_record() &&
              !session.last_was_new_pb() && !session.last_pb_save_failed() &&
              !RouteStore(session.save_root()).load_best(route,budget,sky,vehicle,session.traffic_density()),
              "entertainment run must finish without creating an official best");
    }
    check(run && run->splits_ms.size() == route.gates.size()
        && std::abs(run->time_ms - targets.benchmark_ms) < 1e-7, route.route_code + " finish");
    for (std::size_t i = 0; i < run->splits_ms.size(); ++i) {
        check(std::abs(run->splits_ms[i] - targets.splits_ms[i]) < 1e-7,
            route.route_code + " wrong split " + std::to_string(i));
    }
}

void check_guidance(MapWorldQuery& world, const CustomRoute& route) {
    // Sample every leg, including reversed courses and lap boundaries.
    for (size_t i=1;i<route.gates.size();++i) {
        const auto pos=route.gates[i-1].pos;
        const auto marks=road_arrows(route,int(i),pos,world);
        const auto label=route.id+" leg "+std::to_string(i);
        check(!marks.empty() && marks.size()<=30,label+" arrow count");
        double nearest=std::numeric_limits<double>::infinity();
        for (const auto& m:marks) {
            check(std::isfinite(m.x+m.z+m.y+m.slope+m.cross+m.ahead_m) &&
                  std::abs(std::hypot(m.dx,m.dz)-1.)<1e-6,label+" arrow geometry");
            nearest=std::min(nearest,std::hypot(m.x-pos.x,m.z-pos.z));
        }
        check(nearest<=4.,label+" gap in guidance at checkpoint");
    }
}

void check_map(const Sample& sample, std::set<std::string>& ids) {
    const auto dir = "assets/maps/" + sample.campus + "/";
    MapWorldQuery world(dir + "world.fzwq");
    const auto courses = load_official_courses(world, dir + "official.json");
    for (auto budget : {BudgetClass::Cap400, BudgetClass::Cap700, BudgetClass::Open})
        for (auto vehicle : {VehicleId::Bike, VehicleId::Trail})
            check_clock(courses.at(0),world,vehicle,false,budget);
    for (const auto& c:courses) check_guidance(world,c.route);
    if (std::filesystem::exists(dir+"designed.json"))
        for (const auto& c:load_designed_courses(world,dir+"designed.json")) check_guidance(world,c.route);
    check(static_cast<int>(courses.size()) == sample.variants, sample.campus + " variant count");
    const auto* probe = find_official_course(courses, sample.id, true, sample.laps);
    check(probe && std::abs(probe->route.gates.at(1).pos.x - sample.gate_x) < 1e-9
        && probe->targets(VehicleId::Bike).author_ms == sample.bike_author
        && probe->targets(VehicleId::Trail).gold_ms == sample.trail_gold, sample.campus + " sample");
    int bases = 0, gates = 0, decks = 0;
    double worst = 0;
    const auto data = parse_json_file(dir + "official.json");
    for (const auto& base : data.at("courses").as_array()) {
        const auto& id = base.at("id").as_string();
        const auto* single = find_official_course(courses, id, false, 1);
        check(single && single->supports_reverse, id + " base course");
        ++bases;
        check(!find_official_course(courses, id, true, single->loop ? 4 : 2), id + " invalid laps");
        for (const auto& variant : base.at("variants").as_array()) {
            const auto* c = find_official_course(courses, id, variant.at("direction").as_string() == "reverse",
                variant.at("laps").as_int());
            check(c != nullptr, id + " missing variant");
            const auto& r = c->route;
            check(ids.insert(r.id).second && r.id.starts_with("official-") && r.official && r.reversed == c->reverse
                && r.laps == c->laps && r.first_timed_gate() == 0 && r.route_code == variant.at("code").as_string()
                && r.gates.size() == 1 + (single->route.gates.size() - 1) * r.laps
                && r.gate_names.size() == r.gates.size(), id + " route metadata");
            const auto& start = r.gates.front();
            check(std::hypot(start.pos.x - r.start_pos.x - 5.2 * start.forward.x,
                start.pos.z - r.start_pos.z - 5.2 * start.forward.z) < 1e-8
                && std::abs(std::atan2(start.forward.z, start.forward.x) - r.start_heading) < 1e-9,
                r.route_code + " run-up");
            for (std::size_t i = 0; i < r.gates.size(); ++i) {
                const auto& g = r.gates[i];
                ++gates;
                if (g.rise > .4) ++decks;
                const auto& ref = variant.at("gates").as_array().at(i);
                const double delta = std::abs(g.pos.y + g.rise - ref.at("height").as_number());
                check(delta <= .95, r.route_code + " outside checkpoint height tolerance at " + std::to_string(i));
                if (worst <= 1e-9 && delta > 1e-9)
                    std::cout << "First terrain difference " << r.route_code << " gate " << i << " " << delta << " m\n";
                worst = std::max(worst, delta);
            }
            check_clock(*c, world, VehicleId::Bike);
            check_clock(*c, world, VehicleId::Trail);
            check_clock(*c, world, VehicleId::Bike, true);
            check_clock(*c, world, VehicleId::Trail, true);
        }
    }
    check(bases == sample.base_count, sample.campus + " base count");
    std::cout << sample.campus << " " << bases << " courses, " << courses.size() << " variants, " << gates
        << " gates, " << decks << " elevated, max terrain delta " << worst << " m\n";
}
} // namespace

int main() try {
    check_result_sections();
    std::set<std::string> ids;
    for (const auto& sample : samples) check_map(sample, ids);
    std::cout << "Passed " << ids.size() << " variants on both vehicles with synthetic gate crossings\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << "Official check failed: " << e.what() << '\n';
    return 1;
}
