// The same edge, surface and warm key colour carry from the instruments to the practice editor.
constexpr Color dial_top{.115f,.162f,.198f,.96f}, dial_base{.036f,.063f,.087f,.95f};
constexpr Color key_ink{.067f,.073f,.079f,1};
void dial_panel(Canvas& c,float x,float y,float w,float h,float r=12) {
    c.box(x,y+2,w,h,{.018f,.028f,.042f,.20f},r);
    c.gradient(x,y,w,h,dial_top,dial_base,r);
    c.stroke(x+r,y+.5f,x+w-r,y+.5f,1,hair);
}

// North-up view. Clip each road to the map rectangle, including segments with both ends outside.
void minimap(Canvas& c, const HudState& s, float x, float y, float size) {
    const float cx = x + size * .5f, cy = y + size * .5f, r = size * .5f - 7;
    const bool small=TouchDashboard::shown(s);
    const bool racing=s.trial_phase!=TrialPhase::FreeRide || s.practice_phase!=PracticePhase::Off;
    if(small) c.box(x,y,size,size,{.02f,.043f,.064f,.72f},12);
    else dial_panel(c,x,y,size,size);
    const float ratio = r / 110;
    auto px = [&](double u) { return cx + float(u - s.position.x) * ratio; };
    auto py = [&](double v) { return cy + float(v - s.position.z) * ratio; };
    auto segment = [&](double x1, double z1, double x2, double z2, Color tint, float thickness) {
        chart_line(c,px(x1),py(z1),px(x2),py(z2),cx,cy,r,r,thickness,tint);
    };
    if (s.world)
        for (auto seg : s.world->nearby_roads(s.position.x, s.position.z, 110))
            segment(seg.x,seg.z,seg.end_x,seg.end_z,{.54f,.66f,.78f,1},3);
    if (s.route_preview) {
        const auto& points=s.route_preview->preview;
        for (size_t i=1;i<points.size();++i) {
            const auto& a=points[i-1];
            const auto& b=points[i];
            segment(a.x,a.z,b.x,b.z,ice,4);
        }
    }
    if (s.gates)
        for (size_t i = s.gates->size(); i-- > 0;) {
            // Draw the current gate last when a loop shares its start and finish.
            if (s.trial_phase != TrialPhase::Workshop && int(i) < s.gate_index) continue;
            const auto& p = (*s.gates)[i].pos;
            if (std::abs(px(p.x) - cx) < r && std::abs(py(p.z) - cy) < r) {
                const bool current=int(i)==s.gate_index;
                c.disc(px(p.x),py(p.z),current?6:4,ink);
                c.disc(px(p.x),py(p.z),current?4.5f:3.f,current?accent:ice);
            }
        }
    if (s.guide_path)
        for (size_t i=1; i<s.guide_path->size(); ++i) {
            const auto& a=(*s.guide_path)[i-1];
            const auto& b=(*s.guide_path)[i];
            segment(a.x,a.z,b.x,b.z,ink,7);
            segment(a.x,a.z,b.x,b.z,ice,4);
        }
    if (s.navigation && s.marker && (!s.guide_path || s.guide_path->empty())) {
        // A dotted bearing is distinct from a navigable road route.
        const float dx=px(s.marker->x)-cx, dy=py(s.marker->z)-cy;
        const float len=std::hypot(dx,dy);
        for (float d=14;d<std::min(len,r-4);d+=8)
            c.disc(cx+dx*d/len,cy+dy*d/len,2,ice);
    }
    // Labels must composite after every polyline, especially when a route skirts the frame.
    if (s.world && !(small && racing)) {
        const auto sites=roadside_landmarks(s.world->campus(),s.world->map_revision());
        for (const auto& site : sites) {
            const auto u=px(site.x),v=py(site.z);
            if (std::abs(u-cx)>r-4 || std::abs(v-cy)>r-4) continue;
            c.disc(u,v,4,ink);
            c.disc(u,v,2.7f,{1,.81f,.35f,1});
        }
        draw_city_minimap(c,s,cx,cy,r,px,py);
        if (const auto* site=nearest_roadside_landmark(sites,s.position.x,s.position.z)) {
            const float span=std::min(size-10,c.measure(site->name,13,Face::Bold)+20);
            c.box(cx-span/2,y+size-26,span,22,ink,6);
            c.text(cx,y+size-10,13,site->name,white,Face::Bold,.5f,span-10);
        }
    }
    const auto mark=[&](Vec3 p, float radius, Color col) {
        const float u=px(p.x)-cx, v=py(p.z)-cy;
        const float scale=std::max(1.f,std::max(std::abs(u),std::abs(v))/(r-radius));
        c.disc(cx+u/scale,cy+v/scale,radius,col);
    };
    for (auto p : s.peer_points) mark(p,4,warning);
    if (s.marker) {
        if (s.event && s.event->chase()) {
            if (auto ping=s.event->ping()) {
                const float age=float(ping->age_ms/4200.);
                mark(*s.marker,8+age*13,{1,.596f,.322f,.5f*(1-age)});
            }
        }
        if (s.navigation) {
            mark(*s.marker,8,ink);
            mark(*s.marker,6,ice);
            mark(*s.marker,3,accent);
        } else mark(*s.marker,6,warning);
    }
    auto tip = [&](float a, float b, Color col) {
        if(small) { a*=.73f; b*=.73f; }
        float dx = std::cos(s.heading), dy = std::sin(s.heading);
        return c.point(cx + dx * a - dy * b, cy + dy * a + dx * b, col);
    };
    for (float k : {1.54f, 1.29f, 1.f}) {
        auto color = k > 1.4f ? ink : k > 1.f ? white : accent;
        c.quad(tip(12 * k, 0, color), tip(-9 * k, 8 * k, color), tip(-5 * k, 0, color), tip(-9 * k, -8 * k, color));
    }
    if(!small || !racing) {
        c.disc(x+15,y+15,10,ink);
        c.text(x+15,y+20,13,"N",ice,Face::Bold,.5f);
    }
    c.hit(Action::CityMapOpen, 0, x, y, size, size);
}

void touch_controls(Canvas& c, const HudState& s, bool moto) {
    const TouchLayout layout(c.w,c.h,s.touch_swapped,s.touch_joystick,s.sizes);
    constexpr Color brake{1,.43f,.37f,1};
    // The large rectangles in TouchLayout still own every contact, including
    // a thumb sliding between pedals. Paint only the centre of each target.
    auto pad=[&](TouchRect r,bool down,Color tone,bool gas) {
        const float w=std::min(r.w*.78f,r.h*.83f), h=w*.94f;
        const float x=r.cx()-w/2, y=r.cy()-h/2, radius=w*.18f;
        const Color rim=down?tone:gas?Color{1,.68f,.42f,.49f}:Color{.92f,.96f,.99f,.21f};
        const Color base=down?Color{tone.r,tone.g,tone.b,.84f}:
                         gas?Color{.40f,.135f,.038f,.43f}:Color{.014f,.037f,.061f,.48f};
        c.box(x,y,w,h,rim,radius);
        c.gradient(x+1.4f,y+1.4f,w-2.8f,h-2.8f,base,blend_tint(base,key_ink,down?0:.22f),radius-1.4f);
        return h;
    };
    auto pedal=[&](TouchRect r,bool held,Color tone,std::string_view label,bool gas) {
        const float d=pad(r,held,tone,gas), x=r.cx(), y=r.cy();
        const Color text=held?key_ink:white;
        const Color indicator=held?key_ink:gas?Color{1,.81f,.56f,1}:Color{1,.58f,.50f,1};
        if(d>=46) {
            for(int j=0;j<2;++j) {
                float v=y-d*(.24f-j*.10f);
                if(gas) {
                    c.stroke(x-d*.12f,v+5,x,v,2.6f,indicator);
                    c.stroke(x,v,x+d*.12f,v+5,2.6f,indicator);
                } else c.box(x-d*.13f,v,d*.26f,2.8f,indicator,1.4f);
            }
        }
        const float size=std::min(20.f,d*.29f);
        c.text(x,y+(d>=46?size*.86f:size*.36f),size,label,text,Face::Bold,.5f,d*.78f);
    };
    const auto& skill=layout.skill;
    const bool boosting=s.boost_available && (s.touch_sprint || s.sprinting);
    const auto tone=!s.boost_available?dim:s.boost_locked?warning:ice;
    const float sw=skill.w*.78f,sh=std::min(skill.h*.76f,sw*.61f);
    c.box(skill.cx()-sw/2,skill.cy()-sh/2,sw,sh,boosting?tone:Color{.021f,.073f,.097f,.65f},sh*.25f);
    c.text(skill.cx(),skill.cy()+sh*.15f,std::min(19.f,sh*.43f),!s.boost_available?"未装":moto?"增压":"冲刺",
           boosting?key_ink:tone,Face::Bold,.5f,sw-6);
    if (!s.touch_joystick) {
        pedal(layout.gas,s.touch_gas,accent,"加速",true);
        pedal(layout.brake,s.touch_brake,brake,"刹车",false);
        auto arrow = [&](TouchRect r, int sign) {
            const float amount=std::clamp(float(s.stick_x)*sign,0.f,1.f);
            const float d=pad(r,amount>0,accent,false);
            const auto col=amount>0?key_ink:white;
            const float x=r.cx(),y=r.cy(),dx=d*.125f*sign,dy=d*.18f;
            const float weight=std::clamp(d*.065f,2.25f,5.f);
            c.stroke(x-dx*.8f,y-dy,x+dx*.8f,y,weight,col);
            c.stroke(x+dx*.8f,y,x-dx*.8f,y+dy,weight,col);
            if(amount>0) {
                const float span=d*.48f,fill=span*amount;
                c.box(x-span*.5f,y+d*.31f,span,3,{.06f,.09f,.1f,.27f},1.5f);
                c.box(sign<0 ? x+span*.5f-fill : x-span*.5f,y+d*.31f,fill,3,col,1.5f);
            }
        };
        arrow(layout.left,-1);
        arrow(layout.right,1);
        return;
    }
    // Clamp only the visual indicator. Both axes can still reach full travel together.
    const float cx=layout.stick.cx(),cy=layout.stick.cy();
    const auto color=s.stick_y<0 ? brake : ice;
    const float d=layout.stick.w,scale=d/124;
    c.disc(cx,cy,d*.46f,{.021f,.047f,.071f,s.touching_stick?.58f:.43f});
    c.stroke(cx-49*scale,cy,cx+49*scale,cy,1,hair);
    c.stroke(cx,cy-49*scale,cx,cy+49*scale,1,hair);
    for(float side:{-1.f,1.f}) c.chevron(cx+48*scale*side,cy,side,dim);
    const auto radius=std::max(1.,std::hypot(s.stick_x,s.stick_y));
    const float tx=cx+float(43*scale*s.stick_x/radius),ty=cy-float(43*scale*s.stick_y/radius);
    if(s.touching_stick) c.stroke(cx,cy,tx,ty,5,color);
    else {
        const float font=std::clamp(14*scale,10.f,20.f);
        c.text(cx,cy-32*scale,font,"加速",ice,Face::Bold,.5f);
        c.text(cx,cy+42*scale,font,"刹车",white,Face::Bold,.5f);
    }
    const float knob=std::clamp(13*scale,8.f,24.f);
    c.disc(tx,ty,knob+4,hair);
    c.disc(tx,ty,knob,s.touching_stick?color:white);
}

struct Shifter {
    string label;
    bool down,up;
};
std::optional<Shifter> ride_shifter(const HudState& s) {
    if(!s.can_shift || !s.tuning.assembly) return {};
    if(s.vehicle==VehicleId::Trail) return Shifter{fmt("M%d",s.gear+1),s.gear>0,s.gear<4};
    const auto m=resolve_assembly(*s.tuning.assembly);
    if(!m.chain || m.cogs.size()<2) return {};
    return Shifter{fmt("%d 齿",m.cog),m.cog!=m.cogs.back(),m.cog!=m.cogs.front()};
}
void tachometer(Canvas& c,const HudState& s,float x,float y,float w,float u) {
    if(s.vehicle!=VehicleId::Trail) return;
    const float fill=float(clamp((s.rpm-TrailDrive::idle_rpm)/(TrailDrive::redline_rpm-TrailDrive::idle_rpm),0,1));
    c.box(x,y,w,3*u,hair,u);
    c.box(x,y,w*fill,3*u,fill>=.94f?warning:ice,u);
}
// The map, camera and bell stay directly tappable. In the automatic view
// the road takes priority over the route title and static setup information.
void touch_dashboard(Canvas& c,const HudState& s) {
    const TouchDashboard f(c,s);
    const float pad=f.pad,gap=f.gap,row=f.row,u=f.u;
    const float mapX=c.w-pad-f.map_size;
    const float x=pad+row+gap, end=f.wide?mapX-gap:pad+f.span;
    const float cam=end-row,bell=cam-gap-row;
    const bool moto=s.vehicle==VehicleId::Trail;
    const Color surface{.021f,.05f,.076f,.79f};
    auto tool=[&](float a,Action action) {
        const float cx=a+row*.5f, cy=pad+row*.5f;
        c.disc(cx,cy,19*u,surface);
        auto line=[&](float i,float j,float k,float m,Color col=white){
            c.stroke(cx+i*u,cy+j*u,cx+k*u,cy+m*u,2*u,col);
        };
        if(action==Action::Menu) {
            for(int t:{-6,0,6}) line(-9,t,t>0?4:9,t,t<0?accent:white);
        } else if(action==Action::Bell) {
            line(-10,6,10,6);
            for(float sign:{-1.f,1.f}) {
                line(sign*9,6,sign*7,2); line(sign*7,2,sign*6,-5);
                line(sign*6,-5,sign*3,-8);
            }
            line(-3,-8,3,-8); line(0,-8,0,-11);
            c.disc(cx,cy+9*u,2*u,accent);
        } else {
            line(-10,-5,-5,-5);line(-5,-5,-3,-8);line(-3,-8,3,-8);
            line(3,-8,5,-5);line(5,-5,10,-5);
            for(float sign:{-1.f,1.f}) line(sign*10,-6,sign*10,8);
            line(-11,8,11,8);
            c.disc(cx,cy+u,4.75f*u,white); c.disc(cx,cy+u,2.9f*u,dial_base);
        }
        c.hit(action,0,a,pad,row,row);
    };
    tool(pad,Action::Menu);
    tool(bell,Action::Bell);
    tool(cam,Action::Camera);
    minimap(c,s,mapX,pad,f.map_size);
    const float w=f.wide?164*u:bell-gap-x;
    const float left=x+11*u,right=x+w-11*u;
    c.box(x,pad,w,row,surface,10*u);
    const float energy=s.boost_available?std::clamp(float(s.energy01),0.f,1.f):0.f;
    const bool minimal=s.detail==1;
    const bool gear=moto && !minimal;
    const float dial=right-left-36*u;
    c.text(left,pad+30*u,31*u,fmt(minimal?"%.0f":"%.1f",std::abs(s.speed_kmh)),white,Face::Sport,0,dial);
    c.text(right,pad+(gear?15:28)*u,(gear?11:13)*u,"km/h",dim,Face::Bold,1,34*u);
    if(gear) c.text(right,pad+30*u,14*u,s.drive_available?fmt("%d 挡",s.gear+1):"滑行",white,Face::Bold,1,34*u);
    c.box(left,pad+35*u,right-left,3*u,hair,u*1.5f);
    c.box(left,pad+35*u,(right-left)*energy,3*u,s.boost_locked?warning:s.sprinting?accent:ice,u*1.5f);
    c.hit(Action::Detail,0,x,pad,w,row);
    if(const auto shift=ride_shifter(s)) {
        const float y=f.tools_y;
        const float a=pad+row+gap;
        c.box(a,y,153*u,row,surface,9);
        tachometer(c,s,a+51*u,y+row-8*u,51*u,u);
        c.text(a+76.5f*u,y+27*u,15*u,shift->label,white,Face::Bold,.5f,56*u);
        for(int i=0;i<2;++i) {
            const bool enabled=i?shift->up:shift->down;
            const float b=a+i*109*u;
            c.text(b+22*u,y+29*u,24*u,i?"+":"−",enabled?ice:dim,Face::Bold,.5f);
            if(enabled)c.hit(Action::ShiftCog,i+1,b,y,row,row);
        }
    }
}

void touch_timer(Canvas& c,const HudState& s) {
    const TouchDashboard f(c,s);
    const float x=f.timer_x,y=f.timer_y,w=f.timer_w,h=f.row,u=f.u;
    const bool practice=s.practice_phase!=PracticePhase::Off;
    const bool buttons=practice && s.practice_is_section;
    const bool lead=s.practice_phase==PracticePhase::LeadInReplay;
    const float clock_w=w-(buttons?108*u:0);
    const Color surface{.021f,.05f,.076f,.82f};
    c.box(x,y,clock_w,h,surface,10*u);
    if(!practice && s.trial_phase==TrialPhase::Workshop) {
        c.text(x+w/2,y+28*u,16*u,fmt("已放置 %d 道检查门",s.workshop_gate_count),white,Face::Bold,.5f,w-18*u);
        return;
    }
    if(!practice && s.trial_phase==TrialPhase::Countdown) {
        c.text(x+w/2,y+29*u,20*u,fmt("%d 秒后出发",std::max(1,(s.countdown_ticks+119)/120)),warning,Face::Bold,.5f);
        return;
    }
    if(buttons) {
        for(int i=0;i<2;++i) {
            const float a=x+w-(102-i*54)*u;
            c.box(a,y,48*u,h,surface,9*u);
            c.text(a+24*u,y+28*u,15*u,i?"结束":"重试",i?white:ice,Face::Bold,.5f);
            c.hit(i?Action::Leave:Action::Retry,0,a,y,48*u,h);
        }
    }
    const float left=x+10*u,right=x+clock_w-10*u;
    if(lead) {
        c.text(left,y+29*u,19*u,fmt("%.1f 秒后接管",s.practice_lead_in_sec),warning,Face::Bold,0,right-left);
        return;
    }
    const auto clock=format_race_time(practice?s.practice_elapsed_ms:s.elapsed_ms);
    const float width=std::min(127*u,(right-left)*(buttons?.66f:.49f));
    c.text(left,y+30*u,25*u,clock,white,Face::Sport,0,width);
    const float gap=right-left-width-6*u;
    if(practice) {
        c.text(right,y+28*u,16*u,fmt("%.0f m",s.section_distance),ice,Face::Bold,1,gap);
        return;
    }
    const int gate=s.gate_index-s.first_timed_gate+1;
    const auto step=s.gate_total?fmt("%d/%d 门",std::min(gate,s.gate_total),s.gate_total):string{};
    string target;
    if(s.route_preview && size_t(s.gate_index)<s.route_preview->gates.size()) {
        const auto& p=s.route_preview->gates[s.gate_index].pos;
        target=fmt("%.0f m",std::hypot(p.x-s.position.x,p.z-s.position.z));
    }
    const float next_w=std::min(gap*.45f,c.measure(target,17*u,Face::Bold));
    auto info=step;
    if(s.team) info=fmt("第 %d 名  ",s.team_rank)+step;
    if(s.online_race && !s.gate_total) info=s.room_status;
    const bool delta=s.last_split_delta_ms && s.detail==0;
    if(s.burst>0) info=fmt("加速 %.1f 秒",s.burst);
    else if(s.wake>0) info=s.wake>=1?"侧切加速":fmt("尾流 %.0f%%",s.wake*100);
    const float infoEnd=right-next_w-(target.empty()?0:8*u);
    const float infoWidth=std::max(0.f,infoEnd-left-width-6*u);
    c.text(infoEnd,y+(delta?16:28)*u,(delta?13:15)*u,info,white,Face::Bold,1,infoWidth);
    if(delta) c.text(infoEnd,y+31*u,14*u,format_delta_time(*s.last_split_delta_ms),
                     *s.last_split_delta_ms>0?warning:ice,Face::Bold,1,infoWidth);
    c.text(right,y+28*u,17*u,target,ice,Face::Bold,1,next_w);
    if(s.gate_total>0) {
        const float progress=std::clamp(float(gate-1)/s.gate_total,0.f,1.f);
        c.box(left,y+36*u,right-left,2*u,hair,u);
        c.box(left,y+36*u,std::max(4*u,(right-left)*progress),2*u,accent,u);
    }
}

void performance_hud(Canvas& c,const HudState& s) {
    const bool dev=s.graphics.developer;
    if(!dev && !s.graphics.show_fps) return;
    const TouchDashboard f(c,s);
    const RideFrame ride(c,s);
    const bool touch=TouchDashboard::shown(s);
    const float x=touch?f.pad:ride.pad;
    const float w=dev?std::min(256.f,c.w-2*x):78.f;
    float y=ride.pad+52;
    if(touch) {
        const bool spare=!s.can_shift && !s.navigation && !s.event &&
            s.trial_phase==TrialPhase::FreeRide && s.practice_phase==PracticePhase::Off;
        if(!dev && spare) {
            const float left=f.pad+f.row+f.gap;
            c.box(left,f.tools_y,w,27,ink,7);
            c.text(left+w/2,f.tools_y+19,14,fmt("%d FPS",s.frame_rate),ice,Face::Bold,.5f);
            return;
        }
        y=f.wide?f.pad+f.map_size+f.gap:f.notice_y;
        if(!f.wide && (s.first_ride || !s.toast_text.empty() || !s.story_hint.empty() ||
                       !s.venue_prompt.empty() || s.navigation || s.event)) y+=50;
    } else if(ride.top) y=ride.dial_y+192;
    c.box(x,y,w,dev?84:27,{.018f,.04f,.057f,.84f},7);
    c.text(x+10,y+19,14,fmt("%d FPS",s.frame_rate),ice,Face::Bold);
    if(!dev) return;
    c.text(x+w-10,y+19,13,fmt("%.1f ms   %d MiB",s.frame_ms,s.resident_mib),white,Face::Bold,1,w-87);
    c.text(x+10,y+39,13,fmt("%s   %d × %d   %d%%",graphics_labels[int(s.actual_graphics.quality)],
           s.world_width,s.world_height,s.actual_graphics.scale),white,Face::Body,0,w-20);
    c.text(x+10,y+57,12,fmt("主场景   %d 次绘制   %.1fk 三角形",s.main_draws,s.main_triangles/1000.),white,Face::Body,0,w-20);
    c.text(x+10,y+75,12,s.gpu_label,dim,Face::Body,0,w-20);
}

void instruments(Canvas& c, const HudState& s) {
    if(s.touch_ui) touch_controls(c,s,s.vehicle==VehicleId::Trail);
    if(TouchDashboard::shown(s)) {
        touch_dashboard(c,s);
        return;
    }
    const RideFrame f(c,s);
    const bool moto=s.vehicle==VehicleId::Trail;
    const bool short_view=f.stacked && c.h<740;
    const bool load=s.detail==2 && s.has_front_load;
    const float pad=f.pad,w=f.dial_w,size=f.map_size;
    const float meter=short_view?48:f.compact?60:72;
    const float row=short_view?16:f.compact?21:23;
    const float h=meter+(s.detail==1?17:2*row+16)+(load?row+10:0);
    const float y=f.top?f.dial_y:c.h-pad-h;
    const float inset=f.compact?12:16,left=pad+inset,right=pad+w-inset;
    minimap(c,s,c.w-size-pad,f.top?f.dial_y:c.h-pad-size,size);

    dial_panel(c,pad,y,w,h);
    c.text(left-2,y+meter-10,meter*.91f,fmt("%.1f",std::abs(s.speed_kmh)),white,Face::Sport,0,right-left-47);
    // Three angled marks tie the speed unit to the orange menu glyph.
    for(int i=0;i<3;++i) {
        const float x=right-27+i*9.f;
        c.stroke(x,y+meter-33,x+5,y+meter-43,5,i==2?accent:blend_tint(dial_top,accent,.28f+i*.24f));
    }
    c.text(right,y+meter-11,15,"km/h",dim,Face::Bold,1);
    const float amount=s.boost_available?std::clamp(float(s.energy01),0.f,1.f):0.f;
    const Color energy=s.boost_locked?warning:s.sprinting?accent:ice;
    c.box(left,y+meter,right-left,5,hair,2.5f);
    c.box(left,y+meter,(right-left)*amount,5,energy,2.5f);
    for(int k=1;k<5;++k) c.rect(left+(right-left)*k*.2f-1,y+meter,2,5,dial_base);
    if(s.detail!=1) {
        const float line=y+meter+row+5;
        const float half=(right-left)*.5f;
        const string status=moto?(s.drive_available?fmt("%d 挡  %.0f rpm",s.gear+1,s.rpm):"无动力滑行"):fmt("耐力 %.0f%%",amount*100);
        c.text(left,line,15,status,white,Face::Bold,0,half+3);
        c.text(right,line,14,s.boost_locked?"冷却":s.skill_active?s.skill_label:fmt("坡度 %+.1f%%",100*s.grade),
               s.boost_locked?warning:ice,Face::Bold,1,half-6);
        c.text(left,line+row,13,mode(s)+"模式",dim,Face::Body,0,half-8);
        c.text(right,line+row,13,fmt("抓地负载 %.0f%%",s.grip_load*100),s.grip_load>1?warning:dim,
               Face::Body,1,half+6);
        if(load) {
            const float axle=line+row+10;
            c.box(left,axle,right-left,3,ice,1.5f);
            c.box(left,axle,(right-left)*float(clamp(1-s.front_load,0.,1.)),3,accent,1.5f);
            c.text(left,axle+row,13,fmt("后轮 %.0f%%",100*(1-s.front_load)),white);
            c.text(right,axle+row,13,fmt("前轮 %.0f%%",100*s.front_load),white,Face::Body,1);
        }
    }
    c.hit(Action::Detail,0,pad,y,w,h);
    if(const auto shift=ride_shifter(s)) {
        // Keep the shifter opposite the taller input (the stick or the two-pedal stack).
        const bool flip=short_view && s.touch_ui && !s.navigation && !s.event &&
                        (s.touch_swapped!=s.touch_joystick);
        const float x=flip?c.w-pad-w:pad;
        const float yy=flip?f.dial_y+std::max(size,h)+5:f.top?y+h+5:y-51;
        const float key=(w-68)/2;
        dial_panel(c,x,yy,w,46,9);
        tachometer(c,s,x+w*.5f-25,yy+36,50,1);
        c.text(x+w*.5f,yy+29,15,shift->label,ice,Face::Bold,.5f,62);
        for(int i=0;i<2;++i) {
            const bool enabled=i?shift->up:shift->down;
            garage_ui::button(c,i+1,i?x+w-key:x,yy,key,46,i?"加挡":"减挡",
                enabled?garage_ui::selected:ink,enabled?Action::ShiftCog:Action::None);
        }
    }

    // Hotkeys only appear for the active input method, including remapped keys.
    const bool keys=!s.touch_ui && !s.controller;
    auto key=[&](float end,const char* name) {
        c.box(end-24,pad+10,24,24,hair,5);
        c.text(end-12,pad+27,14,s.shortcut(name),white,Face::Bold,.5f,21);
    };
    dial_panel(c,pad,pad,100,44,9);
    for(int i=0;i<3;++i) c.stroke(pad+16,pad+15+i*7,pad+(i==2?29:36),pad+15+i*7,2.6f,accent);
    c.text(pad+48,pad+28,16,"菜单",white,Face::Bold);
    c.hit(Action::Menu,0,pad,pad,100,44);
    if(!f.small) {
        const float x=pad+108;
        dial_panel(c,x,pad,188,44,9);
        icon(c,Action::CityMapOpen,x+22,pad+22,ice,.88f);
        c.text(x+41,pad+28,16,s.map_label,white,Face::Bold,0,keys?108:133);
        if(keys) key(x+179,"M");
        c.hit(Action::CityMapOpen,-1,x,pad,188,44);
    }
    const float end=c.w-pad;
    dial_panel(c,end-114,pad,114,44,9);
    c.text(end-(keys?72:57),pad+28,15,s.camera_label.empty()?"第三人称":s.camera_label,white,Face::Bold,.5f,keys?73:100);
    if(keys) key(end-9,"V");
    c.hit(Action::Camera,0,end-114,pad,114,44);
    if(s.touch_ui) {
        dial_panel(c,end-194,pad,72,44,9);
        c.text(end-158,pad+28,16,"车铃",white,Face::Bold,.5f);
        c.hit(Action::Bell,0,end-194,pad,72,44);
    }
}

#include "render/section_ui.inl"
void race_info(Canvas& c,const HudState& s) {
    const bool practice=s.practice_phase!=PracticePhase::Off;
    if(!practice && s.trial_phase==TrialPhase::FreeRide) return;
    if(TouchDashboard::shown(s)) {
        touch_timer(c,s);
        return;
    }
    const RideFrame f(c,s);
    const float x=f.timer_x,y=f.timer_y,w=f.timer_w,mid=x+w*.5f;
    if(!practice && s.trial_phase==TrialPhase::Countdown) {
        c.disc(mid,y+48,46,accent);
        c.disc(mid,y+48,42,dial_base);
        c.text(mid-3,y+69,60,to_string(std::max(1,(s.countdown_ticks+119)/120)),white,Face::Sport,.5f);
        return;
    }
    if(!practice && s.trial_phase==TrialPhase::Workshop) {
        dial_panel(c,x,y,w,74);
        c.text(mid,y+29,18,fmt("已放置 %d 道检查门",s.workshop_gate_count),ice,Face::Bold,.5f);
        c.text(mid,y+56,14,s.touch_ui?"打开菜单放置、撤销或保存检查门":"C 放置    Shift+C 撤销    Enter 保存并挑战",
               white,Face::Body,.5f,w-24);
        return;
    }
    const auto& stats=s.practice_stats;
    const bool finish=practice?s.practice_phase==PracticePhase::SectionFinished:s.trial_phase==TrialPhase::Finished;
    const bool lead=s.practice_phase==PracticePhase::LeadInReplay;
    const bool buttons=practice && s.practice_is_section && !finish;
    // A single 96-unit block leaves the horizon clear even on the shortest portrait screen.
    const float action_w=std::min(113.f,w*.30f);
    const float card=(buttons || finish)?w-action_w-6:w;
    const float left=x+14,right=x+card-14,span=right-left;
    dial_panel(c,x,y,card,96);
    if(buttons) {
        const float pos=x+w-action_w;
        section_button(c,Action::Retry,0,pos,y,action_w,s.touch_ui||s.controller?"重新开始":"重新开始  "+s.shortcut("R"),false);
        section_button(c,Action::Leave,0,pos,y+50,action_w,"结束练习",false);
    }
    if(finish) {
        const float pos=x+w-action_w;
        section_button(c,s.online_race?Action::Friends:Action::Retry,0,pos,y+25,action_w,
            s.online_race?"查看好友房间":s.touch_ui||s.controller?"立即重试":"立即重试  "+s.shortcut("R"),true);
    }

    const int gate=s.gate_index-s.first_timed_gate+1;
    const auto pb=practice?stats.best_ms:s.pb_ms;
    string title,corner;
    if(finish) title=(practice?stats.new_best:s.last_new_pb)?"刷新个人最佳":practice?"练习完成":"完赛";
    else if(practice) title=!s.practice_is_section?"倒回":s.testing_kit?"临时试骑":"区间练习";
    else if(s.online_race && !s.gate_total) title=s.district_chase?"街区捉人":"多人捉人";
    else {
        if(s.reverse) title="反向   ";
        if(s.laps>1) title+=fmt("第 %d/%d 圈   ",s.lap,s.laps);
        else if(!s.team && !s.reverse) title+=route_title(s.route_name)+"   ";
        if(s.team) title+=fmt("车队赛 %d/%d 名   ",s.team_rank,s.team_size+1);
        corner=fmt("第 %d/%d 门",gate,s.gate_total);
        if(pb || title.empty()) {
            title+=corner;
            corner.clear();
        }
    }
    if(pb) corner="PB  "+format_race_time(*pb);
    const float corner_w=corner.empty()?0.f:std::min(c.measure(corner,14,Face::Bold)+10,span*.50f);
    c.text(left,y+23,15,title,ice,Face::Bold,0,span-corner_w);
    if(!corner.empty()) c.text(right,y+23,14,corner,dim,Face::Bold,1,corner_w-8);
    const string clock=lead?fmt("%.1f 秒后接管",s.practice_lead_in_sec):
        format_race_time(practice?(finish?stats.section_ms:s.practice_elapsed_ms):(finish?s.last_finish_ms:s.elapsed_ms));
    auto delta=practice?std::optional<double>{}:finish?s.last_finish_delta_ms:s.last_split_delta_ms;
    if(practice && finish) delta=stats.section_ms-stats.orig_section_ms;
    c.text(left-1,y+59,lead?29:36,clock,white,Face::Sport,0,span-(delta||!practice?std::min(120.f,span*.36f):0));
    if(delta) c.text(right,y+57,19,format_delta_time(*delta),*delta<=0?ice:warning,Face::Bold,1,std::min(104.f,span*.33f));

    string note,target;
    if(practice) {
        if(finish) note=fmt("入弯 %.1f    弯心 %.1f    出弯 %.1f km/h",stats.entry_speed_kmh,stats.min_apex_kmh,stats.exit_speed_kmh);
        else if(lead) note=fmt("入弯 %.1f km/h   倾角 %+.0f°   区间 %.1f s",stats.entry_speed_kmh,s.practice_entry_lean_deg,s.practice_entry_offset_sec);
        else {
            note=fmt("原段 %.3f s",stats.orig_section_ms*.001);
            target=fmt("距终点 %.0f m",s.section_distance);
        }
    } else if(s.online_race) {
        note=s.room_status;
        if(s.burst>0) note=fmt("弹弓加速还剩 %.1f 秒",s.burst);
        else if(s.wake>=1) note="向侧面切出即可加速";
        else if(s.wake>0) note=fmt("正在跟车，已积累 %.0f%% 尾流",s.wake*100);
    } else {
        if(s.team) note=s.burst>0?fmt("弹弓加速 %.1f 秒",s.burst):
            s.wake>=1?"侧切加速":s.wake>0?fmt("尾流 %.0f%%",s.wake*100):"跟车积累尾流";
        else if(s.ghost_gap_m) note=std::abs(*s.ghost_gap_m)<.05?"与影子并排":fmt("影子间距 %+.1f m",*s.ghost_gap_m);
        else if(s.ghost_active) note="影子已启用";
        else if(!s.ghost_enabled) note="影子已关闭";
        if(s.route_preview && size_t(s.gate_index)<s.route_preview->gates.size()) {
            const auto& p=s.route_preview->gates[s.gate_index].pos;
            const auto& names=s.route_preview->gate_names;
            if(size_t(s.gate_index)<names.size()) target=names[s.gate_index];
            if(target.empty()) target=gate==s.gate_total?"终点":"下一门";
            const auto dist=fmt("%.0f m",std::hypot(p.x-s.position.x,p.z-s.position.z));
            // Keep the next gate on the right. A recorded split owns the large readout.
            if(pb || delta) target+="  "+dist;
            else c.text(right-1,y+58,27,dist,white,Face::Sport,1,std::min(110.f,span*.33f));
        }
    }
    const bool rail=note.empty() && s.gate_total>0 && !practice && !s.online_race && !finish;
    const float note_w=rail?span*.47f:target.empty()?span:std::min(span*.49f,c.measure(note,14,Face::Body));
    // Passed gates are mint, the current gate orange. Long custom routes use a continuous scale.
    if(rail) {
        if(s.gate_total<=24) {
            const float step=(note_w+2)/s.gate_total;
            for(int i=1;i<=s.gate_total;++i)
                c.box(left+(i-1)*step,y+75,step-2,5,i<gate?ice:i==gate?accent:hair,1.5f);
        } else {
            c.box(left,y+75,note_w,5,hair,2.5f);
            c.box(left,y+75,note_w*std::clamp(float(gate-1)/s.gate_total,0.f,1.f),5,ice,2.5f);
        }
    }
    c.text(left,y+83,14,note,dim,Face::Body,0,note_w);
    if(!target.empty()) c.text(right,y+83,15,target,ice,Face::Bold,1,span-note_w-6);
    if((s.team || s.online_race) && s.wake>0)
        c.box(left,y+89,span*std::min(1.f,float(s.wake)),3,ice,1.5f);
}
