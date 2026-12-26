#pragma once

#include <optional>
#include <string>
#include <vector>

namespace forzero_lab {

enum class DiagEventKind {
    Contact,
    Recovery,
    Exit,
};

struct DiagRecord {
    DiagEventKind kind = DiagEventKind::Contact;
    int tick = 0;
    std::string pair; // e.g., "rider/bike#41", empty for [EXIT]
    std::string raw_line;
    std::size_t source_line_no = 0;

    // Contact-specific fields (optional: missing means NOT sampled, never 0)
    std::optional<double> normal_x;
    std::optional<double> normal_z;
    std::optional<double> closing;
    std::optional<double> jn;
    std::optional<double> jt;
    std::optional<double> push;

    // Shared motion / recovery fields
    std::optional<double> rider_speed;
    std::optional<double> lateral_speed;
    std::optional<double> other_vx;
    std::optional<double> other_vz;
    std::optional<double> offset_x;
    std::optional<double> offset_z;
    std::optional<double> yaw;
    std::optional<double> spin;
    std::optional<double> steer;
    std::optional<double> gas;
    std::optional<double> brake;
    std::optional<std::string> reason;
    std::optional<int> waiting_for;

    // EXIT-specific fields
    std::optional<double> exit_clearance;
    std::optional<double> exit_speed;
    std::optional<int> exit_impacts;
};

struct DiagLogMeta {
    std::string file_path;
    std::optional<std::string> course;
    std::optional<int> seed;
    std::optional<int> density;
    std::optional<int> fleet;
    double step_hz = 120.0;
    std::string step_hz_source = "inferred repo default (src/app/verify_traffic_race.hpp: tick/120.0; log has no explicit hz field)";
    bool step_hz_explicit = false;
};

struct DiagSession {
    DiagLogMeta meta;
    std::vector<DiagRecord> records;
    std::vector<std::string> pairs; // unique non-empty pair names in first-seen order
    int min_tick = 0;
    int max_tick = 0;
    int contact_count = 0;
    int recovery_count = 0;
    int exit_count = 0;
    int gap_count = 0;
    int total_missing_ticks = 0;
};

const char* diag_event_kind_name(DiagEventKind kind);

// Pure C++ read-only parser for FORZERO traffic/contact run.log files.
// Zero dependency on Dear ImGui or SDL3.
DiagSession load_diag_log(const std::string& path);

std::vector<std::size_t> filter_records_by_pair(const DiagSession& session, const std::string& pair_filter);

} // namespace forzero_lab
