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

void diagram(Canvas& c, const HudState& s, const G& g, Color paint, float x, float y,
             float w, float h, int slot) {
    const bool bike = s.ride.vehicle == VehicleId::Bike;
    const bool inspect = g.view.open;
    const float k = std::min(w / (bike ? 566.f : 586.f), (h - (inspect ? 170 : 0)) / (inspect ? 289 : 320)) * g.view.zoom;
    const float mid = x + w * (.5f + g.view.x);
    auto px = [&](float a) { return mid + (a - 302) * k; };
    auto py = [&](float b) { return y + h * (.5f + g.view.y) + (b - 151) * k; };
    // Continuous studio backdrop. The floor fades in below the hubs.
    c.gradient(x, y, w, h, {.626f, .709f, .745f, 1}, {.578f, .656f, .677f, 1}, 10);
    const float floor = std::clamp(py(156), y + 10, y + h - 10);
    c.gradient(x, y + 10, w, floor - y - 10, {1, 1, .98f, 0}, {1, 1, .98f, .76f});
    c.gradient(x, floor, w, y + h - floor - 10, {1, 1, .98f, .76f}, {1, 1, .98f, 0});
    const bool empty = g.models && g.models->get(s.ride.vehicle).empty();
    if (empty && (inspect || g.in_library || g.styling))
        c.text(mid, py(145), 18, "尚未安装零件", ink, Face::Bold, .5f, w - 24);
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
    if (!empty && g.models && s.garage.preview && w > 0 && h > 0) {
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
    if (g.styling || g.view.pure || (!inspect && g.in_library)) return;
    // Project the wheel as it turns, including the shear of the side camera.
    auto outline = [&](float hub, bool missing = false) {
        auto at = [&](int index) {
            const float angle = index * float(kPi) / 36;
            const float r = radius + (bike ? .007f : .014f);
            return GarageModels::side(hub + r * std::cos(angle), radius + r * std::sin(angle), 0, g.angle);
        };
        auto p = at(0);
        for (int i = 1; i <= 72; ++i) {
            auto q = at(i);
            if (!missing || i % 3 != 0)
                c.stroke(px(p.x), py(p.y), px(q.x), py(q.y), missing ? 1.75f : 2.6f,
                         missing ? Color{.12f, .21f, .25f, .38f} : accent);
            p = q;
        }
    };
    if (!inspect) {
        // Project the installed hardware and the empty mounts alike. A rim is
        // a much larger target than its pin, especially on a touch screen.
        const int page = g.editor_page(), row = g.editor_focus();
        const int focus = !g.parts_open || g.show_bench ? -1
            : bike ? (page == 0 ? row : page == 1 ? (row < 2 ? 4 + row : -1) : std::min(8, 6 + row))
                   : page == 4 ? 3 + row / 2 : page == 2 ? 7 : page == 3 ? (row < 2 ? 10 + row : -1) : page * 5 + row;
        if (focus == 1 || !front_contact) outline(front_x, !front_contact);
        if (focus == 2 || !rear_contact) outline(rear_x, !rear_contact);
        if (empty) {
            const auto stem = GarageModels::side(.49f, .84f, 0, g.angle);
            const auto seat = GarageModels::side(-.26f, .81f, 0, g.angle);
            const auto crank = GarageModels::side(-.07f, .38f, 0, g.angle);
            const auto rear_hub = GarageModels::side(rear_x, radius, 0, g.angle);
            const auto front_hub = GarageModels::side(front_x, radius, 0, g.angle);
            auto link = [&](GarageModels::Point a, GarageModels::Point b) {
                c.stroke(px(a.x), py(a.y), px(b.x), py(b.y), 3, {.12f, .21f, .25f, .21f});
            };
            link(rear_hub, crank);
            link(seat, crank);
            link(seat, stem);
            link(stem, crank);
            link(stem, front_hub);
            if (bike) link(seat, rear_hub);
        }
        struct Mount { float x, y; int part; };
        constexpr Mount cycle[] = {
            {0.f, .81f, 0}, {.954f, .278f, 1}, {-.927f, .26f, 2}, {-.305f, .868f, 3},
            {.562f, .591f, 4}, {-.470f, .503f, 5}, {-.07f, .38f, 6}, {-.34f, .29f, 7}, {-.62f, .347f, 8}};
        constexpr Mount trail[] = {
            {.11f, .755f, 0}, {1.01f, .234f, 1}, {-.945f, .234f, 2}, {.75f, .558f, 3}, {-.388f, .614f, 4},
            {.045f, .445f, 5}, {-.20f, .81f, 6}, {-.182f, .424f, 7}, {-.42f, .375f, 8}, {-.68f, .263f, 9},
            {.751f, .33f, 10}, {-.615f, .462f, 11}};
        const int base = bike ? G::asm_bike_focus : G::asm_trail_focus;
        const float across = std::abs(front.x - rear.x);
        if (across < 115) {
            // At an end-on angle both axles project to the same point.
            c.hit(Action::GarageCommand, G::toggle_parts, mid - 62*k, y + h*.5f - 95*k, 124*k, 190*k);
            return;
        }
        for (int i = 1; i <= 2; ++i) {
            const auto hub = GarageModels::side(i == 1 ? front_x : rear_x, radius, 0, g.angle);
            const float half = k * std::min(across * .25f, radius * 232);
            const float height = k * radius * 216;
            const float direction = (front.x > rear.x) == (i == 1) ? 1.f : -1.f;
            c.hit(Action::GarageCommand, base + i, px(hub.x) + (direction - 1) * half / 2,
                  py(hub.y) - height, half, 2 * height);
            c.hit(Action::GarageCommand, base + i, px(hub.x) - (direction + 1) * half / 2,
                  py(hub.y) - height, half, 2 * height);
        }
        const auto* mounts = bike ? cycle : trail;
        const int count = bike ? int(std::size(cycle)) : int(std::size(trail));
        constexpr const char* drive[] = {"牙盘", "链条", "飞轮"};
        string caption;
        float cx = 0, cy = 0;
        for (int i = 0; i < count; ++i) {
            const auto& mount = mounts[i];
            const auto at = GarageModels::side(mount.x, mount.y, 0, g.angle);
            const float u = px(at.x), v = py(at.y);
            float span = std::clamp(k * 43, 40.f, 72.f);
            for (int j = 0; j < count; ++j) {
                if (i == j) continue;
                const auto b = GarageModels::side(mounts[j].x, mounts[j].y, 0, g.angle);
                span = std::min(span, k * std::max(std::abs(b.x - at.x), std::abs(b.y - at.y)));
            }
            c.hit(Action::GarageCommand, base + mount.part, u - span/2, v - span/2, span, span);
            const bool hover = !s.input.touch_ui && !s.input.controller &&
                std::abs(c.w * s.input.pointer_x - u) <= span/2 && std::abs(c.h * s.input.pointer_y - v) <= span/2;
            const bool active = focus == mount.part || hover;
            if (active && (caption.empty() || hover)) {
                caption = !bike ? G::trail_mount_titles[i] : i < 6 ? G::bike_mount_titles[i] : drive[i - 6];
                cx = u;
                cy = v;
            }
            const bool main = i < 3 || i == (bike ? 6 : 5) || i == (bike ? 4 : 3);
            const float r = std::min(span * .38f, active ? 10.f : main ? 7.f : 4.f);
            c.disc(u, v, r + 1.5f, white);
            c.disc(u, v, r, lettering);
            c.disc(u, v, r * .55f, active ? accent : main ? ice : white);
        }
        if (!caption.empty()) {
            const float tag = c.measure(caption, 15, Face::Bold) + 24;
            const float left = std::clamp(cx - tag/2, x + 8, x + w - tag - 8);
            const float top = cy - y < 53 ? cy + 15 : cy - 48;
            c.box(left, top, tag, 31, lettering, 8);
            c.text(left + tag/2, top + 21, 15, caption, white, Face::Bold, .5f);
        }
        return;
    }
    const auto tuning = g.candidate_tuning(s.ride.vehicle, s.garage.tuning);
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
        const float inset = bw / 2 + 13;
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
        const int part = int(V::Part) + i;
        c.hit(Action::GarageView, part, u - bw / 2, v - touch / 2, bw, touch);
        // In an end-on view the hubs can project onto each other. Only shrink
        // the overlapping model targets. The five labels stay full-size.
        float hit = touch;
        for (int j = 0; j < 5; ++j)
            if (i != j) hit = std::min(hit, std::max(std::abs(anchors[j].x - ax), std::abs(anchors[j].y - ay)));
        c.hit(Action::GarageView, part, ax - hit / 2, ay - hit / 2, hit, hit);
    }
}

// Use the simulation's wet and gravel functions so the comparison follows
// the loaded physics parameters.
struct Metric {
    const char* label;
    double before, after;
    bool lower;
    const char* suffix;
    bool neutral = false;
    double delta() const { return (std::round(after * 10) - std::round(before * 10)) / 10; }
    bool improved() const { return (delta() < 0) == lower && delta() != 0; }
};

std::vector<Metric> compare(const HudState& s, const G& g, const BikeParts& candidate) {
    const bool bike = s.ride.vehicle == VehicleId::Bike;
    const auto tune = g.candidate_tuning(s.ride.vehicle, s.garage.tuning);
    const auto before = build_vehicle_tuning(s.ride.vehicle, {});
    const auto after = build_tuned_vehicle(s.ride.vehicle, candidate, tune);
    std::vector<Metric> rows;
    rows.reserve(5);
    auto percent = [&](const char* label, auto f, bool lower = false) {
        rows.push_back({label, 100., 100 * f(after) / f(before), lower, "%"});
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
    const bool motor_edit = !bike && tune.assembly && g.parts_open && g.params;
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
    } else if (!bike && tune.assembly) {
        percent("低转推力", [](const auto& a) { return a.force * a.trail.low_torque * a.trail.reduction.front(); });
        percent("高转推力", [](const auto& a) { return a.high_force * a.trail.high_torque * a.trail.reduction.back(); });
        speed("铺装极速", [](const auto& a) { return a.drive_enabled ? a.road_speed : 0.; });
        percent("后轮碎石", [](const auto& a) { return a.rear_grip_profile().gravel_grip; });
        brake();
    } else {
        road();
        gravel();
        climb();
        wet();
        brake();
    }
    return rows;
}

void metrics(Canvas& c, const std::vector<Metric>& rows, float x, float y, float w, float h) {
    const float pitch = std::min(37.f, (h - 46) / float(rows.size()));
    const float a = x + w * .53f, b = x + w * .76f, d = x + w;
    c.text(x, y + 16, 16, "性能对比", white, Face::Bold);
    c.text(a, y + 16, 14, "原厂", dim, Face::Body, 1);
    c.text(b, y + 16, 14, "当前", ice, Face::Body, 1);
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
void bench_panel(Canvas& c, const G& g, float x, float y, float w, float h, bool bike) {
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
    c.text(x + 109, y + 26, 14, "与原厂对比", dim, Face::Body, 0, w - 212);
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
    const auto& reference = g.original;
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

// All controls act on the same vehicle, whether a part was fitted at the
// factory or added later. Only the focused row needs an accent background.
void assembly_panel(Canvas& c, const HudState& s, const G& g, const DrivingTuning& t, const AssemblyResult& m,
                    float x, float y, float w, float bottom) {
    const bool touch = s.input.touch_ui;
    const char* shift = touch ? "仪表旁点减挡或加挡" : s.input.controller ? "用未改绑的左右肩键换挡" : "逗号减挡，句号加挡";
    const auto& kit = *t.assembly;
    auto find = [&](const char* mount) { return find_component(kit, mount); };
    const int page = g.editor_page();
    const int e_focus = g.editor_focus();
    const int e_gear = g.editor_gear();
    const float third = (w - 12) / 3;
    auto action = [](bool b) { return b ? Action::GarageCommand : Action::None; };
    const bool motor = kit.vehicle == VehicleId::Trail;
    const char* tabs[] = {"车架与轮组", "制动", "传动"};
    constexpr std::array<const char*, G::trail_pages> motor_tabs{"车架轮组", "动力", "齿比", "制动", "悬挂"};
    const float tab = motor ? (w - 6 * (G::trail_pages - 1)) / G::trail_pages : third;
    for (int i = 0; i < (motor ? G::trail_pages : 3); i++) {
        auto xx = x + (tab + 6) * i;
        c.text(xx + tab/2, y + 28, 17, motor ? motor_tabs[i] : tabs[i], page == i ? ice : dim,
               Face::Bold, .5f, tab - 5);
        if (page == i) c.rect(xx + 9, y + 41, tab - 18, 3, ice);
        c.hit(Action::GarageCommand, (motor ? G::asm_trail_page : G::asm_road) + i, xx, y, tab, 46);
    }
    c.rect(x, y + 44, w, 1, hair);
    const float top = y + 54, foot = bottom - 146, step = (foot - top - 6) / 5;
    const float right = x + w;
    auto arrow = [&](int cmd, float cx, float yy, float dir, float height) {
        c.chevron(cx, yy + height/2, dir, ice);
        c.hit(Action::GarageCommand, cmd, cx - 23, yy, 46, height);
    };
    auto row = [&](int index, const string& label, const string& name, const string& price, int prev, int next,
                   int toggle, const string& act, bool on) {
        const float yy = top + step * index;
        const float h = step - 4;
        const bool focus = e_focus == index;
        if (focus) c.box(x, yy, w, h, selected);
        else c.rect(x + 9, yy + h, w - 18, 1, hair);
        c.text(x + 12, yy + h/2 + 5, 16, label, focus ? ice : dim, Face::Bold);
        arrow(prev, x + 91, yy, -1, h);
        const float cx = x + w/2 - 2;
        c.text(cx, yy + h/2 + (price.empty() ? 5 : -3), 17, name, on ? white : dim,
               Face::Bold, .5f, w - 238);
        if (!price.empty()) c.text(cx, yy + h/2 + 15, 14, price, ice, Face::Body, .5f, w - 238);
        const int target = next >= G::asm_cycle_next && next < G::asm_cycle_next + 6
            ? G::asm_bike_focus + next - G::asm_cycle_next
            : next >= G::asm_trail_next && next < G::asm_trail_next + 12
            ? G::asm_trail_focus + next - G::asm_trail_next : -1;
        if (target >= 0) {
            c.hit(Action::GarageCommand, target, x, yy, 68, h);
            c.hit(Action::GarageCommand, target, x + 114, yy, w - 232, h);
        }
        arrow(next, right - 95, yy, 1, h);
        c.text(right - 35, yy + h/2 + 5, 15, act, on ? dim : ice, Face::Bold, .5f);
        c.hit(Action::GarageCommand, toggle, right - 70, yy, 70, h);
    };
    auto cost = [&](const BikeComponent& item, int value) {
        string label = part_is_illegal(item.key) ? "娱乐" : "";
        if (g.show_prices) label += (label.empty() ? "" : "   ") + fmt("¥%d", value);
        return label;
    };
    auto mount = [&](int i) {
        auto item = find(G::bike_mounts[i]);
        int slot = component_slot(G::bike_mounts[i]);
        row(i % 4, G::bike_mount_titles[i], item ? part_name(VehicleId::Bike, slot, item->key) : "空",
            item ? cost(*item, component_price(*item)) : "",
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
            price = cost(*item, trail::price(*item));
        }
        if (i == 8) {
            const float yy = top + 3 * step;
            c.box(x, yy, w, step - 6, e_focus == 3 ? selected : worktop);
            c.text(x + 11, yy + step / 2 + 2, 16, "链条", e_focus == 3 ? ice : dim, Face::Bold);
            c.text(x + w * .46f, yy + step / 2 + 2, 16, item ? "已连接" : "已拆下", item ? white : dim, Face::Bold, .5f);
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
            primary_button(c, G::asm_trail_page, x, top + 4 * step, w, step - 6, "前往车架轮组");
        else
            hint(4, "调节范围", fmt("±%d%%    每格 %d%%", trail::trim_limit, trail::trim_step));
    } else if (motor && page == 2) {
        if (m.motor.gearbox.empty()) {
            hint(0, "变速箱", "未安装");
            primary_button(c, G::asm_trail_page + 1, x, top + step, w, step - 6, "前往动力");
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
                g.show_prices ? fmt("原厂 %d 齿    ¥%d", stock, stock == drive.teeth[gear] ? 0 : trail::gear_price) : fmt("原厂 %d 齿", stock),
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
        if (m.rideable && m.chain && !m.sprint) hint(4, "冲刺", "没有冲刺组件，仍可正常踩踏");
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
        hint(3, "刹停距离", "在性能页查看干地和雨天实测");
    } else {
        auto ring = find("ring");
        row(0, "牙盘", ring ? fmt("%d 齿", m.ring) : "空", ring && g.show_prices ? fmt("¥%d", component_price(*ring)) : "",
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
            }
        }
        float yy = top + 4 * step;
        button(c, G::asm_add_cog, x, yy, third, step - 6, "加一片飞轮", selected);
        button(c, G::asm_cog_less, x + third + 6, yy, (third - 6) / 2, step - 6, "−1 齿", slate, action(m.cog != 0));
        button(c, G::asm_cog_more, x + third * 1.5f + 9, yy, (third - 6) / 2, step - 6, "+1 齿", slate, action(m.cog != 0));
        button(c, G::asm_remove_cog, x + 2 * third + 12, yy, third, step - 6, "拆下所选", slate, action(m.cog != 0));
    }
    // Keep the adjustments for the selected component next to its parts.
    const int param = page == 0 ? (e_focus == 1 || e_focus == 2 ? 1 : 3)
                    : page == (motor ? 3 : 1) ? 2 : (motor && page == 4) ? 3 : 4;
    constexpr const char* labels[] = {"预设", "胎压", "制动力度", "转向响应", "传动微调"};
    c.rect(x, foot - 3, w, 1, hair);
    c.text(x + 12, foot + 25, 16, labels[param], white, Face::Bold);
    arrow(G::tune_less + param, x + 113, foot, -1, 42);
    c.text(x + 177, foot + 26, 16, fmt("%+.0f%%", 100*t.param(param - 1)), ice, Face::Bold, .5f);
    arrow(G::tune_more + param, x + 241, foot, 1, 42);
    c.text(right - 17, foot + 26, 16, "操控调校", dim, Face::Bold, 1);
    c.chevron(right - 5, foot + 21, 1, ice);
    c.hit(Action::Tab, 1, right - 111, foot, 111, 42);
    auto tip = [&]() -> const char* {
        if (param == 1) {
            const auto* tyre = find(e_focus == 1 ? "frontTyre" : "rearTyre");
            if (!tyre) return "装上轮胎后可以单独更换前后轮的型号。";
            const auto& key = tyre->key;
            if (key == "traction" || key == "mud") return "碎石路上抓地更稳，铺装路面滚阻稍大。";
            if (key == "race" || key == "road") return "适合铺装路面，驶上草地更容易打滑。";
            if (key == "usedSlick") return "干燥公路上滚阻小，雨天和碎石路上容易打滑。";
            if (key == "glue") return "娱乐配件，铺装路和碎石路上的抓地力都很强。";
            return e_focus == 1 ? "前轮抓地影响转向，前后轮可以混装。" : "后轮抓地影响驱动，前后轮可以混装。";
        }
        if (param == 2) {
            const auto& brake = e_focus == 0 ? m.front_brake : m.rear_brake;
            if (e_focus == 2) return "前轮占比越大，刹车时前轮分担的制动力越多。";
            if (brake == "frontDisc" || brake == "power") return "直线刹车更有力，带刹过弯时转向更吃力。";
            if (brake == "linked" || brake == "control") return "带刹过弯更灵活，直线制动力稍弱。";
            return "前后刹车都装好后，可以调整制动力分配。";
        }
        if (!motor) {
            if (page == 2) return "点飞轮选择起步挡，后齿越多越省力。";
            if (e_focus == 3) return "耐力巡航消耗体力更慢，爆发冲刺速度更高。";
            if (m.parts.frame == "aero") return "长直道上极速更高，起步加速稍慢。";
            if (m.parts.frame == "agile") return "转向更灵敏，爬坡时速度损失更小。";
            return "换车架可以改变爬坡和转向表现。";
        }
        if (page == 0 && !e_focus) return "车架影响起步加速和转向。";
        if (page == 0) return "软悬挂更适合碎石路，硬悬挂在铺装路上支撑更强。";
        if (page == 4) return "硬度改变支撑，阻尼改变回弹。";
        if (page == 2 || e_focus == 4) return "从动轮齿数越多，轮上推力越大，红线车速越低。";
        if (e_focus == 1) return "快响应增压推力更强，长效高转消耗更慢。";
        if (e_focus == 2) return "爬坡齿组低速推力更强，高速齿组适合长直道。";
        if (e_focus == 3) return "拆下链条后只能滑行。";
        return "低转扭矩适合起步，高转动力适合长直道。";
    };
    c.text(x + 12, foot + 69, 15, tip(), dim, Face::Body, 0, w - 24);
    button(c, G::asm_save_copy, x, bottom - 49, third, 48, "收藏这辆车", selected);
    button(c, G::stock, x + third + 6, bottom - 49, third, 48, "恢复原厂");
    button(c, G::asm_blank, x + 2*third + 12, bottom - 49, third, 48, "全部拆下");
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
    diagram(c, s, g, color, 0, 0, c.w, c.h, view.focus);
    if (!view.pure) {
        const bool bike = v == VehicleId::Bike;
        string title = bike ? "自行车" : "摩托车";
        if (g.in_library && !g.styling) title = g.selection(v).name;
        else if (!g.styling && !t.assembly && view.focus >= 0) title += "   " + part_name(v, view.focus, p.slot(view.focus));
        c.rect(0, 0, c.w, 67, ink);
        c.chevron(24, 33, -1, ice);
        c.text(41, 40, 18, "返回", white, Face::Bold);
        c.hit(Action::Back, 0, 0, 0, 88, 67);
        c.text(95, 40, 18, title, ice, Face::Bold, 0, c.w - 310);
        if (!g.styling)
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

void collection_panel(Canvas& c, const HudState& s, const G& g, float x, float y, float w, float bottom) {
    const auto v = s.ride.vehicle;
    const auto& list = (g.library ? *g.library : default_loadouts()).slots(v);
    const bool writing = g.naming || g.pending == G::remove || g.pending == G::restore || g.pending == G::save;
    const float right = x + w, pitch = (bottom - y - 244) / 4;
    c.text(x, y + 30, 21, "车辆收藏", white, Face::Bold);
    c.text(right - 80, y + 29, 16, fmt("第 %d 页，共 %d 页", g.selected / 4 + 1, int(list.size() + 3) / 4),
           dim, Face::Bold, .5f, 77);
    if (!writing && list.size() > 4) {
        for (int i = 0; i < 2; ++i) {
            const float cx = right - (i ? 20 : 140);
            c.chevron(cx, y + 23, i ? 1.f : -1.f, ice);
            c.hit(Action::GarageCommand, i ? G::next_page : G::previous_page, cx - 21, y, 42, 44);
        }
    }
    for (int i = 0; i < 4 && g.page_first() + i < int(list.size()); ++i) {
        const int j = g.page_first() + i;
        const auto& item = list[j];
        const float yy = y + 53 + pitch * i;
        const bool active = j == g.selected;
        if (active) c.box(x, yy, w, pitch - 4, selected);
        else c.rect(x + 10, yy + pitch - 4, w - 20, 1, hair);
        const auto paint = vehicle_paint(v, item.paint_id);
        c.disc(x + 20, yy + pitch/2 - 1, 9, dim);
        c.disc(x + 20, yy + pitch/2 - 1, 8, {paint.r, paint.g, paint.b, 1});
        const bool fitted = item.parts == s.garage.parts && item.tuning == s.garage.tuning &&
                            item.look == g.equipped_style && paint.name == s.garage.paint_name;
        const string status = !is_rideable(item.tuning) ? "缺件" : fitted ? "当前" : "";
        const float tail = g.show_prices ? 98.f : 14.f;
        c.text(x + 42, yy + pitch/2 + 4, 17, item.name, white, Face::Bold, 0, w - tail - 92);
        c.text(right - tail, yy + pitch/2 + 4, 15, status, fitted ? ice : warning, Face::Body, 1);
        if (g.show_prices) {
            const auto cost = summarize_build(v, item.parts, s.garage.budget_class, item.tuning);
            const double limit = g.prices_required ? g.event_limit : cost.limit;
            const bool blocked = (limit >= 0 && cost.total_price > limit) || (cost.illegal && !g.allow_entertainment);
            c.text(right - 12, yy + pitch/2 + 4, 16, fmt("¥%d", cost.total_price), blocked ? warning : ice, Face::Bold, 1);
        }
        if (!writing) c.hit(Action::GarageCommand, G::loadout + i, x, yy, w, pitch);
    }
    if (writing) {
        const string prompt = g.naming ? (g.name.empty() ? "输入新的车辆名称" : g.name + "_")
            : g.pending == G::remove ? "从收藏移除「" + g.selection(v).name + "」？"
            : g.pending == G::restore ? "将「" + g.selection(v).name + "」还原为默认配置？"
            : "用当前车辆覆盖「" + g.selection(v).name + "」？";
        c.text(x, bottom - 104, 18, prompt, g.naming ? white : warning, Face::Bold, 0, w);
        button(c, G::cancel, x, bottom - 49, w/2 - 4, 48, "取消");
        primary_button(c, G::confirm, x + w/2 + 4, bottom - 49, w/2 - 4, 48,
                       g.naming ? "保存名称" : g.pending == G::remove ? "移除" : g.pending == G::restore ? "还原" : "覆盖");
        return;
    }
    const float unit = (w - 12) / 3;
    button(c, G::save, x, bottom - 163, unit, 44, "用当前车覆盖");
    button(c, G::rename, x + unit + 6, bottom - 163, unit, 44, "重命名");
    button(c, g.selected < 4 ? G::restore : G::remove, right - unit, bottom - 163, unit, 44,
           g.selected < 4 ? "还原范例" : "移除");
    button(c, G::copy_setup, x, bottom - 113, unit, 44, "复制分享");
    button(c, G::paste_setup, x + unit + 6, bottom - 113, unit, 44, "粘贴收藏");
    button(c, G::duplicate, right - unit, bottom - 113, unit, 44, "收藏当前车");
    primary_button(c, G::confirm, x, bottom - 49, w, 48, is_rideable(g.selection(v).tuning) ? "使用这辆车" : "继续改这辆车");
}

void garage_navigation(Canvas& c, const G& g, float x, float y, float w, bool wide) {
    const int active = g.in_library ? 3 : g.show_bench ? 2 : g.parts_open ? 0 : -1;
    const char* labels[] = {"改装", "外观", "性能", "收藏"};
    constexpr int commands[] = {G::toggle_parts, G::open_style, G::toggle_bench, G::library_page};
    const float stride = std::min(w/4, wide ? 184.f : 144.f);
    const bool writing = g.naming || (g.in_library && g.pending >= 0);
    for (int i = 0; i < 4; ++i) {
        const float cx = x + w/2 + (i - 1.5f)*stride;
        const bool on = i == active;
        const bool enabled = !writing && !(i == 1 && g.in_library);
        const Color tint = !enabled ? hair : on ? ice : white;
        const float u = cx - 28, v = y + 27;
        if (on) c.box(cx - stride/2 + 4, y + 3, stride - 8, 48, selected, 10);
        if (i == 0) {
            for (int j = -1; j <= 1; ++j) {
                c.stroke(u - 10, v + 7*j, u + 10, v + 7*j, 2, tint);
                c.disc(u + (j ? -4 : 5), v + 7*j, 3, tint);
            }
        } else if (i == 1) {
            c.box(u - 11, v - 10, 16, 8, tint, 2);
            c.stroke(u + 4, v - 6, u + 9, v - 6, 2, tint);
            c.stroke(u + 9, v - 6, u + 9, v + 2, 2, tint);
            c.stroke(u + 9, v + 2, u - 2, v + 2, 2, tint);
            c.stroke(u - 2, v + 2, u - 2, v + 11, 4, tint);
        } else if (i == 2) {
            for (int j = 0; j < 3; ++j) c.box(u - 10 + 7*j, v + 1 - 6*j, 5, 8 + 6*j, tint, 2);
        } else {
            c.stroke(u - 8, v - 10, u + 8, v - 10, 2, tint);
            for (int d : {-1,1}) {
                c.stroke(u + 8*d, v - 10, u + 8*d, v + 10, 2, tint);
                c.stroke(u + 8*d, v + 10, u, v + 5, 2, tint);
            }
        }
        c.text(cx + 10, v + 6, 18, labels[i], tint, Face::Bold, .5f);
        if (enabled) c.hit(i == 1 ? Action::Style : Action::GarageCommand, commands[i], cx - stride/2 + 3, y, stride - 6, 54);
    }
}

void vehicle_workspace(Canvas& c, const HudState& s, const G& g) {
    const float old_w = c.w, old_h = c.h;
    const bool wide = c.w / c.h >= 1.15f;
    const bool side = g.parts_open || g.show_bench || g.in_library;
    const float scale = wide ? std::max(1040.f / c.w, 700.f / c.h)
                             : std::max(478.f / c.w, (side ? 1040.f : 736.f) / c.h);
    c.w *= scale;
    c.h *= scale;
    const float w = std::min(wide ? 1510.f : 832.f, c.w - (wide ? 50 : 28));
    const float h = std::min(c.h - 12, wide ? 820.f : side ? 1150.f : 875.f);
    const float x = (c.w - w)/2, y = (c.h - h)/2;
    const float right = x + w, top = y + 62, bottom = y + h - 104;
    const float panel_w = wide ? std::clamp(w * .42f, 442.f, 580.f) : w;
    const float panel_x = right - panel_w, panel_y = wide ? top : bottom - 500;
    const float stage_w = wide && side ? w - panel_w - 22 : w;
    const float stage_h = !wide && side ? panel_y - top - 8 : bottom - top;
    const auto v = s.ride.vehicle;
    const bool bike = v == VehicleId::Bike;
    const auto p = g.preview(v, s.garage.parts, -1);
    auto t = g.candidate_tuning(v, s.garage.tuning);
    const auto cost = g.show_prices || !g.allow_entertainment
                    ? summarize_build(v, p, s.garage.budget_class, t) : BudgetSummary{};
    const double limit = g.prices_required ? g.event_limit : cost.limit;
    const bool excess = limit >= 0 && cost.total_price > limit;
    if (g.parts_open && !g.show_bench && !g.in_library && !t.assembly)
        t.assembly = split_vehicle_assembly(v, p, t);
    const auto model = t.assembly ? resolve_assembly(*t.assembly) : AssemblyResult{};
    const bool complete = !t.assembly || model.rideable;
    const bool writing = g.naming || (g.in_library && g.pending >= 0);
    c.rect(0, 0, c.w, c.h, ink);

    // Navigation and history never move when the inspector opens.
    c.chevron(x + 11, y + 29, -1, ice);
    c.text(x + 27, y + 36, 19, s.garage.from_challenge ? "挑战" : "返回", white, Face::Bold);
    c.hit(Action::Back, 0, x - 4, y + 1, 89, 54);
    const bool can_switch = s.race.phase != TrialPhase::ResultPractice && !writing;
    const float title_x = x + w/2;
    c.text(title_x, y + 37, 23, bike ? "自行车" : "摩托车", white, Face::Bold, .5f);
    if (can_switch) {
        c.chevron(title_x + 55, y + 29, 1, ice);
        c.chevron(title_x - 55, y + 29, -1, ice);
        c.hit(Action::GarageCommand, G::switch_vehicle, title_x - 75, y + 2, 150, 53);
    }
    if (!g.in_library) {
        for (int i = 0; i < 2; ++i) {
            const bool enabled = i ? g.can_redo(s.garage.tuning) : g.can_undo(s.garage.tuning);
            if (!enabled) continue;
            const float cx = right - (i ? 27 : 84);
            c.text(cx, y + 35, 16, i ? "重做" : "撤销", ice, Face::Bold, .5f);
            c.hit(Action::GarageCommand, i ? G::asm_redo : G::asm_undo, cx - 27, y + 4, 54, 49);
        }
    }
    diagram(c, s, g, s.garage.paint_swatch, x, top, stage_w, stage_h, -1);
    const float edge = x + stage_w;
    const float controls = top + stage_h - 30;
    for (int i = 0; i < 2; ++i) {
        const float cx = i ? edge - 30 : x + 30;
        c.disc(cx, controls, 19, panel);
        c.chevron(cx, controls, i ? 1.f : -1.f, white);
        c.hit(Action::GarageCommand, i ? G::spin_right : G::spin_left, cx - 24, controls - 24, 48, 48);
    }
    c.box(edge - 89, top + 10, 78, 38, panel, 8);
    c.text(edge - 50, top + 35, 16, "放大", white, Face::Bold, .5f);
    c.hit(Action::GarageView, V::Open, edge - 96, top + 4, 91, 48);
    if (g.show_prices) {
        string status = fmt("整车 ¥%d", cost.total_price);
        if (limit >= 0) status += fmt("    预算 ¥%.0f", limit);
        if (excess) status += fmt("    超出 ¥%.0f", cost.total_price - limit);
        const float badge = std::min(stage_w - 116, c.measure(status, 16, Face::Bold) + 26);
        c.box(x + 11, top + 10, badge, 38, panel, 8);
        c.text(x + 24, top + 35, 16, status, excess ? warning : white, Face::Bold, 0, badge - 26);
    }
    if (!g.in_library) {
        const bool rerun = g.can_test && complete && !g.draft && !s.ride.loading_map;
        const int tools = int(bool(g.best)) + int(bool(g.rival)) + int(rerun);
        if (tools) {
            const float width = std::min(164.f, (stage_w - 115) / tools);
            float cx = x + stage_w/2 - (tools - 1)*width/2;
            auto tool = [&](int code, const string& title) {
                c.box(cx - width/2 + 3, controls - 19, width - 6, 38, panel, 9);
                c.text(cx, controls + 5, 15, title, white, Face::Bold, .5f, width - 18);
                c.hit(Action::GarageCommand, code, cx - width/2 + 3, controls - 22, width - 6, 44);
                cx += width;
            };
            if (g.best) tool(G::personal_best, "换上个人最佳");
            if (g.rival) tool(G::opponent, "换上对手配装");
            if (rerun) tool(G::test_section, g.repeat ? "重跑这一段" : "重跑刚才的路段");
        }
    }

    if (g.in_library) {
        collection_panel(c, s, g, panel_x, panel_y, panel_w, bottom);
    } else if (g.show_bench) {
        if (complete) {
            const float half = (bottom - panel_y - 76)/2;
            metrics(c, compare(s, g, p), panel_x + 9, panel_y + 6, panel_w - 18, half);
            bench_panel(c, g, panel_x, panel_y + half + 14, panel_w, half, bike);
        } else {
            c.text(panel_x + panel_w/2, panel_y + 100, 18, "装齐上路需要的零件后可查看性能", dim, Face::Bold, .5f, panel_w);
            button(c, G::toggle_parts, panel_x + panel_w/2 - 80, panel_y + 139, 160, 49, "查看零件", selected);
        }
        if (!g.prices_required) {
            const float span = g.show_prices ? (panel_w - 8)/2 : panel_w;
            button(c, G::toggle_prices, panel_x, bottom - 47, span, 47, g.show_prices ? "隐藏价格" : "查看改装费用");
            if (g.show_prices)
                button(c, 1, panel_x + span + 8, bottom - 47, span, 47,
                       limit < 0 ? "目标预算  不限  ›" : fmt("目标预算  ¥%.0f  ›", limit), selected, Action::Budget);
        }
    } else if (g.parts_open) {
        assembly_panel(c, s, g, t, model, panel_x, panel_y, panel_w, bottom);
    }

    string help;
    Color tint = dim;
    if (!s.ride.toast_text.empty() && !s.ride.loading_map) {
        help = s.ride.toast_text;
        tint = ice;
    } else if (!g.allow_entertainment && cost.illegal) {
        help = "当前规则禁用娱乐配件";
        tint = warning;
    } else if (g.in_library) {
        help = "选中一辆车查看外观，使用后可继续改装";
    } else if (!complete && t.assembly) {
        const auto& m = model;
        string missing;
        if (!m.frame) missing += "车架 ";
        if (!m.front_wheel) missing += "前轮 ";
        if (!m.rear_wheel) missing += "后轮 ";
        if (!bike && m.motor.fork.empty()) missing += "前叉 ";
        if (!bike && m.motor.shock.empty()) missing += "后减震 ";
        help = "还缺 " + missing + "   离开后使用上次可骑的车";
        tint = warning;
    } else if (g.prices_required && excess) {
        help = "保留了改动，降到预算内才能参赛";
        tint = warning;
    } else if (g.prices_required && cost.illegal) {
        help = "娱乐配件不计正式成绩";
        tint = warning;
    } else if (!s.journey.room_status.empty()) {
        help = s.journey.room_status;
    } else if (t.assembly && model.front_brake.empty() && model.rear_brake.empty()) {
        help = "没有安装刹车";
        tint = warning;
    } else if (t.assembly && !model.chain) {
        help = bike ? "传动未接通，目前只能滑行" : "动力未接通，目前只能滑行";
        tint = warning;
    } else if (g.parts_open && !g.show_bench) {
        help = s.input.touch_ui ? "轻触车上的圆点选部件，用左右箭头更换"
            : s.input.controller ? "X 切换分组    上下选部件    左右换件    B 返回"
            : bike ? "1 至 3 切换分组    方向键换件    Z 撤销    Y 重做"
                   : "1 至 5 切换分组    方向键换件    Z 撤销    Y 重做";
    } else if (!g.show_bench) {
        help = s.input.touch_ui ? "轻触车上圆点改装" : s.input.controller ? "X 查看零件    B 返回" : "点击车上圆点改装    X 查看零件";
    }
    c.text(x + w/2, bottom + 28, 16, help, tint, Face::Body, .5f, w - 12);
    c.rect(x, bottom + 45, w, 1, hair);
    garage_navigation(c, g, x, bottom + 50, w, wide);
    c.w = old_w;
    c.h = old_h;
}
} // namespace

void draw_garage_parts(Canvas& c, const HudState& s) {
    const GarageState empty{};
    const auto& g = s.garage.state ? *s.garage.state : empty;
    if (g.view.open) return inspect_vehicle(c, s, g);
    if (!g.styling) return vehicle_workspace(c, s, g);

    const float canvas_w = c.w, canvas_h = c.h;
    const bool wide = c.w / c.h >= 1.15f;
    const float scale = wide ? std::max(1040.f / c.w, 700.f / c.h) : std::max(478.f / c.w, 945.f / c.h);
    c.w *= scale;
    c.h *= scale;
    const float w = std::min(wide ? c.w - 50 : c.w - 28, wide ? 1510.f : 680.f);
    const float h = std::min(c.h - 32, wide ? 772.f : 946.f);
    const float x = (c.w - w) / 2, y = (c.h - h) / 2;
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
    c.hit(Action::Style, G::cancel_style, x - 6, y + 5, 94, 51);
    auto cmd = [&](int code, float a, float b, float width, float height, const string& title, Color bg = slate) {
        button(c, code, a, b, width, height, title, bg, Action::Style);
    };
    const auto* menu = style_menu(s.ride.vehicle);
    c.text(x + w, y + 38, 19, s.ride.vehicle == VehicleId::Bike ? "自行车外观" : "摩托车外观", white, Face::Bold, 1);
    const auto paint = vehicle_paint(s.ride.vehicle, g.pending_paint);
    diagram(c, s, g, {paint.r, paint.g, paint.b, 1}, x, top, left_w, left_h - 56, -1);
    cmd(G::rotate_left, x, top + left_h - 48, 88, 44, "向左转");
    cmd(G::rotate_right, x + left_w - 88, top + left_h - 48, 88, 44, "向右转");
    button(c, V::Open, x + 96, top + left_h - 48, left_w - 192, 44, "放大", selected, Action::GarageView);
    const float rx = right_x, rw = right_w, pitch = std::min(66.f, (right_h - 215) / 5);
    for (int i = 0; i < 5; ++i) {
        float row = right_y + i * pitch;
        const auto& item = menu[i];
        if (i == g.style_row) c.box(rx, row, rw, pitch - 5, selected);
        else c.rect(rx + 9, row + pitch - 5, rw - 18, 1, hair);
        c.text(rx + 16, row + pitch * .5f + 3, 16, item.title, dim, Face::Body, 0, rw * .34f);
        c.chevron(rx + rw * .38f, row + pitch * .5f - 2, -1, ice);
        c.text(rx + rw * .66f, row + pitch * .5f + 3, 17, item.names[g.pending_style[i]], white, Face::Bold, .5f, rw * .44f);
        c.chevron(rx + rw - 23, row + pitch * .5f - 2, 1, ice);
        c.hit(Action::Style, -(i + 1), rx, row, rw * .51f, pitch - 5);
        c.hit(Action::Style, i + 1, rx + rw * .51f, row, rw * .49f, pitch - 5);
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
                : "外观不会改变车辆性能";
    c.text(rx, py + 116, 15, note, dim, Face::Body, 0, rw);
    primary_button(c, G::apply_style, rx, bottom - 52, rw, 52, "完成", Action::Style);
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
    c.text(x + 27, y + 41, 21, "声音", white, Face::Bold);
    c.hit(g.sound_only ? Action::Back : Action::Tab, 0, x, y, 90, 61);
    c.text(right, y + 40, 16, "调整后立即生效", ice, Face::Body, 1);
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
    c.text(57, y + 29, 26, "操控调校", white, Face::Bold);
    c.text(edge - (s.input.touch_ui ? 0 : 44), y + 26, 15, "返回车库", dim, Face::Body, 1);
    if (!s.input.touch_ui) keycap(c, edge, y + 20, s.input.controller ? "B" : "Esc", ice);
    c.hit(Action::Tab, 0, 0, y - 6, w, 56);
    c.rect(30, y + 53, w - 60, 1, hair);
    const bool bike = s.ride.vehicle == VehicleId::Bike;
    c.text(30, y + 92, 17, bike ? "自行车" : "摩托车", white, Face::Bold);
    c.text(30, y + 138, 15, "调整后立即生效", ice, Face::Body, 0, w - 154);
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
