#include "race/player_profile.hpp"

#include "core/json.hpp"
#include "race/tuning_io.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iomanip>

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

std::string json_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 2);
    for (char c : s) {
        if (c == '\\') out += "\\\\";
        else if (c == '"') out += "\\\"";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else out += c;
    }
    return out;
}

void write_library(std::ostream& out, const GarageLibrary& library) {
    out << "  \"loadouts\": {";
    for (auto vehicle : {VehicleId::Bike, VehicleId::Trail}) {
        out << (vehicle == VehicleId::Bike ? "\"bike\": [" : ", \"trail\": [");
        const auto& slots = library.slots(vehicle);
        for (size_t i = 0; i < slots.size(); ++i) {
            const auto& slot = slots[i];
            out << (i ? ", " : "") << "{\"name\":\"" << json_escape(clean_loadout_name(slot.name)) << "\"";
            if (vehicle == VehicleId::Bike) out << ",\"paint\":\"" << json_escape(slot.paint_id) << "\"";
            if (vehicle == VehicleId::Bike) out << ",\"look\":" << to_json_string(write_style(slot.look));
            out << ",\"parts\":[";
            for (int j = 0; j < 5; ++j)
                out << (j ? "," : "") << "\"" << json_escape(slot.parts.slot(j)) << "\"";
            out << "],\"tuning\":" << to_json_string(write_tuning(slot.tuning)) << "}";
        }
        out << "]";
    }
    out << "},\n";
}

void read_library(const JsonValue& data, GarageLibrary& library) {
    for (auto vehicle : {VehicleId::Bike, VehicleId::Trail}) {
        const auto* list = data.find(vehicle_id_name(vehicle));
        if (!list || !list->is_array()) continue;
        auto& slots = library.slots(vehicle);
        for (size_t i = 0; i < list->as_array().size(); ++i) {
            const auto& entry = list->as_array()[i];
            if (!entry.is_object()) continue;
            if (i>=4 && vehicle!=VehicleId::Bike) break;
            if (i>=4) slots.emplace_back();
            auto& slot = i<4?slots[i]:slots.back();
            slot.tuning=read_tuning(entry,vehicle);
            auto name = clean_loadout_name(entry.string_or("name", ""));
            if (!name.empty()) slot.name = name;
            if (vehicle == VehicleId::Bike)
                slot.paint_id = find_bike_paint(entry.string_or("paint", slot.paint_id)).id;
            if (vehicle == VehicleId::Bike) slot.look=read_style(entry,slot.look);
            auto* values = entry.find("parts");
            if (!values || !values->is_array() || values->as_array().size() != 5) continue;
            for (int j = 0; j < 5; ++j) {
                const auto& key = values->as_array()[j];
                if (key.is_string()) slot.parts.slot(j) = key.as_string();
            }
            slot.parts = sanitize_parts(vehicle, slot.parts);
            if(slot.tuning.assembly) slot.parts=project_assembly(slot.tuning);
        }
    }
}
} // namespace

bool save_player_profile(const PlayerProfile& p, const std::string& path) {
    std::error_code ec;
    const fs::path parent = fs::path(path).parent_path();
    if (!parent.empty()) fs::create_directories(parent, ec);
    std::ofstream ofs(path, std::ios::trunc);
    if (!ofs) return false;
    ofs << std::fixed << std::setprecision(6);
    ofs << "{\n"
        << "  \"schema\": \"forzero-profile-v1\",\n"
        << "  \"lastMap\": \"" << json_escape(p.last_map) << "\",\n"
        << "  \"lastRoute\": \"" << json_escape(p.last_route) << "\",\n"
        << "  \"reverse\": " << (p.reverse ? "true" : "false") << ",\n"
        << "  \"laps\": " << p.laps << ",\n"
        << "  \"isRain\": " << (p.is_rain ? "true" : "false") << ",\n"
        << "  \"rideMode\": \"" << ride_mode_name(p.ride_mode) << "\",\n"
        << "  \"vehicle\": \"" << vehicle_id_name(p.vehicle) << "\",\n"
        << "  \"budgetClass\": \"" << budget_class_name(p.budget_class) << "\",\n"
        << "  \"look\": " << to_json_string(write_style(p.look)) << ",\n"
        << "  \"paintId\": \"" << json_escape(p.paint_id) << "\",\n";
    write_library(ofs, p.loadouts);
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
        << "  \"ghostEnabled\": " << (p.ghost_enabled ? "true" : "false") << ",\n"
        << "  \"touchJoystick\": " << (p.touch_joystick ? "true" : "false") << ",\n"
        << "  \"touchSwapped\": " << (p.touch_swapped ? "true" : "false") << ",\n"
        << "  \"audioMuted\": " << (p.audio_muted ? "true" : "false") << ",\n"
        << "  \"audioVolume\": " << std::clamp(p.audio_volume, 0.0f, 1.0f) << ",\n"
        << "  \"audioUseCustom\": " << (p.audio_use_custom ? "true" : "false") << ",\n"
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
    ofs.close();
    return static_cast<bool>(ofs);
}

bool load_player_profile(const std::string& path, PlayerProfile& out) {
    if (!fs::exists(path)) return false;
    try {
        const JsonValue root = parse_json_file(path);
        PlayerProfile p;
        p.last_map = root.string_or("lastMap", "tai-tam-tuk");
        p.last_route = root.string_or("lastRoute", "");
        p.reverse = root.bool_or("reverse",false);
        const double laps = root.number_or("laps",1);
        p.laps = laps==2 || laps==3 ? int(laps) : 1;
        p.is_rain = root.bool_or("isRain", false);
        p.ride_mode = parse_ride_mode(root.string_or("rideMode", "standard"));
        p.vehicle = parse_vehicle_id(root.string_or("vehicle", "bike"));
        p.budget_class = parse_budget_class(root.string_or("budgetClass", "open"));
        p.look=read_style(root);
        p.paint_id = find_bike_paint(root.string_or("paintId", "classic")).id;
        if (const auto* data = root.find("loadouts"); data && data->is_object()) read_library(*data, p.loadouts);
        if (root.has("parts") && root.at("parts").is_object()) {
            const auto& pj = root.at("parts");
            p.parts.tyres = pj.string_or("tyres", "stock");
            p.parts.gears = pj.string_or("gears", "stock");
            p.parts.brakes = pj.string_or("brakes", "stock");
            p.parts.frame = pj.string_or("frame", "stock");
            p.parts.sprint = pj.string_or("sprint", "stock");
            p.parts = sanitize_bike_parts(p.parts);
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
        p.traffic=int(std::clamp(root.number_or("traffic",1),0.,4.));
        p.traffic_hints=root.bool_or("trafficHints",true);
        p.team_size = int(std::clamp(root.number_or("teamSize",3),1.,3.));
        p.team_difficulty = int(std::clamp(root.number_or("teamDifficulty",0),0.,3.));
        if (root.has("teamWins") && root.at("teamWins").is_object())
            for (auto& [id,n] : root.at("teamWins").as_object())
                if (n.is_number() && n.as_number()>0 && n.as_number()<1e9) p.team_wins[id] = int(n.as_number());
        p.ghost_enabled = root.bool_or("ghostEnabled", true);
        p.touch_joystick = root.bool_or("touchJoystick", false);
        p.touch_swapped = root.bool_or("touchSwapped", false);
        p.audio_muted = root.bool_or("audioMuted", false);
        p.audio_volume = std::clamp(static_cast<float>(root.number_or("audioVolume", 1.0)), 0.0f, 1.0f);
        p.audio_use_custom = root.bool_or("audioUseCustom", true);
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
