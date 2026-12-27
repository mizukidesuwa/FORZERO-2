#include "render/hud_canvas.hpp"

#include "app/garage.hpp"
#include "core/sound_slots.hpp"
#include "sim/part_labels.hpp"
#include "sim/ride_sky.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

namespace forzero::hud {
namespace {
using std::string;
using G = GarageState;
using V = GarageView;
using part_labels::part_name;
using part_labels::slot_name;

constexpr Color slate = garage_slate;
constexpr Color selected = garage_selected;
constexpr Color worktop = garage_worktop;
constexpr Color lettering = garage_lettering;

void button(Canvas& c, int code, float x, float y, float w, float h, const string& title, Color bg = slate,
            Action action = Action::GarageCommand) {
    garage_button(c, code, x, y, w, h, title, bg, action);
}

void primary_button(Canvas& c, int code, float x, float y, float w, float h, const string& title,
                    Action action = Action::GarageCommand) {
    if (action == Action::None) return button(c, code, x, y, w, h, title, slate, action);
    c.gradient(x, y, w, h, {1, .57f, .293f, 1}, accent, 6);
    c.text(x + w / 2, y + h / 2 + 6, 18, title, lettering, Face::Bold, .5f, w - 14);
    c.hit(action, code, x, y, w, h);
}

void diagram(Canvas& c, const HudState& s, const G& g, const BikeParts& preview, Color paint, float x, float y,
             float w, float h, int slot, float spin = 0) {
    const bool bike = s.ride.vehicle == VehicleId::Bike;
    const bool inspect = g.view.open;
    const float k = std::min(w / (bike ? 566.f : 586.f), (h - (inspect ? 170 : 0)) / 289) * g.view.zoom;
    const float mid = x + w * (.5f + g.view.x);
    auto px = [&](float a) { return mid + (a - 302) * k; };
    auto py = [&](float b) { return y + h * (.5f + g.view.y) + (b - 151) * k; };
    // Continuous studio backdrop. The floor fades in below the hubs.
    c.gradient(x, y, w, h, {.626f, .709f, .745f, 1}, {.578f, .656f, .677f, 1}, 10);
    const float floor = std::clamp(py(156), y + 10, y + h - 10);
    c.gradient(x, y + 10, w, floor - y - 10, {1, 1, .98f, 0}, {1, 1, .98f, .76f});
    c.gradient(x, floor, w, y + h - floor - 10, {1, 1, .98f, .76f}, {1, 1, .98f, 0});
    if (g.models && g.models->get(s.ride.vehicle).empty()) {
        c.text(mid, py(137), 18, "选择车架或车轮开始组装", ink, Face::Bold, .5f, w - 24);
        return;
    }
    // A rotor or a loose cassette has no tyre contact patch.
    const bool rear_contact = !g.models || (bike ? g.models->rear_tyre : g.models->trail_rear);
    const bool front_contact = !g.models || (bike ? g.models->front_tyre : g.models->trail_front);
    // Mesh-pack hub mounts in model space, shared by the tyre outline and contact shadows.
    const float rear_x = bike ? -.62f : -.68f, front_x = bike ? .65f : .751f;
    const float radius = bike ? .347f : .317f;
    const auto rear = GarageModels::side(rear_x, 0, 0, g.angle);
    const auto front = GarageModels::side(front_x, 0, 0, g.angle);
    auto shadow = [&](float cx, float cy, float rx, float ry, float slope, float opacity) {
        const auto center = c.point(px(cx), py(cy), {.028f, .077f, .097f, opacity});
        auto edge = [&](int i) {
            const float a = i * float(kPi) / 16;
            return c.point(px(cx + rx * std::cos(a)), py(cy + ry * std::sin(a) + slope * std::cos(a)),
                           {.028f, .077f, .097f, 0});
        };
        auto from = edge(0);
        for (int i = 1; i <= 32; ++i) {
            auto to = edge(i);
            c.verts.insert(c.verts.end(), {center, from, to});
            from = to;
        }
    };
    if (!g.models || (bike ? g.models->frame : g.models->trail_frame))
        shadow((rear.x + front.x) / 2, (rear.y + front.y) / 2,
               (front.x - rear.x) * .5f + std::copysign(74.f, front.x - rear.x), 18, (front.y - rear.y) * .5f, .25f);
    auto contact = [&](GarageModels::Point p) {
        shadow(p.x, p.y, 62, 9, 0, .34f);
        shadow(p.x, p.y, 32, 4, 0, .42f);
    };
    if (rear_contact) contact(rear);
    if (front_contact) contact(front);
    if (!inspect && !bike && !g.styling && !g.editing(s.garage.tuning) && h - 306 * k > 106) {
        const float span = (w - 20) / 5;
        for (int i = 0; i < 5; ++i) {
            const float cx = x + 10 + span * (i + .5f);
            const bool changed = preview.slot(i) != s.garage.parts.slot(i);
            c.text(cx, y + h - 27, 15, part_name(s.ride.vehicle, i, preview.slot(i)),
                   changed ? Color{.03f, .16f, .39f, 1} : ink, Face::Bold, .5f, span - 8);
            c.hit(Action::GarageCommand, G::part + i, cx - span / 2, y + h - 53, span, 46);
        }
        c.text(x + 19, y + 33, 15, slot < 0 || preview != s.garage.parts ? "整车预览" : "当前配装", ink, Face::Bold);
        c.text(x + w - 19, y + 33, 15, g.in_library ? g.selection(s.ride.vehicle).name : "选择部件查看性能", ink,
               Face::Body, 1, w - 160);
    }
    if (g.models && s.garage.preview && w > 0 && h > 0) {
        auto& scene = *s.garage.preview;
        scene.model = &g.models->get(s.ride.vehicle);
        scene.vehicle = s.ride.vehicle;
        // Resolve four samples with the HUD's bilinear sampler on compact
        // panels. Bound colour + depth together to 16 MiB, even on a 4K display.
        constexpr double max_pixels = 2048 * 1024;
        const double width = std::ceil(w * c.pixels / c.w);
        const double height = std::ceil(h * c.pixels / c.w);
        const double pixels = width * height;
        const double scale = pixels <= max_pixels / 4 ? 2.0 : std::min(1.0, std::sqrt(max_pixels / pixels));
        scene.width = std::max(1u, unsigned(width * scale));
        scene.height = std::max(1u, unsigned(height * scale));
        scene.paint = {paint.r, paint.g, paint.b, scene.model->stock_paint ? 1.f : 0.f};
        scene.angle = g.angle;
        // Derive the orthographic basis from the same projection as the
        // wheel outline, part labels and touch targets. Greater depth is nearer.
        auto project = [&](float a, float b, float d) {
            const auto p = GarageModels::side(a, b, d, g.angle);
            const float depth = d * (std::cos(g.angle) + .205f * std::sin(g.angle))
                              + a * (std::sin(g.angle) - .205f * std::cos(g.angle)) + .123f * b;
            return std::array{2 * (px(p.x) - x) / w - 1, 1 - 2 * (py(p.y) - y) / h, .5f + .2f * depth};
        };
        const auto origin = project(0,0,0);
        int col = 0;
        for (auto v : {project(1,0,0),project(0,1,0),project(0,0,1)}) {
            for (int i=0; i<3; ++i) scene.projection[4*col+i] = v[i] - origin[i];
            ++col;
        }
        std::copy(origin.begin(), origin.end(), scene.projection.begin()+12);
        scene.projection[15] = 1;
        // The garage and the photo atlas are mutually exclusive HUD pages.
        c.quad(c.point(x,y,white,-2,0),c.point(x+w,y,white,-1,0),
               c.point(x+w,y+h,white,-1,1),c.point(x,y+h,white,-2,1));
    }
    if (g.styling || g.view.pure) return;
    const auto tuning = g.candidate_tuning(s.ride.vehicle, s.garage.tuning);
    const bool manual = tuning.assembly.has_value();
    // Project the wheel as it turns, including the shear of the side camera.
    auto outline = [&](float hub) {
        auto at = [&](int index) {
            const float angle = index * float(kPi) / 36;
            const float r = radius + (bike ? .007f : .014f);
            return GarageModels::side(hub + r * std::cos(angle), radius + r * std::sin(angle), 0, g.angle);
        };
        auto p = at(0);
        for (int i = 1; i <= 72; ++i) {
            auto q = at(i);
            c.stroke(px(p.x), py(p.y), px(q.x), py(q.y), 2.6f, accent);
            p = q;
        }
    };
    if (manual) {
        if (g.editing(s.garage.tuning) && !g.editor_page()) {
            if (g.editor_focus() == 1 && front_contact) outline(front_x);
            if (g.editor_focus() == 2 && rear_contact) outline(rear_x);
        }
        if (!bike && g.editing(s.garage.tuning)) {
            // Map the hardware in the current tab to the same rotating model.
            // Avoid obstructing the model when viewing it nearly end-on.
            struct Target { float x, y; int mount; };
            constexpr Target targets[] = {
                {.08f, .69f, 0}, {.751f, .317f, 1}, {-.68f, .317f, 2},
                {.67f, .604f, 3}, {-.395f, .56f, 4}, {.01f, .472f, 5}, {-.18f, .548f, 6},
                {-.128f, .417f, 7}, {-.43f, .267f, 8}, {-.68f, .317f, 9}, {.751f, .317f, 10}, {-.68f, .317f, 11}};
            for (auto [mx, my, i] : targets) {
                const int page = i < 10 ? i / 5 : 3;
                if (page != g.editor_page() && !(g.editor_page() == 2 && i == 7) &&
                    !(g.editor_page() == 4 && (i == 3 || i == 4)))
                    continue;
                const bool active = g.editor_page() == 4 ? i == 3 + g.editor_focus() / 2
                                                         : (i % 5 == g.editor_focus() || g.editor_page() == 2);
                const auto p = GarageModels::side(mx, my, 0, g.angle);
                const float u = px(p.x), v = py(p.y);
                if (active) {
                    c.disc(u, v, 8.2f, lettering);
                    c.disc(u, v, 6.f, white);
                    c.disc(u, v, 4.2f, accent);
                } else if (g.view.names && std::abs(front.x - rear.x) > 130) {
                    c.disc(u, v, 4.8f, lettering);
                    c.disc(u, v, 3.2f, white);
                }
                if (!inspect && std::abs(front.x - rear.x) > 130 && g.editor_page() != 2 && g.editor_page() != 4) {
                    const float span = std::clamp(52 * k, 28.f, 46.f);
                    c.hit(Action::GarageCommand, G::asm_trail_focus + i, u - span / 2, v - span / 2, span, span);
                }
            }
        }
        return;
    }
    if (g.models && slot == 0) {
        if (front_contact) outline(front_x);
        if (rear_contact && (!bike || tuning.rear_tyre.empty())) outline(rear_x);
    }
    // Part anchors in model space, labels in the reference 604 x 302 view.
    struct Anchor { float x, y, z, u, v; };
    constexpr Anchor targets[][5] = {
        {{1.03f, .32f, 0, 542, 231}, {-.08f, .44f, .12f, 257, 273}, {.58f, .56f, .09f, 312, 32},
         {.75f, .32f, .09f, 535, 70}, {-.62f, .34f, .07f, 66, 96}},
        {{.92f, .45f, 0, 539, 221}, {-.57f, .36f, .08f, 68, 228}, {.58f, .68f, .07f, 516, 56},
         {.08f, .82f, 0, 291, 29}, {-.07f, .35f, .08f, 310, 273}}};
    GarageModels::Point anchors[5];
    for (int i = 0; i < 5; ++i) {
        const auto& a = targets[bike][i];
        const auto p = GarageModels::side(a.x, a.y, a.z, g.angle);
        anchors[i] = {px(p.x), py(p.y)};
    }
    const float touch = s.input.touch_ui ? 46.f : 40.f;
    const float direction = front.x >= rear.x ? 1.f : -1.f;
    for (int i = 0; i < 5; ++i) {
        const auto& a = targets[bike][i];
        const auto [ax, ay] = anchors[i];
        const bool active = slot == i;
        const float bw = std::clamp(62 * k, 57.f, 76.f), bh = std::clamp(29 * k, 30.f, 36.f);
        const float v = std::clamp(py(a.v), y + bh / 2 + (inspect ? 82 : 8), y + h - bh / 2 - (inspect ? 108 : 8));
        // Keep the complete label hit area clear of the two rotation controls.
        const float inset = bw / 2 + (v - y < spin + 8 + touch / 2 ? spin + 10 : 13);
        const float u = std::clamp(mid + direction * (a.u - 302) * std::min(w / 568, 1.38f * k), x + inset, x + w - inset);
        const Color mark = active ? accent : Color{.185f, .246f, .272f, 1};
        if (!g.view.names && !active) continue;
        if (g.view.names) c.stroke(ax, ay, u, v, active ? 2.4f : 1.35f, mark);
        if (active && slot != 0) c.disc(ax, ay, 9, accent);
        c.disc(ax, ay, active ? 6.5f : 4.6f, white);
        c.disc(ax, ay, active ? 4.7f : 3.1f, mark);
        if (!g.view.names) continue;
        c.box(u - bw / 2 - 1, v - bh / 2 - 1, bw + 2, bh + 2, {.15f, .21f, .23f, .36f}, 6);
        c.box(u - bw / 2, v - bh / 2, bw, bh, active ? accent : white, 5);
        c.text(u, v + 5, 16, slot_name(bike, i), lettering, Face::Bold, .5f);
        const auto action = inspect ? Action::GarageView : Action::GarageCommand;
        const int part = (inspect ? int(V::Part) : int(G::part)) + i;
        c.hit(action, part, u - bw / 2, v - touch / 2, bw, touch);
        // In an end-on view the hubs can project onto each other. Only shrink
        // the overlapping model targets. The five labels stay full-size.
        float hit = touch;
        for (int j = 0; j < 5; ++j)
            if (i != j) hit = std::min(hit, std::max(std::abs(anchors[j].x - ax), std::abs(anchors[j].y - ay)));
        c.hit(action, part, ax - hit / 2, ay - hit / 2, hit, hit);
    }
}

// Same per-slot metrics as workshop-layout.js. Use the simulation's wet and
// gravel functions so the comparison follows the loaded physics parameters.
struct Metric {
    const char* label;
    double before, after;
    bool lower;
    const char* suffix;
    bool neutral = false;
    double delta() const { return (std::round(after * 10) - std::round(before * 10)) / 10; }
    bool improved() const { return (delta() < 0) == lower && delta() != 0; }
};

std::vector<Metric> compare(const HudState& s, const G& g, const BikeParts& candidate, int slot) {
    const bool bike = s.ride.vehicle == VehicleId::Bike;
    const auto tune = g.candidate_tuning(s.ride.vehicle, s.garage.tuning);
    const bool changed = candidate != s.garage.parts || tune != s.garage.tuning;
    const auto before = changed ? build_tuned_vehicle(s.ride.vehicle, s.garage.parts, s.garage.tuning)
                                : build_vehicle_tuning(s.ride.vehicle, {});
    const auto after = build_tuned_vehicle(s.ride.vehicle, candidate, tune);
    const auto stock = build_vehicle_tuning(s.ride.vehicle, {});
    std::vector<Metric> rows;
    auto percent = [&](const char* label, auto f, bool lower = false) {
        rows.push_back({label, 100 * f(before) / f(stock), 100 * f(after) / f(stock), lower, "%"});
    };
    auto speed = [&](const char* label, auto f) {
        rows.push_back({label, 3.6 * f(before), 3.6 * f(after), false, ""});
    };
    const bool rain = g.params && g.params->weathers.contains("rain");
    const auto showers = rain ? standard_sky(true).climate().road(*g.params) : WeatherParams{};
    auto road = [&] { speed("铺装极速", [](const auto& a) { return a.road_speed; }); };
    auto gravel = [&] {
        speed("碎石极速", [bike](const auto& a) { return bike ? bicycle_gravel_speed(a) : a.gravel_speed; });
    };
    auto climb = [&] {
        if (g.params)
            speed("8% 坡极速", [&](const auto& a) {
                return a.road_speed * uphill_speed_scale(*g.params, .08, a.uphill_loss_scale);
            });
    };
    auto wet = [&] {
        if (rain)
            percent("雨地抓地", [&](const auto& a) {
                return a.road_grip * wet_grip_scale(*g.params, a, showers.grip_scale) * std::lerp(1., a.rain_grip, showers.wetness);
            });
    };
    auto brake = [&] { percent("直线制动", [](const auto& a) { return a.brake_power; }); };
    auto loose = [&] { percent("碎石抓地", [](const auto& a) { return a.gravel_grip; }); };
    const bool motor_edit = !bike && tune.assembly && g.editing(s.garage.tuning) && g.params;
    if (motor_edit && (g.editor_page() == 0 || g.editor_page() == 4)) {
        const auto& axle = g.params->axle_rules;
        auto stroke = [&](const auto& a, bool front) {
            return 1000 * g.params->trail_suspension.travel /
                   (axle.spring_rate(a.suspension_part, front ? TrailDrive::Paired : a.trail.rear_spring) *
                    a.trail.suspension[front ? 0 : 1].frequency);
        };
        const auto m = resolve_trail(*tune.assembly);
        rows.push_back({"前叉行程", stroke(before, true), m.motor.fork.empty() ? 0. : stroke(after, true), false, " mm", true});
        rows.push_back({"后轮行程", stroke(before, false), m.motor.shock.empty() ? 0. : stroke(after, false), false, " mm", true});
        if (g.editor_page() == 4) {
            for (int i = 0; i < 2; ++i) {
                const bool mounted = !(i ? m.motor.shock : m.motor.fork).empty();
                rows.push_back({i ? "后减震阻尼" : "前叉阻尼", 100 * before.trail.suspension[i].damping,
                                mounted ? 100 * after.trail.suspension[i].damping : 0., false, "%", true});
            }
        } else {
            percent("前轮碎石抓地", [](const auto& a) { return a.gravel_grip; });
            if (!m.front_wheel) rows.back().after = 0;
            percent("后轮碎石抓地", [](const auto& a) { return a.rear_grip_profile().gravel_grip; });
            if (!m.rear_wheel) rows.back().after = 0;
            percent("转向响应", [](const auto& a) { return a.steer_scale; });
        }
    } else if (motor_edit && g.editor_page() == 2) {
        constexpr const char* labels[] = {"一挡红线", "二挡红线", "三挡红线", "四挡红线", "五挡红线"};
        for (int i = 0; i < 5; ++i)
            speed(labels[i], [&](const auto& a) {
                return a.drive_enabled ? g.params->traction.stock_redline_speed(i) / a.trail.reduction[i] : 0.;
            });
        for (auto& row : rows) row.neutral = true;
    } else if (motor_edit && g.editor_page() == 3) {
        brake();
        percent("前轮制动力", [](const auto& a) { return a.independent_brakes ? a.independent_brakes->front.power : a.brake_power; });
        percent("后轮制动力", [](const auto& a) { return a.independent_brakes ? a.independent_brakes->rear.power : a.brake_power; });
        rows.push_back({"带刹转向损失", 100 * before.brake_turn_loss, 100 * after.brake_turn_loss, true, "%"});
        if (rain)
            percent("雨地制动", [&](const auto& a) {
                return a.brake_power * wet_brake_scale(a, showers.brake_scale);
            });
    } else if (!bike && tune.assembly && slot < 0) {
        percent("低转推力", [](const auto& a) { return a.force * a.trail.low_torque * a.trail.reduction.front(); });
        percent("高转推力", [](const auto& a) { return a.high_force * a.trail.high_torque * a.trail.reduction.back(); });
        speed("铺装极速", [](const auto& a) { return a.drive_enabled ? a.road_speed : 0.; });
        percent("后轮碎石", [](const auto& a) { return a.rear_grip_profile().gravel_grip; });
        brake();
    } else if (slot < 0) {
        road();
        gravel();
        climb();
        wet();
        brake();
    } else if (slot == 0) {
        if (bike) road();
        gravel();
        if (bike) percent("铺装抓地", [](const auto& a) { return a.road_grip; });
        else loose();
        wet();
        if (bike) percent("铺装滚阻", [](const auto& a) { return a.rolling; }, true);
        if (!bike) {
            speed("草地极速", [](const auto& a) { return a.grass_speed; });
            percent("铺装滚阻", [](const auto& a) { return a.rolling; }, true);
        }
    } else if (slot == 1 || (bike && slot == 3)) {
        road();
        climb();
        percent("低速推力", [](const auto& a) { return a.force; });
        if (!bike) percent("高速推力", [](const auto& a) { return a.high_force; });
    } else if (slot == (bike ? 2 : 3)) {
        brake();
        rows.push_back({"带刹转向损失", 100 * before.brake_turn_loss, 100 * after.brake_turn_loss, true, "%"});
        if (rain)
            percent("雨地制动", [&](const auto& a) {
                return a.brake_power * wet_brake_scale(a, showers.brake_scale);
            });
    } else if (slot == 2) {
        loose();
        percent("转向响应", [](const auto& a) { return a.steer_scale; });
        brake();
    } else if (bike) {
        speed("冲刺极速", [](const auto& a) { return a.sprint_speed; });
        percent("冲刺耗能", [](const auto& a) { return a.sprint_drain; }, true);
        percent("体力恢复", [](const auto& a) { return a.sprint_recover; });
    } else {
        percent("中段增压推力", [](const auto& a) { return a.skill_tuning.mid_force; });
        percent("增压消耗", [](const auto& a) { return a.skill_tuning.drain; }, true);
        percent("回充速度", [](const auto& a) { return a.skill_tuning.recovery; });
    }
    return rows;
}

void metrics(Canvas& c, const std::vector<Metric>& rows, float x, float y, float w, float h, bool change) {
    const float pitch = std::min(37.f, (h - 46) / float(rows.size()));
    const float a = x + w * .53f, b = x + w * .76f, d = x + w;
    c.text(x, y + 16, 16, "性能对比", white, Face::Bold);
    c.text(a, y + 16, 14, change ? "已装" : "原厂", dim, Face::Body, 1);
    c.text(b, y + 16, 14, change ? "预选" : "已装", ice, Face::Body, 1);
    c.text(d, y + 16, 14, "差值", dim, Face::Body, 1);
    y += 24;
    for (const auto& row : rows) {
        const auto delta = row.delta();
        const auto color = delta == 0 ? dim : row.neutral ? white : row.improved() ? ice : warning;
        c.rect(x, y, w, 1, hair);
        const float line = y + pitch * .5f + 5;
        c.text(x, line, 15, row.label, white, Face::Body, 0, w * .31f);
        c.text(a, line, 15, fmt("%.1f%s", row.before, row.suffix), dim, Face::Body, 1);
        c.text(b, line, 15, fmt("%.1f%s", row.after, row.suffix), white, Face::Bold, 1);
        c.text(d, line, 15, delta ? fmt("%+.1f", delta) : "—", color, Face::Bold, 1);
        y += pitch;
    }
    c.text(x, y + 17, 13, "速度单位 km/h，抓地、推力等以原厂为 100%", dim, Face::Body, 0, w);
}

// Values are fixed-step trials, not stat multipliers.
void bench_panel(Canvas& c, const G& g, float x, float y, float w, float h, bool change, bool bike) {
    using R = BikeBenchResult;
    struct Measurement { const char* label; const char* unit; double R::*get; bool lower; };
    const Measurement tests[] = {
        {"起步到 20", "秒", &R::accel_0_20_s, true}, {"干地刹停", "米", &R::brake_30_m, true},
        {"雨天刹停", "米", &R::wet_brake_30_m, true}, {"平地巡航", "km/h", &R::flat_kmh, false},
        {"8% 上坡", "km/h", &R::climb_8_kmh, false}, {bike ? "冲刺峰值" : "增压峰值", "km/h", &R::sprint_peak_kmh, false}
    };
    c.box(x, y, w, h, worktop, 9);
    x += 15;
    w -= 30;
    c.text(x, y + 27, 18, "整车实测", white, Face::Bold);
    c.text(x + 105, y + 26, 15, "即时对比  ›", ice, Face::Bold);
    c.hit(Action::GarageCommand, G::toggle_bench, x + 92, y, 98, 38);
    c.text(x + 199, y + 26, 14, change ? "预选与已装对比" : "已装与原厂对比", dim, Face::Body, 0, w - 290);
    c.text(x + w, y + 26, 15, g.detail ? "返回对比" : "测试条件", ice, Face::Bold, 1);
    c.hit(Action::GarageCommand, G::details, x + w - 87, y, 100, 38);
    c.rect(x, y + 37, w, 1, hair);
    const float pitch = (h - 45) / 6;
    if (g.detail) {
        const char* tips[] = {
            "进阶模式，铺装路面，无风、无车流。",
            bike ? "起步全力踩踏，计时到 20 km/h。" : "全油门起步至 20 km/h，手动箱在红线升挡。",
            "干湿地都从 30 km/h 开始全力制动。",
            "平地与上坡骑 30 秒，取末 5 秒平均速度。",
            bike ? "冲刺从静止开始，记录 10 秒内最高速度。" : "全油门并按住增压，取 10 秒内最高速度。",
            "白线是对照值。刹停看距离，越短越早停住。"};
        for (int i = 0; i < 6; i++) c.text(x, y + 43 + (i + .5f) * pitch + 5, 15, tips[i], dim, Face::Body, 0, w);
        return;
    }
    const auto& reference = change ? g.baseline : g.original;
    for (int i = 0; i < 6; i++) {
        const auto& test = tests[i];
        const float line = y + 42 + (i + .5f) * pitch;
        const float bx = x + 90, bw = w - 267;
        const double now = g.tested ? (*g.tested).*test.get : -1;
        const double prev = reference ? (*reference).*test.get : -1;
        const double orig = g.original ? (*g.original).*test.get : -1;
        const double delta = (std::round(now * 100) - std::round(prev * 100)) / 100;
        const bool valid = now >= 0 && prev >= 0;
        const auto color = !valid || delta == 0 ? dim : (delta < 0) == test.lower ? ice : warning;
        c.text(x, line + 5, 15, test.label, dim, Face::Body);
        if (bw > 36) {
            c.rect(bx, line - 3, bw, 6, slate);
            auto amount = [&](double v) {
                if (v < 0 || orig <= 0) return 0.f;
                // A symmetric ratio maps stock to the midpoint and never clips extreme builds.
                return bw * float((test.lower ? orig : v) / (orig + v));
            };
            if (orig > 0 && now >= 0) c.rect(bx, line - 3, amount(now), 6, delta == 0 ? ice : color);
            if (orig > 0 && prev >= 0) c.rect(bx + amount(prev) - 1, line - 6, 2, 12, white);
        }
        const auto number = now >= 0 ? fmt("%.2f %s", std::round(now * 100) / 100, test.unit)
                                     : string(g.tested ? "未达到" : "测试中");
        c.text(x + w - 74, line + 5, 16, number, white, Face::Bold, 1, 100);
        c.text(x + w, line + 5, 15, !valid ? "" : delta == 0 ? "持平" : fmt("%+.2f", delta), color, Face::Bold, 1, 67);
    }
}

string bench_note(const G& g, bool change, int slot, bool bike = true) {
    if (!g.show_bench) return change ? "临时试骑不会更改已装配件。" : "选择零件即可对比，整车实测可查看刹停距离。";
    if (!g.tested || (change && !g.baseline)) return "正在用同一名骑手试车。";
    const auto& b = *g.tested;
    if (change) {
        const auto& a = *g.baseline;
        auto gap = [](double p, double q) { return p < 0 || q < 0 ? 0. : (std::round(q * 100) - std::round(p * 100)) / 100; };
        auto diff = [&](const char* name, double d, const char* win, const char* loss, const char* unit) {
            return d == 0 ? string{} : fmt("%s%s %.2f %s", name, d > 0 ? win : loss, std::abs(d), unit);
        };
        const string d[] = {
            diff("起步", gap(b.accel_0_20_s, a.accel_0_20_s), "快", "慢", "秒"),
            diff("上坡", gap(a.climb_8_kmh, b.climb_8_kmh), "快", "慢", "km/h"),
            diff("干地刹停", gap(b.brake_30_m, a.brake_30_m), "缩短", "增加", "米"),
            diff("雨天刹停", gap(b.wet_brake_30_m, a.wet_brake_30_m), "缩短", "增加", "米"),
            diff("平路", gap(a.flat_kmh, b.flat_kmh), "快", "慢", "km/h"),
            diff(bike ? "冲刺" : "增压", gap(a.sprint_peak_kmh, b.sprint_peak_kmh), "快", "慢", "km/h")};
        const int priority[] = {3, 0, bike ? 2 : 1, bike ? 1 : 2, 5};
        string note;
        for (int j = 0; j < 6; ++j) {
            auto& part = d[(priority[std::clamp(slot, 0, 4)] + j) % 6];
            if (part.empty()) continue;
            if (!note.empty()) return note + "，" + part + "。";
            note = part;
        }
        if (!note.empty()) return note + "。";
        return "这六项没有明显差异，可上路比较弯道和碎石表现。";
    }
    if (!bike) {
        const char* hint[] = {
            "比较雨地抓地和铺装滚阻，再上路试试弯道。", "用同一段坡比较爬坡齿组和极速齿组。",
            "悬挂影响碎石抓地、转向和制动。", "带刹入弯时，留意转向损失。", "比较短时加速与增压能量恢复。"};
        return hint[std::clamp(slot, 0, 4)];
    }
    const char* help[] = {
        "换前胎时后胎默认跟随，也可在下方单独选择。",
        "低齿比省力，高齿比能用更低的踏频巡航。",
        "把制动力分给前后轮，比较干地和雨天刹停距离。",
        "比较平路和坡道速度，再用熟悉的弯道试车。",
        "冲刺峰值看短时速度，长距离还要考虑体力消耗。"};
    return help[std::clamp(slot, 0, 4)];
}

// Each action edits the same candidate used by the bench and the rider.
void assembly_panel(Canvas& c, const G& g, const DrivingTuning& active_tuning, const DrivingTuning& t,
                    float x, float y, float w, float bottom,
                    bool allowed, bool party, bool room, const HudInput& input, bool change, bool feedback) {
    const bool touch=input.touch_ui;
    const char* shift=touch?"仪表旁点减挡或加挡":input.controller?"用未改绑的左右肩键换挡":"逗号减挡，句号加挡";
    const auto& kit = *t.assembly;
    const auto m = resolve_assembly(kit);
    auto find = [&](const char* mount) { return find_component(kit, mount); };
    const int page = g.editor_page();
    const int e_focus = g.editor_focus();
    const int e_gear = g.editor_gear();
    const float third = (w - 12) / 3;
    auto action = [](bool b) { return b ? Action::GarageCommand : Action::None; };
    const bool motor = kit.vehicle == VehicleId::Trail;
    const char* tabs[] = {"车架与轮组", "前后制动", "链条与齿轮"};
    constexpr std::array<const char*, G::trail_pages> motor_tabs{"车架轮组", "动力传动", "五挡齿比", "前后制动", "悬挂调校"};
    const float tab = motor ? (w - 6 * (G::trail_pages - 1)) / G::trail_pages : third;
    for (int i = 0; i < (motor ? G::trail_pages : 3); i++) {
        auto xx = x + (tab + 6) * i;
        button(c, (motor ? G::asm_trail_page : G::asm_road) + i, xx, y, tab, 43, motor ? motor_tabs[i] : tabs[i],
               page == i ? selected : slate);
        if (page == i) c.rect(xx + 10, y + 40, tab - 20, 3, ice);
    }
    const float top = y + 54, foot = bottom - 157, step = (foot - top - 6) / 5;
    const float right = x + w;
    auto row = [&](int index, const string& label, const string& name, const string& price, int prev, int next,
                   int toggle, const string& act, bool on) {
        float yy = top + step * index;
        const bool focus = e_focus == index;
        c.box(x, yy, w, step - 6, focus ? selected : worktop);
        if (focus) c.rect(x, yy + 6, 3, step - 18, ice);
        c.text(x + 11, yy + step / 2 + 2, 16, label, focus ? ice : dim, Face::Bold);
        const float key = touch ? 54.f : 46.f;
        button(c, prev, x + 60, yy, key, step - 6, "‹");
        const auto width = w - 145 - 2 * key;
        c.text(x + 60 + key + width * .5f, yy + step / 2 + (price.empty() ? 2 : -5), 17, name, on ? white : dim,
               Face::Bold, .5f, width - 6);
        if (!price.empty())
            c.text(x + 60 + key + width * .5f, yy + step / 2 + 13, 14, price, ice, Face::Body, .5f, width - 6);
        button(c, next, right - 85 - key, yy, key, step - 6, "›");
        button(c, toggle, right - 79, yy, 79, step - 6, act, on ? ink : selected);
    };
    auto mount = [&](int i) {
        auto item = find(G::bike_mounts[i]);
        int slot = component_slot(G::bike_mounts[i]);
        row(i % 4, G::bike_mount_titles[i], item ? part_name(VehicleId::Bike, slot, item->key) : "空",
            item ? (part_is_illegal(item->key) ? string("派对限定  ") : string()) + fmt("¥%d", component_price(*item)) : "",
            G::asm_cycle_back + i, G::asm_cycle_next + i, item ? G::asm_detach + i : G::asm_cycle_next + i,
            item ? "拆下" : "装上", item != nullptr);
    };
    auto hint = [&](int i, const string& label, const string& value) {
        float yy = top + step * (i + .5f);
        c.text(x + 6, yy + 4, 15, label, dim);
        c.text(right - 5, yy + 4, 15, value, ice, Face::Bold, 1, w - 115);
    };
    auto motor_mount = [&](int i) {
        const auto key = G::trail_mounts[i];
        const auto* item = find(key);
        string name = "空", price;
        if (item) {
            if (i == 0 && item->key == "stock") name = "原厂车架";
            else if (i == 5) name = trail::engine(item->key).name;
            else if (i == 8) name = "传动链条";
            else if (i == 9) name = fmt("后链轮 %d 齿", item->teeth);
            else name = part_name(VehicleId::Trail, trail::slot(key), item->key);
            price = (part_is_illegal(item->key) ? string("派对限定  ") : string()) + fmt("¥%d", trail::price(*item));
        }
        if (i == 8) {
            const float yy = top + 3 * step;
            c.box(x, yy, w, step - 6, e_focus == 3 ? selected : worktop);
            c.text(x + 11, yy + step / 2 + 2, 16, "链条", e_focus == 3 ? ice : dim, Face::Bold);
            c.text(x + w * .46f, yy + step / 2 + 2, 16, item ? "已连接    ¥0" : "已拆下", item ? white : dim, Face::Bold, .5f);
            button(c, item ? G::asm_trail_detach + i : G::asm_trail_next + i, right - 79, yy, 79, step - 6,
                   item ? "拆下" : "装上", item ? ink : selected);
            return;
        }
        row(i % 5, G::trail_mount_titles[i], name, price, G::asm_trail_back + i, G::asm_trail_next + i,
            item ? G::asm_trail_detach + i : G::asm_trail_next + i, item ? "拆下" : "装上", item != nullptr);
    };
    if (motor && page < 2) {
        for (int i = 0; i < 5; ++i) motor_mount(5 * page + i);
    } else if (motor && page == 4) {
        constexpr const char* labels[] = {"前硬度", "前阻尼", "后硬度", "后阻尼"};
        for (int i = 0; i < 4; ++i) {
            const auto& trim = kit.suspension[i / 2];
            const auto& spring = i < 2 ? m.motor.fork : m.motor.shock;
            if (spring.empty()) {
                hint(i, labels[i], i < 2 ? "请先装上前叉" : "请先装上后减震");
                continue;
            }
            const int offset = i % 2 ? trim.damping : trim.stiffness;
            const auto desc = spring == "soft" ? "长行程越野" : spring == "stiff" ? "竞技硬避震" : "原厂悬挂";
            row(i, labels[i], offset ? fmt("%+d%%", offset) : "标准", desc,
                G::asm_spring_less + i, G::asm_spring_more + i, G::asm_spring_reset + i, "复原", true);
        }
        if (m.motor.fork.empty() || m.motor.shock.empty())
            primary_button(c, G::asm_trail_page, x, top + 4 * step, w, step - 6, "安装前叉和后减震");
        else
            hint(4, "调节范围", fmt("±%d%%    每格 %d%%    调校免费", trail::trim_limit, trail::trim_step));
    } else if (motor && page == 2) {
        if (m.motor.gearbox.empty()) {
            hint(0, "变速箱", "未安装");
            primary_button(c, G::asm_trail_page + 1, x, top + step, w, step - 6, "前往动力传动页");
        } else {
            row(0, "换挡", kit.engaged ? fmt("手动  %d 挡起步", kit.engaged) : "自动五速", "",
                G::asm_mode_less, G::asm_mode_more, G::asm_automatic, "自动", true);
            const float cell = (w - 24) / 5;
            const auto& drive = m.motor;
            const int gear = e_gear;
            for (int i = 0; i < 5; i++) {
                const float xx = x + i * (cell + 6), yy = top + step;
                const bool active = i == gear;
                c.box(xx, yy, cell, step - 6, active ? selected : slate);
                c.text(xx + cell / 2, yy + step * .5f - 6, 16, fmt("%d 挡", i + 1), active ? ice : white, Face::Bold, .5f);
                c.text(xx + cell / 2, yy + step * .5f + 14, 14, fmt("%d 齿", drive.teeth[i]), dim, Face::Body, .5f);
                if (active) c.rect(xx + 9, yy + step - 10, cell - 18, 3, e_focus == 1 ? accent : ice);
                c.hit(Action::GarageCommand, G::asm_select_gear + i, xx, yy, cell, step - 6);
            }
            const int stock = trail::stock_teeth[gear];
            row(2, fmt("%d 挡", gear + 1), fmt("从动轮 %d 齿", drive.teeth[gear]),
                fmt("原厂 %d 齿    ¥%d", stock, stock == drive.teeth[gear] ? 0 : trail::gear_price),
                G::asm_tooth_less, G::asm_tooth_more, G::asm_tooth_reset, "复原", true);
            if (drive.final_teeth && g.params) {
                const double scale = drive.reduction(gear);
                const double speed = g.params->traction.stock_redline_speed(gear) / scale;
                hint(3, "当前挡", fmt("传动比 ×%.3f    红线 %.1f km/h", scale, speed * 3.6));
            } else {
                hint(3, "终传", "未安装后链轮");
            }
            hint(4, "换挡方式",kit.engaged ? shift : "根据车速自动升降挡");
        }
    } else if (!motor && page == 0) {
        for (int i = 0; i < 4; ++i) mount(i);
        hint(4, fmt("已装 %d 件", int(kit.items.size())),
             m.rideable && m.chain && !m.sprint ? "没有冲刺组件，仍可正常踩踏" : "前后轮可混装，箭头切换型号");
    } else if (motor || page == 1) {
        if (motor) {
            motor_mount(10);
            motor_mount(11);
        } else {
            mount(4);
            mount(5);
        }
        const bool front = !m.front_brake.empty(), rear = !m.rear_brake.empty();
        if (front && rear)
            row(2, "分配",
                t.front_brake_share ? fmt("前 %.0f%%   后 %.0f%%", 100 * t.front_brake_share, 100 * (1 - t.front_brake_share))
                                    : "自动",
                "", G::asm_brake_less, G::asm_brake_more, G::asm_brake_auto, "自动", true);
        else
            hint(2, "制动力", front ? "仅前轮制动" : rear ? "仅后轮制动" : "无制动");
        if (g.tested && g.tested->brake_30_m >= 0) {
            hint(3, "干地刹停", fmt("%.2f 米", g.tested->brake_30_m));
            hint(4, "雨天刹停", g.tested->wet_brake_30_m >= 0 ? fmt("%.2f 米", g.tested->wet_brake_30_m) : "未刹停");
        } else if (!g.show_bench && motor) {
            button(c, G::toggle_bench, x, top + step * 3, w, step - 6, "整车实测   查看干湿地刹停距离", selected);
        } else {
            hint(3, "刹停测试", g.tested ? "未完成" : "测试中");
        }
    } else {
        auto ring = find("ring");
        row(0, "牙盘", ring ? fmt("%d 齿", m.ring) : "空", ring ? fmt("¥%d", component_price(*ring)) : "",
            G::asm_ring_less, G::asm_ring_more, G::asm_toggle_ring, ring ? "拆下" : "装上", ring != nullptr);
        const bool chain = find("chain") != nullptr;
        const float line = top + step;
        button(c, G::asm_toggle_chain, x, line, 126, step - 6, chain ? "拆下链条" : "装上链条", chain ? slate : selected);
        c.text(right, line + step / 2 + 2, 16,
               m.chain ? fmt("当前齿比 %.3f    共 %d 挡", m.ratio, int(m.cogs.size())) : "传动未接通",
               m.chain ? ice : warning, Face::Bold, 1, w - 138);
        const float cell = (w - 25) / 6;
        for (int i = 0; i < 12; ++i) {
            float xx = x + (i % 6) * (cell + 5), yy = top + (2 + i / 6) * step;
            if (i < int(m.cogs.size())) {
                auto teeth = m.cogs[i];
                button(c, G::asm_pick + i, xx, yy, cell, step - 6, fmt("%d 齿", teeth), m.cog == teeth ? selected : slate);
                if (m.cog == teeth) c.rect(xx + 9, yy + step - 10, cell - 18, 3, ice);
            } else {
                c.box(xx, yy, cell, step - 6, ink);
            }
        }
        float yy = top + 4 * step;
        button(c, G::asm_add_cog, x, yy, third, step - 6, "加一片飞轮", selected);
        button(c, G::asm_cog_less, x + third + 6, yy, (third - 6) / 2, step - 6, "−1 齿", slate, action(m.cog != 0));
        button(c, G::asm_cog_more, x + third * 1.5f + 9, yy, (third - 6) / 2, step - 6, "+1 齿", slate, action(m.cog != 0));
        button(c, G::asm_remove_cog, x + 2 * third + 12, yy, third, step - 6, "拆下所选", slate, action(m.cog != 0));
    }
    float unit = (w - 18) / 4;
    button(c, G::asm_blank, x, foot, unit, 40, "全部拆下");
    button(c, G::asm_undo, x + unit + 6, foot, unit, 40, "撤销", slate, action(g.can_undo(active_tuning)));
    button(c, G::asm_redo, x + unit * 2 + 12, foot, unit, 40, "重做", slate, action(g.can_redo(active_tuning)));
    button(c, G::asm_save_copy, right - unit, foot, unit, 40, "另存草稿", selected);
    string missing;
    if (!m.frame) missing += "车架 ";
    if (!m.front_wheel) missing += "前轮 ";
    if (!m.rear_wheel) missing += "后轮 ";
    if (motor && m.motor.fork.empty()) missing += "前叉 ";
    if (motor && m.motor.shock.empty()) missing += "后减震 ";
    string note = !missing.empty() ? "上路还缺 " + missing
                                   : !m.chain ? (motor ? "只能滑行，请装好引擎、变速箱、链条和终传。"
                                                       : "只能滑行，请装好牙盘、飞轮和链条。")
                                              : "";
    if (m.rideable && m.front_brake.empty() && m.rear_brake.empty()) note += " 没有刹车。";
    if (note.empty() && !allowed) note = party ? "这组零件只能在派对组使用。" : "超出预算，可以先另存配装。";
    const char* motor_notes[] = {
        "前胎管转向，后胎管驱动。软悬挂增加行程，硬悬挂提升支撑。",
        "低转适合起步，高转适合直道。后链轮越大，起步推力越强。",
        "增加齿数可提高轮上推力，红线车速随之降低。",
        "制动分配决定前后轮各自承担的制动力。",
        "硬度提高会缩短行程。增大阻尼能减小震荡，也会减慢回弹。"};
    const auto why = motor ? motor_notes[page]
                           : room ? "房间会重新核算整车价格和组装合法性。"
                                  : page == 2 ? (touch ? "点选飞轮设定起步挡，后齿越大越省力。"
                                                       : string("选好起步挡，上路后")+shift+"。")
                                              : bench_note(g, change, page ? 2 : 0);
    c.text(x, foot + (feedback ? 61 : 73), 15, note.empty() ? why : note, note.empty() ? dim : warning, Face::Body, 0, w);
    button(c, G::asm_discard, x, bottom - 49, third, 49, "放弃更改");
    bool ready = allowed && m.rideable;
    primary_button(c, G::asm_install, x + third + 6, bottom - 49, third, 49,
                   !m.rideable ? "缺少部件" : !allowed ? party ? "派对限定" : "超出预算" : "确认装车", action(ready));
    button(c, G::test_section, right - third, bottom - 49, third, 49,
           !m.rideable ? "试骑缺件" : !g.can_test ? "试骑条件" : g.repeat ? "重试原路段" : "临时试骑",
           m.rideable && g.can_test ? selected : slate);
}

// Keep one gain and one trade-off next to the decision, using the rounded
// differences already shown in the table. Which row matters depends on the slot.
string comparison_note(const std::vector<Metric>& rows) {
    string gain, loss;
    for (const auto& row : rows) {
        if (!row.delta() || row.neutral) continue;
        auto& result = row.improved() ? gain : loss;
        if (result.empty()) result = fmt("%s %+.1f %s", row.label, row.delta(), *row.suffix ? "个百分点" : "km/h");
    }
    return gain.empty() ? loss : loss.empty() ? gain : gain + "，" + loss;
}

void inspect_vehicle(Canvas& c, const HudState& s, const G& g) {
    const float old_w = c.w, old_h = c.h;
    const float scale = std::max(460.f / c.w, 535.f / c.h);
    c.w *= scale;
    c.h *= scale;
    const auto v = s.ride.vehicle;
    const auto p = g.preview(v, s.garage.parts, std::clamp(s.garage.slot - 1, 0, 4));
    const auto t = g.candidate_tuning(v, s.garage.tuning);
    const auto& view = g.view;
    Color color = s.garage.paint_swatch;
    if (g.styling) {
        const auto paint = vehicle_paint(v, g.pending_paint);
        color = {paint.r, paint.g, paint.b, 1};
    }
    c.rect(0, 0, c.w, c.h, {.6f, .68f, .7f, 1});
    c.hit(Action::GarageView, V::Drag, 0, 0, c.w, c.h);
    diagram(c, s, g, p, color, 0, 0, c.w, c.h, view.focus);
    if (!view.pure) {
        const bool bike = v == VehicleId::Bike;
        string title = g.styling ? "外观预览" : g.editing(s.garage.tuning) ? "组装草稿"
                       : g.in_library ? "配装预览" : p != s.garage.parts || t != s.garage.tuning ? "预选" : "实车";
        if (g.in_library && !g.styling) title += "   " + g.selection(v).name;
        else if (!g.styling && !t.assembly && view.focus >= 0) title += "   " + part_name(v, view.focus, p.slot(view.focus));
        else title += bike ? "   自行车" : "   摩托车";
        c.rect(0, 0, c.w, 67, ink);
        c.chevron(24, 33, -1, ice);
        c.text(41, 40, 18, "返回", white, Face::Bold);
        c.hit(Action::Back, 0, 0, 0, 88, 67);
        c.text(95, 40, 18, title, ice, Face::Bold, 0, c.w - 310);
        if (!g.styling && (!t.assembly || (!bike && g.editing(s.garage.tuning))))
            button(c, V::Labels, c.w - 209, 11, 96, 45, view.names ? "隐藏标注" : "显示标注", slate, Action::GarageView);
        button(c, V::Show, c.w - 106, 11, 94, 45, "纯展示", selected, Action::GarageView);
        const float w = std::min(660.f, c.w - 20), x = (c.w - w) / 2, y = c.h - 93;
        const float stride = (w + 6) / 6;
        c.box(x - 7, y, w + 14, 86, ink, 12);
        const char* labels[] = {"左转", "右转", "缩小", "放大", view.pan ? "旋转" : "平移", "复位"};
        const int controls[] = {V::Left, V::Right, V::Smaller, V::Larger, V::Pan, V::Reset};
        for (int i = 0; i < 6; ++i)
            button(c, controls[i], x + i * stride, y + 7, stride - 6, 44, labels[i],
                   i == 4 && view.pan ? selected : slate, Action::GarageView);
        const char* hint = s.input.controller ? "左右旋转   上下缩放   Y 复位   A 纯展示   B 返回"
            : s.input.touch_ui ? (view.pan ? "拖动平移，轻触退出纯展示" : "横拖旋转，轻触退出纯展示")
            : view.pan ? "拖动平移    滚轮缩放    R 复位    空格切换纯展示"
                       : "横拖旋转    滚轮缩放    R 复位    空格切换纯展示";
        c.text(x + 12, y + 73, 15, hint, dim, Face::Body, 0, w - 88);
        c.text(x + w - 12, y + 73, 16, fmt("%.0f%%", 100 * view.zoom), ice, Face::Bold, 1);
    }
    c.w = old_w;
    c.h = old_h;
}

void vehicle_workspace(Canvas& c, const HudState& s, const G& g) {
    const float old_w = c.w, old_h = c.h;
    const bool wide = c.w / c.h >= 1.17f;
    float scale = wide ? std::max(1080.f / c.w, 750.f / c.h) : std::max(482.f / c.w, 1194.f / c.h);
    c.w *= scale;
    c.h *= scale;
    const float w = std::min(wide ? 1410.f : 690.f, c.w - 36), x = (c.w - w) / 2;
    const float height = wide ? 704.f : 1148.f, y = (c.h - height - 24) / 2;
    const float top = y + 64, bottom = y + height;
    const float left = wide ? (w - 24) * .54f : w;
    const float rx = wide ? x + left + 24 : x, rw = x + w - rx;
    const float ry = wide ? top : top + 518;
    // Vehicle and paint are keyboard stops too. On those stops the command
    // handler treats a click in the parts list as a tyre selection.
    const bool part_focus = s.garage.slot >= 1 && s.garage.slot <= 5;
    const int slot = part_focus ? s.garage.slot - 1 : 0;
    const bool full = g.in_library || g.pending == G::stock || g.pending == G::opponent || g.pending == G::personal_best;
    const auto v = s.ride.vehicle;
    const bool bike = v == VehicleId::Bike;
    const auto p = g.preview(v, s.garage.parts, slot);
    const auto t = g.candidate_tuning(v, s.garage.tuning);
    const bool change = p != s.garage.parts || t != s.garage.tuning;
    const auto budget = summarize_build(v, p, s.garage.budget_class, t);
    const int spent = summarize_build(v, s.garage.parts, s.garage.budget_class, s.garage.tuning).total_price;
    const int limit = s.journey.room_cap >= 0 ? s.journey.room_cap : budget.limit;
    const string cap = limit < 0 ? (s.garage.budget_class == BudgetClass::Party ? "派对" : "不限") : fmt("¥%d", limit);
    const bool room = s.journey.room_cap >= 0;
    c.rect(0, 0, c.w, c.h, ink);
    c.chevron(x + 9, y + 29, -1, ice);
    const bool challenge=s.garage.from_challenge && !g.in_library;
    const float back_width=challenge && wide ? 163.f : 88.f;
    c.text(x + 26, y + 37, challenge ? 19 : 23, challenge ? (wide ? "返回友人对战" : "挑战") : "车库", white, Face::Bold);
    c.hit(Action::Back, 0, x - 5, y, back_width, 55);
    if (wide && !s.journey.room_status.empty())
        c.text(x + 110, y + 36, 16, s.journey.room_status, ice, Face::Bold, 0, left - 135);
    const char* tabs[] = {"装车", "驾驶调校", "声音", "骑手皮肤"};
    const float tab = std::min(118.f, (w - back_width) / 4);
    for (int i = 0; i < 4; i++) {
        float xx = x + w - (4 - i) * tab;
        c.text(xx + tab / 2, y + 35, 17, tabs[i], i ? dim : ice, Face::Bold, .5f, tab - 5);
        if (!i) c.rect(xx + 10, y + 49, tab - 20, 3, ice);
        c.hit(i == 3 ? Action::Skins : Action::Tab, i == 3 ? 0 : i, xx, y, tab, 53);
    }
    c.rect(x, y + 54, w, 1, hair);
    const bool editing = g.editing(s.garage.tuning);
    const float b = (left - 18) / 4;
    const bool result_drill=s.race.phase==TrialPhase::ResultPractice;
    button(c, 1, x, top, b, 40, result_drill ? (bike ? "本局自行车" : "本局摩托车") : (bike ? "自行车  ›" : "摩托车  ›"),
           s.garage.slot == 0 ? selected : slate, result_drill ? Action::None : Action::Adjust);
    button(c, G::open_style, x + b + 6, top, b, 40, "外观与涂装", s.garage.slot == 6 ? selected : slate, Action::Style);
    button(c, G::asm_open, x + 3 * b + 18, top, b, 40, editing ? "自由组装" : t.assembly ? "继续组装" : "自由组装",
           editing ? selected : slate, editing || g.naming ? Action::None : Action::GarageCommand);
    button(c, 1, x + 2 * b + 12, top, b, 40, "预算 " + cap + "  ›", slate, Action::Budget);
    const float dh = wide ? (g.show_bench ? 294.f : 334.f) : 206.f;
    const float spin = wide ? 40.f : 46.f;
    diagram(c, s, g, p, s.garage.paint_swatch, x, top + 48, left, dh, full || s.garage.slot == 6 ? -1 : slot, spin);
    for (int i = 0; i < 2; ++i) {
        const float cx = i ? x + left - spin / 2 - 5 : x + spin / 2 + 5, cy = top + 53 + spin / 2;
        c.disc(cx, cy, spin * .41f, {.075f, .114f, .143f, .68f});
        c.chevron(cx, cy, i ? 1.f : -1.f, white);
        c.hit(Action::GarageCommand, i ? G::spin_right : G::spin_left, cx - spin / 2, cy - spin / 2, spin, spin);
    }
    const float tools = top + dh + 56;
    const float tool = g.rival ? (left - 24) / 5 : (left - 18) / 4;
    button(c, G::library_page, x, tools, tool, 40, g.in_library ? "返回装车" : "配装库", g.in_library ? selected : slate);
    button(c, G::stock, x + tool + 6, tools, tool, 40, "恢复原厂", g.pending == G::stock ? selected : slate);
    button(c, G::personal_best, x + 2 * tool + 12, tools, tool, 40, "个人最佳", g.pending == G::personal_best ? selected : slate);
    if (g.rival) button(c, G::opponent, x + 3 * tool + 18, tools, tool, 40, "对手配装", g.pending == G::opponent ? selected : slate);
    button(c, V::Open, x + left - tool, tools, tool, 40, "查看整车", selected, g.naming ? Action::None : Action::GarageView);
    const float py = tools + 50, ph = (wide ? bottom : ry - 10) - py;
    string summary;
    if (g.show_bench) bench_panel(c, g, x, py, left, ph, change, bike);
    else {
        c.box(x, py, left, ph, worktop, 9);
        const int focus = full || editing || !part_focus ? -1 : slot;
        const auto rows = compare(s, g, p, focus);
        metrics(c, rows, x + 15, py + 10, left - 30, ph - 16, change);
        if (change) summary = comparison_note(rows);
        c.text(x + 104, py + 26, 15, "整车实测  ›", ice, Face::Bold);
        c.hit(Action::GarageCommand, G::toggle_bench, x + 92, py, 100, 36);
    }

    const bool front_only = bike && slot == 0 && !t.rear_tyre.empty();
    const string title = editing ? (bike ? "自行车草稿" : "摩托车草稿") : g.in_library ? "配装库" : g.pending == G::stock ? "恢复原厂"
                       : g.pending == G::opponent ? "对手配装" : g.pending == G::personal_best ? "个人最佳"
                       : front_only ? "前轮轮胎" : !bike && slot == 0 ? "前后轮胎" : slot_name(bike, slot);
    c.text(rx, ry + 25, 22, title, white, Face::Bold);
    const bool affordable = budget.valid && (limit < 0 || budget.total_price <= limit);
    const string total = change ? fmt("已装 ¥%d    预选 ¥%d", spent, budget.total_price) : fmt("已装 ¥%d", spent);
    string balance;
    if (limit >= 0) balance = fmt("%s%s ¥%d", room ? "房间" : "", budget.total_price > limit ? "超出" : "余款",
                                  std::abs(limit - budget.total_price));
    else if (change) balance = budget.total_price == spent ? "价格不变" : fmt("差价 %+d 元", budget.total_price - spent);
    const float badge = balance.empty() ? 0 : std::min(c.measure(balance, 15, Face::Bold) + 20, rw * .36f);
    if (badge > 0) {
        c.box(rx + rw - badge, ry + 3, badge, 29, affordable ? selected : Color{.283f, .169f, .133f, 1}, 6);
        c.text(rx + rw - badge / 2, ry + 23, 15, balance, affordable ? ice : warning, Face::Bold, .5f, badge - 12);
    }
    const float reserve = badge > 0 ? badge + 12 : 0;
    c.text(rx + rw - reserve, ry + 23, 16, total, change ? dim : ice, Face::Bold, 1, rw - reserve - 100);
    // Keep garage feedback in its own line above the actions. In the library
    // the bottom line may be a live name input, so use the clipboard hint.
    const bool feedback = s.garage.state && !s.ride.loading_map && !s.ride.toast_text.empty();
    if (feedback && !g.in_library) {
        c.box(rx, bottom - 80, rw, 27, slate, 5);
        c.rect(rx + 5, bottom - 75, 3, 17, ice);
        c.text(rx + 17, bottom - 62, 15, s.ride.toast_text, white, Face::Bold, 0, rw - 27);
    }
    if (editing) {
        assembly_panel(c, g, s.garage.tuning, t, rx, ry + 40, rw, bottom, affordable, budget.illegal, room, s.input, change, feedback);
        if (!s.input.touch_ui && wide && s.ride.toast_text.empty())
            c.text(x, bottom + 25, 14,
                   s.input.controller ? "X 切换分组    上下选择    左右换件    按左摇杆撤销    A 装车    B 返回"
                   : bike ? "数字键 1 至 3 切换分组     方向键换件     S 另存     Enter 装车     T 试骑"
                        : "数字键 1 至 5 切换分组     方向键换件     Delete 拆下     Z 和 Y 撤销与重做     S 另存     Enter 装车     T 试骑",
                   dim);
        c.w = old_w;
        c.h = old_h;
        return;
    }
    const float row_y = ry + 38, pitch = wide ? 50.f : 47.f;
    if (g.in_library) {
        auto& list = (g.library ? *g.library : default_loadouts()).slots(v);
        for (int i = 0; i < 4 && g.page_first() + i < int(list.size()); ++i) {
            const int j = g.page_first() + i;
            const auto& item = list[j];
            auto cost = summarize_build(v, item.parts, s.garage.budget_class, item.tuning);
            const float yy = row_y + pitch * i;
            const bool active = j == g.selected;
            c.box(rx, yy, rw, pitch - 4, active ? selected : slate);
            auto paint = vehicle_paint(v, item.paint_id);
            c.box(rx + 13, yy + pitch / 2 - 10, 16, 16, {paint.r, paint.g, paint.b, 1});
            const bool fitted = item.parts == s.garage.parts && item.tuning == s.garage.tuning &&
                                (item.look == g.equipped_style && paint.name == s.garage.paint_name);
            c.text(rx + 40, yy + pitch / 2 + 4, 16, item.name, white, Face::Bold, 0, rw - 171);
            if (fitted) c.text(rx + rw - 89, yy + pitch / 2 + 4, 14, "已装", ice, Face::Body, 1);
            c.text(rx + rw - 13, yy + pitch / 2 + 4, 16, fmt("¥%d", cost.total_price), cost.valid ? ice : warning,
                   Face::Bold, 1);
            c.hit(Action::GarageCommand, G::loadout + i, rx, yy, rw, pitch);
        }
        const float line = row_y + 4 * pitch, cell = (rw - 110) / 3;
        button(c, G::previous_page, rx, line, 46, 39, "‹");
        button(c, G::save, rx + 51, line, cell, 39, "用实车覆盖");
        button(c, G::rename, rx + 56 + cell, line, cell, 39, "重命名");
        button(c, g.selected < 4 ? G::restore : G::remove, rx + 61 + cell * 2, line, cell, 39,
               g.selected < 4 ? "恢复默认" : "移除");
        button(c, G::next_page, rx + rw - 46, line, 46, 39, "›");
        const float share = (rw - 12) / 3;
        button(c, G::copy_setup, rx, line + 46, share, 38, "复制配装");
        button(c, G::paste_setup, rx + share + 6, line + 46, share, 38, "粘贴收藏");
        button(c, G::duplicate, rx + 2 * share + 12, line + 46, share, 38, "另存实车", selected);
        c.text(rx, line + 106, 14, fmt("第 %d 页，共 %d 套", g.selected / 4 + 1, int(list.size())), dim);
        c.text(rx + rw, line + 106, feedback ? 15.f : 14.f, feedback ? s.ride.toast_text : "粘贴只收藏，确认后再装车",
               ice, feedback ? Face::Bold : Face::Body, 1, rw - 140);

    } else if (!full) {
        const auto options = slot_option_keys(v, slot);
        c.box(rx, row_y, rw, pitch * float(options.size()), worktop, 9);
        for (int i = 0; i < int(options.size()); i++) {
            const auto& key = options[i];
            const float yy = row_y + pitch * i;
            const bool selected_part = p.slot(slot) == key;
            const bool fitted = s.garage.parts.slot(slot) == key;
            const float cy = yy + pitch / 2;
            if (selected_part) {
                c.box(rx, yy, rw, pitch, {.247f, .596f, .545f, 1}, 8);
                c.box(rx + 1.5f, yy + 1.5f, rw - 3, pitch - 3, selected, 7);
            } else if (i && p.slot(slot) != options[i - 1]) {
                c.rect(rx + 15, yy, rw - 30, 1, hair);
            }
            c.disc(rx + 22, cy, 7.5f, selected_part ? ice : Color{.396f, .482f, .52f, 1});
            c.disc(rx + 22, cy, 6, selected_part ? selected : worktop);
            if (selected_part) c.disc(rx + 22, cy, 3.8f, ice);
            c.text(rx + 42, cy + 6, 18, part_name(v, slot, key), white, selected_part ? Face::Bold : Face::Body, 0, rw - 218);
            const bool party = part_is_illegal(key);
            const string status = fitted ? "已装" : selected_part ? "预选" : "";
            c.text(rx + rw - 100, cy + 5, 15, status, ice, Face::Bold, 1);
            if (party) c.text(rx + rw - (status.empty() ? 100 : 141), cy + 5, 14, "派对限定", warning, Face::Body, 1);
            const int price = part_price(v, slot, key);
            c.text(rx + rw - 15, cy + 5, 17, fmt("¥%d", front_only ? (price + 1) / 2 : price),
                   selected_part ? ice : white, Face::Bold, 1, 79);
            c.hit(Action::GarageCommand, G::option + i, rx, yy, rw, pitch);
        }
    } else {
        for (int i = 0; i < 5; i++) {
            c.text(rx, row_y + pitch * (i + .6f), 16, slot_name(bike, i), dim);
            c.text(rx + rw, row_y + pitch * (i + .6f), 17, part_name(v, i, p.slot(i)), white, Face::Bold, 1);
            c.rect(rx, row_y + pitch * (i + 1) - 4, rw, 1, hair);
        }
    }
    const float line = bottom - (wide ? 300.f : 260.f), step = wide ? 50.f : g.in_library ? 42.f : 46.f;
    if (bike && !g.in_library) {
        c.text(rx, line - 10, 17, "机械设定", white, Face::Bold);
        if (!full) {
            c.text(rx + rw, line - 10, 15, "恢复联动和默认值", ice, Face::Body, 1);
            c.hit(Action::GarageCommand, G::reset_setup, rx + rw - 175, line - (wide ? 38.f : 32.f), 175, wide ? 38.f : 32.f);
        }
    }
    const bool complete = !t.assembly || resolve_assembly(*t.assembly).rideable;
    if (bike || t.assembly) {
        string rear = t.rear_tyre.empty() ? "跟随前轮"
                                          : part_name(v, 0, t.rear_tyre) + fmt("  ¥%d", (part_price(VehicleId::Bike, 0, t.rear_tyre) + 1) / 2);
        auto adjust = [&](int row, const string& label, const string& value, int code, bool changed) {
            float yy = line + step * row + (g.in_library ? step : 0.f);
            c.rect(rx, yy, rw, 1, hair);
            c.text(rx, yy + step * .5f + 5, 16, label, dim);
            const float key = wide ? 47.f : 55.f;
            const float controls = full ? 0.f : 2 * key + 18;
            c.text(rx + rw - controls, yy + step * .5f + 5, 16, value, changed ? ice : white, Face::Bold, 1,
                   rw - controls - 102);
            if (!full) {
                for (int i = 0; i < 2; ++i) {
                    const float center = rx + rw - key * .5f - (1 - i) * (key + 6);
                    c.box(center - key / 2, yy + 3, key, step - 6, slate, 6);
                    c.stroke(center - 6, yy + step / 2, center + 6, yy + step / 2, 2, white);
                    if (i) c.stroke(center, yy + step / 2 - 6, center, yy + step / 2 + 6, 2, white);
                    c.hit(Action::GarageCommand, code + i, center - key / 2, yy, key, step);
                }
            }
        };
        if (!bike && t.assembly) {
            const auto m = resolve_trail(*t.assembly);
            const auto& motor = m.motor;
            adjust(0, "发动机", motor.engine.empty() ? "未装" : trail::engine(motor.engine).name, 0, true);
            adjust(1, "变速箱",
                   !m.chain ? "动力未接通" : t.assembly->engaged ? fmt("手动五速    %d 挡起步", t.assembly->engaged) : "自动五速",
                   0, true);
            adjust(2, "前叉与后减震",
                   (motor.fork.empty() ? string("未装") : part_name(v, 2, motor.fork)) + "    " +
                       (motor.shock.empty() ? string("未装") : part_name(v, 2, motor.shock)),
                   0, true);
        } else if (t.assembly) {
            auto m = resolve_assembly(*t.assembly);
            auto brake = [&](const string& key) { return key.empty() ? string("无") : part_name(v, 2, key); };
            adjust(0, "前刹与后刹", brake(m.front_brake) + "    " + brake(m.rear_brake), 0, true);
            adjust(1, "传动", m.chain ? fmt("牙盘 %d 齿    飞轮 %d 齿    共 %d 挡", m.ring, m.cog, int(m.cogs.size())) : "未接通",
                   0, true);
            adjust(2, "自由组装", fmt("已装 %d 件    ", int(t.assembly->items.size())) + (complete ? "可上路" : "草稿"), 0, true);
        } else {
            adjust(0, "后轮轮胎", rear, G::rear_prev, t.rear_tyre != s.garage.tuning.rear_tyre);
            adjust(1, "制动力分配",
                   t.front_brake_share ? fmt("前 %.0f%%   后 %.0f%%", 100 * t.front_brake_share, 100 * (1 - t.front_brake_share))
                                       : "自动",
                   G::front_less, t.front_brake_share != s.garage.tuning.front_brake_share);
            adjust(2, "传动比", t.drive_ratio ? fmt("%.3f", t.drive_ratio) : fmt("随齿组  %.3f", fitted_drive_ratio(p)),
                   G::gear_less, t.drive_ratio != s.garage.tuning.drive_ratio);
        }
    } else {
        const float my = g.in_library ? row_y + 4 * pitch + 118 : line - 16;
        const float end = g.in_library ? bottom - 89 : line + 3 * step;
        if (g.in_library || g.show_bench) metrics(c, compare(s, g, p, full ? -1 : slot), rx, my, rw, end - my, change);
        else {
            c.box(rx, my, rw, end - my, slate, 9);
            c.text(rx + 16, my + 29, 16, change ? "准备换上" : "当前配装", ice, Face::Bold);
            c.text(rx + 16, my + 65, 22, part_name(v, slot, p.slot(slot)), white, Face::Bold, 0, rw - 32);
            c.text(rx + 16, my + 97, 15, bench_note(g, change, slot, false), dim, Face::Body, 0, rw - 32);
            if (slot == 0 && end - my > 141)
                c.text(rx + 16, my + 130, 14, "自由组装可独立更换前后胎与制动", dim, Face::Body, 0, rw - 32);
        }
    }

    const bool writing = g.pending == G::save || g.pending == G::restore || g.pending == G::remove || g.naming;
    const auto swap = budget_swap(v, p, full ? -1 : slot, s.garage.budget_class, t);
    const bool rebalance = !t.assembly && !budget.valid && swap && summarize_build(v, *swap, s.garage.budget_class, t).valid;
    const string ok = g.naming ? "保存名称" : g.pending == G::remove ? "确认移除" : g.pending == G::restore ? "确认恢复默认"
                    : g.pending == G::save ? "确认覆盖" : !complete ? "待组装" : budget.illegal ? "派对限定"
                    : rebalance ? "退回部分零件" : !budget.valid ? "超出预算" : full ? "应用配装"
                    : change ? "确认装上" : "已装上";
    const string note = g.naming ? (g.name.empty() ? "输入名称，回车保存" : g.name + "_")
                      : g.pending == G::remove ? "从配装库移除「" + g.selection(v).name + "」？实车保持不变"
                      : g.pending == G::restore ? "将「" + g.selection(v).name + "」恢复为默认配装？"
                      : g.pending == G::save ? "用当前实车覆盖「" + g.selection(v).name + "」？"
                      : rebalance ? "保留选中部件，其余部分零件将换回原厂。"
                      : !complete ? (bike ? "点击继续组装，补齐车架和两个车轮。" : "点击继续组装，补齐车架、车轮与悬挂。")
                      : g.in_library && !change ? "选择另一套方案即可对比。"
                      : !summary.empty() ? summary : bench_note(g, change, slot, bike);
    if (g.in_library || (!feedback && (writing || change || g.show_bench || !complete)))
        c.text(rx, bottom - 66, 15, note, writing ? warning : dim, Face::Body, 0, rw);
    const float third = (rw - 12) / 3;
    const bool choosing = writing || change || full || g.pending >= 0;
    if (choosing) button(c, G::cancel, rx, bottom - 49, third * .72f, 49, writing || g.in_library ? "取消" : "放弃修改");
    else button(c, 0, rx, bottom - 49, third, 49, challenge ? "返回挑战" : "返回", slate, Action::Back);
    const bool enable = writing || rebalance || (complete && budget.valid && (change || full));
    if (choosing)
        primary_button(c, rebalance && !writing ? G::rebalance : G::confirm, rx + third * .72f + 6, bottom - 49,
                       third * 1.23f, 49, ok, enable ? Action::GarageCommand : Action::None);
    const bool test = g.can_test && !writing && complete;
    const string test_label = test ? (g.repeat ? "重试原路段" : "临时试骑")
                                   : writing ? "编辑中" : !complete ? "试骑缺件" : "试骑条件";
    if (test && !choosing) primary_button(c, G::test_section, rx + third + 6, bottom - 49, rw - third - 6, 49, test_label);
    else
        button(c, G::test_section, rx + (choosing ? third * 1.95f + 12 : third + 6), bottom - 49,
               choosing ? third * 1.05f : rw - third - 6, 49, test_label, test ? selected : slate,
               writing ? Action::None : Action::GarageCommand);
    if (!g.in_library) {
        const float ty = line + step * 3 + 3;
        button(c, G::undo_setup, rx, ty, 76, 36, "撤销", slate, g.can_undo(s.garage.tuning) ? Action::GarageCommand : Action::None);
        button(c, G::redo_setup, rx + 82, ty, 76, 36, "重做", slate, g.can_redo(s.garage.tuning) ? Action::GarageCommand : Action::None);
        const string why = room ? "按房间预算计价，确认后提交配装"
                         : !bike ? (change ? "尚未装上，取消可放弃预选" : "点车上部件比较性能")
                         : !change ? "点击车上部件换件"
                         : t.drive_ratio != s.garage.tuning.drive_ratio && t.drive_ratio > 0 ? "齿比越低，同车速下踏频越高"
                         : t.front_brake_share != s.garage.tuning.front_brake_share ? "前后轮分别受各自抓地力限制"
                         : t.rear_tyre != s.garage.tuning.rear_tyre ? "前轮影响转向，后轮影响驱动"
                         : p.tyres != s.garage.parts.tyres ? "公路看滚阻，雨天和碎石弯看抓地"
                         : p.gears != s.garage.parts.gears ? "换齿组会改变轮上推力和踏频"
                         : p.brakes != s.garage.parts.brakes ? "制动力还受轮胎抓地力限制"
                         : p.sprint != s.garage.parts.sprint ? "冲刺强度与体力消耗会一起变化" : "尚未装上，取消可放弃预选";
        if (bike || room) c.text(rx + rw, ty + 23, 14, why, dim, Face::Body, 1, rw - 166);
    }
    if (!s.input.touch_ui && s.ride.toast_text.empty() && wide) {
        const char* navigation = !g.in_library && s.garage.slot == 0 ?
                                   (result_drill ? "练习沿用本局车型     上下选择项目" : "左右换车     上下选择项目")
                               : s.input.controller ? "方向键选择"
                               : g.in_library ? "方向键选方案" : "方向键选择零件";
        const char* actions = s.input.controller ? "A 装上     按右摇杆查看整车     肩键切换页面     B 返回"
                            : g.in_library ? "Ctrl+C 复制     Ctrl+V 收藏     Enter 装上"
                            : challenge ? "Enter 装上     Q 返回挑战     E 调整实车预算"
                                        : "Enter 装上     V 查看整车     Q 和 E 调整预算     T 试骑路段     Tab 返回";
        c.text(x, bottom + 25, 14, navigation, dim);
        c.text(x + c.measure(navigation, 14, Face::Body) + 20, bottom + 25, 14, actions, dim);
    }
    c.w = old_w;
    c.h = old_h;
}
} // namespace

void draw_garage_parts(Canvas& c, const HudState& s) {
    // Near-square windows can be too short for a stacked layout. Scale both
    // dimensions together so normalized pointer coordinates remain unchanged.
    const float canvas_w = c.w, canvas_h = c.h;
    if (c.w < 860 && c.h < 884) {
        const float factor = std::min(860.f / c.w, 884.f / c.h);
        c.w *= factor;
        c.h *= factor;
    }
    const GarageState empty{};
    const auto& g = s.garage.state ? *s.garage.state : empty;
    if (g.view.open) {
        c.w = canvas_w;
        c.h = canvas_h;
        return inspect_vehicle(c, s, g);
    }
    if (!g.styling) {
        c.w = canvas_w;
        c.h = canvas_h;
        return vehicle_workspace(c, s, g);
    }
    const bool wide = c.w >= 859;
    const float w = std::min(wide ? c.w - 64 : c.w - 28, wide ? 1360.f : 600.f);
    const float h = std::min(c.h - 44, wide ? 772.f : 910.f);
    const float x = (c.w - w) / 2, y = std::max(0.f, (c.h - h - 44) / 2);
    const float top = y + 68, bottom = y + h;
    const float left_w = wide ? w * .54f : w;
    const float right_x = wide ? x + left_w + 30 : x;
    const float right_w = w - (right_x - x);
    const float left_h = wide ? bottom - top : std::min(351.f, h - 540);
    const float right_y = wide ? top : top + left_h + 9;
    const float right_h = bottom - right_y;

    c.rect(0, 0, c.w, c.h, ink);
    c.chevron(x + 7, y + 31, -1, ice);
    c.text(x + 24, y + 39, wide ? 24.f : 19.f, "车库", white, Face::Bold);
    c.hit(Action::Back, 0, x - 6, y + 5, 94, 51);
    auto cmd = [&](int code, float a, float b, float width, float height, const string& title, Color bg = slate) {
        button(c, code, a, b, width, height, title, bg, Action::Style);
    };
    const auto* menu = style_menu(s.ride.vehicle);
    c.text(x + w, y + 38, 19, s.ride.vehicle == VehicleId::Bike ? "自行车外观" : "摩托车外观", white, Face::Bold, 1);
    const auto paint = vehicle_paint(s.ride.vehicle, g.pending_paint);
    diagram(c, s, g, s.garage.parts, {paint.r, paint.g, paint.b, 1}, x, top, left_w, left_h - 56, -1);
    cmd(G::rotate_left, x, top + left_h - 48, 88, 44, "向左转");
    cmd(G::rotate_right, x + left_w - 88, top + left_h - 48, 88, 44, "向右转");
    button(c, V::Open, x + 96, top + left_h - 48, left_w - 192, 44, "查看整车", selected, Action::GarageView);
    const float rx = right_x, rw = right_w, pitch = std::min(66.f, (right_h - 215) / 5);
    for (int i = 0; i < 5; ++i) {
        float row = right_y + i * pitch;
        const auto& item = menu[i];
        c.box(rx, row, rw, pitch - 5, i == g.style_row ? selected : slate);
        c.text(rx + 16, row + pitch * .5f + 3, 16, item.title, dim, Face::Body, 0, rw * .38f);
        c.text(rx + rw - 45, row + pitch * .5f + 3, 17, item.names[g.pending_style[i]], white, Face::Bold, 1, rw * .44f);
        c.chevron(rx + rw - 23, row + pitch * .5f - 2, 1, ice);
        c.hit(Action::Style, -(i + 1), rx, row, rw * .4f, pitch - 5);
        c.hit(Action::Style, i + 1, rx + rw * .4f, row, rw * .6f, pitch - 5);
    }
    const float py = right_y + 5 * pitch + 13;
    c.text(rx, py + 19, 17, "车架涂装", g.style_row == 5 ? ice : white, Face::Bold);
    c.text(rx + rw, py + 19, 17, paint.name, white, Face::Bold, 1);
    const auto colors = bike_paints();
    const float gap = (rw + 6) / float(colors.size());
    for (std::size_t i = 0; i < colors.size(); ++i) {
        const auto p = vehicle_paint(s.ride.vehicle, colors[i].id);
        const auto px = rx + i * gap;
        c.box(px, py + 34, gap - 6, 52, paint.id == p.id ? ice : slate);
        c.box(px + 4, py + 38, gap - 14, 44, {p.r, p.g, p.b, 1}, 5);
        if (!g.awards.allowed(p.id)) {
            c.box(px + gap / 2 - 14, py + 47, 22, 25, ink);
            c.text(px + gap / 2 - 3, py + 65, 13, "锁", white, Face::Bold, .5f);
        }
        c.hit(Action::Style, G::color_start + int(i), px, py + 34, gap - 6, 52);
    }
    string note = paint.id == "amethyst" ? fmt("%s    金牌 %d 枚，需 6 枚或 1 枚作者奖牌", g.awards.allowed(paint.id) ? "已解锁" : "预览", g.awards.gold)
                : paint.id == "obsidian" ? fmt("%s    作者奖牌 %d 枚，需 1 枚", g.awards.allowed(paint.id) ? "已解锁" : "预览", g.awards.author)
                : "保存后上路，外观不会改变性能";
    c.text(rx, py + 116, 15, note, dim, Face::Body, 0, rw);
    cmd(G::cancel_style, rx, bottom - 52, rw * .36f, 52, "取消");
    primary_button(c, G::apply_style, rx + rw * .36f + 8, bottom - 52, rw * .64f - 8, 52,
                   g.awards.allowed(paint.id) ? "保存外观" : "保留原涂装并保存", Action::Style);
    c.w = canvas_w;
    c.h = canvas_h;
}

void draw_sound(Canvas& c, const HudState& s) {
    const auto& g = s.garage;
    const float ow = c.w, oh = c.h;
    const bool wide = ow > oh * 1.23f;
    const float scale = wide ? std::max(970.f / ow, 620.f / oh) : std::max(438.f / ow, 930.f / oh);
    c.w *= scale;
    c.h *= scale;
    const float w = std::min(wide ? 1110.f : 570.f, c.w - 28);
    const float x = (c.w - w) / 2, y = (c.h - (wide ? 592 : 905)) / 2;
    const float right = x + w, top = y + 80, lw = wide ? w * .48f : w;
    const float rx = wide ? x + lw + 28 : x, ry = wide ? top : top + 350, rw = right - rx;
    const int slot = g.audio_preview_slot;
    const auto& sound = sound_slots[slot];
    const auto stored = g.sources[slot] == SoundSource::Player || g.sources[slot] == SoundSource::Unreadable;
    c.rect(0, 0, c.w, c.h, ink);
    c.chevron(x + 10, y + 33, -1, ice);
    c.text(x + 27, y + 41, 21, g.sound_only ? "声音" : "车库", white, Face::Bold);
    c.hit(Action::Back, 0, x, y, 90, 61);
    if (!g.sound_only) {
        const char* tabs[] = {"装车", "驾驶调校", "声音", "骑手皮肤"};
        const float tw = std::min(112.f, (w - 86) / 4);
        for (int i = 0; i < 4; ++i) {
            const float tx = right - (4 - i) * tw;
            c.text(tx + tw / 2, y + 39, 17, tabs[i], i == 2 ? ice : dim, Face::Bold, .5f, tw - 5);
            if (i == 2) c.rect(tx + 8, y + 55, tw - 16, 3, ice);
            c.hit(i == 3 ? Action::Skins : Action::Tab, i == 3 ? 0 : i, tx, y, tw, 58);
        }
    } else c.text(right, y + 40, 16, "调整后立即生效", ice, Face::Body, 1);
    c.rect(x, y + 60, w, 1, hair);
    const auto& mix=g.audio_mix;
    const int scope=g.audio_scope;
    const auto& setting=mix.slots[scope][slot];
    const bool packs=g.audio_row>=PackAll, levels=!packs && g.audio_row>=10;
    const float pitch=wide?76:52, cell=(lw+7)/3;
    auto arrow=[&](int row, int d, float ax, float cy, float h) {
        c.chevron(ax,cy,float(d),ice);
        c.hit(Action::Adjust,(row+1)*d,ax-21,cy-h/2,42,h);
    };
    c.text(x,top+25,19,"自定义音效",white,Face::Bold);
    c.text(x+111,top+25,15,fmt("%d 项",g.custom_wav_count),dim);
    const float sx=x+lw-164;
    c.box(sx,top,164,38,g.audio_row==7?selected:slate,8);
    c.text(sx+82,top+25,17,scope_names[scope],ice,Face::Bold,.5f);
    c.hit(Action::Select,7,sx+42,top,80,38);
    for(int d:{-1,1}) arrow(7,d,sx+82+61*d,top+19,38);
    for (int i = 0; i < SoundCount; ++i) {
        const float a = x + i % 3 * cell, b = top + 42 + i / 3 * pitch;
        const auto source = g.sources[i];
        const auto custom = source == SoundSource::Player || source == SoundSource::Pack;
        const char* origin = source == SoundSource::Player ? "个人副本" : source == SoundSource::Pack ? "音效包"
                           : source == SoundSource::Unreadable ? "副本不可读" : scope ? "沿用全局" : "原版";
        c.box(a, b, cell - 7, pitch - 7, slot == i ? selected : worktop, 8);
        if (i == slot) c.box(a, b + 8, 3, pitch - 23, ice, 1.5f);
        const float cy = b + (pitch - 7) * .5f;
        c.text(a + 13, cy - 4, 17, sound_slots[i].name, white, Face::Bold, 0, cell - 25);
        c.disc(a + 17, cy + 13, 3, source == SoundSource::Unreadable ? warning : custom && g.audio_use_custom ? ice : dim);
        c.text(a + 28, cy + 18, 14, origin, custom && g.audio_use_custom ? ice : dim);
        c.hit(Action::SoundSlotPick, i, a, b, cell - 7, pitch - 7);
    }
    const float strip=top+4*pitch+44, half_row=(lw-8)/2;
    for(int i=0;i<2;++i) {
        const int row=i+8;
        const float a=x+i*(half_row+8);
        c.box(a,strip,half_row,43,g.audio_row==row?selected:slate,8);
        const string value=i?(setting.volume<0?"默认音量":fmt("音量 %d%%",setting.volume)):slot_labels[int(setting.mode)];
        c.text(a+half_row/2,strip+27,16,value,ice,Face::Bold,.5f,half_row-75);
        if(!i) c.hit(Action::Select,row,a+42,strip,half_row-84,43);
        for(int d:{-1,1}) arrow(row,d,d<0?a+21:a+half_row-21,strip+21,43);
    }
    c.text(x,strip+67,15,string(sound.name)+"    "+sound.file,white,Face::Bold);
    c.text(x+lw,strip+67,15,!g.audio_active?"输出不可用":s.ride.muted || !g.audio_volume ? "静音中"
        : !mix.gains[int(sound_bus(slot))] ? "分类静音"
        : g.effective_sound.mode==SlotMode::Silent || !g.effective_sound.volume ? "本项静音"
        : g.effective_sound.mode==SlotMode::Original || !g.audio_use_custom ? "使用原版"
        : g.sources[slot]==SoundSource::Unreadable ? "副本不可读"
        : g.sources[slot]==SoundSource::Original ? (scope?"沿用全局":"使用原版"):"使用自定义音效",ice,Face::Bold,1);
    if(wide) c.text(x,strip+94,15,"逐车设置优先，未替换的音效沿用全局。",dim);
    const int panel=packs?2:levels?1:0;
    const float tabWidth=std::min(118.f,(rw-87)/3);
    for(int i=0;i<3;++i) {
        const float a=rx+tabWidth*i;
        c.text(a,ry+24,17,i==2?"音效包与地图":i?"分类混音":"播放与文件",i==panel?ice:dim,Face::Bold,0,tabWidth-6);
        if(i==panel) c.rect(a,ry+33,std::min(tabWidth-6,i==2?102.f:i?68.f:85.f),2,ice);
        c.hit(Action::SoundPanel,i,a-3,ry-7,tabWidth,46);
    }
    c.text(right,ry+24,16,"恢复默认",ice,Face::Bold,1);
    c.hit(Action::Reset,0,right-86,ry-7,86,46);
    if(packs) {
        const float unit=(wide?413.f:371.f)/7;
        for(int group=0;group<2;++group) {
            const auto baseline=ry+44+unit*(group?4:0)+unit*.62f;
            c.text(rx,baseline,16,group?"地图附带音频":"个人音效包  ZIP",ice,Face::Bold);
            c.text(right,baseline,15,group?"跟随音乐和环境音量":scope_names[scope],dim,Face::Body,1);
        }
        for(int row=PackAll;row<SoundRows;++row) {
            const bool on=row==MapMusic?mix.map_music:mix.map_ambient,focus=g.audio_row==row;
            const float a=ry+44+unit*(1+row-PackAll+(row>=MapMusic)),cy=a+(unit-5)*.5f;
            const char* name=row==PackAll?"整包导入":row==PackOne?"只导入所选项":row==PackExport?"导出本组":row==MapMusic?"地图配乐":"地图环境声";
            c.box(rx,a,rw,unit-5,focus?selected:slate,8);
            c.text(rx+14,cy+6,17,name,white,Face::Bold);
            if(row<MapMusic) {
                c.text(right-39,cy+6,16,row==PackAll?"仅替换包内同名项":row==PackOne?sound.name:"仅个人副本",dim,Face::Body,1,rw-188);
                c.chevron(right-19,cy,1,ice);
            } else {
                c.text(right-82,cy+6,16,on?"开启":"关闭",on?ice:dim,Face::Body,1);
                c.box(right-69,cy-12,52,24,on?ice:dim,12);
                c.disc(right-(on?30:56),cy,9,worktop);
            }
            c.hit(Action::Select,row,rx,a,rw,unit-5);
        }
    }
    const char* labels[]={"总音量","全局静音","音源","试听","重新扫描","导入 WAV","移除副本"};
    const string values[]={fmt("%.0f%%",100*g.audio_volume),s.ride.muted?"开启":"关闭",
        g.audio_use_custom?"优先自定义":"只用原版",sound.name,"更新本机音效",
        string(stored?"替换":"用于")+sound.name+"    最长 30 秒",stored?sound.file:"无个人副本"};
    const int rows=levels?1+bus_count:7;
    const float rh=(wide?413.f:371.f)/rows;
    for(int i=0;!packs && i<rows;++i) {
        const int row=levels?10+i:i;
        const float a=ry+44+rh*i,cy=a+(rh-5)*.5f;
        const bool focus=g.audio_row==row, adjust=levels || i<4;
        const char* label=levels?(i?bus_labels[i-1]:"混音预设"):labels[i];
        const int preset=mix.preset();
        const string value=levels?(i?fmt("%d%%",mix.gains[i-1]):preset>=0?audio_presets[preset].name:"自定义"):values[i];
        c.box(rx,a,rw,rh-5,focus?selected:slate,8);
        c.text(rx+14,cy+6,17,label,row==6 && stored?warning:white,Face::Bold);
        const float left=rx+122;
        if(levels && i) {
            const float width=rw-260;
            c.box(left+25,cy-2,width,4,worktop,2);
            if(mix.gains[i-1]) c.box(left+25,cy-2,width*mix.gains[i-1]*.01f,4,focus?ice:dim,2);
        }
        c.text(right-(adjust?49:19),cy+6,16,value,focus?ice:dim,Face::Bold,1,rw-185);
        if((levels && !i) || (!levels && i)) c.hit(Action::Select,row,rx,a,rw,rh-5);
        if(adjust) for(int d:{-1,1}) arrow(row,d,d<0?left:right-23,cy,rh-5);
    }
    const float foot=ry+rows*rh+69;
    const auto hint = packs ? "选择范围和音效后导入。地图配乐只在自动配乐时生效。"
        : s.input.touch_ui ? "轻触箭头调整，轻触试听播放所选音效"
        : s.input.controller ? "方向键选择与调整    A 确认    B 返回" : "上下选择项目和分类    左右调整    Enter 确认    Esc 返回";
    const auto& feedback = s.ride.toast_text;
    c.text(wide ? x : rx, foot, 15, feedback.empty() ? hint : feedback, feedback.empty() ? dim : ice,
           Face::Body, 0, w);
    if (g.sound_prompt != SoundPrompt::None) {
        if (c.buttons) c.buttons->clear();
        const bool reset = g.sound_prompt == SoundPrompt::Reset, remove = g.sound_prompt == SoundPrompt::Remove;
        const float bw = std::min(w, 515.f), bx = (c.w - bw) / 2, by = (c.h - 234) / 2;
        c.rect(0, 0, c.w, c.h, {.008f, .014f, .021f, .78f});
        c.box(bx, by, bw, 234, slate, 14);
        const bool pack=g.sound_prompt==SoundPrompt::Pack || g.sound_prompt==SoundPrompt::PackSlot;
        const string title = pack ? string("导入到")+scope_names[scope]+"？" :
            reset ? "恢复默认声音？" : string(remove ? "移除" : "替换") + sound.name + "的个人副本？";
        c.text(bx + 20, by + 40, 22, title, white, Face::Bold, 0, bw - 40);
        if(pack) {
            c.text(bx+20,by+76,16,g.sound_prompt==SoundPrompt::Pack?"用包内同名项替换个人副本，其他项不变。":
                string("只导入")+sound.name+"    "+sound.file,white,Face::Body,0,bw-40);
            c.text(bx+20,by+104,15,"旧副本保留在 removed，导入后启用自定义音效。",dim,Face::Body,0,bw-40);
            c.text(bx+20,by+131,15,"ZIP 根目录放 WAV，每项最长 30 秒，合计限 64 MiB。",dim,Face::Body,0,bw-40);
        } else {
        c.text(bx + 20, by + 76, 16, reset ? "恢复均衡混音与原版音效，保留总音量和静音。" : string(scope_names[scope])+"    "+sound.file, white);
        c.text(bx + 20, by + 104, 15, reset ? "自定义音效和导入原件都会保留。" : "旧副本移入对应目录的 removed 文件夹。", dim, Face::Body, 0, bw - 40);
        if (!reset) c.text(bx + 20, by + 131, 15, remove ? "原文件保留，未替换的逐车声音沿用全局。" : "选择有效 WAV 后才会替换，导入原件保持不变。", dim, Face::Body, 0, bw - 40);
        }
        const float half = (bw - 48) / 2;
        button(c, 0, bx + 20, by + 162, half, 51, "取消", !g.sound_confirm ? selected : worktop, Action::SoundDecision);
        button(c, 1, bx + 28 + half, by + 162, half, 51, reset ? "确认恢复" : remove ? "确认移除" : "选择文件",
               g.sound_confirm ? selected : worktop, Action::SoundDecision);
    }
    c.w = ow;
    c.h = oh;
}

void draw_drawer(Canvas& c, const HudState& s) {
    if (s.garage.open && s.garage.tab == 2) return draw_sound(c, s);
    const float w = std::min(c.w, 490.f), edge = w - 30;
    const float y = std::max(22.f, (c.h - 650) * .4f);
    c.rect(0, 0, c.w, c.h, {0, 0, .02f, .28f});
    c.rect(0, 0, w, c.h, ink);
    c.chevron(34, y + 19, -1, ice);
    c.text(57, y + 29, 26, "车库与调校", white, Face::Bold);
    c.text(edge - (s.input.touch_ui ? 0 : 44), y + 26, 15, "返回", dim, Face::Body, 1);
    if(!s.input.touch_ui) keycap(c,edge,y+20,s.input.controller?"B":"Esc",ice);
    c.hit(Action::Back, 0, 0, y - 6, w, 56);

    const char* tabs[] = {"装车", "驾驶调校", "声音", "骑手皮肤"};
    const float tw = (w - 48) / 4;
    for (int i = 0; i < 4; ++i) {
        float x = 24 + i * tw;
        if (s.garage.tab == i) c.rect(x, y + 100, tw, 3, blue);
        c.text(x + tw / 2, y + 85, 17, tabs[i], s.garage.tab == i ? white : dim, Face::Bold, .5f);
        c.hit(i == 3 ? Action::Skins : Action::Tab, i == 3 ? 0 : i, x, y + 51, tw, 52);
    }
    const bool bike = s.ride.vehicle == VehicleId::Bike;
    c.text(30, y + 138, 15, "实车调校立即生效，不占改装预算", ice, Face::Body, 0, w - 154);
    c.text(edge, y + 138, 15, "恢复默认", white, Face::Bold, 1);
    c.hit(Action::Reset, 0, edge - 90, y + 107, 96, 45);
    const char* tuning[] = {"预设", "胎压", "制动力度", "转向响应", "传动微调"};
    const float pitch = std::min(62.f, (c.h - y - 279) / 5);
    for (int i = 0; i < 5; ++i) {
        const float top = y + 156 + i * pitch;
        const bool sel = i == s.garage.tuning_row;
        c.box(20,top,w-40,pitch-4,sel?garage_selected:garage_slate,8);
        if(sel) c.box(20,top+8,3,pitch-20,accent,1.5f);
        const string val = i ? fmt("%+.0f%%", 100 * s.garage.tuning.param(i - 1)) : s.garage.tuning_preset_label;
        c.text(33, top + pitch * .5f + 5, 16, tuning[i], sel ? white : dim);
        c.text((w + 98) * .5f, top + pitch * .5f + 5, 16, val, white, Face::Bold, .5f, w - 215);
        c.hit(Action::Select, i, 20, top, w - 40, pitch - 3);
        for (int d : {-1, 1}) {
            float x = d == -1 ? 145 : edge - 10;
            c.box(x-17,top+pitch*.5f-18,34,33,ink,8);
            c.chevron(x,top+pitch*.5f-1,float(d),sel?ice:white);
            c.hit(Action::Adjust, (i + 1) * d, x - 22, top, 44, pitch - 3);
        }
    }
    {
        constexpr const char* help[]{"选择一组调校，单项调整后显示自定义",
            "改变轮胎的抓地和滚动表现","调整制动力度，留意制动距离",
            "改变转向输入的响应","微调传动，留意下方的速度变化"};
        c.text(30,y+156+pitch*5+22,14,help[std::clamp(s.garage.tuning_row,0,4)],dim,Face::Body,0,w-60);
        const auto bt = build_tuned_vehicle(s.ride.vehicle, s.garage.parts, s.garage.tuning);
        c.text(30, c.h - 83, 15,
               fmt("公路 %.1f    %s %.1f km/h", bt.road_speed * 3.6, bike ? "冲刺" : "增压", bt.sprint_speed * 3.6), ice);
        c.text(30, c.h - 56, 14,
               fmt("抓地 %.2f   制动 %.2f   转向 %.2f   动力 %.2f", bt.road_grip, bt.brake_power, bt.steer_scale, bt.force),
               dim, Face::Body, 0, w - 60);
    }
    if (!s.ride.toast_text.empty() || s.ride.loading_map) return;
    c.text(30, c.h - 24, 14,
           s.input.touch_ui ? "轻触箭头调整，轻触顶部返回"
           : s.input.controller ? "肩键切页    上下选择    左右调整    Y 恢复默认"
                                : "[ ] 切换分页    ← → 调整",
           dim, Face::Body, 0, w - 60);
}

} // namespace forzero::hud
