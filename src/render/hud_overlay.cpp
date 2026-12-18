#include "render/hud_overlay.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace forzero {

namespace {

// Compact 5x7 uppercase bitmap font (each row is 5 bits, MSB = left column).
struct Glyph5x7 {
    char ch;
    unsigned char rows[7];
};

constexpr Glyph5x7 kFont[] = {
    {'A', {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}},
    {'B', {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}},
    {'C', {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}},
    {'D', {0x1E,0x11,0x11,0x11,0x11,0x11,0x1E}},
    {'E', {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}},
    {'F', {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}},
    {'G', {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}},
    {'H', {0x11,0x11,0x11,0x1F,0x11,0x11,0x11}},
    {'I', {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}},
    {'J', {0x07,0x02,0x02,0x02,0x12,0x12,0x0C}},
    {'K', {0x11,0x12,0x14,0x18,0x14,0x12,0x11}},
    {'L', {0x10,0x10,0x10,0x10,0x10,0x10,0x1F}},
    {'M', {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}},
    {'N', {0x11,0x19,0x15,0x13,0x11,0x11,0x11}},
    {'O', {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}},
    {'P', {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}},
    {'Q', {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}},
    {'R', {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}},
    {'S', {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}},
    {'T', {0x1F,0x04,0x04,0x04,0x04,0x04,0x04}},
    {'U', {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}},
    {'V', {0x11,0x11,0x11,0x11,0x11,0x0A,0x04}},
    {'W', {0x11,0x11,0x11,0x15,0x15,0x1B,0x11}},
    {'X', {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11}},
    {'Y', {0x11,0x11,0x0A,0x04,0x04,0x04,0x04}},
    {'Z', {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}},
    {'0', {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}},
    {'1', {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}},
    {'2', {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F}},
    {'3', {0x1F,0x02,0x04,0x02,0x01,0x11,0x0E}},
    {'4', {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}},
    {'5', {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}},
    {'6', {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}},
    {'7', {0x1F,0x01,0x02,0x04,0x08,0x08,0x08}},
    {'8', {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}},
    {'9', {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}},
    {':', {0x00,0x04,0x04,0x00,0x04,0x04,0x00}},
    {'.', {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C}},
    {'/', {0x01,0x02,0x02,0x04,0x08,0x08,0x10}},
    {'-', {0x00,0x00,0x00,0x1F,0x00,0x00,0x00}},
    {'+', {0x00,0x04,0x04,0x1F,0x04,0x04,0x00}},
    {'=', {0x00,0x00,0x1F,0x00,0x1F,0x00,0x00}},
    {'%', {0x18,0x19,0x02,0x04,0x08,0x13,0x03}},
    {'(', {0x02,0x04,0x08,0x08,0x08,0x04,0x02}},
    {')', {0x08,0x04,0x02,0x02,0x02,0x04,0x08}},
    {'[', {0x0E,0x08,0x08,0x08,0x08,0x08,0x0E}},
    {']', {0x0E,0x02,0x02,0x02,0x02,0x02,0x0E}},
    {'|', {0x04,0x04,0x04,0x04,0x04,0x04,0x04}},
    {'!', {0x04,0x04,0x04,0x04,0x04,0x00,0x04}},
    {'*', {0x00,0x15,0x0E,0x1F,0x0E,0x15,0x00}},
    {'>', {0x08,0x04,0x02,0x01,0x02,0x04,0x08}},
    {'<', {0x02,0x04,0x08,0x10,0x08,0x04,0x02}},
    {'_', {0x00,0x00,0x00,0x00,0x00,0x00,0x1F}},
    {'#', {0x0A,0x1F,0x0A,0x0A,0x1F,0x0A,0x00}},
    {',', {0x00,0x00,0x00,0x00,0x04,0x04,0x08}},
};

const Glyph5x7* find_glyph(char raw) {
    const char c = static_cast<char>(std::toupper(static_cast<unsigned char>(raw)));
    for (const auto& g : kFont) {
        if (g.ch == c) return &g;
    }
    return nullptr;
}

std::string to_upper(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

} // namespace

HudBuilder::HudBuilder(int width, int height)
    : inv_w_(width > 0 ? 1.0f / static_cast<float>(width) : 1.0f / 1280.0f),
      inv_h_(height > 0 ? 1.0f / static_cast<float>(height) : 1.0f / 720.0f) {
    verts_.reserve(4096);
}

void HudBuilder::push_quad(float x0, float y0, float x1, float y1, HudColor c) {
    // Screen pixel top-left origin -> SDL_GPU NDC (Y-up: +1 top, -1 bottom)
    const float nx0 = x0 * inv_w_ * 2.0f - 1.0f;
    const float nx1 = x1 * inv_w_ * 2.0f - 1.0f;
    const float ny0 = 1.0f - y0 * inv_h_ * 2.0f;
    const float ny1 = 1.0f - y1 * inv_h_ * 2.0f;
    verts_.push_back({nx0, ny0, c.r, c.g, c.b, c.a});
    verts_.push_back({nx1, ny0, c.r, c.g, c.b, c.a});
    verts_.push_back({nx1, ny1, c.r, c.g, c.b, c.a});
    verts_.push_back({nx0, ny0, c.r, c.g, c.b, c.a});
    verts_.push_back({nx1, ny1, c.r, c.g, c.b, c.a});
    verts_.push_back({nx0, ny1, c.r, c.g, c.b, c.a});
}

void HudBuilder::add_rect(float x, float y, float w, float h, HudColor c) {
    push_quad(x, y, x + w, y + h, c);
}

void HudBuilder::add_bar(float x, float y, float w, float h, float fill01, HudColor fg, HudColor bg) {
    add_rect(x, y, w, h, bg);
    const float f = std::clamp(fill01, 0.0f, 1.0f);
    if (f > 0.001f) add_rect(x, y, w * f, h, fg);
}

float HudBuilder::measure_text(float scale, const std::string& text) const {
    if (text.empty()) return 0.0f;
    return static_cast<float>(text.size()) * 6.0f * scale - scale;
}

void HudBuilder::add_text(float x, float y, float scale, const std::string& text, HudColor c) {
    float cx = x;
    for (char ch : text) {
        if (ch == ' ') {
            cx += 6.0f * scale;
            continue;
        }
        const Glyph5x7* g = find_glyph(ch);
        if (g) {
            for (int r = 0; r < 7; ++r) {
                const unsigned char bits = g->rows[r];
                for (int col = 0; col < 5; ++col) {
                    if (bits & (1u << (4 - col))) {
                        push_quad(cx + col * scale, y + r * scale,
                                  cx + (col + 1) * scale, y + (r + 1) * scale, c);
                    }
                }
            }
        }
        cx += 6.0f * scale;
    }
}

std::string format_race_time(double ms) {
    const double safe = std::max(0.0, ms);
    const int total_ms = static_cast<int>(std::llround(safe));
    const int mins = total_ms / 60000;
    const int secs = (total_ms / 1000) % 60;
    const int rem = total_ms % 1000;
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%02d:%02d.%03d", mins, secs, rem);
    return buf;
}

std::string format_delta_time(double delta_ms) {
    const double sec = delta_ms * 0.001;
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%+.3fS", sec);
    return buf;
}

std::vector<HudVertex> build_game_hud(const HudState& st, int width, int height) {
    if (!st.visible || width <= 0 || height <= 0) return {};

    HudBuilder hb(width, height);
    const float ui = std::clamp(static_cast<float>(height) / 720.0f, 0.85f, 1.55f);

    const HudColor panel_bg{0.04f, 0.07f, 0.11f, 0.72f};
    const HudColor accent_cyan{0.26f, 0.88f, 0.96f, 1.0f};
    const HudColor accent_gold{1.0f, 0.82f, 0.25f, 1.0f};
    const HudColor accent_green{0.32f, 0.95f, 0.56f, 1.0f};
    const HudColor accent_red{1.0f, 0.36f, 0.34f, 1.0f};
    const HudColor white{0.96f, 0.97f, 0.99f, 1.0f};
    const HudColor dim{0.72f, 0.78f, 0.86f, 0.95f};
    const HudColor bar_bg{0.16f, 0.22f, 0.29f, 0.85f};

    const BudgetSummary bud = summarize_budget(st.vehicle, st.parts, st.budget_class);
    const bool is_trail = (st.vehicle == VehicleId::Trail);

    // 1. Top-left status card
    {
        const float px = 16.0f * ui;
        const float py = 14.0f * ui;
        const float pw = 408.0f * ui;
        const float ph = 78.0f * ui;
        hb.add_rect(px, py, pw, ph, panel_bg);
        hb.add_rect(px, py, 3.0f * ui, ph, bud.valid ? accent_cyan : accent_red);

        const std::string line1 =
            to_upper(st.map_label) + " | " + (st.is_rain ? "RAIN" : "DAY") + " | " +
            to_upper(ride_mode_name(st.ride_mode)) + (is_trail ? " | MOTO" : " | BIKE") +
            (st.muted ? " | MUTE" : "");
        hb.add_text(px + 12.0f * ui, py + 10.0f * ui, 1.45f * ui, line1, white);

        std::string bstr = "Y" + std::to_string(bud.total_price);
        if (bud.limit >= 0) bstr += "/" + std::to_string(bud.limit);
        bstr += " [" + budget_class_label(st.budget_class) + "]";
        if (!bud.valid) bstr += " " + bud.violation;
        hb.add_text(px + 12.0f * ui, py + 31.0f * ui, 1.45f * ui, bstr, bud.valid ? accent_green : accent_red);

        hb.add_text(px + 12.0f * ui, py + 53.0f * ui, 1.15f * ui,
                    "1-8:MAP N:MAPS F1:VEH TAB:GAR L:RTE", dim);
    }

    // 2. Top-center active mode banner (Practice takes precedence over Trial; mutually exclusive)
    if (st.practice_phase == PracticePhase::LeadInReplay) {
        const float pw = 368.0f * ui;
        const float ph = 92.0f * ui;
        const float bx = (width - pw) * 0.5f;
        hb.add_rect(bx, 14.0f * ui, pw, ph, panel_bg);
        hb.add_rect(bx, 14.0f * ui, pw, 4.0f * ui, accent_gold);

        const std::string hdr = st.practice_is_section
            ? "PRACTICE LEAD-IN (UNOFFICIAL)"
            : "REWIND LEAD-IN";
        hb.add_text((width - hb.measure_text(1.45f * ui, hdr)) * 0.5f, 24.0f * ui, 1.45f * ui, hdr, accent_gold);

        char tbuf[48];
        std::snprintf(tbuf, sizeof(tbuf), "TAKEOVER IN %.1fS", std::max(0.0, st.practice_lead_in_sec));
        hb.add_text((width - hb.measure_text(2.2f * ui, tbuf)) * 0.5f, 46.0f * ui, 2.2f * ui, tbuf, white);

        const double lean_disp = (std::abs(st.practice_entry_lean_deg) < 0.5) ? 0.0 : st.practice_entry_lean_deg;
        char lbuf[24];
        if (lean_disp == 0.0) std::snprintf(lbuf, sizeof(lbuf), "0");
        else std::snprintf(lbuf, sizeof(lbuf), "%+.0f", lean_disp);
        char ebuf[80];
        if (st.practice_is_section) {
            std::snprintf(ebuf, sizeof(ebuf), "ENTRY %.1f KM/H  LEAN %s DEG  SPAN %.1fS",
                          st.practice_stats.entry_speed_kmh, lbuf, st.practice_entry_offset_sec);
        } else {
            std::snprintf(ebuf, sizeof(ebuf), "ENTRY %.1f KM/H  LEAN %s DEG",
                          st.practice_stats.entry_speed_kmh, lbuf);
        }
        hb.add_text((width - hb.measure_text(1.25f * ui, ebuf)) * 0.5f, 76.0f * ui, 1.25f * ui, ebuf, accent_cyan);
    } else if (st.practice_phase == PracticePhase::Active) {
        const float pw = 398.0f * ui;
        const float ph = 104.0f * ui;
        const float bx = (width - pw) * 0.5f;
        hb.add_rect(bx, 14.0f * ui, pw, ph, panel_bg);
        hb.add_rect(bx, 14.0f * ui, pw, 4.0f * ui, accent_gold);

        const std::string badge = "PRACTICE DRILL (UNOFFICIAL)";
        hb.add_text((width - hb.measure_text(1.25f * ui, badge)) * 0.5f, 22.0f * ui, 1.25f * ui, badge, accent_gold);

        const std::string tstr = format_race_time(st.practice_elapsed_ms);
        hb.add_text((width - hb.measure_text(2.5f * ui, tstr)) * 0.5f, 38.0f * ui, 2.5f * ui, tstr, white);

        std::string left_info = "ORIG " + format_race_time(st.practice_stats.orig_section_ms);
        if (st.practice_stats.best_ms.has_value()) {
            left_info += "  BEST " + format_race_time(*st.practice_stats.best_ms);
        }
        hb.add_text(bx + 12.0f * ui, 66.0f * ui, 1.25f * ui, left_info, dim);

        if (st.ghost_gap_m.has_value()) {
            char gbuf[32];
            std::snprintf(gbuf, sizeof(gbuf), "GHOST %+.1fM", *st.ghost_gap_m);
            const HudColor gcol = (*st.ghost_gap_m >= 0.0) ? accent_green : accent_gold;
            hb.add_text(bx + pw - hb.measure_text(1.3f * ui, gbuf) - 12.0f * ui, 66.0f * ui, 1.3f * ui, gbuf, gcol);
        }
        const std::string hint = "R:REPEAT  F4:-1S EARLIER  F2:+1S  ESC:EXIT";
        hb.add_text((width - hb.measure_text(1.2f * ui, hint)) * 0.5f, 88.0f * ui, 1.2f * ui, hint, accent_cyan);
    } else if (st.practice_phase == PracticePhase::SectionFinished) {
        const float pw = 420.0f * ui;
        const float ph = 126.0f * ui;
        const float bx = (width - pw) * 0.5f;
        const float by = height * 0.14f;
        hb.add_rect(bx, by, pw, ph, panel_bg);
        hb.add_rect(bx, by, pw, 4.0f * ui, st.practice_stats.new_best ? accent_green : accent_gold);

        const std::string hdr = st.practice_stats.new_best
            ? "NEW PRACTICE BEST! (UNOFFICIAL)"
            : "PRACTICE COMPLETE (UNOFFICIAL)";
        hb.add_text((width - hb.measure_text(1.65f * ui, hdr)) * 0.5f, by + 12.0f * ui, 1.65f * ui,
                    hdr, st.practice_stats.new_best ? accent_green : accent_gold);

        const std::string ft = format_race_time(st.practice_stats.section_ms);
        hb.add_text((width - hb.measure_text(3.0f * ui, ft)) * 0.5f, by + 34.0f * ui, 3.0f * ui, ft, white);

        const double vs_orig = st.practice_stats.section_ms - st.practice_stats.orig_section_ms;
        const std::string dstr = "VS ORIG " + format_delta_time(vs_orig);
        hb.add_text((width - hb.measure_text(1.45f * ui, dstr)) * 0.5f, by + 64.0f * ui, 1.45f * ui,
                    dstr, vs_orig <= 0.0 ? accent_green : accent_red);

        char spbuf[80];
        std::snprintf(spbuf, sizeof(spbuf), "ENTRY %.1f  APEX %.1f  EXIT %.1f KM/H",
                      st.practice_stats.entry_speed_kmh,
                      st.practice_stats.min_apex_kmh,
                      st.practice_stats.exit_speed_kmh);
        hb.add_text((width - hb.measure_text(1.3f * ui, spbuf)) * 0.5f, by + 86.0f * ui, 1.3f * ui, spbuf, accent_cyan);

        const std::string hint = "R:REPEAT  F4:EARLIER  ESC:FREE RIDE";
        hb.add_text((width - hb.measure_text(1.25f * ui, hint)) * 0.5f, by + 106.0f * ui, 1.25f * ui, hint, dim);
    } else if (st.trial_phase == TrialPhase::Workshop) {
        const std::string txt = "WORKSHOP: " + std::to_string(st.workshop_gate_count) +
                                " GATES | C:DROP SHIFT+C:UNDO ENTER:START";
        const float s = 1.65f * ui;
        const float tw = hb.measure_text(s, txt);
        const float bx = (width - tw) * 0.5f - 14.0f * ui;
        hb.add_rect(bx, 14.0f * ui, tw + 28.0f * ui, 34.0f * ui, panel_bg);
        hb.add_rect(bx, 14.0f * ui, tw + 28.0f * ui, 3.0f * ui, accent_gold);
        hb.add_text(bx + 14.0f * ui, 25.0f * ui, s, txt, accent_gold);
    } else if (st.trial_phase == TrialPhase::Countdown) {
        const int sec = std::max(1, (st.countdown_ticks + 119) / 120);
        const std::string big = std::to_string(sec);
        const float s = 8.0f * ui;
        const float tw = hb.measure_text(s, big);
        hb.add_rect((width - tw) * 0.5f - 28.0f * ui, height * 0.22f - 14.0f * ui,
                    tw + 56.0f * ui, 7.0f * s + 28.0f * ui, panel_bg);
        hb.add_text((width - tw) * 0.5f, height * 0.22f, s, big, accent_gold);
    } else if (st.trial_phase == TrialPhase::Racing) {
        const float pw = 330.0f * ui;
        const float ph = 88.0f * ui;
        const float bx = (width - pw) * 0.5f;
        hb.add_rect(bx, 14.0f * ui, pw, ph, panel_bg);
        hb.add_rect(bx, 14.0f * ui, pw, 3.0f * ui, accent_cyan);

        const std::string tstr = format_race_time(st.elapsed_ms);
        const float ts = 2.8f * ui;
        hb.add_text((width - hb.measure_text(ts, tstr)) * 0.5f, 23.0f * ui, ts, tstr, white);

        std::string info = to_upper(st.route_name) + "  G" + std::to_string(st.gate_index) +
                           "/" + std::to_string(std::max(1, st.gate_total - 1));
        hb.add_text(bx + 12.0f * ui, 52.0f * ui, 1.35f * ui, info, accent_cyan);

        if (!st.ghost_enabled) {
            const std::string goff = "GHOST OFF";
            hb.add_text(bx + pw - hb.measure_text(1.35f * ui, goff) - 12.0f * ui, 52.0f * ui, 1.35f * ui, goff, dim);
        } else if (st.ghost_gap_m.has_value()) {
            char gbuf[32];
            std::snprintf(gbuf, sizeof(gbuf), "GHOST %+.1fM", *st.ghost_gap_m);
            const HudColor gcol = (*st.ghost_gap_m >= 0.0) ? accent_green : accent_gold;
            hb.add_text(bx + pw - hb.measure_text(1.35f * ui, gbuf) - 12.0f * ui, 52.0f * ui, 1.35f * ui, gbuf, gcol);
        } else if (st.ghost_active) {
            const std::string gon = "GHOST ON";
            hb.add_text(bx + pw - hb.measure_text(1.35f * ui, gon) - 12.0f * ui, 52.0f * ui, 1.35f * ui, gon, accent_cyan);
        }

        if (st.pb_ms.has_value()) {
            hb.add_text(bx + 12.0f * ui, 72.0f * ui, 1.35f * ui,
                        "PB " + format_race_time(*st.pb_ms), dim);
        }
        if (st.last_split_delta_ms.has_value()) {
            const std::string dstr = format_delta_time(*st.last_split_delta_ms);
            const HudColor dcol = (*st.last_split_delta_ms <= 0.0) ? accent_green : accent_red;
            hb.add_text(bx + pw - hb.measure_text(1.5f * ui, dstr) - 12.0f * ui, 71.0f * ui, 1.5f * ui, dstr, dcol);
        }
    } else if (st.trial_phase == TrialPhase::Finished) {
        const float pw = 360.0f * ui;
        const float ph = 112.0f * ui;
        const float bx = (width - pw) * 0.5f;
        const float by = height * 0.16f;
        hb.add_rect(bx, by, pw, ph, panel_bg);
        hb.add_rect(bx, by, pw, 4.0f * ui, st.last_new_pb ? accent_gold : accent_cyan);

        const std::string hdr = st.last_new_pb ? "FINISH - NEW PB!" : "FINISH";
        hb.add_text((width - hb.measure_text(2.2f * ui, hdr)) * 0.5f, by + 12.0f * ui, 2.2f * ui,
                    hdr, st.last_new_pb ? accent_gold : white);

        const std::string ft = format_race_time(st.last_finish_ms);
        hb.add_text((width - hb.measure_text(3.2f * ui, ft)) * 0.5f, by + 38.0f * ui, 3.2f * ui, ft, white);

        if (st.last_finish_delta_ms.has_value()) {
            const std::string dstr = "VS PB " + format_delta_time(*st.last_finish_delta_ms);
            const HudColor dcol = (*st.last_finish_delta_ms <= 0.0) ? accent_green : accent_red;
            hb.add_text((width - hb.measure_text(1.5f * ui, dstr)) * 0.5f, by + 68.0f * ui, 1.5f * ui, dstr, dcol);
        }
        const std::string hint = "R: INSTANT RETRY   ESC: FREE RIDE";
        hb.add_text((width - hb.measure_text(1.3f * ui, hint)) * 0.5f, by + 90.0f * ui, 1.3f * ui, hint, dim);
    }

    if (st.paused || st.loading_map) {
        const std::string msg = st.loading_map
            ? ("LOADING " + to_upper(st.loading_target) + "... BACKSPACE:CANCEL")
            : "PAUSED";
        const float s = 2.0f * ui;
        const float tw = hb.measure_text(s, msg);
        hb.add_rect((width - tw) * 0.5f - 18.0f * ui, height * 0.45f, tw + 36.0f * ui, 38.0f * ui, panel_bg);
        hb.add_text((width - tw) * 0.5f, height * 0.45f + 12.0f * ui, s, msg, accent_gold);
    }

    if (!st.toast_text.empty()) {
        const float s = 1.6f * ui;
        const std::string up = to_upper(st.toast_text);
        const float tw = hb.measure_text(s, up);
        hb.add_rect((width - tw) * 0.5f - 12.0f * ui, height - 62.0f * ui, tw + 24.0f * ui, 28.0f * ui, panel_bg);
        hb.add_text((width - tw) * 0.5f, height - 54.0f * ui, s, up, accent_gold);
    }

    // 3. Bottom-right speedometer, gearbox (trail), and stamina/boost bar
    {
        const float pw = 204.0f * ui;
        const float ph = (is_trail ? 90.0f : 72.0f) * ui;
        const float px = width - pw - 18.0f * ui;
        const float py = height - ph - 16.0f * ui;
        const HudColor bar_col = st.boost_locked ? accent_red : ((st.sprinting || st.skill_active) ? accent_gold : accent_cyan);
        hb.add_rect(px, py, pw, ph, panel_bg);
        hb.add_rect(px + pw - 3.0f * ui, py, 3.0f * ui, ph, bar_col);

        if (is_trail) {
            char gbuf[40];
            std::snprintf(gbuf, sizeof(gbuf), "G%d  %d RPM", st.gear + 1, static_cast<int>(std::llround(st.rpm)));
            hb.add_text(px + 14.0f * ui, py + 9.0f * ui, 1.3f * ui, gbuf, accent_gold);
            const std::string tag = st.boost_locked ? "LOCK"
                                  : st.skill_active ? (st.skill_label.empty() ? "BOOST" : to_upper(st.skill_label))
                                  : "";
            if (!tag.empty()) {
                hb.add_text(px + pw - hb.measure_text(1.25f * ui, tag) - 12.0f * ui, py + 9.0f * ui, 1.25f * ui,
                            tag, st.boost_locked ? accent_red : accent_gold);
            }
            char spbuf[32];
            std::snprintf(spbuf, sizeof(spbuf), "%4.1f", st.speed_kmh);
            hb.add_text(px + 14.0f * ui, py + 29.0f * ui, 3.2f * ui, spbuf, white);
            hb.add_text(px + 118.0f * ui, py + 41.0f * ui, 1.5f * ui, "KM/H", dim);
            hb.add_bar(px + 14.0f * ui, py + 66.0f * ui, pw - 28.0f * ui, 10.0f * ui,
                       static_cast<float>(st.energy01), bar_col, bar_bg);
        } else {
            char spbuf[32];
            std::snprintf(spbuf, sizeof(spbuf), "%4.1f", st.speed_kmh);
            hb.add_text(px + 14.0f * ui, py + 12.0f * ui, 3.2f * ui, spbuf, white);
            hb.add_text(px + 118.0f * ui, py + 24.0f * ui, 1.5f * ui, "KM/H", dim);

            hb.add_bar(px + 14.0f * ui, py + 48.0f * ui, pw - 28.0f * ui, 10.0f * ui,
                       static_cast<float>(st.energy01), bar_col, bar_bg);
        }
    }

    // 4. Tabbed Garage / Tuning / Audio Drawer (Tab)
    if (st.garage_open) {
        const float pw = 452.0f * ui;
        const float ph = 382.0f * ui;
        const float px = 16.0f * ui;
        const float py = 106.0f * ui;
        hb.add_rect(px, py, pw, ph, {0.03f, 0.06f, 0.10f, 0.91f});
        hb.add_rect(px, py, pw, 4.0f * ui, accent_cyan);

        // 3-tab header bar
        const char* tab_names[3] = {"PARTS", "TUNING", "AUDIO"};
        const float tab_w = (pw - 24.0f * ui) / 3.0f;
        for (int t = 0; t < 3; ++t) {
            const float tx = px + 12.0f * ui + static_cast<float>(t) * tab_w;
            const bool active = (t == st.garage_tab);
            hb.add_rect(tx + 2.0f * ui, py + 12.0f * ui, tab_w - 4.0f * ui, 24.0f * ui,
                        active ? HudColor{0.15f, 0.39f, 0.50f, 0.92f} : HudColor{0.08f, 0.13f, 0.19f, 0.85f});
            if (active) hb.add_rect(tx + 2.0f * ui, py + 34.0f * ui, tab_w - 4.0f * ui, 2.0f * ui, accent_gold);
            const float tw = hb.measure_text(1.45f * ui, tab_names[t]);
            hb.add_text(tx + (tab_w - tw) * 0.5f, py + 18.0f * ui, 1.45f * ui, tab_names[t],
                        active ? white : dim);
        }

        const BikeTuning bt = build_tuned_vehicle(st.vehicle, st.parts, st.tuning);

        if (st.garage_tab == 0) {
            hb.add_text(px + 14.0f * ui, py + 48.0f * ui, 1.25f * ui,
                        "[/]:TAB  UP/DN:SLOT  L/R:OPT  Q/E:CLASS  F5-F9:PRE", dim);

            std::string cls_line = "CLASS: [" + budget_class_label(st.budget_class) + "]   COST: Y" +
                                   std::to_string(bud.total_price);
            if (bud.limit >= 0) cls_line += " / Y" + std::to_string(bud.limit);
            hb.add_text(px + 14.0f * ui, py + 70.0f * ui, 1.5f * ui, cls_line, bud.valid ? accent_green : accent_red);

            const float fill = (bud.limit > 0) ? (static_cast<float>(bud.total_price) / static_cast<float>(bud.limit))
                                               : std::min(1.0f, static_cast<float>(bud.total_price) / 1200.0f);
            hb.add_bar(px + 14.0f * ui, py + 90.0f * ui, pw - 28.0f * ui, 8.0f * ui, fill,
                       bud.valid ? accent_green : accent_red, bar_bg);

            const int num_rows = is_trail ? 6 : 7;
            for (int i = 0; i < num_rows; ++i) {
                const float ry = py + 109.0f * ui + static_cast<float>(i) * 26.0f * ui;
                const bool sel = (i == st.garage_slot);
                if (sel) hb.add_rect(px + 8.0f * ui, ry - 3.0f * ui, pw - 16.0f * ui, 21.0f * ui, {0.14f, 0.34f, 0.44f, 0.72f});

                if (i == 0) {
                    const std::string row = (sel ? "> " : "  ") + std::string("VEHICLE");
                    hb.add_text(px + 14.0f * ui, ry + 1.0f * ui, 1.45f * ui, row, sel ? accent_gold : dim);
                    const std::string val = std::string("< ") + vehicle_display_name(st.vehicle) + " >";
                    hb.add_text(px + 154.0f * ui, ry + 1.0f * ui, 1.45f * ui, val, sel ? white : accent_cyan);
                } else if (i >= 1 && i <= 5) {
                    const int slot = i - 1;
                    const std::string& pkey = st.parts.slot(slot);
                    const std::string pname = part_display_name(st.vehicle, slot, pkey);
                    const int pcost = part_price(st.vehicle, slot, pkey);
                    const std::string row = (sel ? "> " : "  ") + std::string(slot_label(st.vehicle, slot));
                    hb.add_text(px + 14.0f * ui, ry + 1.0f * ui, 1.45f * ui, row, sel ? accent_gold : dim);

                    const std::string val = "< " + pname + "  Y" + std::to_string(pcost) + " >";
                    hb.add_text(px + 154.0f * ui, ry + 1.0f * ui, 1.45f * ui, val,
                                part_is_illegal(pkey) ? accent_red : (sel ? white : dim));
                } else {
                    const std::string row = (sel ? "> " : "  ") + std::string("PAINT");
                    hb.add_text(px + 14.0f * ui, ry + 1.0f * ui, 1.45f * ui, row, sel ? accent_gold : dim);
                    hb.add_rect(px + 154.0f * ui, ry, 18.0f * ui, 14.0f * ui, white);
                    hb.add_rect(px + 156.0f * ui, ry + 2.0f * ui, 14.0f * ui, 10.0f * ui, st.paint_swatch);
                    const std::string val = "< " + to_upper(st.paint_name) + " >";
                    hb.add_text(px + 182.0f * ui, ry + 1.0f * ui, 1.45f * ui, val, sel ? white : dim);
                }
            }

            char stat1[64], stat2[64];
            if (is_trail) {
                std::snprintf(stat1, sizeof(stat1), "ROAD %.1f KM/H   BOOST %.1f KM/H",
                              bt.road_speed * 3.6, bt.sprint_speed * 3.6);
            } else {
                std::snprintf(stat1, sizeof(stat1), "ROAD %.1f KM/H   SPRINT %.1f KM/H",
                              bt.road_speed * 3.6, bt.sprint_speed * 3.6);
            }
            std::snprintf(stat2, sizeof(stat2), "GRIP %.2f  BRAKE %.2f  STEER %.2f  FORCE %.2f",
                          bt.road_grip, bt.brake_power, bt.steer_scale, bt.force);
            hb.add_rect(px + 12.0f * ui, py + 296.0f * ui, pw - 24.0f * ui, 1.0f * ui, bar_bg);
            hb.add_text(px + 14.0f * ui, py + 308.0f * ui, 1.45f * ui, stat1, accent_cyan);
            hb.add_text(px + 14.0f * ui, py + 330.0f * ui, 1.35f * ui, stat2, white);
            hb.add_text(px + 14.0f * ui, py + 354.0f * ui, 1.25f * ui,
                        is_trail ? "F5:STK F6:CLB F7:650 F8:OFFR F9:CIRC"
                                 : "F5:STOCK F6:Y400 F7:GRV F8:CLIMB F9:AERO", dim);
        } else if (st.garage_tab == 1) {
            hb.add_text(px + 14.0f * ui, py + 48.0f * ui, 1.25f * ui,
                        "0-COST HARDWARE TUNING  (NEUTRAL = BIT-EXACT P0)", accent_cyan);

            const float ry0 = py + 82.0f * ui;
            if (st.tuning_row == 0) {
                hb.add_rect(px + 8.0f * ui, ry0 - 5.0f * ui, pw - 16.0f * ui, 26.0f * ui, {0.14f, 0.34f, 0.44f, 0.72f});
            }
            hb.add_text(px + 14.0f * ui, ry0 + 1.0f * ui, 1.55f * ui,
                        (st.tuning_row == 0 ? "> PRESET" : "  PRESET"),
                        st.tuning_row == 0 ? accent_gold : dim);
            hb.add_text(px + 168.0f * ui, ry0 + 1.0f * ui, 1.55f * ui,
                        "< " + to_upper(st.tuning_preset_label) + " >",
                        st.tuning_row == 0 ? white : accent_cyan);

            for (int i = 0; i < 4; ++i) {
                const int row = i + 1;
                const float ry = py + 124.0f * ui + static_cast<float>(i) * 38.0f * ui;
                const bool sel = (st.tuning_row == row);
                if (sel) hb.add_rect(px + 8.0f * ui, ry - 5.0f * ui, pw - 16.0f * ui, 30.0f * ui, {0.14f, 0.34f, 0.44f, 0.72f});
                hb.add_text(px + 14.0f * ui, ry + 2.0f * ui, 1.45f * ui,
                            (sel ? "> " : "  ") + std::string(tuning_param_label(i)),
                            sel ? accent_gold : dim);

                const double v = std::clamp(st.tuning.param(i), -1.0, 1.0);
                const float sx = px + 168.0f * ui;
                const float sw = 188.0f * ui;
                hb.add_rect(sx, ry + 4.0f * ui, sw, 10.0f * ui, bar_bg);
                const float mid_x = sx + sw * 0.5f;
                hb.add_rect(mid_x - 1.0f * ui, ry + 1.0f * ui, 2.0f * ui, 16.0f * ui, dim);
                if (std::abs(v) > 1e-3) {
                    const float bar_w = static_cast<float>(std::abs(v)) * (sw * 0.5f);
                    const float bx = (v >= 0.0) ? mid_x : (mid_x - bar_w);
                    hb.add_rect(bx, ry + 4.0f * ui, bar_w, 10.0f * ui, v >= 0.0 ? accent_gold : accent_cyan);
                }
                char pbuf[24];
                std::snprintf(pbuf, sizeof(pbuf), "%+d%%", static_cast<int>(std::llround(v * 100.0)));
                hb.add_text(sx + sw + 14.0f * ui, ry + 2.0f * ui, 1.4f * ui, pbuf, sel ? white : dim);
            }

            char stat1[64], stat2[64];
            std::snprintf(stat1, sizeof(stat1), "TUNED ROAD %.1f KM/H   SPRINT %.1f KM/H",
                          bt.road_speed * 3.6, bt.sprint_speed * 3.6);
            std::snprintf(stat2, sizeof(stat2), "GRIP %.2f  BRAKE %.2f  STEER %.2f  FORCE %.2f",
                          bt.road_grip, bt.brake_power, bt.steer_scale, bt.force);
            hb.add_rect(px + 12.0f * ui, py + 292.0f * ui, pw - 24.0f * ui, 1.0f * ui, bar_bg);
            hb.add_text(px + 14.0f * ui, py + 306.0f * ui, 1.4f * ui, stat1, accent_green);
            hb.add_text(px + 14.0f * ui, py + 328.0f * ui, 1.35f * ui, stat2, white);
            hb.add_text(px + 14.0f * ui, py + 352.0f * ui, 1.25f * ui,
                        "[/]:TAB  UP/DN:ROW  L/R:ADJ  BKSP/Y:RESET", dim);
        } else {
            hb.add_text(px + 14.0f * ui, py + 48.0f * ui, 1.25f * ui,
                        "ASSETS/AUDIO/*.WAV  (FREEHUB, GATE, PB, GO...)", accent_cyan);

            const char* p_lbl = (st.audio_preview_slot == 0) ? "FREEHUB"
                              : (st.audio_preview_slot == 1) ? "GATE"
                              : (st.audio_preview_slot == 2) ? "PB" : "GO";
            const float r_start = py + 86.0f * ui;
            const float r_step = 38.0f * ui;
            for (int row = 0; row < 5; ++row) {
                const float ry = r_start + static_cast<float>(row) * r_step;
                const bool sel = (st.audio_row == row);
                if (sel) hb.add_rect(px + 8.0f * ui, ry - 5.0f * ui, pw - 16.0f * ui, 28.0f * ui, {0.14f, 0.34f, 0.44f, 0.72f});
                if (row == 0) {
                    hb.add_text(px + 14.0f * ui, ry + 2.0f * ui, 1.5f * ui, sel ? "> VOLUME" : "  VOLUME", sel ? accent_gold : dim);
                    hb.add_bar(px + 168.0f * ui, ry + 4.0f * ui, 180.0f * ui, 10.0f * ui,
                               std::clamp(st.audio_volume, 0.0f, 1.0f), accent_cyan, bar_bg);
                    char vbuf[16];
                    std::snprintf(vbuf, sizeof(vbuf), "%d%%", static_cast<int>(std::llround(st.audio_volume * 100.0f)));
                    hb.add_text(px + 362.0f * ui, ry + 2.0f * ui, 1.5f * ui, vbuf, sel ? white : dim);
                } else if (row == 1) {
                    hb.add_text(px + 14.0f * ui, ry + 2.0f * ui, 1.5f * ui, sel ? "> MUTE" : "  MUTE", sel ? accent_gold : dim);
                    hb.add_text(px + 168.0f * ui, ry + 2.0f * ui, 1.5f * ui,
                                st.muted ? "< MUTED >" : "< ACTIVE >", st.muted ? accent_red : accent_green);
                } else if (row == 2) {
                    hb.add_text(px + 14.0f * ui, ry + 2.0f * ui, 1.5f * ui, sel ? "> PACK" : "  PACK", sel ? accent_gold : dim);
                    const std::string pack_txt = st.audio_use_custom
                        ? ("< CUSTOM (" + std::to_string(st.custom_wav_count) + " WAV) >")
                        : "< DEFAULT PROC >";
                    hb.add_text(px + 168.0f * ui, ry + 2.0f * ui, 1.5f * ui, pack_txt,
                                st.audio_use_custom ? accent_cyan : white);
                } else if (row == 3) {
                    hb.add_text(px + 14.0f * ui, ry + 2.0f * ui, 1.5f * ui, sel ? "> PREVIEW" : "  PREVIEW", sel ? accent_gold : dim);
                    hb.add_text(px + 168.0f * ui, ry + 2.0f * ui, 1.5f * ui,
                                std::string("< ") + p_lbl + " >  ENT:PLAY", sel ? white : dim);
                } else {
                    hb.add_text(px + 14.0f * ui, ry + 2.0f * ui, 1.5f * ui, sel ? "> RELOAD" : "  RELOAD", sel ? accent_gold : dim);
                    hb.add_text(px + 168.0f * ui, ry + 2.0f * ui, 1.5f * ui, "ENTER: RESCAN WAVS", sel ? accent_green : dim);
                }
            }
            hb.add_rect(px + 12.0f * ui, py + 292.0f * ui, pw - 24.0f * ui, 1.0f * ui, bar_bg);
            hb.add_text(px + 14.0f * ui, py + 312.0f * ui, 1.35f * ui,
                        "FREEHUB RATCHET PLAYS WHEN COASTING > 5 KM/H", white);
            hb.add_text(px + 14.0f * ui, py + 352.0f * ui, 1.25f * ui,
                        "[/]:TAB  L/R:ADJ  ENT:ACT  BKSP/Y:DEFAULT", dim);
        }
    }

    // 5. Route Library Overlay (L)
    if (st.routes_open) {
        const float pw = 420.0f * ui;
        const int max_show = 8;
        const int show_count = std::min(max_show, static_cast<int>(st.route_items.size()));
        const float ph = (116.0f + static_cast<float>(std::max(1, show_count)) * 30.0f) * ui;
        const float px = static_cast<float>(width) - pw - 18.0f * ui;
        const float py = 106.0f * ui;
        hb.add_rect(px, py, pw, ph, {0.03f, 0.06f, 0.10f, 0.90f});
        hb.add_rect(px, py, pw, 4.0f * ui, accent_gold);

        hb.add_text(px + 14.0f * ui, py + 14.0f * ui, 2.0f * ui, "ROUTE LIBRARY", white);
        hb.add_text(px + 14.0f * ui, py + 38.0f * ui, 1.25f * ui,
                    to_upper(st.map_label) + "  [" + budget_class_label(st.budget_class) + " / " +
                    (st.is_rain ? "RAIN" : "DAY") + "]", accent_cyan);

        if (st.route_items.empty()) {
            hb.add_text(px + 14.0f * ui, py + 68.0f * ui, 1.4f * ui, "NO ROUTES", dim);
        } else {
            const int total = static_cast<int>(st.route_items.size());
            const int cur = std::clamp(st.route_cursor, 0, total - 1);
            int start_idx = 0;
            if (cur >= max_show) start_idx = cur - max_show + 1;
            for (int r = 0; r < show_count; ++r) {
                const int idx = start_idx + r;
                const auto& item = st.route_items[static_cast<std::size_t>(idx)];
                const float ry = py + 64.0f * ui + static_cast<float>(r) * 30.0f * ui;
                const bool sel = (idx == cur);
                if (sel) hb.add_rect(px + 8.0f * ui, ry - 4.0f * ui, pw - 16.0f * ui, 24.0f * ui, {0.14f, 0.34f, 0.44f, 0.78f});
                const std::string label = (sel ? "> " : "  ") + std::string(item.builtin ? "* " : "  ") +
                                          to_upper(item.name);
                hb.add_text(px + 12.0f * ui, ry + 2.0f * ui, 1.4f * ui, label, sel ? accent_gold : white);

                const std::string gtxt = std::to_string(item.gates) + "G";
                hb.add_text(px + 258.0f * ui, ry + 2.0f * ui, 1.35f * ui, gtxt, dim);

                const std::string pbtxt = item.pb_ms.has_value() ? format_race_time(*item.pb_ms) : "--:--.---";
                hb.add_text(px + pw - hb.measure_text(1.4f * ui, pbtxt) - 14.0f * ui, ry + 2.0f * ui, 1.4f * ui,
                            pbtxt, item.pb_ms.has_value() ? accent_green : dim);
            }
        }
        hb.add_rect(px + 12.0f * ui, py + ph - 36.0f * ui, pw - 24.0f * ui, 1.0f * ui, bar_bg);
        hb.add_text(px + 14.0f * ui, py + ph - 24.0f * ui, 1.2f * ui,
                    "UP/DN:SEL  ENTER:RACE  DEL:DEL  L/ESC:CLOSE", dim);
    }

    // 6. Map Selector Overlay (N)
    if (st.maps_open) {
        const float pw = 340.0f * ui;
        const int show_count = std::max(1, static_cast<int>(st.map_items.size()));
        const float ph = (112.0f + static_cast<float>(show_count) * 30.0f) * ui;
        const float px = static_cast<float>(width) - pw - 18.0f * ui;
        const float py = 106.0f * ui;
        hb.add_rect(px, py, pw, ph, {0.03f, 0.06f, 0.10f, 0.91f});
        hb.add_rect(px, py, pw, 4.0f * ui, accent_cyan);

        hb.add_text(px + 14.0f * ui, py + 14.0f * ui, 2.0f * ui, "MAP SELECT", white);
        hb.add_text(px + 14.0f * ui, py + 38.0f * ui, 1.25f * ui,
                    "ACTIVE: " + to_upper(st.map_label), accent_green);

        const int total = static_cast<int>(st.map_items.size());
        const int cur = (total > 0) ? std::clamp(st.map_cursor, 0, total - 1) : 0;
        for (int i = 0; i < total; ++i) {
            const auto& item = st.map_items[static_cast<std::size_t>(i)];
            const float ry = py + 62.0f * ui + static_cast<float>(i) * 30.0f * ui;
            const bool sel = (i == cur);
            if (sel) hb.add_rect(px + 8.0f * ui, ry - 4.0f * ui, pw - 16.0f * ui, 24.0f * ui, {0.14f, 0.34f, 0.44f, 0.78f});
            const std::string label = (sel ? "> " : "  ") +
                                      std::string("[") + std::to_string(item.key_num) + "] " +
                                      (item.active ? "* " : "  ") +
                                      to_upper(item.label);
            const HudColor col = item.active ? accent_green : (sel ? accent_gold : white);
            hb.add_text(px + 12.0f * ui, ry + 2.0f * ui, 1.45f * ui, label, col);
        }
        hb.add_rect(px + 12.0f * ui, py + ph - 36.0f * ui, pw - 24.0f * ui, 1.0f * ui, bar_bg);
        hb.add_text(px + 14.0f * ui, py + ph - 24.0f * ui, 1.15f * ui,
                    "UP/DN:SEL ENT:GO 1-8:QUICK N/ESC:CLOSE", dim);
    }

    return std::vector<HudVertex>(hb.vertices().begin(), hb.vertices().end());
}

} // namespace forzero
