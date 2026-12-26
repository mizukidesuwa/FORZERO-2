#include "physics_diag_model.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <unordered_set>

namespace forzero_lab {
namespace {

bool parse_double_strict(const std::string& s, double& out) {
    if (s.empty()) return false;
    char* end = nullptr;
    out = std::strtod(s.c_str(), &end);
    return end == s.c_str() + s.size();
}

bool parse_int_strict(const std::string& s, int& out) {
    if (s.empty()) return false;
    char* end = nullptr;
    const long v = std::strtol(s.c_str(), &end, 10);
    if (end != s.c_str() + s.size()) return false;
    out = static_cast<int>(v);
    return true;
}

bool parse_pair_doubles(const std::string& s, double& a, double& b) {
    const auto comma = s.find(',');
    if (comma == std::string::npos) return false;
    return parse_double_strict(s.substr(0, comma), a) && parse_double_strict(s.substr(comma + 1), b);
}

void parse_kv_tokens(const std::string& rest, DiagRecord& rec) {
    std::istringstream iss(rest);
    std::string tok;
    while (iss >> tok) {
        const auto eq = tok.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = tok.substr(0, eq);
        const std::string v = tok.substr(eq + 1);
        double d = 0.0, d2 = 0.0;
        int iv = 0;
        if (k == "tick" && parse_int_strict(v, iv)) rec.tick = iv;
        else if (k == "pair") rec.pair = v;
        else if (k == "n" && parse_pair_doubles(v, d, d2)) { rec.normal_x = d; rec.normal_z = d2; }
        else if (k == "closing" && parse_double_strict(v, d)) rec.closing = d;
        else if (k == "Jn" && parse_double_strict(v, d)) rec.jn = d;
        else if (k == "Jt" && parse_double_strict(v, d)) rec.jt = d;
        else if (k == "push" && parse_double_strict(v, d)) rec.push = d;
        else if (k == "rider" && parse_double_strict(v, d)) rec.rider_speed = d;
        else if (k == "lateral" && parse_double_strict(v, d)) rec.lateral_speed = d;
        else if (k == "other" && parse_pair_doubles(v, d, d2)) { rec.other_vx = d; rec.other_vz = d2; }
        else if (k == "offset" && parse_pair_doubles(v, d, d2)) { rec.offset_x = d; rec.offset_z = d2; }
        else if (k == "yaw" && parse_double_strict(v, d)) rec.yaw = d;
        else if (k == "spin" && parse_double_strict(v, d)) rec.spin = d;
        else if (k == "steer" && parse_double_strict(v, d)) rec.steer = d;
        else if (k == "gas" && parse_double_strict(v, d)) rec.gas = d;
        else if (k == "brake" && parse_double_strict(v, d)) rec.brake = d;
        else if (k == "reason") rec.reason = v;
        else if (k == "waiting_for" && parse_int_strict(v, iv)) rec.waiting_for = iv;
        else if (k == "clearance" && parse_double_strict(v, d)) rec.exit_clearance = d;
        else if (k == "speed" && parse_double_strict(v, d)) rec.exit_speed = d;
        else if (k == "impacts" && parse_int_strict(v, iv)) rec.exit_impacts = iv;
    }
}

void parse_header_line(const std::string& rest, DiagLogMeta& meta) {
    std::istringstream iss(rest);
    std::string tok;
    while (iss >> tok) {
        const auto eq = tok.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = tok.substr(0, eq);
        const std::string v = tok.substr(eq + 1);
        int iv = 0;
        double dv = 0.0;
        if (k == "course") meta.course = v;
        else if (k == "seed" && parse_int_strict(v, iv)) meta.seed = iv;
        else if (k == "density" && parse_int_strict(v, iv)) meta.density = iv;
        else if (k == "fleet" && parse_int_strict(v, iv)) meta.fleet = iv;
        else if (k == "hz" && parse_double_strict(v, dv) && dv > 0.0) {
            meta.step_hz = dv;
            meta.step_hz_explicit = true;
            meta.step_hz_source = "explicit log header (hz=)";
        }
    }
}

} // namespace

const char* diag_event_kind_name(DiagEventKind kind) {
    switch (kind) {
        case DiagEventKind::Contact: return "CONTACT";
        case DiagEventKind::Recovery: return "RECOVERY";
        case DiagEventKind::Exit: return "EXIT";
    }
    return "UNKNOWN";
}

DiagSession load_diag_log(const std::string& path) {
    std::ifstream ifs(path);
    if (!ifs) throw std::runtime_error("Failed to open diagnostic log: " + path);

    DiagSession session;
    session.meta.file_path = path;
    std::unordered_set<std::string> seen_pairs;

    std::string line;
    std::size_t line_no = 0;
    while (std::getline(ifs, line)) {
        ++line_no;
        if (!line.empty() && line.back() == '\r') line.pop_back();

        if (line.rfind("[Race traffic] ", 0) == 0) {
            parse_header_line(line.substr(15), session.meta);
            continue;
        }
        DiagEventKind kind;
        std::size_t prefix_len = 0;
        if (line.rfind("[CONTACT] ", 0) == 0) {
            kind = DiagEventKind::Contact;
            prefix_len = 10;
            ++session.contact_count;
        } else if (line.rfind("[RECOVERY] ", 0) == 0) {
            kind = DiagEventKind::Recovery;
            prefix_len = 11;
            ++session.recovery_count;
        } else if (line.rfind("[EXIT] ", 0) == 0) {
            kind = DiagEventKind::Exit;
            prefix_len = 7;
            ++session.exit_count;
        } else {
            continue;
        }

        DiagRecord rec;
        rec.kind = kind;
        rec.raw_line = line;
        rec.source_line_no = line_no;
        parse_kv_tokens(line.substr(prefix_len), rec);

        if (!rec.pair.empty() && seen_pairs.insert(rec.pair).second) {
            session.pairs.push_back(rec.pair);
        }
        session.records.push_back(std::move(rec));
    }

    if (!session.records.empty()) {
        session.min_tick = session.records.front().tick;
        session.max_tick = session.records.front().tick;
        for (std::size_t i = 0; i < session.records.size(); ++i) {
            const int t = session.records[i].tick;
            session.min_tick = std::min(session.min_tick, t);
            session.max_tick = std::max(session.max_tick, t);
            if (i > 0) {
                const int dt = t - session.records[i - 1].tick;
                if (dt > 1) {
                    ++session.gap_count;
                    session.total_missing_ticks += (dt - 1);
                }
            }
        }
    }

    return session;
}

std::vector<std::size_t> filter_records_by_pair(const DiagSession& session, const std::string& pair_filter) {
    std::vector<std::size_t> out;
    out.reserve(session.records.size());
    for (std::size_t i = 0; i < session.records.size(); ++i) {
        if (pair_filter.empty() || pair_filter == "ALL" || session.records[i].pair == pair_filter ||
            session.records[i].kind == DiagEventKind::Exit) {
            out.push_back(i);
        }
    }
    return out;
}

} // namespace forzero_lab
