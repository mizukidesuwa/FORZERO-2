// Included inside garage_ui. Values are fixed-step trials, not stat multipliers.
void bench_panel(Canvas& c,const G& g,float x,float y,float w,float h,bool change,bool bike) {
    using R=BikeBenchResult;
    struct Measurement { const char* label; const char* unit; double R::*get; bool lower; };
    const Measurement tests[]={
        {"起步到 20","秒",&R::accel_0_20_s,true}, {"干地刹停","米",&R::brake_30_m,true},
        {"雨天刹停","米",&R::wet_brake_30_m,true}, {"平地巡航","km/h",&R::flat_kmh,false},
        {"8% 上坡","km/h",&R::climb_8_kmh,false}, {bike?"冲刺峰值":"增压峰值","km/h",&R::sprint_peak_kmh,false}
    };
    c.box(x,y,w,h,worktop,9);
    x+=15; w-=30;
    c.text(x,y+27,18,"整车实测",white,Face::Bold);
    c.text(x+105,y+26,15,"即时对比  ›",ice,Face::Bold);
    c.hit(Action::GarageCommand,G::toggle_bench,x+92,y,98,38);
    c.text(x+199,y+26,14,change?"预选与已装对比":"已装与原厂对比",dim,Face::Body,0,w-290);
    c.text(x+w,y+26,15,g.detail?"返回对比":"测试条件",ice,Face::Bold,1);
    c.hit(Action::GarageCommand,G::details,x+w-87,y,100,38);
    c.rect(x,y+37,w,1,hair);
    const float pitch=(h-45)/6;
    if(g.detail) {
        const char* tips[]={"进阶模式，铺装路面，无风、无车流。",bike?"起步全力踩踏，计时到 20 km/h。":"全油门起步至 20 km/h，手动箱在红线升挡。",
            "干湿地都从 30 km/h 开始全力制动。","平地与上坡骑 30 秒，取末 5 秒平均速度。",
            bike?"冲刺从静止开始，记录 10 秒内最高速度。":"全油门并按住增压，取 10 秒内最高速度。","白线是对照值。条越长，单项表现越好。"};
        for(int i=0;i<6;i++) c.text(x,y+43+(i+.5f)*pitch+5,15,tips[i],dim,Face::Body,0,w);
        return;
    }
    const auto& reference=change?g.baseline:g.original;
    for(int i=0;i<6;i++) {
        const auto& test=tests[i];
        const float line=y+42+(i+.5f)*pitch;
        const float bx=x+90, bw=w-267;
        const double now=g.tested?(*g.tested).*test.get:-1;
        const double prev=reference?(*reference).*test.get:-1;
        const double orig=g.original?(*g.original).*test.get:-1;
        const double delta=(std::round(now*100)-std::round(prev*100))/100;
        const bool valid=now>=0 && prev>=0;
        const auto color=!valid || delta==0?dim:(delta<0)==test.lower?ice:warning;
        c.text(x,line+5,15,test.label,dim,Face::Body);
        if(bw>36) {
            c.rect(bx,line-3,bw,6,slate);
            auto amount=[&](double v) {
                if (v<0 || orig<=0) return 0.f;
                // A symmetric ratio maps stock to the midpoint and never clips extreme builds.
                return bw*float((test.lower?orig:v)/(orig+v));
            };
            if(orig>0 && now>=0) c.rect(bx,line-3,amount(now),6,delta==0?ice:color);
            if(orig>0 && prev>=0) c.rect(bx+amount(prev)-1,line-6,2,12,white);
        }
        const auto number=now>=0?fmt("%.2f %s",std::round(now*100)/100,test.unit):string(g.tested?"未达到":"测试中");
        c.text(x+w-74,line+5,16,number,white,Face::Bold,1,100);
        c.text(x+w,line+5,15,!valid?"":delta==0?"持平":fmt("%+.2f",delta),color,Face::Bold,1,67);
    }
}

string bench_note(const G& g,bool change,int slot,bool bike=true) {
    if (!g.show_bench) return change?"临时试骑不会更改已装配件。":"选择零件即可对比，整车实测可查看刹停距离。";
    if(!g.tested || (change && !g.baseline)) return "正在用同一名骑手试车。";
    const auto& b=*g.tested;
    if(change) {
        const auto& a=*g.baseline;
        auto gap=[](double p,double q) {return p<0 || q<0?0.:(std::round(q*100)-std::round(p*100))/100;};
        auto diff=[&](const char* name,double d,const char* win,const char* loss,const char* unit) {
            return d==0?string{}:fmt("%s%s %.2f %s",name,d>0?win:loss,std::abs(d),unit);
        };
        const string d[]={diff("起步",gap(b.accel_0_20_s,a.accel_0_20_s),"快","慢","秒"),
            diff("上坡",gap(a.climb_8_kmh,b.climb_8_kmh),"快","慢","km/h"),
            diff("干地刹停",gap(b.brake_30_m,a.brake_30_m),"缩短","增加","米"),
            diff("雨天刹停",gap(b.wet_brake_30_m,a.wet_brake_30_m),"缩短","增加","米"),
            diff("平路",gap(a.flat_kmh,b.flat_kmh),"快","慢","km/h"),
            diff(bike?"冲刺":"增压",gap(a.sprint_peak_kmh,b.sprint_peak_kmh),"快","慢","km/h")};
        const int priority[]={3,0,bike?2:1,bike?1:2,5};
        string note;
        for(int j=0;j<6;++j) {
            auto& part=d[(priority[std::clamp(slot,0,4)]+j)%6];
            if(part.empty()) continue;
            if(!note.empty()) return note+"，"+part+"。";
            note=part;
        }
        if(!note.empty()) return note+"。";
        return "这六项没有明显差异，可上路比较弯道和碎石表现。";
    }
    if (!bike) {
        const char* hint[]={"比较雨地抓地和铺装滚阻，再上路试试弯道。","用同一段坡比较爬坡齿组和极速齿组。",
            "悬挂影响碎石抓地、转向和制动。","带刹入弯时，留意转向损失。","比较短时加速与增压能量恢复。"};
        return hint[std::clamp(slot,0,4)];
    }
    const char* help[]={"换前胎时后胎默认跟随，也可在下方单独选择。",
        "低齿比省力，高齿比能用更低的踏频巡航。","把制动力分给前后轮，比较干地和雨天刹停距离。",
        "比较平路和坡道速度，再用熟悉的弯道试车。","冲刺峰值看短时速度，长距离还要考虑体力消耗。"};
    return help[std::clamp(slot,0,4)];
}

#include "render/assembly_panel.inl"

// Keep one gain and one trade-off next to the decision, using the rounded
// differences already shown in the table. Which row matters depends on the slot.
string comparison_note(const std::vector<Metric>& rows) {
    string gain,loss;
    for(const auto& row:rows) {
        if(!row.delta()) continue;
        auto& result=row.improved()?gain:loss;
        if(result.empty()) result=fmt("%s %+.1f %s",row.label,row.delta(),*row.suffix?"个百分点":"km/h");
    }
    return gain.empty()?loss:loss.empty()?gain:gain+"，"+loss;
}

void vehicle_workspace(Canvas& c,const HudState& s,const G& g) {
    const float old_w=c.w,old_h=c.h;
    const bool wide=c.w/c.h>=1.17f;
    float scale=wide?std::max(1080.f/c.w,750.f/c.h):std::max(482.f/c.w,1194.f/c.h);
    c.w*=scale; c.h*=scale;
    const float w=std::min(wide?1410.f:690.f,c.w-36),x=(c.w-w)/2;
    const float height=wide?704:1148,y=(c.h-height-24)/2;
    const float top=y+64, bottom=y+height;
    const float left=wide?(w-24)*.54f:w;
    const float rx=wide?x+left+24:x, rw=x+w-rx;
    const float ry=wide?top:top+518;
    // Vehicle and paint are keyboard stops too. On those stops the command
    // handler treats a click in the parts list as a tyre selection.
    const bool part_focus=s.garage_slot>=1 && s.garage_slot<=5;
    const int slot=part_focus?s.garage_slot-1:0;
    const bool full=g.in_library || g.pending==G::stock || g.pending==G::opponent || g.pending==G::personal_best;
    const auto v=s.vehicle;
    const bool bike=v==VehicleId::Bike;
    const auto p=g.preview(v,s.parts,slot);
    const auto t=g.candidate_tuning(v,s.tuning);
    const bool change=p!=s.parts || t!=s.tuning;
    const auto budget=build_cost(v,p,s.budget_class,t);
    const int spent=build_cost(v,s.parts,s.budget_class,s.tuning).total_price;
    const int limit=s.room_cap>=0?s.room_cap:budget.limit;
    const string cap=limit<0?(s.budget_class==BudgetClass::Party?"派对":"不限"):fmt("¥%d",limit);
    const bool room=s.room_cap>=0;
    c.rect(0,0,c.w,c.h,ink);
    c.chevron(x+9,y+29,-1,ice);
    c.text(x+26,y+37,23,"车库",white,Face::Bold);
    c.hit(Action::Back,0,x-5,y,88,55);
    if (wide && !s.room_status.empty()) c.text(x+110,y+36,16,s.room_status,ice,Face::Bold,0,left-135);
    const char* tabs[]={"装车","驾驶调校","声音","骑手皮肤"};
    const float tab=std::min(118.f,(w-88)/4);
    for(int i=0;i<4;i++) {
        float xx=x+w-(4-i)*tab;
        c.text(xx+tab/2,y+35,17,tabs[i],i?dim:ice,Face::Bold,.5f,tab-5);
        if(!i)c.rect(xx+10,y+49,tab-20,3,ice);
        c.hit(i==3?Action::Skins:Action::Tab,i==3?0:i,xx,y,tab,53);
    }
    c.rect(x,y+54,w,1,hair);
    using E=AssemblyEditor;
    const bool editing=g.editing(s.tuning);
    const float b=(left-18)/4;
    button(c,1,x,top,b,40,bike?"自行车  ›":"摩托车  ›",s.garage_slot==0?selected:slate,Action::Adjust);
    button(c,G::open_style,x+b+6,top,b,40,"外观与涂装",s.garage_slot==6?selected:slate,Action::Style);
    button(c,E::open,x+3*b+18,top,b,40,editing?"自由组装":t.assembly?"继续组装":"自由组装",
               editing?selected:slate,editing || g.naming?Action::None:Action::GarageCommand);
    button(c,1,x+2*b+12,top,b,40,"预算 "+cap+"  ›",slate,Action::Budget);
    const float dh=wide?(g.show_bench?294:334):206;
    const float spin=wide?40:46;
    diagram(c,s,g,p,s.paint_swatch,x,top+48,left,dh,full || s.garage_slot==6?-1:slot,spin);
    for(int i=0;i<2;++i) {
        const float cx=i?x+left-spin/2-5:x+spin/2+5, cy=top+53+spin/2;
        c.disc(cx,cy,spin*.41f,{.075f,.114f,.143f,.68f});
        c.chevron(cx,cy,i?1:-1,white);
        c.hit(Action::GarageCommand,i?G::spin_right:G::spin_left,cx-spin/2,cy-spin/2,spin,spin);
    }
    const float tools=top+dh+56;
    const float tool=g.rival?(left-18)/4:(left-12)/3;
    button(c,G::library_page,x,tools,tool,40,g.in_library?"返回装车":"配装库",g.in_library?selected:slate);
    button(c,G::stock,x+tool+6,tools,tool,40,"恢复原厂",g.pending==G::stock?selected:slate);
    button(c,G::personal_best,x+2*tool+12,tools,tool,40,"个人最佳",g.pending==G::personal_best?selected:slate);
    if(g.rival) button(c,G::opponent,x+3*tool+18,tools,tool,40,"对手配装",g.pending==G::opponent?selected:slate);
    const float py=tools+50, ph=(wide?bottom:ry-10)-py;
    string summary;
    if (g.show_bench) bench_panel(c,g,x,py,left,ph,change,bike);
    else {
        c.box(x,py,left,ph,worktop,9);
        const int focus=full || editing || !part_focus?-1:slot;
        const auto rows=compare(s,g,p,focus);
        metrics(c,rows,x+15,py+10,left-30,ph-16,change);
        if(change) summary=comparison_note(rows);
        c.text(x+104,py+26,15,"整车实测  ›",ice,Face::Bold);
        c.hit(Action::GarageCommand,G::toggle_bench,x+92,py,100,36);
    }

    const bool front_only=bike && slot==0 && !t.rear_tyre.empty();
    const string title=editing?"自由组装":g.in_library?"配装库":g.pending==G::stock?"恢复原厂":g.pending==G::opponent?"对手配装":
        g.pending==G::personal_best?"个人最佳":front_only?"前轮轮胎":!bike && slot==0?"前后轮胎":slot_name(bike,slot);
    c.text(rx,ry+25,22,title,white,Face::Bold);
    const bool affordable=budget.valid && (limit<0 || budget.total_price<=limit);
    const string total=change?fmt("已装 ¥%d    预选 ¥%d",spent,budget.total_price):fmt("已装 ¥%d",spent);
    string balance;
    if(limit>=0) balance=fmt("%s%s ¥%d",room?"房间":"",budget.total_price>limit?"超出":"余款",
                             std::abs(limit-budget.total_price));
    else if(change) balance=budget.total_price==spent?"价格不变":fmt("差价 %+d 元",budget.total_price-spent);
    const float badge=balance.empty()?0:std::min(c.measure(balance,15,Face::Bold)+20,rw*.36f);
    if(badge>0) {
        c.box(rx+rw-badge,ry+3,badge,29,affordable?selected:Color{.283f,.169f,.133f,1},6);
        c.text(rx+rw-badge/2,ry+23,15,balance,affordable?ice:warning,Face::Bold,.5f,badge-12);
    }
    const float reserve=badge>0?badge+12:0;
    c.text(rx+rw-reserve,ry+23,16,total,change?dim:ice,Face::Bold,1,rw-reserve-100);
    // Keep garage feedback in its own line above the actions. In the library
    // the bottom line may be a live name input, so use the clipboard hint.
    const bool feedback=s.garage_state && !s.loading_map && !s.toast_text.empty();
    if(feedback && !g.in_library) {
        c.box(rx,bottom-80,rw,27,slate,5);
        c.rect(rx+5,bottom-75,3,17,ice);
        c.text(rx+17,bottom-62,15,s.toast_text,white,Face::Bold,0,rw-27);
    }
    if(editing) {
        assembly_panel(c,g,t,rx,ry+40,rw,bottom,affordable,budget.illegal,room,s.touch_ui,change,feedback);
        if(!s.touch_ui && wide && s.toast_text.empty())
            c.text(x,bottom+25,14,bike?"数字键 1 至 3 切换分组     方向键换件     S 另存     Enter 装车     T 试骑":
                "数字键 1 至 5 切换分组     方向键换件     Delete 拆下     Z 和 Y 撤销与重做     S 另存     Enter 装车     T 试骑",dim);
        c.w=old_w; c.h=old_h;
        return;
    }
    const float row_y=ry+38, pitch=wide?50:47;
    if(g.in_library) {
        auto& list=(g.library?*g.library:default_loadouts()).slots(v);
        for(int i=0;i<4 && g.page_first()+i<int(list.size());++i) {
            const int j=g.page_first()+i;
            const auto& item=list[j];
            auto cost=build_cost(v,item.parts,s.budget_class,item.tuning);
            const float yy=row_y+pitch*i;
            const bool active=j==g.selected;
            c.box(rx,yy,rw,pitch-4,active?selected:slate);
            auto paint=vehicle_paint(v,item.paint_id);
            c.box(rx+13,yy+pitch/2-10,16,16,{paint.r,paint.g,paint.b,1});
            const bool fitted=item.parts==s.parts && item.tuning==s.tuning &&
                (item.look==g.equipped_style && paint.name==s.paint_name);
            c.text(rx+40,yy+pitch/2+4,16,item.name,white,Face::Bold,0,rw-171);
            if(fitted)c.text(rx+rw-89,yy+pitch/2+4,14,"已装",ice,Face::Body,1);
            c.text(rx+rw-13,yy+pitch/2+4,16,fmt("¥%d",cost.total_price),cost.valid?ice:warning,Face::Bold,1);
            c.hit(Action::GarageCommand,G::loadout+i,rx,yy,rw,pitch);
        }
        const float line=row_y+4*pitch, cell=(rw-110)/3;
        button(c,G::previous_page,rx,line,46,39,"‹");
        button(c,G::save,rx+51,line,cell,39,"覆盖");
        button(c,G::rename,rx+56+cell,line,cell,39,"重命名");
        button(c,g.selected<4?G::restore:G::remove,rx+61+cell*2,line,cell,39,g.selected<4?"恢复默认":"移除");
        button(c,G::next_page,rx+rw-46,line,46,39,"›");
        const float share=(rw-12)/3;
        button(c,G::copy_setup,rx,line+46,share,38,"复制配装");
        button(c,G::paste_setup,rx+share+6,line+46,share,38,"粘贴收藏");
        button(c,G::duplicate,rx+2*share+12,line+46,share,38,"另存当前车",selected);
        c.text(rx,line+106,14,fmt("第 %d 页，共 %d 套",g.selected/4+1,int(list.size())),dim);
        c.text(rx+rw,line+106,feedback?15:14,feedback?s.toast_text:"粘贴只收藏，确认后再装车",
               ice,feedback?Face::Bold:Face::Body,1,rw-140);

    } else if(!full) {
        const auto options=slot_option_keys(v,slot);
        c.box(rx,row_y,rw,pitch*options.size(),worktop,9);
        for(int i=0;i<int(options.size());i++) {
            const auto& key=options[i];
            const float yy=row_y+pitch*i;
            const bool selected_part=p.slot(slot)==key;
            const bool fitted=s.parts.slot(slot)==key;
            const float cy=yy+pitch/2;
            if(selected_part) {
                c.box(rx,yy,rw,pitch,{.247f,.596f,.545f,1},8);
                c.box(rx+1.5f,yy+1.5f,rw-3,pitch-3,selected,7);
            } else if(i && p.slot(slot)!=options[i-1]) c.rect(rx+15,yy,rw-30,1,hair);
            c.disc(rx+22,cy,7.5f,selected_part?ice:Color{.396f,.482f,.52f,1});
            c.disc(rx+22,cy,6,selected_part?selected:worktop);
            if(selected_part) c.disc(rx+22,cy,3.8f,ice);
            c.text(rx+42,cy+6,18,part_name(v,slot,key),white,selected_part?Face::Bold:Face::Body,0,rw-218);
            const bool party=part_is_illegal(key);
            const string status=fitted?"已装":selected_part?"预选":"";
            c.text(rx+rw-100,cy+5,15,status,ice,Face::Bold,1);
            if(party) c.text(rx+rw-(status.empty()?100:141),cy+5,14,"派对限定",warning,Face::Body,1);
            const int price=part_price(v,slot,key);
            c.text(rx+rw-15,cy+5,17,fmt("¥%d",front_only?(price+1)/2:price),
                   selected_part?ice:white,Face::Bold,1,79);
            c.hit(Action::GarageCommand,G::option+i,rx,yy,rw,pitch);
        }
    } else {
        for(int i=0;i<5;i++) {
            c.text(rx,row_y+pitch*(i+.6f),16,slot_name(bike,i),dim);
            c.text(rx+rw,row_y+pitch*(i+.6f),17,part_name(v,i,p.slot(i)),white,Face::Bold,1);
            c.rect(rx,row_y+pitch*(i+1)-4,rw,1,hair);
        }
    }
    const float line=bottom-(wide?300:260), step=wide?50:g.in_library?42:46;
    if(bike && !g.in_library) {
        c.text(rx,line-10,17,"机械设定",white,Face::Bold);
        if(!full) {
            c.text(rx+rw,line-10,15,"恢复联动和默认值",ice,Face::Body,1);
            c.hit(Action::GarageCommand,G::reset_setup,rx+rw-175,line-(wide?38:32),175,wide?38:32);
        }
    }
    const bool complete=!t.assembly || resolve_assembly(*t.assembly).rideable;
    if(bike || t.assembly) {
        string rear=t.rear_tyre.empty()?"跟随前轮":part_name(v,0,t.rear_tyre)+fmt("  ¥%d",(part_price(0,t.rear_tyre)+1)/2);
        auto adjust=[&](int row,const string& label,const string& value,int code,bool changed) {
            float yy=line+step*row+(g.in_library?step:0.f);
            c.rect(rx,yy,rw,1,hair);
            c.text(rx,yy+step*.5f+5,16,label,dim);
            const float key=wide?47:55;
            const float controls=full?0:2*key+18;
            c.text(rx+rw-controls,yy+step*.5f+5,16,value,changed?ice:white,Face::Bold,1,rw-controls-102);
            if(!full) {
                for(int i=0;i<2;++i) {
                    const float center=rx+rw-key*.5f-(1-i)*(key+6);
                    c.box(center-key/2,yy+3,key,step-6,slate,6);
                    c.stroke(center-6,yy+step/2,center+6,yy+step/2,2,white);
                    if(i)c.stroke(center,yy+step/2-6,center,yy+step/2+6,2,white);
                    c.hit(Action::GarageCommand,code+i,center-key/2,yy,key,step);
                }
            }
        };
        if(!bike && t.assembly) {
            const auto m=resolve_trail(*t.assembly);
            const auto& motor=m.motor;
            adjust(0,"发动机",motor.engine.empty()?"未装":trail::engine(motor.engine).name,0,true);
            adjust(1,"变速箱",!m.chain?"动力未接通":t.assembly->engaged?fmt("手动五速    %d 挡起步",t.assembly->engaged):"自动五速",0,true);
            adjust(2,"前叉与后减震",(motor.fork.empty()?string("未装"):part_name(v,2,motor.fork))+"    "+
                (motor.shock.empty()?string("未装"):part_name(v,2,motor.shock)),0,true);
        } else if(t.assembly) {
            auto m=resolve_assembly(*t.assembly);
            auto brake=[&](const string& key){return key.empty()?string("无"):part_name(v,2,key);};
            adjust(0,"前刹与后刹",brake(m.front_brake)+"    "+brake(m.rear_brake),0,true);
            adjust(1,"传动",m.chain?fmt("牙盘 %d 齿    飞轮 %d 齿    共 %d 挡",m.ring,m.cog,int(m.cogs.size())):"未接通",0,true);
            adjust(2,"自由组装",fmt("已装 %d 件    ",int(t.assembly->items.size()))+(complete?"可上路":"草稿"),0,true);
        } else {
            adjust(0,"后轮轮胎",rear,G::rear_prev,t.rear_tyre!=s.tuning.rear_tyre);
            adjust(1,"制动力分配",t.front_brake_share?fmt("前 %.0f%%   后 %.0f%%",100*t.front_brake_share,100*(1-t.front_brake_share)):"自动",
                   G::front_less,t.front_brake_share!=s.tuning.front_brake_share);
            adjust(2,"传动比",t.drive_ratio?fmt("%.3f",t.drive_ratio):fmt("随齿组  %.3f",fitted_drive_ratio(p)),
                   G::gear_less,t.drive_ratio!=s.tuning.drive_ratio);
        }

    } else {
        const float my=g.in_library?row_y+4*pitch+118:line-16;
        const float end=g.in_library?bottom-89:line+3*step;
        if(g.in_library || g.show_bench) metrics(c,compare(s,g,p,full?-1:slot),rx,my,rw,end-my,change);
        else {
            c.box(rx,my,rw,end-my,slate,9);
            c.text(rx+16,my+29,16,change?"准备换上":"当前配装",ice,Face::Bold);
            c.text(rx+16,my+65,22,part_name(v,slot,p.slot(slot)),white,Face::Bold,0,rw-32);
            c.text(rx+16,my+97,15,bench_note(g,change,slot,false),dim,Face::Body,0,rw-32);
            if(slot==0 && end-my>141)c.text(rx+16,my+130,14,"自由组装可独立更换前后胎与制动",dim,Face::Body,0,rw-32);
        }
    }

    const bool writing=g.pending==G::save || g.pending==G::restore || g.pending==G::remove || g.naming;
    const auto swap=budget_swap(v,p,full?-1:slot,s.budget_class,t);
    const bool rebalance=!t.assembly && !budget.valid && swap && build_cost(v,*swap,s.budget_class,t).valid;
    const string ok=g.naming?"保存名称":g.pending==G::remove?"确认移除":g.pending==G::restore?"确认恢复默认":
        g.pending==G::save?"确认覆盖":!complete?"待组装":budget.illegal?"派对限定":rebalance?"退回部分零件":!budget.valid?"超出预算":
        full?"应用配装":change?"确认装上":"已装上";
    const string note=g.naming?(g.name.empty()?"输入名称，回车保存":g.name+"_"):writing?"正在编辑  "+g.selection(v).name:rebalance?"保留选中部件，其余部分零件将换回原厂。":
        !complete?(bike?"点击继续组装，补齐车架和两个车轮。":"点击继续组装，补齐车架、车轮与悬挂。"):g.in_library && !change?
        "选择另一套方案即可对比。":!summary.empty()?summary:bench_note(g,change,slot,bike);
    if(g.in_library || (!feedback && (writing || change || g.show_bench || !complete)))
        c.text(rx,bottom-66,15,note,writing?warning:dim,Face::Body,0,rw);
    const float third=(rw-12)/3;
    const bool choosing=writing || change || full || g.pending>=0;
    if(choosing)button(c,G::cancel,rx,bottom-49,third*.72f,49,writing||g.in_library?"取消":"放弃修改");
    else button(c,0,rx,bottom-49,third,49,"返回",slate,Action::Back);
    const bool enable=writing || rebalance || (complete && budget.valid && (change || full));
    if(choosing)primary_button(c,rebalance && !writing?G::rebalance:G::confirm,rx+third*.72f+6,bottom-49,third*1.23f,49,ok,
                              enable?Action::GarageCommand:Action::None);
    const bool test=g.can_test && !writing && complete;
    const string test_label=test?(g.repeat?"重试原路段":"临时试骑"):
        s.trial_phase==TrialPhase::FreeRide && !room?"先骑一段路":"仅自由骑行";
    if(test && !choosing) primary_button(c,G::test_section,rx+third+6,bottom-49,rw-third-6,49,test_label);
    else button(c,G::test_section,rx+(choosing?third*1.95f+12:third+6),bottom-49,choosing?third*1.05f:rw-third-6,49,
                test_label,test?selected:slate,test?Action::GarageCommand:Action::None);
    if(!g.in_library) {
        const float ty=line+step*3+3;
        const bool staging=!g.staged_undo.empty() || !g.staged_redo.empty();
        button(c,G::undo_setup,rx,ty,76,36,"撤销",slate,(staging?g.staged_undo:g.undo).empty()?Action::None:Action::GarageCommand);
        button(c,G::redo_setup,rx+82,ty,76,36,"重做",slate,(staging?g.staged_redo:g.redo).empty()?Action::None:Action::GarageCommand);
        const string why=room?"按房间预算计价，确认后提交配装":
            !bike?(change?"尚未装上，取消可放弃预选":"点车上部件比较性能"):
            !change?"点击车上部件换件":
            t.drive_ratio!=s.tuning.drive_ratio && t.drive_ratio>0?"齿比越低，同车速下踏频越高":
            t.front_brake_share!=s.tuning.front_brake_share?"前后轮分别受各自抓地力限制":
            t.rear_tyre!=s.tuning.rear_tyre?"前轮影响转向，后轮影响驱动":
            p.gears!=s.parts.gears?"换齿组会改变轮上推力和踏频":
            p.brakes!=s.parts.brakes?"制动力还受轮胎抓地力限制":
            p.sprint!=s.parts.sprint?"冲刺强度与体力消耗会一起变化":"尚未装上，取消可放弃预选";
        if(bike || room)c.text(rx+rw,ty+23,14,why,dim,Face::Body,1,rw-166);
    }
    if(!s.touch_ui && s.toast_text.empty() && wide)
        c.text(x,bottom+25,14,g.in_library?"方向键选方案     Ctrl+C 复制     Ctrl+V 收藏     Enter 装上":
            "方向键选择零件     Enter 装上     T 试骑路段     Tab 返回",dim);
    c.w=old_w; c.h=old_h;
}
