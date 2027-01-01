#include "render/hud_canvas.hpp"

#include "app/section_editor.hpp"
#include "race/section_comparison.hpp"
#include "race/activities.hpp"
#include "world/roadside.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>

namespace forzero::hud {
namespace {
using std::string;
using std::to_string;

// North-up view. Clip each road to the map rectangle, including segments with both ends outside.
void minimap(Canvas& c, const HudState& s, float x, float y, float size) {
    const float cx = x + size * .5f, cy = y + size * .5f, r = size * .5f - 7;
    const bool small = TouchDashboard::shown(s);
    const bool racing = s.race.phase != TrialPhase::FreeRide || s.practice.phase != PracticePhase::Off;
    if (small) c.box(x, y, size, size, {.02f, .043f, .064f, .72f}, 12);
    else dial_panel(c, x, y, size, size);
    const float ratio = r / 110;
    const double rotation = s.ride.world ? s.ride.world->preview_rotation() : 0;
    const double ca=std::cos(rotation), sa=std::sin(rotation);
    auto px = [&](double u,double v) { return cx + float(ca*(u-s.ride.position.x)+sa*(v-s.ride.position.z))*ratio; };
    auto py = [&](double u,double v) { return cy + float(ca*(v-s.ride.position.z)-sa*(u-s.ride.position.x))*ratio; };
    auto segment = [&](double x1, double z1, double x2, double z2, Color tint, float thickness) {
        chart_line(c, px(x1,z1), py(x1,z1), px(x2,z2), py(x2,z2), cx, cy, r, r, thickness, tint);
    };
    if (s.ride.world)
        for (auto seg : s.ride.world->nearby_roads(s.ride.position.x, s.ride.position.z, 110))
            segment(seg.x, seg.z, seg.end_x, seg.end_z, {.54f, .66f, .78f, 1}, 3);
    if (s.race.route_preview) {
        const auto& points = s.race.route_preview->preview;
        for (std::size_t i = 1; i < points.size(); ++i) {
            const auto& a = points[i - 1];
            const auto& b = points[i];
            segment(a.x, a.z, b.x, b.z, ice, 4);
        }
    }
    if (s.race.gates)
        for (std::size_t i = s.race.gates->size(); i-- > 0;) {
            // Draw the current gate last when a loop shares its start and finish.
            if (s.race.phase != TrialPhase::Workshop && int(i) < s.race.gate_index) continue;
            const auto& p = (*s.race.gates)[i].pos;
            if (std::abs(px(p.x,p.z) - cx) < r && std::abs(py(p.x,p.z) - cy) < r) {
                const bool current = int(i) == s.race.gate_index;
                if (current && s.race.gate_miss!=GateMiss::None) {
                    // Offset the chevrons from the gate dot and rider marker.
                    const auto& f=(*s.race.gates)[i].forward;
                    const float dx=float(ca*f.x+sa*f.z),dy=float(ca*f.z-sa*f.x);
                    for (float offset:{-20.f,20.f}) {
                        const float a=px(p.x,p.z)+offset*dx,b=py(p.x,p.z)+offset*dy;
                        if (std::abs(a-cx)>r-7 || std::abs(b-cy)>r-7) continue;
                        for (float line:{6.f,3.f}) for (float side:{-5.f,5.f})
                            c.stroke(a-3*dx+side*dy,b-3*dy-side*dx,a+3*dx,b+3*dy,line,line>3?ink:accent);
                    }
                }
                c.disc(px(p.x,p.z), py(p.x,p.z), current ? 6.f : 4.f, ink);
                c.disc(px(p.x,p.z), py(p.x,p.z), current ? 4.5f : 3.f, current ? accent : ice);
            }
        }
    if (s.events.guide_path)
        for (std::size_t i = 1; i < s.events.guide_path->size(); ++i) {
            const auto& a = (*s.events.guide_path)[i - 1];
            const auto& b = (*s.events.guide_path)[i];
            segment(a.x, a.z, b.x, b.z, ink, 7);
            segment(a.x, a.z, b.x, b.z, ice, 4);
        }
    if (s.events.navigation && s.events.marker && (!s.events.guide_path || s.events.guide_path->empty())) {
        // A dotted bearing is distinct from a navigable road route.
        const float dx = px(s.events.marker->x,s.events.marker->z) - cx, dy = py(s.events.marker->x,s.events.marker->z) - cy;
        const float len = std::hypot(dx, dy);
        for (float d = 14; d < std::min(len, r - 4); d += 8)
            c.disc(cx + dx * d / len, cy + dy * d / len, 2, ice);
    }
    // Labels must composite after every polyline, especially when a route skirts the frame.
    if (s.ride.world && !(small && racing)) {
        const auto sites = roadside_landmarks(s.ride.world->campus(), s.ride.world->map_revision());
        for (const auto& site : sites) {
            const auto u = px(site.x,site.z), v = py(site.x,site.z);
            if (std::abs(u - cx) > r - 4 || std::abs(v - cy) > r - 4) continue;
            c.disc(u, v, 4, ink);
            c.disc(u, v, 2.7f, {1, .81f, .35f, 1});
        }
        draw_city_minimap(c, s, cx, cy, r, ratio);
        if (const auto* site = nearest_roadside_landmark(sites, s.ride.position.x, s.ride.position.z)) {
            const float span = std::min(size - 10, c.measure(site->name, 13, Face::Bold) + 20);
            c.box(cx - span / 2, y + size - 26, span, 22, ink, 6);
            c.text(cx, y + size - 10, 13, site->name, white, Face::Bold, .5f, span - 10);
        }
    }
    const auto mark = [&](Vec3 p, float radius, Color col) {
        const float u = px(p.x,p.z) - cx, v = py(p.x,p.z) - cy;
        const float scale = std::max(1.f, std::max(std::abs(u), std::abs(v)) / (r - radius));
        c.disc(cx + u / scale, cy + v / scale, radius, col);
    };
    for (auto p : s.events.peer_points) mark(p, 4, warning);
    if (s.events.marker) {
        if (s.events.active && s.events.active->chase()) {
            if (auto ping = s.events.active->ping()) {
                const float age = float(ping->age_ms / 4200.);
                mark(*s.events.marker, 8 + age * 13, {1, .596f, .322f, .5f * (1 - age)});
            }
        }
        if (s.events.navigation) {
            mark(*s.events.marker, 8, ink);
            mark(*s.events.marker, 6, ice);
            mark(*s.events.marker, 3, accent);
        } else {
            mark(*s.events.marker, 6, warning);
        }
    }
    auto tip = [&](float a, float b, Color col) {
        if (small) {
            a *= .73f;
            b *= .73f;
        }
        float dx = float(std::cos(s.ride.heading-rotation)), dy = float(std::sin(s.ride.heading-rotation));
        return c.point(cx + dx * a - dy * b, cy + dy * a + dx * b, col);
    };
    for (float k : {1.54f, 1.29f, 1.f}) {
        auto color = k > 1.4f ? ink : k > 1.f ? white : accent;
        c.quad(tip(12 * k, 0, color), tip(-9 * k, 8 * k, color), tip(-5 * k, 0, color), tip(-9 * k, -8 * k, color));
    }
    if (!small || !racing) {
        c.disc(x + 15, y + 15, 10, ink);
        c.text(x + 15, y + 20, 13, "N", ice, Face::Bold, .5f);
    }
    c.hit(Action::CityMapOpen, 0, x, y, size, size);
}

void touch_controls(Canvas& c, const HudState& s, bool moto) {
    const TouchLayout layout(c.w, c.h, s.input.touch_swapped, s.input.touch_joystick, s.input.sizes);
    constexpr Color brake{1, .43f, .37f, 1};
    // The large rectangles in TouchLayout still own every contact, including
    // a thumb sliding between pedals. Paint only the centre of each target.
    auto pad = [&](TouchRect r, bool down, Color tone, bool gas) {
        const float w = std::min(r.w * .78f, r.h * .83f), h = w * .94f;
        const float x = r.cx() - w / 2, y = r.cy() - h / 2, radius = w * .18f;
        const Color rim = down ? tone : gas ? Color{1, .68f, .42f, .49f} : Color{.92f, .96f, .99f, .21f};
        const Color base = down ? Color{tone.r, tone.g, tone.b, .84f}
                                : gas ? Color{.40f, .135f, .038f, .43f} : Color{.014f, .037f, .061f, .48f};
        c.box(x, y, w, h, rim, radius);
        c.gradient(x + 1.4f, y + 1.4f, w - 2.8f, h - 2.8f, base, blend_tint(base, key_ink, down ? 0.f : .22f),
                   radius - 1.4f);
        return h;
    };
    auto pedal = [&](TouchRect r, bool held, Color tone, std::string_view label, bool gas) {
        const float d = pad(r, held, tone, gas), x = r.cx(), y = r.cy();
        const Color text = held ? key_ink : white;
        const Color indicator = held ? key_ink : gas ? Color{1, .81f, .56f, 1} : Color{1, .58f, .50f, 1};
        if (d >= 46) {
            for (int j = 0; j < 2; ++j) {
                float v = y - d * (.24f - j * .10f);
                if (gas) {
                    c.stroke(x - d * .12f, v + 5, x, v, 2.6f, indicator);
                    c.stroke(x, v, x + d * .12f, v + 5, 2.6f, indicator);
                } else {
                    c.box(x - d * .13f, v, d * .26f, 2.8f, indicator, 1.4f);
                }
            }
        }
        const float size = std::min(20.f, d * .29f);
        c.text(x, y + (d >= 46 ? size * .86f : size * .36f), size, label, text, Face::Bold, .5f, d * .78f);
    };
    const auto& skill = layout.skill;
    const bool boosting = s.ride.boost_available && (s.input.touch_sprint || s.ride.sprinting);
    const auto tone = !s.ride.boost_available ? dim : s.ride.boost_locked ? warning : ice;
    const float sw = skill.w * .78f, sh = std::min(skill.h * .76f, sw * .61f);
    c.box(skill.cx() - sw / 2, skill.cy() - sh / 2, sw, sh, boosting ? tone : Color{.021f, .073f, .097f, .65f},
          sh * .25f);
    c.text(skill.cx(), skill.cy() + sh * .15f, std::min(19.f, sh * .43f),
           !s.ride.boost_available ? "未装" : moto ? "增压" : "冲刺",
           boosting ? key_ink : tone, Face::Bold, .5f, sw - 6);
    if (!s.input.touch_joystick) {
        pedal(layout.gas, s.input.touch_gas, accent, "加速", true);
        pedal(layout.brake, s.input.touch_brake, brake, "刹车", false);
        auto arrow = [&](TouchRect r, int sign) {
            const float amount = std::clamp(float(s.input.stick_x) * sign, 0.f, 1.f);
            const float d = pad(r, amount > 0, accent, false);
            const auto col = amount > 0 ? key_ink : white;
            const float x = r.cx(), y = r.cy(), dx = d * .125f * sign, dy = d * .18f;
            const float weight = std::clamp(d * .065f, 2.25f, 5.f);
            c.stroke(x - dx * .8f, y - dy, x + dx * .8f, y, weight, col);
            c.stroke(x + dx * .8f, y, x - dx * .8f, y + dy, weight, col);
            if (amount > 0) {
                const float span = d * .48f, fill = span * amount;
                c.box(x - span * .5f, y + d * .31f, span, 3, {.06f, .09f, .1f, .27f}, 1.5f);
                c.box(sign < 0 ? x + span * .5f - fill : x - span * .5f, y + d * .31f, fill, 3, col, 1.5f);
            }
        };
        arrow(layout.left, -1);
        arrow(layout.right, 1);
        return;
    }
    // Clamp only the visual indicator. Both axes can still reach full travel together.
    const float cx = layout.stick.cx(), cy = layout.stick.cy();
    const auto color = s.input.stick_y < 0 ? brake : ice;
    const float d = layout.stick.w, scale = d / 124;
    c.disc(cx, cy, d * .46f, {.021f, .047f, .071f, s.input.touching_stick ? .58f : .43f});
    c.stroke(cx - 49 * scale, cy, cx + 49 * scale, cy, 1, hair);
    c.stroke(cx, cy - 49 * scale, cx, cy + 49 * scale, 1, hair);
    for (float side : {-1.f, 1.f}) c.chevron(cx + 48 * scale * side, cy, side, dim);
    const auto radius = std::max(1., std::hypot(s.input.stick_x, s.input.stick_y));
    const float tx = cx + float(43 * scale * s.input.stick_x / radius),
                ty = cy - float(43 * scale * s.input.stick_y / radius);
    if (s.input.touching_stick) c.stroke(cx, cy, tx, ty, 5, color);
    else {
        const float font = std::clamp(14 * scale, 10.f, 20.f);
        c.text(cx, cy - 32 * scale, font, "加速", ice, Face::Bold, .5f);
        c.text(cx, cy + 42 * scale, font, "刹车", white, Face::Bold, .5f);
    }
    const float knob = std::clamp(13 * scale, 8.f, 24.f);
    c.disc(tx, ty, knob + 4, hair);
    c.disc(tx, ty, knob, s.input.touching_stick ? color : white);
}

struct Shifter {
    string label;
    bool down, up;
};

std::optional<Shifter> ride_shifter(const HudState& s) {
    if (!s.ride.can_shift || !s.garage.tuning.assembly) return {};
    if (s.ride.vehicle == VehicleId::Trail) return Shifter{fmt("M%d", s.ride.gear + 1), s.ride.gear > 0, s.ride.gear < 4};
    const auto m = resolve_assembly(*s.garage.tuning.assembly);
    if (!m.chain || m.cogs.size() < 2) return {};
    return Shifter{fmt("%d 齿", m.cog), m.cog != m.cogs.back(), m.cog != m.cogs.front()};
}

void tachometer(Canvas& c, const HudState& s, float x, float y, float w, float u) {
    if (s.ride.vehicle != VehicleId::Trail) return;
    const float fill = float(clamp((s.ride.rpm - TrailDrive::idle_rpm) / (TrailDrive::redline_rpm - TrailDrive::idle_rpm),
                                   0, 1));
    c.box(x, y, w, 3 * u, hair, u);
    c.box(x, y, w * fill, 3 * u, fill >= .94f ? warning : ice, u);
}

// The map, camera and bell stay directly tappable. In the automatic view
// the road takes priority over the route title and static setup information.
void touch_dashboard(Canvas& c, const HudState& s) {
    const TouchDashboard f(c, s);
    const float pad = f.pad, gap = f.gap, row = f.row, u = f.u;
    const float mapX = c.w - pad - f.map_size;
    const float x = pad + row + gap, end = f.wide ? mapX - gap : pad + f.span;
    const float cam = end - row, bell = cam - gap - row;
    const bool moto = s.ride.vehicle == VehicleId::Trail;
    const Color surface{.021f, .05f, .076f, .79f};
    auto tool = [&](float a, Action action) {
        const float cx = a + row * .5f, cy = pad + row * .5f;
        c.disc(cx, cy, 19 * u, surface);
        auto line = [&](float i, float j, float k, float m, Color col = white) {
            c.stroke(cx + i * u, cy + j * u, cx + k * u, cy + m * u, 2 * u, col);
        };
        if (action == Action::Menu) {
            for (int t : {-6, 0, 6}) line(-9, float(t), t > 0 ? 4.f : 9.f, float(t), t < 0 ? accent : white);
        } else if (action == Action::Bell) {
            line(-10, 6, 10, 6);
            for (float sign : {-1.f, 1.f}) {
                line(sign * 9, 6, sign * 7, 2);
                line(sign * 7, 2, sign * 6, -5);
                line(sign * 6, -5, sign * 3, -8);
            }
            line(-3, -8, 3, -8);
            line(0, -8, 0, -11);
            c.disc(cx, cy + 9 * u, 2 * u, accent);
        } else {
            line(-10, -5, -5, -5);
            line(-5, -5, -3, -8);
            line(-3, -8, 3, -8);
            line(3, -8, 5, -5);
            line(5, -5, 10, -5);
            for (float sign : {-1.f, 1.f}) line(sign * 10, -6, sign * 10, 8);
            line(-11, 8, 11, 8);
            c.disc(cx, cy + u, 4.75f * u, white);
            c.disc(cx, cy + u, 2.9f * u, dial_base);
        }
        c.hit(action, 0, a, pad, row, row);
    };
    tool(pad, Action::Menu);
    tool(bell, Action::Bell);
    tool(cam, Action::Camera);
    minimap(c, s, mapX, pad, f.map_size);
    const float w = f.wide ? 164 * u : bell - gap - x;
    const float left = x + 11 * u, right = x + w - 11 * u;
    c.box(x, pad, w, row, surface, 10 * u);
    const float energy = s.ride.boost_available ? std::clamp(float(s.ride.energy01), 0.f, 1.f) : 0.f;
    const bool minimal = s.menu.detail == 1;
    const bool gear = moto && !minimal;
    const float dial = right - left - 36 * u;
    c.text(left, pad + 30 * u, 31 * u, fmt(minimal ? "%.0f" : "%.1f", std::abs(s.ride.speed_kmh)), white, Face::Sport, 0,
           dial);
    if (s.ride.sidewalk_load)
        c.text(right, pad + (gear ? 15 : 28) * u, 11 * u, "人行道", warning, Face::Bold, 1, 34 * u);
    else
        c.text(right, pad + (gear ? 15 : 28) * u, (gear ? 11 : 13) * u, "km/h", dim, Face::Bold, 1, 34 * u);
    if (gear)
        c.text(right, pad + 30 * u, 14 * u, s.ride.drive_available ? fmt("%d 挡", s.ride.gear + 1) : "滑行", white,
               Face::Bold, 1, 34 * u);
    c.box(left, pad + 35 * u, right - left, 3 * u, hair, u * 1.5f);
    c.box(left, pad + 35 * u, (right - left) * energy, 3 * u,
          s.ride.boost_locked ? warning : s.ride.sprinting ? accent : ice, u * 1.5f);
    c.hit(Action::Detail, 0, x, pad, w, row);
    if (const auto shift = ride_shifter(s)) {
        const float y = f.tools_y;
        const float a = pad + row + gap;
        c.box(a, y, 153 * u, row, surface, 9);
        tachometer(c, s, a + 51 * u, y + row - 8 * u, 51 * u, u);
        c.text(a + 76.5f * u, y + 27 * u, 15 * u, shift->label, white, Face::Bold, .5f, 56 * u);
        for (int i = 0; i < 2; ++i) {
            const bool enabled = i ? shift->up : shift->down;
            const float b = a + i * 109 * u;
            c.text(b + 22 * u, y + 29 * u, 24 * u, i ? "+" : "−", enabled ? ice : dim, Face::Bold, .5f);
            if (enabled) c.hit(Action::ShiftCog, i + 1, b, y, row, row);
        }
    }
}

void touch_timer(Canvas& c, const HudState& s) {
    const TouchDashboard f(c, s);
    const float x = f.timer_x, y = f.timer_y, w = f.timer_w, h = f.row, u = f.u;
    const bool practice = s.practice.phase != PracticePhase::Off;
    const bool buttons = practice && s.practice.is_section;
    const bool lead = s.practice.phase == PracticePhase::LeadInReplay;
    const float clock_w = w - (buttons ? 108 * u : 0);
    const Color surface{.021f, .05f, .076f, .82f};
    c.box(x, y, clock_w, h, surface, 10 * u);
    if (!practice && s.race.phase == TrialPhase::Workshop) {
        c.text(x + w / 2, y + 28 * u, 16 * u, fmt("%d 道门    放置与保存  ›",s.race.workshop_gate_count),ice,
               Face::Bold,.5f,w-14*u);
        c.hit(Action::Menu,0,x,y,w,h);
        return;
    }
    if (!practice && s.race.phase == TrialPhase::Countdown) {
        c.text(x + w / 2, y + 29 * u, 20 * u, fmt("%d 秒后出发", std::max(1, (s.race.countdown_ticks + 119) / 120)),
               warning, Face::Bold, .5f);
        return;
    }
    if (buttons) {
        for (int i = 0; i < 2; ++i) {
            const float a = x + w - (102 - i * 54) * u;
            c.box(a, y, 48 * u, h, surface, 9 * u);
            c.text(a + 24 * u, y + 28 * u, 15 * u, i ? "结束" : "重试", i ? white : ice, Face::Bold, .5f);
            c.hit(i ? Action::Leave : Action::Retry, 0, a, y, 48 * u, h);
        }
    }
    const float left = x + 10 * u, right = x + clock_w - 10 * u;
    if (lead) {
        c.text(left, y + 29 * u, 19 * u, fmt("%.1f 秒后接管", s.practice.lead_in_sec), warning, Face::Bold, 0,
               right - left);
        return;
    }
    const auto clock = format_race_time(practice ? s.practice.elapsed_ms : s.race.elapsed_ms);
    const float width = std::min(127 * u, (right - left) * (buttons ? .66f : .49f));
    c.text(left, y + 30 * u, 25 * u, clock, white, Face::Sport, 0, width);
    const float gap = right - left - width - 6 * u;
    if (practice) {
        c.text(right, y + 28 * u, 16 * u, fmt("%.0f m", s.practice.section_distance), ice, Face::Bold, 1, gap);
        return;
    }
    const int gate = s.race.gate_index - s.race.first_timed_gate + 1;
    const auto step = s.race.gate_total ? fmt("%d/%d 门", std::min(gate, s.race.gate_total), s.race.gate_total) : string{};
    string target;
    if (s.race.route_preview && std::size_t(s.race.gate_index) < s.race.route_preview->gates.size()) {
        const auto& p = s.race.route_preview->gates[s.race.gate_index].pos;
        target = fmt("%.0f m", std::hypot(p.x - s.ride.position.x, p.z - s.ride.position.z));
    }
    const float next_w = std::min(gap * .45f, c.measure(target, 17 * u, Face::Bold));
    auto info = step;
    if (s.events.team) info = fmt("第 %d 名  ", s.events.team_rank) + step;
    if (s.journey.online_race && !s.race.gate_total) info = s.journey.room_status;
    const bool challenge=!s.race.speed_status.empty();
    const bool delta = !challenge && s.race.last_split_delta_ms && s.menu.detail == 0;
    if (s.events.burst > 0) info = fmt("加速 %.1f 秒", s.events.burst);
    else if (s.events.wake > 0) info = s.events.wake >= 1 ? "侧切加速" : fmt("尾流 %.0f%%", s.events.wake * 100);
    const float infoEnd = right - next_w - (target.empty() ? 0 : 8 * u);
    const float infoWidth = std::max(0.f, infoEnd - left - width - 6 * u);
    c.text(infoEnd, y + (delta || challenge ? 16 : 28) * u, (delta || challenge ? 13 : 15) * u, info, white, Face::Bold, 1, infoWidth);
    if(challenge) c.text(infoEnd,y+32*u,13*u,s.race.speed_status,s.race.speed_failed?warning:ice,Face::Bold,1,infoWidth);
    if (delta)
        c.text(infoEnd, y + 31 * u, 14 * u, format_delta_time(*s.race.last_split_delta_ms),
               *s.race.last_split_delta_ms > 0 ? warning : ice, Face::Bold, 1, infoWidth);
    c.text(right, y + 28 * u, 17 * u, target, ice, Face::Bold, 1, next_w);
    if (s.race.gate_total > 0) {
        const float progress = std::clamp(float(gate - 1) / s.race.gate_total, 0.f, 1.f);
        c.box(left, y + 36 * u, right - left, 2 * u, hair, u);
        c.box(left, y + 36 * u, std::max(4 * u, (right - left) * progress), 2 * u, accent, u);
    }
}

void section_button(Canvas& c, Action a, int index, float x, float y, float w, const string& label, bool primary,
                    std::string_view shortcut = {}) {
    c.gradient(x, y, w, 46, primary ? blend_tint(accent, white, .13f) : Color{.17f, .224f, .255f, 1},
               primary ? accent : Color{.105f, .154f, .194f, 1}, 9);
    c.stroke(x + 9, y + .5f, x + w - 9, y + .5f, 1, hair);
    const float extra=shortcut.empty()?0.f:std::max(25.f,c.measure(shortcut,13,Face::Bold)+14)+6;
    const bool show=extra>0 && w>=extra+12+c.measure(label,14,Face::Bold);
    const float room=w-(show?extra:0);
    c.text(x + room / 2, y + 29, 16, label, primary ? key_ink : white, Face::Bold, .5f, room - 12);
    if(show) keycap(c,x+w-6,y+23,shortcut);
    c.hit(a, index, x, y, w, 46);
}
} // namespace

// Render the same pedal and steering controls inside a non-interactive
// preview. Only the lower strip of the screen contains the touch controls.
void draw_touch_sample(Canvas& c,const HudState& s,float x,float y,float w,float h) {
    Canvas sample(390,620,nullptr,c.verts);
    const auto first=c.verts.size();
    const TouchLayout layout(sample.w,sample.h,s.input.touch_swapped,s.input.touch_joystick,s.input.sizes);
    const float top=std::min(layout.skill.y,s.input.touch_joystick?layout.stick.y:layout.gas.y);
    const float scale=std::min(w/sample.w,h/(sample.h-top));
    touch_controls(sample,s,s.ride.vehicle==VehicleId::Trail);
    for(auto i=first;i<c.verts.size();++i) {
        auto& v=c.verts[i];
        v.x=(2*x+w+v.x*sample.w*scale)/c.w-1;
        v.y=1-(2*(y+h)-(v.y+1)*sample.h*scale)/c.h;
    }
}

void draw_performance_hud(Canvas& c, const HudState& s) {
    const bool dev = s.menu.graphics.developer;
    if (!dev && !s.menu.graphics.show_fps) return;
    const TouchDashboard f(c, s);
    const RideFrame ride(c, s);
    const bool touch = TouchDashboard::shown(s);
    const float x = touch ? f.pad : ride.pad;
    const float w = dev ? std::min(256.f, c.w - 2 * x) : 78.f;
    float y = ride.pad + 52;
    if (touch) {
        const bool spare = !s.ride.can_shift && !s.events.navigation && !s.events.active &&
                           s.race.phase == TrialPhase::FreeRide && s.practice.phase == PracticePhase::Off;
        if (!dev && spare) {
            const float left = f.pad + f.row + f.gap;
            c.box(left, f.tools_y, w, 27, ink, 7);
            c.text(left + w / 2, f.tools_y + 19, 14, fmt("%d FPS", s.menu.frame_rate), ice, Face::Bold, .5f);
            return;
        }
        y = f.wide ? f.pad + f.map_size + f.gap : f.notice_y;
        if(!f.wide && s.menu.show_badge) y+=64;
        else if (!f.wide && (s.ride.first_ride || !s.ride.toast_text.empty() || !s.journey.story_hint.empty() ||
                        !s.journey.venue_prompt.empty() || s.events.navigation || s.events.active))
            y += 50;
    } else if (ride.top) {
        y = ride.dial_y + 192;
    }
    c.box(x, y, w, dev ? 84.f : 27.f, {.018f, .04f, .057f, .84f}, 7);
    c.text(x + 10, y + 19, 14, fmt("%d FPS", s.menu.frame_rate), ice, Face::Bold);
    if (!dev) return;
    c.text(x + w - 10, y + 19, 13, fmt("%.1f ms   %d MiB", s.menu.frame_ms, s.menu.resident_mib), white, Face::Bold, 1,
           w - 87);
    c.text(x + 10, y + 39, 13,
           fmt("%s   %d × %d   %d%%", graphics_labels[int(s.menu.actual_graphics.quality)],
               s.menu.world_width, s.menu.world_height, s.menu.actual_graphics.scale),
           white, Face::Body, 0, w - 20);
    c.text(x + 10, y + 57, 12,
           fmt("主场景   %d 次绘制   %.1fk 三角形", s.menu.main_draws, s.menu.main_triangles / 1000.), white,
           Face::Body, 0, w - 20);
    c.text(x + 10, y + 75, 12, s.menu.gpu_label, dim, Face::Body, 0, w - 20);
}

void draw_instruments(Canvas& c, const HudState& s) {
    if (s.input.touch_ui) touch_controls(c, s, s.ride.vehicle == VehicleId::Trail);
    if (TouchDashboard::shown(s)) {
        touch_dashboard(c, s);
        return;
    }
    const RideFrame f(c, s);
    const bool moto = s.ride.vehicle == VehicleId::Trail;
    const bool short_view = f.stacked && c.h < 740;
    const bool load = s.menu.detail == 2 && s.ride.has_front_load;
    const float pad = f.pad, w = f.dial_w, size = f.map_size;
    const float meter = short_view ? 48.f : f.compact ? 60.f : 72.f;
    const float row = short_view ? 16.f : f.compact ? 21.f : 23.f;
    const float h = meter + (s.menu.detail == 1 ? 17.f : 2 * row + 16.f) + (load ? row + 10.f : 0.f);
    const float y = f.top ? f.dial_y : c.h - pad - h;
    const float inset = f.compact ? 12.f : 16.f, left = pad + inset, right = pad + w - inset;
    minimap(c, s, c.w - size - pad, f.top ? f.dial_y : c.h - pad - size, size);

    dial_panel(c, pad, y, w, h);
    c.text(left - 2, y + meter - 10, meter * .91f, fmt("%.1f", std::abs(s.ride.speed_kmh)), white, Face::Sport, 0,
           right - left - 47);
    if (s.ride.sidewalk_load) c.text(right,y+meter-32,14,"人行道",warning,Face::Bold,1,44);
    else for (int i = 0; i < 3; ++i) {
        const float x = right - 27 + i * 9.f;
        c.stroke(x, y + meter - 33, x + 5, y + meter - 43, 5, i == 2 ? accent : blend_tint(dial_top, accent, .28f + i * .24f));
    }
    c.text(right, y + meter - 11, 15, "km/h", dim, Face::Bold, 1);
    const float amount = s.ride.boost_available ? std::clamp(float(s.ride.energy01), 0.f, 1.f) : 0.f;
    const Color energy = s.ride.boost_locked ? warning : s.ride.sprinting ? accent : ice;
    c.box(left, y + meter, right - left, 5, hair, 2.5f);
    c.box(left, y + meter, (right - left) * amount, 5, energy, 2.5f);
    for (int k = 1; k < 5; ++k) c.rect(left + (right - left) * k * .2f - 1, y + meter, 2, 5, dial_base);
    if (s.menu.detail != 1) {
        const float line = y + meter + row + 5;
        const float half = (right - left) * .5f;
        const string status = moto ? (s.ride.drive_available ? fmt("%d 挡  %.0f rpm", s.ride.gear + 1, s.ride.rpm) : "无动力滑行")
                                   : fmt("耐力 %.0f%%", amount * 100);
        c.text(left, line, 15, status, white, Face::Bold, 0, half + 3);
        c.text(right, line, 14,
               s.ride.boost_locked ? "冷却" : s.ride.skill_active ? s.ride.skill_label : fmt("坡度 %+.1f%%", 100 * s.ride.grade),
               s.ride.boost_locked ? warning : ice, Face::Bold, 1, half - 6);
        c.text(left, line + row, 13, mode_text(s) + "模式", dim, Face::Body, 0, half - 8);
        c.text(right, line + row, 13, fmt("抓地负载 %.0f%%", s.ride.grip_load * 100), s.ride.grip_load > 1 ? warning : dim,
               Face::Body, 1, half + 6);
        if (load) {
            const float axle = line + row + 10;
            c.box(left, axle, right - left, 3, ice, 1.5f);
            c.box(left, axle, (right - left) * float(clamp(1 - s.ride.front_load, 0., 1.)), 3, accent, 1.5f);
            c.text(left, axle + row, 13, fmt("后轮 %.0f%%", 100 * (1 - s.ride.front_load)), white);
            c.text(right, axle + row, 13, fmt("前轮 %.0f%%", 100 * s.ride.front_load), white, Face::Body, 1);
        }
    }
    c.hit(Action::Detail, 0, pad, y, w, h);
    if (const auto shift = ride_shifter(s)) {
        // Keep the shifter opposite the taller input (the stick or the two-pedal stack).
        const bool flip = short_view && s.input.touch_ui && !s.events.navigation && !s.events.active &&
                          (s.input.touch_swapped != s.input.touch_joystick);
        const float x = flip ? c.w - pad - w : pad;
        const float yy = flip ? f.dial_y + std::max(size, h) + 5 : f.top ? y + h + 5 : y - 51;
        const float key = (w - 68) / 2;
        dial_panel(c, x, yy, w, 46, 9);
        tachometer(c, s, x + w * .5f - 25, yy + 36, 50, 1);
        c.text(x + w * .5f, yy + 29, 15, shift->label, ice, Face::Bold, .5f, 62);
        for (int i = 0; i < 2; ++i) {
            const bool enabled = i ? shift->up : shift->down;
            garage_button(c, i + 1, i ? x + w - key : x, yy, key, 46, i ? "加挡" : "减挡",
                          enabled ? garage_selected : ink, enabled ? Action::ShiftCog : Action::None);
        }
    }

    // Hotkeys only appear for the active input method, including remapped keys.
    const bool keys = !s.input.touch_ui && !s.input.controller;
    auto key = [&](float end, const char* name) {
        c.box(end - 24, pad + 10, 24, 24, hair, 5);
        c.text(end - 12, pad + 27, 14, s.shortcut(name), white, Face::Bold, .5f, 21);
    };
    dial_panel(c, pad, pad, 100, 44, 9);
    for (int i = 0; i < 3; ++i) c.stroke(pad + 16, pad + 15 + i * 7, pad + (i == 2 ? 29.f : 36.f), pad + 15 + i * 7, 2.6f, accent);
    c.text(pad + 48, pad + 28, 16, "菜单", white, Face::Bold);
    c.hit(Action::Menu, 0, pad, pad, 100, 44);
    if (!f.small) {
        const float x = pad + 108;
        dial_panel(c, x, pad, 188, 44, 9);
        icon(c, Action::CityMapOpen, x + 22, pad + 22, ice, .88f);
        c.text(x + 41, pad + 28, 16, s.ride.map_label, white, Face::Bold, 0, keys ? 108.f : 133.f);
        if (keys) key(x + 179, "M");
        c.hit(Action::CityMapOpen, -1, x, pad, 188, 44);
    }
    const float end = c.w - pad;
    dial_panel(c, end - 114, pad, 114, 44, 9);
    c.text(end - (keys ? 72 : 57), pad + 28, 15, s.ride.camera_label.empty() ? "第三人称" : s.ride.camera_label, white,
           Face::Bold, .5f, keys ? 73.f : 100.f);
    if (keys) key(end - 9, "V");
    c.hit(Action::Camera, 0, end - 114, pad, 114, 44);
    if (s.input.touch_ui) {
        dial_panel(c, end - 194, pad, 72, 44, 9);
        c.text(end - 158, pad + 28, 16, "车铃", white, Face::Bold, .5f);
        c.hit(Action::Bell, 0, end - 194, pad, 72, 44);
    }
}

void draw_section_editor(Canvas& c, const HudState& s) {
    const auto& e = *s.practice.trim;
    const auto& p = *s.practice.history;
    const bool narrow = c.w < 660;
    const bool side = c.w >= 990;
    const float w = side ? std::min(510.f, c.w * .425f) : std::min(c.w - 24, 820.f);
    const float x = side ? c.w - w - 22 : (c.w - w) / 2, y = c.h - 249;
    const string hint = s.input.controller ? "上下选择起终点    左右微调    X 预览    A 开始"
                                           : s.input.touch_ui ? "拖动两端选取路段" : "拖动两端选段    上下选择起终点    左右微调";
    const float header = narrow ? 166.f : std::min(c.w - 166, 193 + c.measure(hint, 15, Face::Body));
    dial_panel(c, 16, 16, header, 54);
    icon(c, Action::Section, 44, 43, accent);
    c.text(68, 51, 22, s.practice.from_result?"本局练习":"区间练习", white, Face::Bold);
    if (!narrow) c.text(180, 49, 15, hint, dim, Face::Body, 0, header - 180);
    section_button(c, Action::Back, 0, c.w - 124, 20, 108, "取消选段", false);
    if(!e.selected_split.empty()) {
        dial_panel(c,x,y-44,w,37,9);
        if(e.split_delta_ms) {
            auto delta=*e.split_delta_ms;
            const auto caption=string(e.personal?"较最佳局":"较参考")+fmt(" %+.3f 秒",delta*.001);
            const auto right=c.measure(caption,14,Face::Bold);
            c.text(x+13,y-19,16,e.selected_split,ice,Face::Bold,0,w-right-38);
            c.text(x+w-13,y-19,14,caption,delta<=0?ice:warning,Face::Bold,1);
        } else c.text(x+w*.5f,y-19,16,e.selected_split,ice,Face::Bold,.5f,w-24);
    }
    dial_panel(c, x, y, w, 233, 15);
    c.text(x + 18, y + 34, narrow ? 20.f : 24.f, fmt("%.0f m     %.2f s", e.distance(p), (e.last - e.first) * e.step),
           white, Face::Sport, 0, w * .49f);
    c.text(x + w - 18, y + 33, narrow ? 14.f : 16.f, fmt("起点 %.1f km/h", p.source(e.first).speed * 3.6), ice,
           Face::Bold, 1, w * .41f);
    const auto pos = [&](int i) { return x + 30 + (w - 60) * (i - e.lead) / float(e.limit - e.lead); };
    const float a = pos(e.first), b = pos(e.last);
    c.box(x + 30, y + 70, w - 60, 5, hair, 2.5f);
    c.box(a, y + 61, b - a, 23, {1, .51f, .24f, .12f}, 5);
    c.box(a, y + 69, b - a, 7, accent, 3.5f);
    const auto seconds = (e.limit - e.lead) * e.step;
    const int tick = seconds <= 12 ? 1 : seconds <= 60 ? 5 : 15;
    for (int t = tick; t < seconds; t += tick) {
        const float mark = x + w - 30 - (w - 60) * float(t / seconds);
        c.stroke(mark, y + 54, mark, y + 64, 1.5f, mark >= a && mark <= b ? dim : hair);
    }
    for (int k = 0; k < 2; ++k) {
        const float h = k ? b : a;
        c.box(h - 11, y + 52, 22, 41, ink, 8);
        c.box(h - 9, y + 54, 18, 37, k == int(e.end) ? accent : white, 7);
        c.box(h - 1.5f, y + 65, 3, 15, key_ink, 1.5f);
    }
    if (e.playing) c.rect(pos(e.cursor) - 1, y + 50, 3, 44, ice);
    c.hit(Action::SectionTrack, 0, x + 15, y + 43, w - 30, 58);
    float half = (w - 44) / 2;
    for (int k = 0; k < 2; ++k) {
        const float l = x + 16 + k * (half + 12);
        const auto t = (e.limit - (k ? e.last : e.first)) * e.step;
        const string label = k ? "终点" : "起点";
        const string offset = t < .005 ? "刚刚" : fmt("%.2f 秒前", t);
        const bool active = k == int(e.end);
        c.box(l, y + 107, half, 46, active ? Color{.27f, .155f, .10f, 1} : dial_base, 8);
        if (half < 209) {
            c.text(l + half / 2, y + 124, 13, label, active ? warning : dim, Face::Bold, .5f);
            c.text(l + half / 2, y + 143, 15, offset, white, Face::Bold, .5f, half - 75);
        } else {
            c.text(l + half / 2, y + 136, 16, label + "  " + offset, active ? warning : white, Face::Bold, .5f, half - 78);
        }
        c.hit(Action::SectionHandle, k, l, y + 107, half, 46);
        for (int d : {-1, 1}) {
            float u = l + (d < 0 ? 0 : half - 36);
            c.stroke(u + 12, y + 130, u + 24, y + 130, 2, white);
            if (d > 0) c.stroke(u + 18, y + 124, u + 18, y + 136, 2, white);
            c.hit(Action::SectionNudge, d * (k + 1), u, y + 107, 36, 46);
        }
    }
    section_button(c, Action::SectionPlay, 0, x + 16, y + 171, half, e.playing ? "暂停预览" : "预览路段", false,
                   s.input.touch_ui?"":s.input.controller?"X":"Space");
    section_button(c, Action::SectionStart, 0, x + 28 + half, y + 171, half, "开始练习", true,
                   s.input.touch_ui?"":s.input.controller?"A":"Enter");
}

void section_summary(Canvas& c, const HudState& s, float x, float y, float w) {
    const auto& r=s.practice.stats;
    const auto* comparison=s.practice.comparison;
    const float mid=x+w*.5f;
    c.text(mid - 4, y + 110, 60, format_race_time(r.section_ms), white, Face::Sport, .5f, w - 52);
    const auto gain = std::round(r.orig_section_ms) - std::round(r.section_ms);
    const auto tone = gain > -.5 ? ice : warning;
    const string delta = std::abs(gain) < .5 ? "与原段持平" : fmt("比原段%s %.3f 秒", gain >= 0 ? "快" : "慢", std::abs(gain) * .001);
    const float band = std::min(w - 36, c.measure(delta, 17, Face::Bold) + 30);
    c.box(mid - band / 2, y + 124, band, 32, blend_tint(dial_base, tone, .12f), 8);
    c.text(mid, y + 146, 17, delta, tone, Face::Bold, .5f, band - 18);
    c.text(mid, y + 185, 15,
           "原段  " + format_race_time(r.orig_section_ms) + "      练习最佳  " + format_race_time(r.best_ms.value_or(r.section_ms)),
           dim, Face::Body, .5f, w - 38);
    c.rect(x + 20, y + 204, w - 40, 1, hair);
    const float stride = (w - 52) / 4;
    const string head[] = {"", "最低 km/h", "终点 km/h", "配装"};
    for (int i = 1; i < 4; ++i) c.text(x + 26 + (i + 1) * stride, y + 227, 14, head[i], dim, Face::Body, 1, stride - 4);
    auto row = [&](float line, const string& name, double minimum, double exit, int cost, Color color) {
        c.text(x + 26, line, 15, name, color, Face::Bold);
        c.text(x + 26 + stride * 2, line, 16, fmt("%.1f", minimum), color, Face::Bold, 1);
        c.text(x + 26 + stride * 3, line, 16, fmt("%.1f", exit), color, Face::Bold, 1);
        c.text(x + w - 26, line, 16, fmt("¥%d", cost), color, Face::Bold, 1, stride - 4);
    };
    row(y + 253, "原段", r.orig_min_kmh, r.orig_exit_kmh, s.practice.original_cost, dim);
    c.box(x + 15, y + 262, w - 30, 32, blend_tint(dial_base, ice, .1f), 7);
    row(y + 284, "本次", r.min_apex_kmh, r.exit_speed_kmh, comparison ? comparison->current().cost : 0, white);
    c.text(mid, y + 318, 14,
           fmt("起点 %.1f km/h    ", r.entry_speed_kmh) + (comparison && comparison->current().changed_on_road ? "途中改车，显示起点车价" :
               s.practice.testing_kit ? "使用当前车辆，改装已保留" : "仅作练习，不计入正式成绩"),
           ice, Face::Body, .5f, w - 32);
}

void section_pair(Canvas& c, const SectionComparison& pair, float x, float y, float w) {
    const auto& a=*pair.reference();
    const auto& b=pair.current();
    const float left=x+22, right=x+w-22, mid=x+w*.5f;
    const float col=(right-left)*.36f;
    const float first=right-1.5f*col, last=right-.5f*col;
    c.box(right-col,y+56,col,198,blend_tint(dial_base,ice,.1f),8);
    c.text(left,y+80,14,"同一区间",dim,Face::Body);
    c.text(first,y+80,15,fmt("固定第 %d 次",a.stats.attempt_count),dim,Face::Bold,.5f,col-4);
    c.text(last,y+80,15,"本次",ice,Face::Bold,.5f,col-4);
    auto row=[&](float top,const char* name,const string& original,const string& now,bool time=false) {
        c.text(left,y+top,14,name,dim,Face::Body,0,right-left-2*col-2);
        const float size=time?21.f:16.f;
        c.text(first,y+top,size,original,white,Face::Bold,.5f,col-4);
        c.text(last,y+top,size,now,ice,Face::Bold,.5f,col-4);
    };
    row(112,"用时",format_race_time(a.stats.section_ms),format_race_time(b.stats.section_ms),true);
    row(140,"接管挡位",a.gear,b.gear);
    row(166,"最低 km/h",fmt("%.1f",a.stats.min_apex_kmh),fmt("%.1f",b.stats.min_apex_kmh));
    row(192,"终点 km/h",fmt("%.1f",a.stats.exit_speed_kmh),fmt("%.1f",b.stats.exit_speed_kmh));
    row(218,"起点车价",fmt("¥%d",a.cost),fmt("¥%d",b.cost));
    row(244,"起点 km/h",fmt("%.1f",a.stats.entry_speed_kmh),fmt("%.1f",b.stats.entry_speed_kmh));
    const double gain=std::round(a.stats.section_ms)-std::round(b.stats.section_ms);
    const string delta=a.stats.attempt_count==b.stats.attempt_count ? "已固定本次成绩"
        : std::abs(gain)<.5 ? "与固定成绩持平" : fmt("比固定成绩%s %.3f 秒",gain>0?"快":"慢",std::abs(gain)*.001);
    c.text(mid,y+278,17,delta,gain<0?warning:ice,Face::Bold,.5f,w-32);
    c.text(mid,y+302,15,pair.changes(),white,Face::Body,.5f,w-32);
    c.text(mid,y+324,14,"走线和操作也会影响成绩",dim,Face::Body,.5f,w-32);
}

void draw_section_result(Canvas& c, const HudState& s) {
    const auto& r = s.practice.stats;
    const auto* comparison=s.practice.comparison;
    const bool paired=comparison && comparison->reference();
    c.rect(0, 0, c.w, c.h, {.015f, .034f, .055f, .55f});
    const float w = std::min(488.f, c.w - 28), x = (c.w - w) * .5f, y = (c.h - 526) * .5f, mid = c.w * .5f;
    dial_panel(c, x, y, w, 526, 16);
    icon(c, Action::Routes, x + 32, y + 30, accent, .9f);
    c.text(x + 54, y + 38, 20, paired ? "同段对照" : s.practice.testing_kit ? "重跑路段完成" : "区间练习完成", white, Face::Bold, 0, w - 172);
    c.text(x + w - 22, y + 37, 14, fmt("第 %d 次", r.attempt_count), dim, Face::Body, 1);
    if (paired) section_pair(c,*comparison,x,y,w);
    else section_summary(c,s,x,y,w);
    float half = (w - 52) * .5f;
    section_button(c, Action::Retry, 0, x + 20, y + 342, w - 40, "再练一次", s.practice.result_focus == 0,
                   s.input.touch_ui || s.input.controller ? "" : s.shortcut("R"));
    section_button(c, Action::Section, 0, x + 20, y + 399, half, "调整区间", s.practice.result_focus == 1);
    section_button(c, Action::Garage, 0, mid + 6, y + 399, half, s.practice.testing_kit ? "返回车库" : "改车再试",
                   s.practice.result_focus == 2);
    section_button(c, Action::Leave, 0, x + 20, y + 456, half,
                   s.practice.from_result?"返回结算":"返回骑行", s.practice.result_focus == 3);
    section_button(c, Action::SectionCompare, 0, mid + 6, y + 456, half, paired?"取消对照":"固定本次对照",
                   s.practice.result_focus == 4);
}

void draw_race_info(Canvas& c, const HudState& s) {
    const bool practice = s.practice.phase != PracticePhase::Off;
    if (!practice && s.race.phase == TrialPhase::FreeRide) return;
    if (TouchDashboard::shown(s)) {
        touch_timer(c, s);
        return;
    }
    const RideFrame f(c, s);
    const float x = f.timer_x, y = f.timer_y, w = f.timer_w, mid = x + w * .5f;
    if (!practice && s.race.phase == TrialPhase::Countdown) {
        c.disc(mid, y + 48, 46, accent);
        c.disc(mid, y + 48, 42, dial_base);
        c.text(mid - 3, y + 69, 60, to_string(std::max(1, (s.race.countdown_ticks + 119) / 120)), white, Face::Sport, .5f);
        return;
    }
    if (!practice && s.race.phase == TrialPhase::Workshop) {
        dial_panel(c, x, y, w, 74);
        c.text(mid, y + 29, 18, fmt("已放置 %d 道检查门", s.race.workshop_gate_count), ice, Face::Bold, .5f);
        if(s.input.touch_ui) {
            c.text(mid,y+56,15,"放置、撤销或保存检查门  ›",white,Face::Bold,.5f,w-24);
            c.hit(Action::Menu,0,x,y,w,74);
        }
        else {
            const bool pad=s.input.controller;
            const string key[]={pad?s.shortcut("方向键上"):"C",pad?s.shortcut("方向键下"):"Shift+C",pad?"A":"Enter"};
            const char* name[]={"放置","撤销",w>=362?"保存并挑战":"开赛"};
            const float cell=(w-14)/3;
            for(int i=0;i<3;++i) {
                const float end=x+7+cell*(i+1),label=std::clamp(14+c.measure(key[i],13,Face::Bold),25.f,80.f);
                keycap(c,end-4,y+51,key[i],ice);
                c.text(end-cell+3,y+56,14,name[i],white,Face::Body,0,cell-label-12);
                c.hit(i==0?Action::Place:i==1?Action::Undo:Action::Start,0,end-cell,y+32,cell,42);
            }
        }
        return;
    }
    const auto& stats = s.practice.stats;
    const bool finish = practice ? s.practice.phase == PracticePhase::SectionFinished : s.race.phase == TrialPhase::Finished;
    const bool lead = s.practice.phase == PracticePhase::LeadInReplay;
    const bool buttons = practice && s.practice.is_section && !finish;
    // A single 96-unit block leaves the horizon clear even on the shortest portrait screen.
    const float action_w = std::min(113.f, w * .30f);
    const float card = (buttons || finish) ? w - action_w - 6 : w;
    const float left = x + 14, right = x + card - 14, span = right - left;
    dial_panel(c, x, y, card, 96);
    if (buttons) {
        const float pos = x + w - action_w;
        section_button(c, Action::Retry, 0, pos, y, action_w, "重新开始", false,
                       s.input.touch_ui ? "" : s.input.controller ? s.shortcut("上面键") : s.shortcut("R"));
        section_button(c, Action::Leave, 0, pos, y + 50, action_w, s.practice.from_result?"返回结算":"结束练习", false);
    }
    if (finish) {
        const float pos = x + w - action_w;
        section_button(c, s.journey.online_race ? Action::Friends : Action::Retry, 0, pos, y + 25, action_w,
                       s.journey.online_race ? "查看好友房间" : "立即重试", true,
                       s.journey.online_race || s.input.touch_ui ? "" : s.input.controller ? "A" : s.shortcut("R"));
    }

    const int gate = s.race.gate_index - s.race.first_timed_gate + 1;
    const auto pb = practice ? stats.best_ms : s.race.pb_ms;
    string title, corner;
    if (finish) title = (practice ? stats.new_best : s.race.last_new_pb) ? "刷新个人最佳" : practice ? "练习完成" : "完赛";
    else if (practice) title = !s.practice.is_section ? "倒回" : s.practice.testing_kit ? "重跑路段" : "区间练习";
    else if (s.journey.online_race && !s.race.gate_total) title = s.journey.district_chase ? "街区捉人" : "多人捉人";
    else {
        if (s.race.reverse) title = "反向   ";
        if (s.race.laps > 1) title += fmt("第 %d/%d 圈   ", s.race.lap, s.race.laps);
        else if (!s.events.team && !s.race.reverse) title += route_title(s.race.route_name) + "   ";
        if (s.events.team) title += fmt("车队赛 %d/%d 名   ", s.events.team_rank, s.events.team_size + 1);
        corner = fmt("第 %d/%d 门", gate, s.race.gate_total);
        if (pb || title.empty()) {
            title += corner;
            corner.clear();
        }
    }
    if (pb) corner = "PB  " + format_race_time(*pb);
    const float corner_w = corner.empty() ? 0.f : std::min(c.measure(corner, 14, Face::Bold) + 10, span * .50f);
    c.text(left, y + 23, 15, title, ice, Face::Bold, 0, span - corner_w);
    if (!corner.empty()) c.text(right, y + 23, 14, corner, dim, Face::Bold, 1, corner_w - 8);
    const string clock = lead ? fmt("%.1f 秒后接管", s.practice.lead_in_sec)
                              : format_race_time(practice ? (finish ? stats.section_ms : s.practice.elapsed_ms)
                                                          : (finish ? s.race.last_finish_ms : s.race.elapsed_ms));
    auto delta = practice ? std::optional<double>{} : finish ? s.race.last_finish_delta_ms : s.race.last_split_delta_ms;
    if (practice && finish) delta = stats.section_ms - stats.orig_section_ms;
    c.text(left - 1, y + 59, lead ? 29.f : 36.f, clock, white, Face::Sport, 0,
           span - (delta || !practice ? std::min(120.f, span * .36f) : 0.f));
    if (delta)
        c.text(right, y + 57, 19, format_delta_time(*delta), *delta <= 0 ? ice : warning, Face::Bold, 1,
               std::min(104.f, span * .33f));

    string note, target;
    if (practice) {
        if (finish) note = fmt("起点 %.1f    最低 %.1f    终点 %.1f km/h", stats.entry_speed_kmh, stats.min_apex_kmh, stats.exit_speed_kmh);
        else if (lead) note = fmt("起点 %.1f km/h   倾角 %+.0f°   区间 %.1f s", stats.entry_speed_kmh, s.practice.entry_lean_deg, s.practice.entry_offset_sec);
        else {
            note = fmt("原段 %.3f s", stats.orig_section_ms * .001);
            target = fmt("距终点 %.0f m", s.practice.section_distance);
        }
    } else if (s.journey.online_race) {
        note = s.journey.room_status;
        if (s.events.burst > 0) note = fmt("弹弓加速还剩 %.1f 秒", s.events.burst);
        else if (s.events.wake >= 1) note = "向侧面切出即可加速";
        else if (s.events.wake > 0) note = fmt("正在跟车，已积累 %.0f%% 尾流", s.events.wake * 100);
    } else {
        if (s.events.team)
            note = s.events.burst > 0 ? fmt("弹弓加速 %.1f 秒", s.events.burst)
                                      : s.events.wake >= 1 ? "侧切加速" : s.events.wake > 0 ? fmt("尾流 %.0f%%", s.events.wake * 100) : "跟车积累尾流";
        else if (s.race.ghost_enabled && s.race.last_split_delta_ms && !finish)
            note = fmt("第 %d 门较影子",gate-1);
        else if (s.race.ghost_gap_m)
            note = fmt("影子里程差 %+.1f m", *s.race.ghost_gap_m);
        else if (s.race.ghost_active) note = "影子已启用";
        else if (!s.race.ghost_enabled) note = "影子已关闭";
        if (s.race.route_preview && std::size_t(s.race.gate_index) < s.race.route_preview->gates.size()) {
            const auto& p = s.race.route_preview->gates[s.race.gate_index].pos;
            const auto& names = s.race.route_preview->gate_names;
            if (std::size_t(s.race.gate_index) < names.size()) target = names[s.race.gate_index];
            if (target.empty()) target = gate == s.race.gate_total ? "终点" : "下一门";
            const auto dist = fmt("%.0f m", std::hypot(p.x - s.ride.position.x, p.z - s.ride.position.z));
            // Keep the next gate on the right. A recorded split owns the large readout.
            if (pb || delta) target += "  " + dist;
            else c.text(right - 1, y + 58, 27, dist, white, Face::Sport, 1, std::min(110.f, span * .33f));
        }
    }
    if(!s.race.speed_status.empty() && !practice) note=s.race.speed_status;
    const bool rail = note.empty() && s.race.gate_total > 0 && !practice && !s.journey.online_race && !finish;
    const float note_w = rail ? span * .47f : target.empty() ? span : std::min(span * .49f, c.measure(note, 14, Face::Body));
    // Passed gates are mint, the current gate orange. Long custom routes use a continuous scale.
    if (rail) {
        if (s.race.gate_total <= 24) {
            const float step = (note_w + 2) / s.race.gate_total;
            for (int i = 1; i <= s.race.gate_total; ++i)
                c.box(left + (i - 1) * step, y + 75, step - 2, 5, i < gate ? ice : i == gate ? accent : hair, 1.5f);
        } else {
            c.box(left, y + 75, note_w, 5, hair, 2.5f);
            c.box(left, y + 75, note_w * std::clamp(float(gate - 1) / s.race.gate_total, 0.f, 1.f), 5, ice, 2.5f);
        }
    }
    c.text(left, y + 83, 14, note, dim, Face::Body, 0, note_w);
    if (!target.empty()) c.text(right, y + 83, 15, target, ice, Face::Bold, 1, span - note_w - 6);
    if ((s.events.team || s.journey.online_race) && s.events.wake > 0)
        c.box(left, y + 89, span * std::min(1.f, float(s.events.wake)), 3, ice, 1.5f);
}

// Only visible while waiting for the first pedal stroke. No hit area over the road.
void draw_launch_hint(Canvas& c, const HudState& s) {
    if (s.input.touch_ui) {
        const std::string_view text = s.input.touch_joystick ? "上下滑动控制车速，左右滑动转向"
                                                             : "按住加速起步，在方向键上横滑微调";
        const TouchDashboard f(c, s);
        const float w = std::min(f.notice_w, c.measure(text, 16, Face::Bold) + 36);
        const float y = TouchDashboard::shown(s) && f.wide ? f.timer_y : f.notice_y;
        c.box((c.w - w) / 2, y, w, 44, panel);
        c.text(c.w / 2, y + 28, 16, text, white, Face::Bold, .5f, w - 20);
        return;
    }
    struct Hint { const char* key; const char* pad; const char* what; };
    constexpr Hint hints[] = {{"W", "RT", "加速"}, {"A D", "左摇杆", "转向"}, {"S", "LT", "刹车"},
                              {"Shift", "下方键", "冲刺"}, {"Esc", "Start", "菜单"}};
    const float gap = c.w < 650 ? 14.f : 18.f;
    float width = gap;
    const auto key = [&](const Hint& h) {
        return s.input.controller ? string(h.pad)
                                  : string(h.key) == "A D" ? s.shortcut("A") + " " + s.shortcut("D") : s.shortcut(h.key);
    };
    const auto unit = [&](const Hint& h) { return std::max(24.f, c.measure(key(h), 14, Face::Bold) + 13); };
    int count = 0;
    const float available = c.w < 650 ? c.w - 28 : c.w - 495;
    for (const auto& hint : hints) {
        const float extra = unit(hint) + 40 + gap;
        if (width + extra > available && count >= 3) break;
        width += extra;
        ++count;
    }
    float left = (c.w - width) / 2;
    const float top = c.h - 76 - (width > available && c.w >= 650 ? 168 : 0);
    c.box(left, top, width, 48, panel, 9);
    left += gap;
    for (int i = 0; i < count; ++i) {
        const auto& h = hints[i];
        const auto w = unit(h);
        c.box(left, top + 11, w, 26, i == 0 ? accent : Color{.18f, .22f, .29f, 1}, 5);
        c.text(left + w / 2, top + 29, 14, key(h), i == 0 ? ink : white, Face::Bold, .5f);
        c.text(left + w + 8, top + 30, 15,
               s.ride.vehicle==VehicleId::Trail && std::string_view(h.key)=="Shift"?"增压":h.what, white, Face::Body);
        left += w + 40 + gap;
    }
}

void draw_ride_guide(Canvas& c, const HudState& s) {
    // A reassigned shoulder takes its bound action before the manual shifter.
    const auto assigned=[&](std::string_view key) {
        return std::any_of(s.input.key_names.begin(),s.input.key_names.end(),
                           [&](const auto& mapping){return mapping.second==key;});
    };
    const bool left=assigned("左肩键"),right=assigned("右肩键");
    const char* shift=left ? (right?"肩键均已改绑":"左已改绑  右肩键")
                           : (right?"左肩键  右已改绑":"左肩键  右肩键");
    struct Control { const char* action; const char* keyboard; const char* pad; const char* pad_default = ""; };
    const Control rows[] = {
        {"加速", "W", "右扳机 RT"}, {"刹车", "S", "左扳机 LT"}, {"转向", "A D", "左摇杆"},
        {s.ride.vehicle == VehicleId::Trail ? "增压" : "冲刺", "Shift", "下方键"},
        {"菜单", "Esc", "Start"}, {"确认", "Enter", "下方键"}, {"返回", "Esc", "右侧键"},
        {"查看大地图", "M", "菜单 → 地图"}, {"切换地图", "地图内 T", "地图内 View"},
        {"自由骑行换车", "F1", "车库车型 ← →"}, {"车库", "Tab", "菜单 → 车库"},
        {"组装与切页", "X  数字键", "左侧键"},
        {"减挡与加挡", "逗号  句号", shift}, {"赛事中心", "L", "View"}, {"复位或重试", "R", "上面键"},
        {"倒回", "Z", "按左摇杆", "左面键"}, {"区间练习", "F3", "按右摇杆", "未绑定"}
    };
    const float w = std::min(c.w - 24, 576.f), h = std::min(c.h - 24, 724.f);
    const float x = (c.w - w) / 2, y = (c.h - h) / 2, pad = w < 430 ? 18.f : 28.f;
    c.rect(0, 0, c.w, c.h, {.01f, .02f, .05f, .42f});
    c.box(x, y, w, h, ink, 14);
    c.text(x + pad, y + 43, 24, "按键速查", white, Face::Bold);
    c.box(x + w - pad - 84, y + 12, 84, 42, blue);
    c.text(x + w - pad - 42, y + 39, 16, "返回", white, Face::Bold, .5f);
    c.hit(Action::Back, 0, x + w - pad - 84, y + 12, 84, 42);
    const float column = (w - 2 * pad) / 3;
    c.text(x + pad, y + 85, 15, "骑行动作", dim, Face::Body);
    c.text(x + pad + column, y + 85, 15, "键盘", ice, Face::Bold);
    c.text(x + pad + 2 * column, y + 85, 15, "手柄", ice, Face::Bold);
    const float pitch = (h - 210) / float(std::size(rows));
    float top = y + 98;
    for (const auto& row : rows) {
        c.rect(x + pad, top, w - 2 * pad, 1, hair);
        float base = top + pitch * .5f + 6;
        c.text(x + pad, base, 17, row.action, white, Face::Bold, 0, column - 8);
        c.text(x + pad + column, base, 16,
               string(row.keyboard) == "A D" ? s.shortcut("A") + "  " + s.shortcut("D") : s.shortcut(row.keyboard),
               white, Face::Body, 0, column - 8);
        c.text(x + pad + 2 * column, base, 16,
               s.shortcut(row.pad, row.pad_default),
               white, Face::Body, 0, column);
        top += pitch;
    }
    c.rect(x + pad, top, w - 2 * pad, 1, hair);
    const float tw = w - 2 * pad;
    c.text(x + pad, top + 29, 15, "触屏可按住方向键横滑微调，摇杆上下滑动控速。", ice, Face::Body, 0, tw);
    c.text(x + pad, top + 57, 15, "骑行设置可换手，也能调按键、摇杆与仪表大小。", dim, Face::Body, 0, tw);
    c.text(x + pad, top + 85, 15, "鼠标在左半屏按住拖动，左右转向，上下控速。", dim, Face::Body, 0, tw);
}

} // namespace forzero::hud
