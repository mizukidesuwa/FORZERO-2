#include "race/player_profile.hpp"
#include "core/atomic_file.hpp"

#include "core/json.hpp"
#include "race/tuning_io.hpp"

#include <algorithm>
#include <filesystem>
#include <iomanip>
#include <initializer_list>

namespace fs = std::filesystem;

namespace forzero {

// Same four templates per vehicle as FORZERO-6 src/data/parts.js.
const GarageLibrary& default_loadouts() {
    static const GarageLibrary library{
        {{"深南气动公路", {"race", "long", "stock", "aero", "burst"}, "bay",{1,2,0,3,0}},
          {"杜鹃轻量爬坡", {"stock", "short", "power", "agile", "burst"}, "red",{2,1,0,1,0}},
          {"全地形越野瓜车", {"traction", "short", "control", "stock", "endurance"}, "white",{3,1,1,1,1}},
          {"经典荔园校园", {}, "shared",{0,1,1,2,1}}},
        {{"公路压弯竞技", {"road", "speed", "stiff", "frontDisc", "quickEngage"}},
          {"山地攀爬扭矩", {"stock", "climb", "stock", "stock", "longDrive"}},
          {"碎石泥地越野", {"mud", "climb", "soft", "linked", "longDrive"}},
          {"原厂均衡林道", {}}}};
    return library;
}

// Count Unicode characters, not UTF-8 bytes. Exclude controls and directional overrides.
std::string clean_loadout_name(std::string_view text) {
    std::string out;
    int count = 0;
    while (!text.empty() && count < 16) {
        const unsigned char start = text.front();
        const int n = start < 128 ? 1 : start < 194 || start > 244 ? 0 : start < 224 ? 2 : start < 240 ? 3 : 4;
        if (!n || text.size() < size_t(n)) { text.remove_prefix(1); continue; }
        unsigned cp = start & (n == 1 ? 127 : 127 >> n);
        bool valid = true;
        for (int i = 1; i < n; ++i) {
            valid &= (text[i] & 192) == 128;
            cp = (cp << 6) | (text[i] & 63);
        }
        if (!valid) { text.remove_prefix(1); continue; }
        if (!(cp < 32 || (cp >= 127 && cp <= 159) || (n == 3 && cp < 2048) || (n == 4 && cp < 65536) ||
              (cp >= 0xd800 && cp <= 0xdfff) || cp > 0x10ffff || (cp >= 0x202a && cp <= 0x202e) ||
              (cp >= 0x2066 && cp <= 0x2069) || (out.empty() && cp == 32))) {
            out.append(text.substr(0, n));
            ++count;
        }
        text.remove_prefix(n);
    }
    return out;
}

namespace {

JsonValue write_loadout(VehicleId vehicle,const GarageLoadout& item) {
    auto parts=JsonValue::make_array();
    for(int i=0;i<5;++i) parts.arr_val.push_back(JsonValue::make_string(item.parts.slot(i)));
    auto row=JsonValue::make_object({
        {"name",JsonValue::make_string(clean_loadout_name(item.name))},
        {"parts",std::move(parts)},{"tuning",write_tuning(item.tuning)}});
    if(vehicle==VehicleId::Bike || item.paint_id!="classic" || item.look!=BikeStyle{}) {
        row.set("paint",JsonValue::make_string(item.paint_id));
        row.set("look",write_style(item.look,vehicle));
    }
    return row;
}

GarageLoadout read_loadout(const JsonValue& entry,VehicleId vehicle,GarageLoadout item={}) {
    item.tuning=read_tuning(entry,vehicle);
    auto name=clean_loadout_name(entry.string_or("name",""));
    if(!name.empty()) item.name=std::move(name);
    if(vehicle==VehicleId::Bike || entry.has("paint") || entry.has("look")) {
        item.paint_id=find_bike_paint(entry.string_or("paint",item.paint_id)).id;
        item.look=read_style(entry,item.look,vehicle);
    }
    auto* parts=entry.find("parts");
    if(parts && parts->is_array() && parts->as_array().size()==5) {
        for(int i=0;i<5;++i) {
            const auto& key=parts->as_array()[i];
            if(key.is_string()) item.parts.slot(i)=key.as_string();
        }
        item.parts=sanitize_parts(vehicle,item.parts);
    }
    if(item.tuning.assembly) item.parts=project_assembly(item.tuning);
    return item;
}

void write_library(std::ostream& out,const GarageLibrary& library) {
    out<<"  \"loadouts\": {";
    for(auto vehicle:{VehicleId::Bike,VehicleId::Trail}) {
        out<<(vehicle==VehicleId::Bike?"\"bike\":[":",\"trail\":[");
        bool first=true;
        for(const auto& item:library.slots(vehicle)) {
            if(!first) out<<',';
            first=false;
            out<<to_json_string(write_loadout(vehicle,item));
        }
        out<<']';
    }
    out<<"},\n";
}

void read_library(const JsonValue& data,GarageLibrary& library) {
    for(auto vehicle:{VehicleId::Bike,VehicleId::Trail}) {
        const auto* list=data.find(vehicle_id_name(vehicle));
        if(!list || !list->is_array()) continue;
        auto& slots=library.slots(vehicle);
        const size_t presets=slots.size();
        for(size_t i=0;i<list->as_array().size();++i) {
            const auto& entry=list->as_array()[i];
            if(!entry.is_object()) continue;
            if(i<presets) slots[i]=read_loadout(entry,vehicle,slots[i]);
            else slots.push_back(read_loadout(entry,vehicle));
        }
    }
}

// An import must survive validation unchanged, even if its JSON keys have
// been reordered. Profile recovery may replace invalid values with defaults.
bool unchanged(const JsonValue& data,const JsonValue& expected) {
    if(data.type!=expected.type) return false;
    if(data.is_object()) {
        if(data.obj_val.size()!=expected.obj_val.size()) return false;
        for(const auto& [key,value]:expected.obj_val) {
            const auto* field=data.find(key);
            if(!field || !unchanged(*field,value)) return false;
        }
        return true;
    }
    if(data.is_array()) return std::equal(data.arr_val.begin(),data.arr_val.end(),
        expected.arr_val.begin(),expected.arr_val.end(),unchanged);
    return data.str_val==expected.str_val && data.num_val==expected.num_val && data.bool_val==expected.bool_val;
}
JsonValue mix_json(const AudioSettings& settings) {
    auto out=JsonValue::make_object();
    out.set("mapMusic",JsonValue::make_bool(settings.map_music));
    out.set("mapAmbient",JsonValue::make_bool(settings.map_ambient));
    for(int i=0;i<bus_count;++i)
        out.set(bus_keys[i],JsonValue::make_number(std::clamp(settings.gains[i],0,100)));
    for(int i=0;i<scope_count;++i) {
        auto sounds=JsonValue::make_object();
        for(int s=0;s<SoundCount;++s) {
            const auto& v=settings.slots[i][s];
            if(v==SlotSetting{}) continue;
            sounds.set(sound_slots[s].file,JsonValue::make_object({
                {"mode",JsonValue::make_number(int(v.mode))},
                {"volume",JsonValue::make_number(std::clamp(v.volume,-1,100))}}));
        }
        if(!sounds.obj_val.empty()) out.set(scope_keys[i],std::move(sounds));
    }
    return out;
}

void read_mix(const JsonValue& root, AudioSettings& settings) {
    const auto* mix=root.find("audioMix");
    if(!mix || !mix->is_object()) return;
    settings.map_music=mix->bool_or("mapMusic",true);
    settings.map_ambient=mix->bool_or("mapAmbient",true);
    for(int i=0;i<bus_count;++i)
        settings.gains[i]=int(std::clamp(mix->number_or(bus_keys[i],settings.gains[i]),0.,100.));
    for(int i=0;i<scope_count;++i) {
        const auto* sounds=mix->find(scope_keys[i]);
        if(!sounds || !sounds->is_object()) continue;
        for(int s=0;s<SoundCount;++s) {
            const auto* entry=sounds->find(sound_slots[s].file);
            if(!entry || !entry->is_object()) continue;
            settings.slots[i][s]={SlotMode(int(std::clamp(entry->number_or("mode",0),0.,2.))),
                                  int(std::clamp(entry->number_or("volume",-1),-1.,100.))};
        }
    }
}
} // namespace

std::string share_loadout(VehicleId vehicle,const GarageLoadout& loadout) {
    return to_json_string(JsonValue::make_object({
        {"schema",JsonValue::make_string("forzero-loadout-v1")},
        {"vehicle",JsonValue::make_string(vehicle_id_name(vehicle))},
        {"build",write_loadout(vehicle,loadout)}}));
}

std::optional<SharedLoadout> read_shared_loadout(std::string_view text) {
    if(text.empty() || text.size()>16384) return {};
    try {
        const auto root=parse_json(text);
        if(root.string_or("schema","")!="forzero-loadout-v1") return {};
        const auto id=root.string_or("vehicle","");
        if(id!="bike" && id!="trail") return {};
        const auto vehicle=id=="bike"?VehicleId::Bike:VehicleId::Trail;
        const auto& entry=root.at("build");
        auto item=read_loadout(entry,vehicle);
        if(item.name.empty() || !unchanged(entry,write_loadout(vehicle,item))) return {};
        return SharedLoadout{vehicle,std::move(item)};
    } catch(const std::exception&) { return {}; }
}

ProfileFile::ProfileFile(std::string path, PlayerProfile& initial) {
    if (path.empty()) return;
    std::error_code ec;
    const auto status = fs::symlink_status(path, ec);
    if (fs::is_regular_file(status)) {
        if (!load_player_profile(path, initial)) return;
        loaded_ = true;
    } else if (status.type() != fs::file_type::not_found) {
        return; // A failed lookup, directory or symlink isn't a new profile.
    }
    path_ = std::move(path);
}

bool save_player_profile(const PlayerProfile& profile, const std::string& path) {
    PlayerProfile previous;
    return ProfileFile(path, previous).save(profile);
}

bool ProfileFile::save(const PlayerProfile& p) const {
    if (!writable()) return false;
    const auto& path = path_;
    std::error_code ec;
    const fs::path parent = fs::path(path).parent_path();
    if (!parent.empty()) fs::create_directories(parent, ec);
    if (ec) return false;
    AtomicFile file(path, std::ios::out);
    auto& ofs = file.stream();
    if (!ofs) return false;
    ofs << std::fixed << std::setprecision(6);
    ofs << "{\n"
        << "  \"schema\": \"forzero-profile-v1\",\n"
        << "  \"lastMap\": \"" << json_escape(p.last_map) << "\",\n"
        << "  \"lastRoute\": \"" << json_escape(p.last_route) << "\",\n"
        << "  \"reverse\": " << (p.reverse ? "true" : "false") << ",\n"
        << "  \"laps\": " << p.laps << ",\n"
        << "  \"minuteOfDay\": " << std::setprecision(16) << p.sky.minute << ",\n"
        << "  \"dayMinutes\": " << p.sky.day_minutes << ",\n"
        << "  \"skyMode\": " << int(p.sky.mode) << ",\n"
        << "  \"windSpeed\": " << p.sky.wind.speed << ",\n"
        << "  \"windDirection\": " << p.sky.wind.direction << ",\n"
        << "  \"windGusts\": " << (p.sky.wind.gusts ? "true" : "false") << ",\n"
        << "  \"weatherPhase\": " << p.sky.phase << ",\n" << std::setprecision(6)
        << "  \"isRain\": " << (p.is_rain ? "true" : "false") << ",\n"
        << "  \"rideMode\": \"" << ride_mode_name(p.ride_mode) << "\",\n"
        << "  \"vehicle\": \"" << vehicle_id_name(p.vehicle) << "\",\n"
        << "  \"budgetClass\": \"" << budget_class_name(p.budget_class) << "\",\n"
        << "  \"trailLook\": " << to_json_string(write_style(p.trail_look,VehicleId::Trail)) << ",\n"
        << "  \"trailPaintId\": \"" << json_escape(p.trail_paint_id) << "\",\n"
        << "  \"look\": " << to_json_string(write_style(p.look)) << ",\n"
        << "  \"paintId\": \"" << json_escape(p.paint_id) << "\",\n";
    write_library(ofs, p.loadouts);
    if (p.bike_draft) ofs << "  \"bikeDraft\": " << to_json_string(write_loadout(VehicleId::Bike,*p.bike_draft)) << ",\n";
    if (p.trail_draft) ofs << "  \"trailDraft\": " << to_json_string(write_loadout(VehicleId::Trail,*p.trail_draft)) << ",\n";
    ofs << "  \"parts\": {\"tyres\":\"" << json_escape(p.parts.tyres)
        << "\",\"gears\":\"" << json_escape(p.parts.gears)
        << "\",\"brakes\":\"" << json_escape(p.parts.brakes)
        << "\",\"frame\":\"" << json_escape(p.parts.frame)
        << "\",\"sprint\":\"" << json_escape(p.parts.sprint) << "\"},\n"
        << "  \"trailParts\": {\"tyres\":\"" << json_escape(p.trail_parts.slot(0))
        << "\",\"gears\":\"" << json_escape(p.trail_parts.slot(1))
        << "\",\"suspension\":\"" << json_escape(p.trail_parts.slot(2))
        << "\",\"brakes\":\"" << json_escape(p.trail_parts.slot(3))
        << "\",\"traction\":\"" << json_escape(p.trail_parts.slot(4)) << "\"},\n"
        << "  \"tuning\": " << to_json_string(write_tuning(p.tuning)) << ",\n"
        << "  \"trailTuning\": " << to_json_string(write_tuning(p.trail_tuning)) << ",\n"
        << "  \"traffic\": " << p.traffic << ",\n"
        << "  \"trafficHints\": " << (p.traffic_hints ? "true" : "false") << ",\n"
        << "  \"rideNotices\": " << (p.ride_notices ? "true" : "false") << ",\n"
        << "  \"lastUiVersion\": \"" << json_escape(p.last_ui_version) << "\",\n"
        << "  \"ghostEnabled\": " << (p.ghost_enabled ? "true" : "false") << ",\n"
        << "  \"touchSize\": " << p.sizes.buttons << ",\n"
        << "  \"stickSize\": " << p.sizes.stick << ",\n"
        << "  \"quality\": " << int(p.graphics.mode) << ",\n"
        << "  \"renderScale\": " << p.graphics.scale << ",\n"
        << "  \"fsr1Mode\": " << int(p.graphics.fsr) << ",\n"
        << "  \"fsr1Sharpness\": " << p.graphics.sharpness << ",\n"
        << "  \"fsrAlgorithm\": " << int(p.graphics.fsr_algorithm) << ",\n"
        << "  \"frameGeneration\": " << (p.graphics.frame_generation?"true":"false") << ",\n"
        << "  \"fpsLimit\": " << p.graphics.fps << ",\n"
        << "  \"showFps\": " << (p.graphics.show_fps?"true":"false") << ",\n"
        << "  \"developerHud\": " << (p.graphics.developer?"true":"false") << ",\n"
        << "  \"airMotes\": " << (p.graphics.air_motes?"true":"false") << ",\n"
        << "  \"skyLighting\": " << (p.graphics.sky_lighting?"true":"false") << ",\n"
        << "  \"surfaceResponse\": " << (p.graphics.surface_response?"true":"false") << ",\n"
        << "  \"temporal\": " << (p.graphics.temporal?"true":"false") << ",\n"
        << "  \"motionFilter\": " << (p.graphics.motion_filter?"true":"false") << ",\n"
        << "  \"placeDressing\": " << (p.graphics.place_dressing?"true":"false") << ",\n"
        << "  \"transferLighting\": " << (p.graphics.transfer_lighting?"true":"false") << ",\n"
        << "  \"fxaaQuality\": " << int(p.graphics.custom.fxaa) << ",\n"
        << "  \"shadowQuality\": " << int(p.graphics.custom.shadows) << ",\n"
        << "  \"reflectionQuality\": " << int(p.graphics.custom.reflections) << ",\n"
        << "  \"sceneryQuality\": " << int(p.graphics.custom.scenery) << ",\n"
        << "  \"aoQuality\": " << p.graphics.custom.ao << ",\n"
        << "  \"bloomQuality\": " << p.graphics.custom.bloom << ",\n"
        << "  \"volumeLight\": " << (p.graphics.custom.volume?"true":"false") << ",\n"
        << "  \"hudScale\": " << p.sizes.hud << ",\n"
        << "  \"rideBindings\": \"" << json_escape(p.ride_bindings) << "\",\n"
        << "  \"touchJoystick\": " << (p.touch_joystick ? "true" : "false") << ",\n"
        << "  \"touchSwapped\": " << (p.touch_swapped ? "true" : "false") << ",\n"
        << "  \"audioMuted\": " << (p.audio_muted ? "true" : "false") << ",\n"
        << "  \"audioVolume\": " << std::clamp(p.audio_volume, 0.0f, 1.0f) << ",\n"
        << "  \"audioUseCustom\": " << (p.audio_use_custom ? "true" : "false") << ",\n"
        << "  \"audioMix\": " << to_json_string(mix_json(p.audio_mix)) << ",\n"
        << "  \"teamSize\": " << p.team_size << ",\n"
        << "  \"teamDifficulty\": " << p.team_difficulty << ",\n"
        << "  \"teamWins\": {";
    bool first = true;
    for (const auto& [course, wins] : p.team_wins) {
        if (!first) ofs << ",";
        ofs << "\"" << json_escape(course) << "\":" << wins;
        first = false;
    }
    ofs << "},\n  \"mapPoses\": {\n";
    std::size_t idx = 0;
    for (const auto& [campus, pose] : p.map_poses) {
        ofs << "    \"" << json_escape(campus) << "\": {\"pos\": ["
            << pose.position.x << ", " << pose.position.y << ", " << pose.position.z
            << "], \"heading\": " << pose.heading << "}"
            << (++idx < p.map_poses.size() ? "," : "") << "\n";
    }
    ofs << "  }\n}\n";
    return file.commit(&ec);
}

bool load_player_profile(const std::string& path, PlayerProfile& out, ProfileFormat format) {
    try {
        const JsonValue root = parse_json_file(path);
        if (!root.is_object()) return false;
        if (const auto* schema = root.find("schema")) {
            if (!schema->is_string() || schema->as_string() != "forzero-profile-v1" ||
                std::count_if(root.obj_val.begin(), root.obj_val.end(),
                              [](const auto& item){ return item.first == "schema"; }) != 1)
                return false;
        } else {
            if (format == ProfileFormat::CurrentOnly) return false;
            // Older local profiles can contain just a garage or shared tuning.
            // Don't turn an unrelated JSON object into a new player profile.
            using Type = JsonValue::Type;
            auto has_any = [&](Type type, std::initializer_list<const char*> keys) {
                for (const char* key : keys)
                    if (const auto* field = root.find(key); field && field->type == type) return true;
                return false;
            };
            if (!has_any(Type::String, {"lastMap","lastRoute","rideMode","vehicle","budgetClass","paintId"}) &&
                !has_any(Type::Object, {"parts","trailParts","tuning","trailTuning","mapPoses","loadouts",
                                        "look","bikeDraft","trailDraft","teamWins"}) &&
                !has_any(Type::Bool, {"reverse","isRain","windGusts","trafficHints","ghostEnabled",
                                      "touchJoystick","touchSwapped","audioMuted","audioUseCustom"}) &&
                !has_any(Type::Number, {"laps","minuteOfDay","dayMinutes","skyMode","weatherPhase",
                                        "windSpeed","windDirection","traffic","teamSize","teamDifficulty",
                                        "quality","renderScale","fpsLimit","touchSize","stickSize","hudScale","audioVolume"}))
                return false;
        }
        PlayerProfile p;
        p.last_map = root.string_or("lastMap", "tai-tam-tuk");
        p.last_route = root.string_or("lastRoute", "");
        p.reverse = root.bool_or("reverse",false);
        const double laps = root.number_or("laps",1);
        p.laps = laps==2 || laps==3 ? int(laps) : 1;
        p.is_rain = root.bool_or("isRain", false);
        p.sky.set(root.number_or("minuteOfDay",720),root.number_or("dayMinutes",0),
                  root.number_or("skyMode",p.is_rain ? int(SkyMode::Showers) : 0),root.number_or("weatherPhase",0));
        p.sky.wind.load(root.number_or("windSpeed",0),root.number_or("windDirection",0),
                        root.bool_or("windGusts",false));
        p.ride_mode = parse_ride_mode(root.string_or("rideMode", "standard"));
        p.vehicle = parse_vehicle_id(root.string_or("vehicle", "bike"));
        p.budget_class = solo_budget_class(parse_budget_class(root.string_or("budgetClass", "open")));
        p.look=read_style(root);
        p.trail_look=read_style(root,{},VehicleId::Trail,"trailLook");
        p.trail_paint_id=find_bike_paint(root.string_or("trailPaintId","classic")).id;
        p.paint_id = find_bike_paint(root.string_or("paintId", "classic")).id;
        for (auto v:{VehicleId::Bike,VehicleId::Trail}) {
            if (auto* item=root.find(v==VehicleId::Bike?"bikeDraft":"trailDraft"); item && item->is_object())
                p.draft_for(v)=read_loadout(*item,v);
        }
        if (const auto* data = root.find("loadouts"); data && data->is_object()) read_library(*data, p.loadouts);
        // Old previews were never accepted by the player. Preserve usable ones
        // in the collection, and resume missing parts in place.
        for (auto v : {VehicleId::Bike, VehicleId::Trail}) {
            auto& pending = p.draft_for(v);
            if (!pending || pending->name != "预选" || !is_rideable(pending->tuning)) continue;
            pending->name = "旧版改装";
            auto& saved = p.loadouts.slots(v);
            if (std::find(saved.begin(), saved.end(), *pending) == saved.end())
                saved.push_back(std::move(*pending));
            pending.reset();
        }
        if (root.has("parts") && root.at("parts").is_object()) {
            const auto& pj = root.at("parts");
            p.parts.tyres = pj.string_or("tyres", "stock");
            p.parts.gears = pj.string_or("gears", "stock");
            p.parts.brakes = pj.string_or("brakes", "stock");
            p.parts.frame = pj.string_or("frame", "stock");
            p.parts.sprint = pj.string_or("sprint", "stock");
            p.parts = sanitize_parts(VehicleId::Bike, p.parts);
        }
        if (root.has("trailParts") && root.at("trailParts").is_object()) {
            const auto& tj = root.at("trailParts");
            p.trail_parts.slot(0) = tj.string_or("tyres", "stock");
            p.trail_parts.slot(1) = tj.string_or("gears", "stock");
            p.trail_parts.slot(2) = tj.string_or("suspension", "stock");
            p.trail_parts.slot(3) = tj.string_or("brakes", "stock");
            p.trail_parts.slot(4) = tj.string_or("traction", "stock");
            p.trail_parts = sanitize_parts(VehicleId::Trail, p.trail_parts);
        }
        p.tuning=read_tuning(root,VehicleId::Bike);
        if(p.tuning.assembly) {
            if(resolve_assembly(*p.tuning.assembly).rideable) p.parts=project_assembly(p.tuning);
            else {p.tuning={};p.parts={};}
        }
        p.trail_tuning=read_tuning(root,VehicleId::Trail,"trailTuning",read_tuning(root,VehicleId::Trail));
        if(p.trail_tuning.assembly) {
            if(resolve_assembly(*p.trail_tuning.assembly).rideable) p.trail_parts=project_assembly(p.trail_tuning);
            else {p.trail_tuning={};p.trail_parts={};}
        }
        p.traffic=int(std::clamp(root.number_or("traffic",1),0.,4.));
        p.traffic_hints=root.bool_or("trafficHints",true);
        p.ride_notices=root.bool_or("rideNotices",true);
        p.last_ui_version=root.string_or("lastUiVersion","");
        p.team_size = int(std::clamp(root.number_or("teamSize",3),1.,3.));
        p.team_difficulty = int(std::clamp(root.number_or("teamDifficulty",0),0.,3.));
        if (root.has("teamWins") && root.at("teamWins").is_object())
            for (auto& [id,n] : root.at("teamWins").as_object())
                if (n.is_number() && n.as_number()>0 && n.as_number()<1e9) p.team_wins[id] = int(n.as_number());
        p.ghost_enabled = root.bool_or("ghostEnabled", true);
        p.graphics.load(root.number_or("quality",0),root.number_or("renderScale",100),root.number_or("fpsLimit",0));
        p.graphics.show_fps=root.bool_or("showFps",false);
        p.graphics.developer=root.bool_or("developerHud",false);
        p.graphics.air_motes=root.bool_or("airMotes",GraphicsSettings{}.air_motes);
        p.graphics.sky_lighting=root.bool_or("skyLighting",false);
        p.graphics.surface_response=root.bool_or("surfaceResponse",false);
        p.graphics.temporal=root.bool_or("temporal",false);
        p.graphics.motion_filter=root.bool_or("motionFilter",false);
        p.graphics.place_dressing=root.bool_or("placeDressing",false);
        p.graphics.transfer_lighting=root.bool_or("transferLighting",false);
        auto level=[&](const char* key,int low,int high,int fallback) {
            const double v=root.number_or(key,fallback);
            return v>=low && v<=high && v==std::floor(v)?int(v):fallback;
        };
        p.graphics.fsr=FsrMode(level("fsr1Mode",0,int(FsrMode::Custom),0));
        p.graphics.sharpness=level("fsr1Sharpness",0,100,25);
        p.graphics.frame_generation=root.bool_or("frameGeneration",false);
        p.graphics.fsr_algorithm=FsrAlgorithm(level("fsrAlgorithm",0,int(FsrAlgorithm::Fsr31),0));
        auto& detail=p.graphics.custom;
        const auto legacy_aa=root.bool_or("fxaa",true)?FxaaQuality::Medium:FxaaQuality::Off;
        detail.fxaa=FxaaQuality(level("fxaaQuality",0,int(FxaaQuality::Ultra),int(legacy_aa)));
        detail.shadows=GraphicsMode(level("shadowQuality",1,4,3));
        detail.reflections=GraphicsMode(level("reflectionQuality",1,4,3));
        detail.scenery=GraphicsMode(level("sceneryQuality",1,4,3));
        detail.ao=level("aoQuality",0,2,2);
        detail.bloom=level("bloomQuality",0,2,2);
        detail.volume=root.bool_or("volumeLight",true);
        p.sizes.buttons=RideSizes::percent(root.number_or("touchSize",100));
        p.sizes.stick=RideSizes::percent(root.number_or("stickSize",100),300);
        double hud=root.number_or("hudScale",0);
        p.sizes.hud=hud?RideSizes::percent(hud):0;
        p.ride_bindings=root.string_or("rideBindings","");
        p.touch_joystick = root.bool_or("touchJoystick", false);
        p.touch_swapped = root.bool_or("touchSwapped", false);
        p.audio_muted = root.bool_or("audioMuted", false);
        p.audio_volume = std::clamp(static_cast<float>(root.number_or("audioVolume", 1.0)), 0.0f, 1.0f);
        p.audio_use_custom = root.bool_or("audioUseCustom", true);
        read_mix(root,p.audio_mix);
        if (root.has("mapPoses") && root.at("mapPoses").is_object()) {
            for (const auto& [campus, val] : root.at("mapPoses").as_object()) {
                if (!val.is_object() || !val.has("pos") || !val.at("pos").is_array()) continue;
                const auto& arr = val.at("pos").as_array();
                if (arr.size() < 3) continue;
                SavedPose sp;
                sp.position = {arr[0].as_number(), arr[1].as_number(), arr[2].as_number()};
                sp.heading = val.number_or("heading", 0.0);
                p.map_poses[campus] = sp;
            }
        }
        out = std::move(p);
        return true;
    } catch (...) {
        return false;
    }
}

} // namespace forzero
