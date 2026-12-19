#include "race/player_profile.hpp"

#include "core/json.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iomanip>

namespace fs = std::filesystem;

namespace forzero {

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
        << "  \"isRain\": " << (p.is_rain ? "true" : "false") << ",\n"
        << "  \"rideMode\": \"" << ride_mode_name(p.ride_mode) << "\",\n"
        << "  \"vehicle\": \"" << vehicle_id_name(p.vehicle) << "\",\n"
        << "  \"budgetClass\": \"" << budget_class_name(p.budget_class) << "\",\n"
        << "  \"paintId\": \"" << json_escape(p.paint_id) << "\",\n"
        << "  \"parts\": {\"tyres\":\"" << json_escape(p.parts.tyres)
        << "\",\"gears\":\"" << json_escape(p.parts.gears)
        << "\",\"brakes\":\"" << json_escape(p.parts.brakes)
        << "\",\"frame\":\"" << json_escape(p.parts.frame)
        << "\",\"sprint\":\"" << json_escape(p.parts.sprint) << "\"},\n"
        << "  \"trailParts\": {\"tyres\":\"" << json_escape(p.trail_parts.slot(0))
        << "\",\"gears\":\"" << json_escape(p.trail_parts.slot(1))
        << "\",\"suspension\":\"" << json_escape(p.trail_parts.slot(2))
        << "\",\"brakes\":\"" << json_escape(p.trail_parts.slot(3))
        << "\",\"traction\":\"" << json_escape(p.trail_parts.slot(4)) << "\"},\n"
        << "  \"tuning\": {\"tyrePressure\":" << clamp(p.tuning.tyre_pressure, -1.0, 1.0)
        << ",\"brakeBias\":" << clamp(p.tuning.brake_bias, -1.0, 1.0)
        << ",\"steerResponse\":" << clamp(p.tuning.steer_response, -1.0, 1.0)
        << ",\"gearTrim\":" << clamp(p.tuning.gear_trim, -1.0, 1.0) << "},\n"
        << "  \"ghostEnabled\": " << (p.ghost_enabled ? "true" : "false") << ",\n"
        << "  \"touchJoystick\": " << (p.touch_joystick ? "true" : "false") << ",\n"
        << "  \"touchSwapped\": " << (p.touch_swapped ? "true" : "false") << ",\n"
        << "  \"audioMuted\": " << (p.audio_muted ? "true" : "false") << ",\n"
        << "  \"audioVolume\": " << std::clamp(p.audio_volume, 0.0f, 1.0f) << ",\n"
        << "  \"audioUseCustom\": " << (p.audio_use_custom ? "true" : "false") << ",\n"
        << "  \"mapPoses\": {\n";
    std::size_t idx = 0;
    for (const auto& [campus, pose] : p.map_poses) {
        ofs << "    \"" << json_escape(campus) << "\": {\"pos\": ["
            << pose.position.x << ", " << pose.position.y << ", " << pose.position.z
            << "], \"heading\": " << pose.heading << "}"
            << (++idx < p.map_poses.size() ? "," : "") << "\n";
    }
    ofs << "  }\n}\n";
    return static_cast<bool>(ofs);
}

bool load_player_profile(const std::string& path, PlayerProfile& out) {
    if (!fs::exists(path)) return false;
    try {
        const JsonValue root = parse_json_file(path);
        PlayerProfile p;
        p.last_map = root.string_or("lastMap", "tai-tam-tuk");
        p.is_rain = root.bool_or("isRain", false);
        p.ride_mode = parse_ride_mode(root.string_or("rideMode", "standard"));
        p.vehicle = parse_vehicle_id(root.string_or("vehicle", "bike"));
        p.budget_class = parse_budget_class(root.string_or("budgetClass", "open"));
        p.paint_id = find_bike_paint(root.string_or("paintId", "classic")).id;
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
        if (root.has("tuning") && root.at("tuning").is_object()) {
            const auto& tj = root.at("tuning");
            p.tuning.tyre_pressure = clamp(tj.number_or("tyrePressure", 0.0), -1.0, 1.0);
            p.tuning.brake_bias = clamp(tj.number_or("brakeBias", 0.0), -1.0, 1.0);
            p.tuning.steer_response = clamp(tj.number_or("steerResponse", 0.0), -1.0, 1.0);
            p.tuning.gear_trim = clamp(tj.number_or("gearTrim", 0.0), -1.0, 1.0);
        }
        p.ghost_enabled = root.bool_or("ghostEnabled", true);
        p.touch_joystick = root.bool_or("touchJoystick", false);
        p.touch_swapped = root.bool_or("touchSwapped", false);
        p.audio_muted = root.bool_or("audioMuted", false);
        p.audio_volume = std::clamp(static_cast<float>(root.number_or("audioVolume", 0.85)), 0.0f, 1.0f);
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
