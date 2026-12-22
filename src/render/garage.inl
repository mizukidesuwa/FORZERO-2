// Included in hud_overlay.cpp after Canvas.
namespace garage_ui {
using G = GarageState;
constexpr Color slate{.115f,.156f,.192f,1};
constexpr Color selected{.104f,.263f,.257f,1};
constexpr Color worktop{.075f,.108f,.137f,1};
constexpr Color lettering{.052f,.080f,.094f,1};

using part_labels::slot_name;
using part_labels::part_name;

void button(Canvas &c, int code, float x, float y, float w, float h, const string &title, Color bg = slate,
            Action action = Action::GarageCommand) {
    c.box(x, y, w, h, bg, 6);
    if (title=="‹" || title=="›") c.chevron(x+w/2,y+h/2,title=="‹"?-1:1,white);
    else c.text(x + w / 2, y + h / 2 + 5, 16, title, action==Action::None?dim:white, Face::Bold, .5f, w - 12);
    if (action != Action::None)
        c.hit(action, code, x, y, w, h);
}

void primary_button(Canvas& c,int code,float x,float y,float w,float h,const string& title,
                    Action action=Action::GarageCommand) {
    if(action==Action::None) return button(c,code,x,y,w,h,title,slate,action);
    c.gradient(x,y,w,h,{1,.57f,.293f,1},accent,6);
    c.text(x+w/2,y+h/2+6,18,title,lettering,Face::Bold,.5f,w-14);
    c.hit(action,code,x,y,w,h);
}

void diagram(Canvas &c, const HudState &s, const G &g, const BikeParts &preview, Color paint, float x, float y,
             float w, float h, int slot, float spin=0) {
    const bool bike = s.vehicle == VehicleId::Bike;
    const float k = std::min(w / (bike?566.f:586.f), h / 289), mid = x + w / 2;
    auto px = [&](float a) { return mid + (a - 302) * k; };
    auto py = [&](float b) { return y + h / 2 + (b - 151) * k; };
    // Continuous studio backdrop. The floor fades in below the hubs.
    c.gradient(x,y,w,h,{.626f,.709f,.745f,1},{.578f,.656f,.677f,1},10);
    const float floor=py(156);
    c.gradient(x,y+10,w,floor-y-10,{1,1,.98f,0},{1,1,.98f,.76f});
    c.gradient(x,floor,w,y+h-floor-10,{1,1,.98f,.76f},{1,1,.98f,0});
    if (g.models && g.models->get(s.vehicle).empty()) {
        c.text(mid,py(137),18,"选择车架或车轮开始组装",ink,Face::Bold,.5f,w-24);
        return;
    }
    // A rotor or a loose cassette has no tyre contact patch.
    const bool rear_contact=!g.models || (bike?g.models->rear_tyre:g.models->trail_rear);
    const bool front_contact=!g.models || (bike?g.models->front_tyre:g.models->trail_front);
    // Mesh-pack hub mounts in model space, shared by the tyre outline and contact shadows.
    const float rear_x=bike?-.62f:-.68f, front_x=bike?.65f:.751f;
    const float radius=bike?.347f:.317f;
    const auto rear=GarageModels::side(rear_x,0,0,g.angle);
    const auto front=GarageModels::side(front_x,0,0,g.angle);
    auto shadow=[&](float cx,float cy,float rx,float ry,float slope,float opacity) {
        const auto center=c.point(px(cx),py(cy),{.028f,.077f,.097f,opacity});
        auto edge=[&](int i) {
            const float a=i*float(kPi)/16;
            return c.point(px(cx+rx*std::cos(a)),py(cy+ry*std::sin(a)+slope*std::cos(a)),
                           {.028f,.077f,.097f,0});
        };
        auto from=edge(0);
        for(int i=1;i<=32;++i) {
            auto to=edge(i);
            c.verts.insert(c.verts.end(),{center,from,to});
            from=to;
        }
    };
    if(!g.models || (bike?g.models->frame:g.models->trail_frame))
        shadow((rear.x+front.x)/2,(rear.y+front.y)/2,(front.x-rear.x)*.5f+std::copysign(74.f,front.x-rear.x),
               18,(front.y-rear.y)*.5f,.25f);
    auto contact=[&](GarageModels::Point p) {
        shadow(p.x,p.y,62,9,0,.34f);
        shadow(p.x,p.y,32,4,0,.42f);
    };
    if (rear_contact) contact(rear);
    if (front_contact) contact(front);
    if (!bike && !g.styling && !g.editing(s.tuning) && h - 306 * k > 106) {
        const float span = (w - 20) / 5;
        for (int i = 0; i < 5; ++i) {
            const float cx = x + 10 + span * (i + .5f);
            const bool changed = preview.slot(i) != s.parts.slot(i);
            c.text(cx, y + h - 27, 15, part_name(s.vehicle, i, preview.slot(i)), changed ? Color{.03f,.16f,.39f,1} : ink, Face::Bold,
                   .5f, span - 8);
            c.hit(Action::GarageCommand, G::part + i, cx - span / 2, y + h - 53, span, 46);
        }
        c.text(x + 19, y + 33, 15, slot < 0 || preview != s.parts ? "整车预览" : "当前配装", ink, Face::Bold);
        c.text(x + w - 19, y + 33, 15, g.in_library ? g.selection(s.vehicle).name : "选择部件查看性能", ink,
               Face::Body, 1, w - 160);
    }
    if (g.models) {
        const auto &model = g.models->get(s.vehicle);
        c.verts.reserve(c.verts.size() + 3 * model.size() + 3500);
        for (const auto &t : model) {
            const Color color{t.r + t.tint * paint.r, t.g + t.tint * paint.g, t.b + t.tint * paint.b, 1};
            for (const auto &p : t.p)
                c.verts.push_back(c.point(px(p.x), py(p.y), color));
        }
    }
    if (g.styling) return;
    const auto tuning=g.candidate_tuning(s.vehicle,s.tuning);
    const bool manual=tuning.assembly.has_value();
    // Project the wheel as it turns, including the shear of the side camera.
    auto outline=[&](float hub) {
        auto at=[&](int index) {
            const float angle=index*float(kPi)/36;
            const float r=radius+(bike?.007f:.014f);
            return GarageModels::side(hub+r*std::cos(angle),radius+r*std::sin(angle),0,g.angle);
        };
        auto p=at(0);
        for(int i=1;i<=72;++i) {
            auto q=at(i);
            c.stroke(px(p.x),py(p.y),px(q.x),py(q.y),2.6f,accent);
            p=q;
        }
    };
    if(manual) {
        if(g.editing(s.tuning) && !g.editor.page) {
            if(g.editor.focus==1 && front_contact) outline(front_x);
            if(g.editor.focus==2 && rear_contact) outline(rear_x);
        }
        if(!bike && g.editing(s.tuning)) {
            // Map the hardware in the current tab to the same rotating model.
            // Avoid obstructing the model when viewing it nearly end-on.
            struct Target { float x,y; int mount; };
            constexpr Target targets[]={{.08f,.69f,0},{.751f,.317f,1},{-.68f,.317f,2},
                {.67f,.604f,3},{-.395f,.56f,4},{.01f,.472f,5},{-.18f,.548f,6},
                {-.128f,.417f,7},{-.43f,.267f,8},{-.68f,.317f,9},{.751f,.317f,10},{-.68f,.317f,11}};
            for(auto [mx,my,i]:targets) {
                const int page=i<10?i/5:3;
                if(page!=g.editor.page && !(g.editor.page==2 && i==7) &&
                   !(g.editor.page==4 && (i==3 || i==4))) continue;
                const bool active=g.editor.page==4?i==3+g.editor.focus/2:(i%5==g.editor.focus || g.editor.page==2);
                const auto p=GarageModels::side(mx,my,0,g.angle);
                const float u=px(p.x),v=py(p.y);
                if(active) {
                    c.disc(u,v,8.2f,lettering);
                    c.disc(u,v,6.f,white);
                    c.disc(u,v,4.2f,accent);
                } else if(std::abs(front.x-rear.x)>130) {
                    c.disc(u,v,4.8f,lettering);
                    c.disc(u,v,3.2f,white);
                }
                if(std::abs(front.x-rear.x)>130 && g.editor.page!=2 && g.editor.page!=4) {
                    const float span=std::clamp(52*k,28.f,46.f);
                    c.hit(Action::GarageCommand,AssemblyEditor::trail_focus+i,u-span/2,v-span/2,span,span);
                }
            }
        }
        return;
    }
    if(g.models && slot==0) {
        if(front_contact) outline(front_x);
        if(rear_contact && (!bike || tuning.rear_tyre.empty())) outline(rear_x);
    }
    // Part anchors in model space, labels in the reference 604 x 302 view.
    struct Anchor {
        float x, y, z, u, v;
    };
    constexpr Anchor targets[][5] = {{{1.03f, .32f, 0, 542, 231},
                                      {-.08f, .44f, .12f, 257, 273},
                                      {.58f, .56f, .09f, 312, 32},
                                      {.75f, .32f, .09f, 535, 70},
                                      {-.62f, .34f, .07f, 66, 96}},
                                     {{.92f, .45f, 0, 539, 221},
                                      {-.57f, .36f, .08f, 68, 228},
                                      {.58f, .68f, .07f, 516, 56},
                                      {.08f, .82f, 0, 291, 29},
                                      {-.07f, .35f, .08f, 310, 273}}};
    GarageModels::Point anchors[5];
    for (int i = 0; i < 5; ++i) {
        const auto &a = targets[bike][i];
        const auto p = GarageModels::side(a.x, a.y, a.z,g.angle);
        anchors[i]={px(p.x),py(p.y)};
    }
    const float touch=s.touch_ui?46.f:40.f;
    const float direction=front.x>=rear.x?1.f:-1.f;
    for (int i = 0; i < 5; ++i) {
        const auto &a = targets[bike][i];
        const auto [ax,ay]=anchors[i];
        const bool active = slot == i;
        const float bw=std::clamp(62*k,57.f,76.f), bh=std::clamp(29*k,30.f,36.f);
        const float v=std::clamp(py(a.v),y+bh/2+8,y+h-bh/2-8);
        // Keep the complete label hit area clear of the two rotation controls.
        const float inset=bw/2+(v-y<spin+8+touch/2?spin+10:13);
        const float u=std::clamp(mid+direction*(a.u-302)*std::min(w/568,1.38f*k),x+inset,x+w-inset);
        const Color mark=active?accent:Color{.185f,.246f,.272f,1};
        c.stroke(ax,ay,u,v,active?2.4f:1.35f,mark);
        if(active && slot!=0) c.disc(ax,ay,9,accent);
        c.disc(ax,ay,active?6.5f:4.6f,white);
        c.disc(ax,ay,active?4.7f:3.1f,mark);
        c.box(u-bw/2-1,v-bh/2-1,bw+2,bh+2,{.15f,.21f,.23f,.36f},6);
        c.box(u-bw/2,v-bh/2,bw,bh,active?accent:white,5);
        c.text(u,v+5,16,slot_name(bike,i),lettering,Face::Bold,.5f);
        c.hit(Action::GarageCommand,G::part+i,u-bw/2,v-touch/2,bw,touch);
        // In an end-on view the hubs can project onto each other. Only shrink
        // the overlapping model targets. The five labels stay full-size.
        float hit=touch;
        for(int j=0;j<5;++j) if(i!=j)
            hit=std::min(hit,std::max(std::abs(anchors[j].x-ax),std::abs(anchors[j].y-ay)));
        c.hit(Action::GarageCommand,G::part+i,ax-hit/2,ay-hit/2,hit,hit);
    }
}

// Same per-slot metrics as workshop-layout.js. Use the simulation's wet and
// gravel functions so the comparison follows the loaded physics parameters.
struct Metric {
    const char *label;
    double before, after;
    bool lower;
    const char *suffix;
    bool neutral=false;
    double delta() const { return (std::round(after*10)-std::round(before*10))/10; }
    bool improved() const { return (delta()<0)==lower && delta()!=0; }
};
std::vector<Metric> compare(const HudState &s, const G &g, const BikeParts &candidate, int slot) {
    const bool bike = s.vehicle == VehicleId::Bike;
    const auto tune=g.candidate_tuning(s.vehicle,s.tuning);
    const bool changed=candidate!=s.parts || tune!=s.tuning;
    const auto before = changed?build_tuned_vehicle(s.vehicle,s.parts,s.tuning):build_vehicle_tuning(s.vehicle,{});
    const auto after = build_tuned_vehicle(s.vehicle,candidate,tune);
    const auto stock = build_vehicle_tuning(s.vehicle, {});
    std::vector<Metric> rows;
    auto percent = [&](const char *label, auto f, bool lower = false) {
        rows.push_back({label, 100 * f(before) / f(stock), 100 * f(after) / f(stock), lower, "%"});
    };
    auto speed = [&](const char *label, auto f) {
        rows.push_back({label, 3.6 * f(before), 3.6 * f(after), false, ""});
    };
    const bool rain = g.params && g.params->weathers.contains("rain");
    auto road = [&] { speed("铺装极速", [](const auto &a) { return a.road_speed; }); };
    auto gravel = [&] {
        speed("碎石极速", [bike](const auto &a) { return bike ? bicycle_gravel_speed(a) : a.gravel_speed; });
    };
    auto climb = [&] {
        if (g.params)
            speed("8% 坡极速", [&](const auto &a) {
                return a.road_speed * uphill_speed_scale(*g.params, .08, a.uphill_loss_scale);
            });
    };
    auto wet = [&] {
        if (rain)
            percent("雨地抓地", [&](const auto &a) {
                return a.road_grip * wet_grip_scale(*g.params, a, g.params->weather_for("rain").grip_scale) *
                       a.rain_grip;
            });
    };
    auto brake = [&] { percent("直线制动", [](const auto &a) { return a.brake_power; }); };
    auto loose = [&] { percent("碎石抓地", [](const auto &a) { return a.gravel_grip; }); };
    const bool motor_edit=!bike && tune.assembly && g.editing(s.tuning) && g.params;
    if(motor_edit && (g.editor.page==0 || g.editor.page==4)) {
        const auto& axle=g.params->axle_rules;
        auto stroke=[&](const auto& a,bool front) {
            return 1000*g.params->trail_suspension.travel/
                   (axle.spring_rate(a.suspension_part,front?TrailDrive::Paired:a.trail.rear_spring)*
                    a.trail.suspension[front?0:1].frequency);
        };
        const auto m=resolve_trail(*tune.assembly);
        rows.push_back({"前叉行程",stroke(before,true),m.motor.fork.empty()?0.:stroke(after,true),false," mm",true});
        rows.push_back({"后轮行程",stroke(before,false),m.motor.shock.empty()?0.:stroke(after,false),false," mm",true});
        if(g.editor.page==4) {
            for(int i=0;i<2;++i) {
                const bool mounted=!(i?m.motor.shock:m.motor.fork).empty();
                rows.push_back({i?"后减震阻尼":"前叉阻尼",100*before.trail.suspension[i].damping,
                                mounted?100*after.trail.suspension[i].damping:0.,false,"%",true});
            }
        } else {
            percent("前轮碎石抓地",[](const auto& a){return a.gravel_grip;});
            if(!m.front_wheel)rows.back().after=0;
            percent("后轮碎石抓地",[](const auto& a){return a.rear_grip_profile().gravel_grip;});
            if(!m.rear_wheel)rows.back().after=0;
            percent("转向响应",[](const auto& a){return a.steer_scale;});
        }
    } else if(motor_edit && g.editor.page==2) {
        constexpr const char* labels[]={"一挡红线","二挡红线","三挡红线","四挡红线","五挡红线"};
        for(int i=0;i<5;++i)
            speed(labels[i],[&](const auto& a){
                return a.drive_enabled?g.params->traction.stock_redline_speed(i)/a.trail.reduction[i]:0.;
            });
        for(auto& row:rows) row.neutral=true;
    } else if(motor_edit && g.editor.page==3) {
        brake();
        percent("前轮制动力",[](const auto& a){return a.independent_brakes?a.independent_brakes->front.power:a.brake_power;});
        percent("后轮制动力",[](const auto& a){return a.independent_brakes?a.independent_brakes->rear.power:a.brake_power;});
        rows.push_back({"带刹转向损失",100*before.brake_turn_loss,100*after.brake_turn_loss,true,"%"});
        if(rain) percent("雨地制动",[&](const auto& a){
            return a.brake_power*wet_brake_scale(a,g.params->weather_for("rain").brake_scale);
        });
    } else if (!bike && tune.assembly && slot<0) {
        percent("低转推力",[](const auto& a){return a.force*a.trail.low_torque*a.trail.reduction.front();});
        percent("高转推力",[](const auto& a){return a.high_force*a.trail.high_torque*a.trail.reduction.back();});
        speed("铺装极速",[](const auto& a){return a.drive_enabled?a.road_speed:0.;});
        percent("后轮碎石",[](const auto& a){return a.rear_grip_profile().gravel_grip;});
        brake();
    } else if (slot < 0) {
        road();
        gravel();
        climb();
        wet();
        brake();
    } else if (slot == 0) {
        if (bike)
            road();
        gravel();
        if (bike)
            percent("铺装抓地", [](const auto &a) { return a.road_grip; });
        else
            loose();
        wet();
        if (bike) percent("铺装滚阻", [](const auto &a) { return a.rolling; }, true);
        if (!bike) {
            speed("草地极速", [](const auto &a) { return a.grass_speed; });
            percent("铺装滚阻", [](const auto &a) { return a.rolling; }, true);
        }
    } else if (slot == 1 || (bike && slot == 3)) {
        road();
        climb();
        percent("低速推力", [](const auto &a) { return a.force; });
        if (!bike)
            percent("高速推力", [](const auto &a) { return a.high_force; });
    } else if (slot == (bike ? 2 : 3)) {
        brake();
        rows.push_back({"带刹转向损失", 100 * before.brake_turn_loss, 100 * after.brake_turn_loss, true, "%"});
        if (rain)
            percent("雨地制动", [&](const auto &a) {
                return a.brake_power * wet_brake_scale(a, g.params->weather_for("rain").brake_scale);
            });
    } else if (slot == 2) {
        loose();
        percent("转向响应", [](const auto &a) { return a.steer_scale; });
        brake();
    } else if (bike) {
        speed("冲刺极速", [](const auto &a) { return a.sprint_speed; });
        percent("冲刺耗能", [](const auto &a) { return a.sprint_drain; }, true);
        percent("体力恢复", [](const auto &a) { return a.sprint_recover; });
    } else {
        percent("中段增压推力", [](const auto &a) { return a.skill_tuning.mid_force; });
        percent("增压消耗", [](const auto &a) { return a.skill_tuning.drain; }, true);
        percent("回充速度", [](const auto &a) { return a.skill_tuning.recovery; });
    }
    return rows;
}

void metrics(Canvas &c, const std::vector<Metric> &rows, float x, float y, float w, float h,bool change) {
    const float pitch = std::min(37.f, (h - 46) / rows.size());
    const float a = x + w * .53f, b = x + w * .76f, d = x + w;
    c.text(x, y + 16, 16, "性能对比", white, Face::Bold);
    c.text(a, y + 16, 14, change?"已装":"原厂", dim, Face::Body, 1);
    c.text(b, y + 16, 14, change?"预选":"已装", ice, Face::Body, 1);
    c.text(d, y + 16, 14, "差值", dim, Face::Body, 1);
    y += 24;
    for (const auto &row : rows) {
        const auto delta = row.delta();
        const auto color = delta == 0 ? dim : row.neutral || row.improved() ? ice : warning;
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
#include "render/bike_workbench.inl"
} // namespace garage_ui

void garage_parts(Canvas &c, const HudState &s) {
    using namespace garage_ui;
    // Near-square windows can be too short for a stacked layout. Scale both
    // dimensions together so normalized pointer coordinates remain unchanged.
    const float canvas_w = c.w, canvas_h = c.h;
    if (c.w < 860 && c.h < 884) {
        const float factor = std::min(860.f / c.w, 884.f / c.h);
        c.w *= factor;
        c.h *= factor;
    }
    const GarageState empty{};
    const auto &g = s.garage_state ? *s.garage_state : empty;
    if(!g.styling) {
        c.w=canvas_w;
        c.h=canvas_h;
        return vehicle_workspace(c,s,g);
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
    c.text(x + 24, y + 39, wide ? 24 : 19, "车库", white, Face::Bold);
    c.hit(Action::Back, 0, x - 6, y + 5, 94, 51);
    auto cmd=[&](int code,float a,float b,float width,float height,const string& title,Color bg=slate) {
        button(c,code,a,b,width,height,title,bg,Action::Style);
    };
    const auto* menu=style_menu(s.vehicle);
    c.text(x+w,y+38,19,s.vehicle==VehicleId::Bike?"自行车外观":"摩托车外观",white,Face::Bold,1);
    const auto paint=vehicle_paint(s.vehicle,g.pending_paint);
    diagram(c,s,g,s.parts,{paint.r,paint.g,paint.b,1},x,top,left_w,left_h-56,-1);
    cmd(G::rotate_left,x,top+left_h-48,88,44,"向左转");
    cmd(G::rotate_right,x+left_w-88,top+left_h-48,88,44,"向右转");
    c.text(x+left_w/2,top+left_h-20,16,menu[0].names[g.pending_style[0]],white,Face::Bold,.5f,left_w-184);
    const float rx=right_x, rw=right_w, pitch=std::min(66.f,(right_h-215)/5);
    for (int i=0;i<5;++i) {
        float row=right_y+i*pitch;
        const auto& item=menu[i];
        c.box(rx,row,rw,pitch-5,i==g.style_row?selected:slate);
        c.text(rx+16,row+pitch*.5f+3,16,item.title,dim,Face::Body,0,rw*.38f);
        c.text(rx+rw-45,row+pitch*.5f+3,17,item.names[g.pending_style[i]],white,Face::Bold,1,rw*.44f);
        c.chevron(rx+rw-23,row+pitch*.5f-2,1,ice);
        c.hit(Action::Style,-(i+1),rx,row,rw*.4f,pitch-5);
        c.hit(Action::Style,i+1,rx+rw*.4f,row,rw*.6f,pitch-5);
    }
    const float py=right_y+5*pitch+13;
    c.text(rx,py+19,17,"车架涂装",g.style_row==5?ice:white,Face::Bold);
    c.text(rx+rw,py+19,17,paint.name,white,Face::Bold,1);
    const auto colors=bike_paints();
    const float gap=(rw+6)/colors.size();
    for (size_t i=0;i<colors.size();++i) {
        const auto p=vehicle_paint(s.vehicle,colors[i].id);
        const auto px=rx+i*gap;
        c.box(px,py+34,gap-6,52,paint.id==p.id?ice:slate);
        c.box(px+4,py+38,gap-14,44,{p.r,p.g,p.b,1},5);
        if (!g.awards.allowed(p.id)) {
            c.box(px+gap/2-14,py+47,22,25,ink);
            c.text(px+gap/2-3,py+65,13,"锁",white,Face::Bold,.5f);
        }
        c.hit(Action::Style,G::color_start+int(i),px,py+34,gap-6,52);
    }
    string note=g.awards.allowed(paint.id)?"保存后上路，外观不会改变性能":
        paint.id=="amethyst"?fmt("已获 %d 枚金牌，集齐 6 枚或取得作者奖牌解锁",g.awards.gold)
                          :"取得一枚作者奖牌解锁暗曜金";
    c.text(rx,py+116,15,note,dim,Face::Body,0,rw);
    cmd(G::cancel_style,rx,bottom-52,rw*.36f,52,"取消");
    primary_button(c,G::apply_style,rx+rw*.36f+8,bottom-52,rw*.64f-8,52,
                   g.awards.allowed(paint.id)?"保存外观":"保留原涂装并保存",Action::Style);
    c.w=canvas_w;
    c.h=canvas_h;
}
