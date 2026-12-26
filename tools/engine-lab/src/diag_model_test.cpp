#include "physics_diag_model.hpp"

#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>

namespace {

void expect(bool cond, const std::string& msg) {
    if (!cond) throw std::runtime_error(msg);
}

void expect_near(double actual, double expected, double tol, const std::string& label) {
    if (std::abs(actual - expected) > tol) {
        throw std::runtime_error(label + ": expected " + std::to_string(expected) + ", got " + std::to_string(actual));
    }
}

} // namespace

int main(int argc, char** argv) try {
    std::filesystem::path root = argc > 1 ? argv[1] : ".";
    const auto crossing_path = (root / "build/acceptance/lead-2a-1798167690181/gdut-crossing_retry/run.log").string();
    const auto cutleft_path = (root / "build/acceptance/lead-2a-1798167690181/gdut-cut-left/run.log").string();

    const auto crossing = forzero_lab::load_diag_log(crossing_path);
    expect(crossing.meta.course.value_or("") == "tuanknot", "crossing course");
    expect(crossing.meta.seed.value_or(-1) == 345, "crossing seed");
    expect(!crossing.meta.step_hz_explicit, "crossing step_hz should be marked inferred");
    expect(crossing.contact_count > 0 && crossing.recovery_count > 0, "crossing events");

    bool found_2798 = false, found_2808 = false;
    for (const auto& r : crossing.records) {
        if (r.tick == 2798 && r.kind == forzero_lab::DiagEventKind::Contact) {
            found_2798 = true;
            expect(r.pair == "rider/bike#41", "2798 pair");
            expect_near(r.normal_x.value(), -1.0, 1e-6, "2798 nx");
            expect_near(r.normal_z.value(), 0.0, 1e-6, "2798 nz");
            expect_near(r.closing.value(), 6.76539, 1e-5, "2798 closing");
            expect_near(r.jn.value(), 129.386, 1e-3, "2798 Jn");
            expect_near(r.jt.value(), 21.9956, 1e-4, "2798 Jt");
            expect_near(r.push.value(), 0.0277028, 1e-6, "2798 push");
            expect_near(r.rider_speed.value(), 5.7997, 1e-4, "2798 rider");
            expect_near(r.lateral_speed.value(), -0.527779, 1e-5, "2798 lateral");
            expect(r.reason.value_or("") == "following", "2798 reason");
            expect(r.waiting_for.value_or(-999) == 163, "2798 waiting_for");
        }
        if (r.tick == 2808 && r.kind == forzero_lab::DiagEventKind::Recovery) {
            found_2808 = true;
            expect(!r.jn.has_value() && !r.jt.has_value() && !r.push.has_value() && !r.normal_x.has_value(),
                   "2808 RECOVERY must leave contact-only fields unset (not zero)");
            expect_near(r.offset_x.value(), 0.111464, 1e-5, "2808 offset.x");
            expect_near(r.offset_z.value(), 0.0184701, 1e-6, "2808 offset.z");
        }
    }
    expect(found_2798, "missing tick 2798 CONTACT in crossing_retry");
    expect(found_2808, "missing tick 2808 RECOVERY in crossing_retry");
    expect(crossing.gap_count > 0 && crossing.total_missing_ticks > 0, "expected unsampled gaps in crossing_retry");

    const auto cutleft = forzero_lab::load_diag_log(cutleft_path);
    expect(cutleft.meta.seed.value_or(-1) == 2, "cutleft seed");
    expect(cutleft.exit_count >= 1, "cutleft EXIT record");
    bool found_2078 = false;
    for (const auto& r : cutleft.records) {
        if (r.tick == 2078 && r.kind == forzero_lab::DiagEventKind::Exit) {
            found_2078 = true;
            expect_near(r.exit_clearance.value(), 0.420562, 1e-6, "2078 clearance");
            expect_near(r.exit_speed.value(), 2.22341, 1e-5, "2078 speed");
            expect(r.exit_impacts.value_or(-1) == 1, "2078 impacts");
            expect(!r.jn.has_value() && !r.normal_x.has_value() && !r.offset_x.has_value(),
                   "2078 EXIT must leave unsampled fields empty");
        }
    }
    expect(found_2078, "missing tick 2078 EXIT in cut-left");

    std::cout << "[PASS] diag_model crossing(contacts=" << crossing.contact_count
              << ", rec=" << crossing.recovery_count << ", gaps=" << crossing.gap_count
              << ", missing_ticks=" << crossing.total_missing_ticks << ", pairs=" << crossing.pairs.size() << ")"
              << " cutleft(contacts=" << cutleft.contact_count
              << ", rec=" << cutleft.recovery_count << ", exit=" << cutleft.exit_count
              << ", pairs=" << cutleft.pairs.size() << ")\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << "[FAIL] " << e.what() << "\n";
    return 1;
}
