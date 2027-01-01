#include "app/client_checks.hpp"
#include "race/phone.hpp"
#include "race/story_day.hpp"
#include "world/map_library.hpp"
#include <fstream>
#include <chrono>
#include <filesystem>
#include <stdexcept>

namespace forzero {

// Start the same journal at the course entrance. Free ride has no inbox.
void prepare_phone_fixture(Phone& phone,const std::string& dir,const Rider& rider) {
    school::Day day;
    day.begin(0,42);
    day.pos=rider.position;
    day.heading=rider.heading;
    const auto file=std::filesystem::path(dir)/"inbox-start.json";
    const auto save=JsonValue::make_object({{"schema",JsonValue::make_string("forzero-whut-4")},
        {"personal",day.json()},{"preview",school::Day{}.json()}});
    std::ofstream(file)<<to_json_string(save);
    if(!phone.load(file.string())) throw std::runtime_error("Cannot load isolated journal");
    phone.open(true);
    phone.page("whut",0,0);
    if(phone.select("start")!="start") throw std::runtime_error("Cannot start isolated journal");
    phone.open();
}

bool CheckRequest::parse(std::string_view arg) {
    constexpr std::string_view prefix="--verify-";
    if (!arg.starts_with(prefix)) return false;
    if (task_!=ClientCheck::None)
        throw std::runtime_error("Choose one --verify- task per launch");
    arg.remove_prefix(prefix.size());
    const auto eq=arg.find('=');
    const auto name=arg.substr(0,eq);
    using C=ClientCheck;
    using enum Mode;
    struct Spec { std::string_view name; C task; Mode mode; };
    static constexpr Spec checks[]{
        {"perf-ride",C::PerfRide,ProfileUi}, {"perf-maps",C::PerfMaps,ProfileUi},
        {"collision",C::Collision,Direct}, {"street",C::Street,Direct},
        {"three-maps",C::ThreeMaps,Standalone}, {"eight-maps",C::EightMaps,Standalone},
        {"p4",C::TimeTrial,Standalone}, {"p5-practice",C::Practice,Standalone},
        {"p5-trail",C::Trail,Standalone}, {"framing",C::Framing,Standalone}, {"ride-ui",C::Ride,Ui},
        {"first-ride",C::FirstRide,ProfileUi}, {"return-ride",C::ReturnRide,ProfileUi},
        {"route",C::Route,Ui}, {"traffic-stop",C::TrafficStop,Ui}, {"traffic-race",C::TrafficRace,Ui},
        {"hazard",C::Hazard,Ui}, {"gate-recovery",C::GateRecovery,Ui}, {"light",C::Light,Ui},
        {"controller",C::Controller,Ui}, {"pin",C::Pin,Ui}, {"outdoor",C::Outdoor,Ui}, {"nearby",C::Nearby,ProfileUi}, {"building",C::Building,Ui}, {"building-scene",C::BuildingScene,ProfileUi}, {"courses",C::Courses,Ui},
        {"designed",C::Designed,Ui}, {"story",C::Story,ProfileUi}, {"phone",C::Phone,ProfileUi},
        {"story-economy",C::StoryEconomy,ProfileUi},
        {"handset",C::Handset,ProfileUi},
        {"arcade",C::Arcade,ProfileUi}, {"storage",C::Storage,ProfileUi}, {"library",C::Library,ProfileUi}, {"scenery",C::Scenery,ProfileUi},
        {"environment",C::Environment,ProfileUi}, {"assembly",C::Assembly,ProfileUi}, {"trail-assembly",C::TrailAssembly,ProfileUi},
        {"bike-lab",C::BikeLab,ProfileUi}, {"trail-lab",C::TrailLab,ProfileUi}, {"style",C::Style,ProfileUi},
        {"skin",C::Skin,ProfileUi}, {"playback",C::Playback,ProfileUi}, {"replay-route",C::ReplayRoute,ProfileUi}, {"host",C::Host,ProfileUi},
        {"guest",C::Guest,ProfileUi}, {"budget",C::Budget,ProfileUi}, {"events",C::Events,ProfileUi},
        {"explore",C::Explore,ProfileUi}, {"chase",C::Chase,ProfileUi}, {"team",C::Team,ProfileUi}, {"bus",C::Bus,ProfileUi},
        {"delivery",C::Delivery,ProfileUi}, {"delivery-road",C::DeliveryRoad,ProfileUi},
        {"road-links",C::RoadLinks,ProfileUi}, {"workshop",C::Workshop,ProfileUi},
        {"workshop-reopen",C::Reopen,ProfileUi},
    };
    if(name=="map-dialog" && eq==arg.npos) {
        task_=C::Library;
        mode_=ProfileUi;
        return true;
    }
    for (const auto& spec : checks) {
        if (spec.name!=name) continue;
        if (spec.task==C::Route || spec.task==C::Reopen || spec.task==C::ReturnRide ||
            spec.task==C::Library || spec.task==C::Light || spec.task==C::Outdoor || ((spec.task==C::Delivery || spec.task==C::Chase) && eq!=arg.npos)) {
            if (eq==arg.npos || eq+1==arg.size()) throw std::runtime_error("Missing verification source");
            source_=arg.substr(eq+1);
            if (spec.task==C::Outdoor) {
                // The Windows process code page need not support the
                // caption. Read the UTF-8 name from the test workspace.
                std::ifstream input(source_);
                if (!std::getline(input,source_) || source_.empty() || source_.size()>256)
                    throw std::runtime_error("Expected a UTF-8 outdoor destination file");
            }
        } else if (eq!=arg.npos) throw std::runtime_error("Unexpected verification value");
        task_=spec.task;
        mode_=spec.mode;
        return true;
    }
    throw std::runtime_error("Unknown verification task: "+std::string(name));
}

void CheckRequest::validate(bool version, bool endurance, bool scripted) const {
    if (int(version)+int(endurance)+int(scripted)+int(task_!=ClientCheck::None)>1)
        throw std::runtime_error("Choose one of --verify-, --version, --endurance-seconds or --script-inputs");
}

std::string CheckRequest::scratch(const std::string& save_dir) const {
    namespace fs=std::filesystem;
    if (task_==ClientCheck::None || task_==ClientCheck::Collision) return save_dir;
    const auto root=save_dir=="saves" ? fs::path("build")/"checks" : fs::path(save_dir);
    fs::create_directories(root);
    // Never reuse an existing directory, even for simultaneous checks on the same clock tick.
    const auto name="verify-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    auto dir=root/name;
    for (std::size_t i=1; !fs::create_directory(dir); ++i) dir=root/(name+"-"+std::to_string(i));
    if(task_==ClientCheck::Library && !source_.empty()) {
        const fs::path source=source_;
        if(fs::is_directory(source)) {
            for(auto file:{"profile.json","maps.json"}) fs::copy_file(source/file,dir/file);
            std::ifstream index(dir/"maps.json",std::ios::binary);
            const std::string data{std::istreambuf_iterator<char>(index),{}};
            for(const auto& path:MapLibrary::source_paths(data)) {
                fs::create_directories((dir/path).parent_path());
                fs::copy_file(source/path,dir/path);
            }
            fs::create_directory(dir/"records");
            if(fs::is_directory(source/"records")) for(const auto& e:fs::directory_iterator(source/"records"))
                if(e.is_regular_file() && e.path().extension()==".json") fs::copy_file(e.path(),dir/"records"/e.path().filename());
        } else {
            fs::create_directory(dir/"exchange");
            fs::copy_file(source,dir/"exchange"/"FORZERO-map.json");
        }
    }
    if (task_==ClientCheck::Reopen || task_==ClientCheck::ReturnRide) {
        const fs::path source=source_;
        fs::copy_file(source/"profile.json",dir/"profile.json");
        if(task_==ClientCheck::ReturnRide)
            for(auto file:{"activities.json","ride-journal.json"}) fs::copy_file(source/file,dir/file);
        for (const auto* folder : {"routes","records"}) {
            if(task_==ClientCheck::ReturnRide && !fs::is_directory(source/folder)) continue;
            fs::create_directories(dir/folder);
            for (const auto& entry : fs::directory_iterator(source/folder)) {
                if (entry.is_regular_file() && entry.path().extension()==".json")
                    fs::copy_file(entry.path(),dir/folder/entry.path().filename());
            }
        }
    }
    return dir.string();
}
} // namespace forzero
