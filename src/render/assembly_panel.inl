// Included inside garage_ui. Each action edits the same candidate used by the bench and the rider.
void assembly_panel(Canvas& c,const G& g,const DrivingTuning& t,float x,float y,float w,float bottom,
                    bool allowed,bool party,bool room,bool touch,bool change,bool feedback) {
    using E=AssemblyEditor;
    const auto& kit=*t.assembly;
    const auto m=resolve_assembly(kit);
    auto find=[&](const char* mount){return E::find(kit,mount);};
    const auto& e=g.editor;
    const float third=(w-12)/3;
    auto action=[](bool b){return b?Action::GarageCommand:Action::None;};
    const bool motor=kit.vehicle==VehicleId::Trail;
    const char* tabs[]={"车架与轮组","前后制动","链条与齿轮"};
    constexpr std::array<const char*,E::trail_pages> motor_tabs{"车架轮组","动力传动","五挡齿比","前后制动","悬挂调校"};
    const float tab=motor?(w-6*(E::trail_pages-1))/E::trail_pages:third;
    for(int i=0;i<(motor?E::trail_pages:3);i++) {
        auto xx=x+(tab+6)*i;
        button(c,(motor?E::trail_page:E::road)+i,xx,y,tab,43,motor?motor_tabs[i]:tabs[i],e.page==i?selected:slate);
        if(e.page==i)c.rect(xx+10,y+40,tab-20,3,ice);
    }
    const float top=y+54, foot=bottom-157, step=(foot-top-6)/5;
    const float right=x+w;
    auto row=[&](int index,const string& label,const string& name,const string& price,int prev,int next,int toggle,const string& act,bool on) {
        float yy=top+step*index;
        const bool focus=e.focus==index;
        c.box(x,yy,w,step-6,focus?selected:worktop);
        if(focus)c.rect(x,yy+6,3,step-18,ice);
        c.text(x+11,yy+step/2+2,16,label,focus?ice:dim,Face::Bold);
        const float key=touch?54:46;
        button(c,prev,x+60,yy,key,step-6,"‹");
        const auto width=w-145-2*key;
        c.text(x+60+key+width*.5f,yy+step/2+(price.empty()?2:-5),17,name,on?white:dim,Face::Bold,.5f,width-6);
        if(!price.empty())c.text(x+60+key+width*.5f,yy+step/2+13,14,price,ice,Face::Body,.5f,width-6);
        button(c,next,right-85-key,yy,key,step-6,"›");
        button(c,toggle,right-79,yy,79,step-6,act,on?ink:selected);
    };
    auto mount=[&](int i) {
        auto item=find(E::mounts[i]);
        int slot=component_slot(E::mounts[i]);
        row(i%4,E::titles[i],item?part_name(VehicleId::Bike,slot,item->key):"空",
            item?(part_is_illegal(item->key)?string("派对限定  "):string())+fmt("¥%d",component_price(*item)):"",
            E::cycle_back+i,E::cycle_next+i,item?E::detach+i:E::cycle_next+i,item?"拆下":"装上",item);
    };
    auto hint=[&](int i,const string& label,const string& value) {
        float yy=top+step*(i+.5f);
        c.text(x+6,yy+4,15,label,dim);
        c.text(right-5,yy+4,15,value,ice,Face::Bold,1,w-115);
    };
    auto motor_mount=[&](int i) {
        const auto key=E::motor_mounts[i];
        const auto* item=find(key);
        string name="空",price;
        if(item) {
            if(i==0 && item->key=="stock") name="原厂车架";
            else if(i==5) name=trail::engine(item->key).name;
            else if(i==8) name="传动链条";
            else if(i==9) name=fmt("后链轮 %d 齿",item->teeth);
            else name=part_name(VehicleId::Trail,trail::slot(key),item->key);
            price=(part_is_illegal(item->key)?string("派对限定  "):string())+fmt("¥%d",trail::price(*item));
        }
        if(i==8) {
            const float yy=top+3*step;
            c.box(x,yy,w,step-6,e.focus==3?selected:worktop);
            c.text(x+11,yy+step/2+2,16,"链条",e.focus==3?ice:dim,Face::Bold);
            c.text(x+w*.46f,yy+step/2+2,16,item?"已连接    ¥0":"已拆下",item?white:dim,Face::Bold,.5f);
            button(c,item?E::trail_detach+i:E::trail_next+i,right-79,yy,79,step-6,item?"拆下":"装上",item?ink:selected);
            return;
        }
        row(i%5,E::motor_titles[i],name,price,E::trail_back+i,E::trail_next+i,
            item?E::trail_detach+i:E::trail_next+i,item?"拆下":"装上",item);
    };
    if(motor && e.page<2) {
        for(int i=0;i<5;++i) motor_mount(5*e.page+i);
    } else if(motor && e.page==4) {
        constexpr const char* labels[]={"前硬度","前阻尼","后硬度","后阻尼"};
        for(int i=0;i<4;++i) {
            const auto& trim=kit.suspension[i/2];
            const auto& spring=i<2?m.motor.fork:m.motor.shock;
            if(spring.empty()) {
                hint(i,labels[i],i<2?"请先装上前叉":"请先装上后减震");
                continue;
            }
            const int offset=i%2?trim.damping:trim.stiffness;
            const auto desc=spring=="soft"?"长行程越野":spring=="stiff"?"竞技硬避震":"原厂悬挂";
            row(i,labels[i],offset?fmt("%+d%%",offset):"标准",desc,
                E::spring_less+i,E::spring_more+i,E::spring_reset+i,"复原",true);
        }
        if(m.motor.fork.empty() || m.motor.shock.empty())
            primary_button(c,E::trail_page,x,top+4*step,w,step-6,"安装前叉和后减震");
        else hint(4,"调节范围",fmt("±%d%%    每格 %d%%    调校免费",trail::trim_limit,trail::trim_step));
    } else if(motor && e.page==2) {
        if(m.motor.gearbox.empty()) {
            hint(0,"变速箱","未安装");
            primary_button(c,E::trail_page+1,x,top+step,w,step-6,"前往动力传动页");
        } else {
            row(0,"换挡",kit.engaged?fmt("手动  %d 挡起步",kit.engaged):"自动五速","",
                E::mode_less,E::mode_more,E::automatic,"自动",true);
            const float cell=(w-24)/5;
            const auto& drive=m.motor;
            const int gear=e.gear;
            for(int i=0;i<5;i++) {
                const float xx=x+i*(cell+6),yy=top+step;
                const bool active=i==gear;
                c.box(xx,yy,cell,step-6,active?selected:slate);
                c.text(xx+cell/2,yy+step*.5f-6,16,fmt("%d 挡",i+1),active?ice:white,Face::Bold,.5f);
                c.text(xx+cell/2,yy+step*.5f+14,14,fmt("%d 齿",drive.teeth[i]),dim,Face::Body,.5f);
                if(active) c.rect(xx+9,yy+step-10,cell-18,3,e.focus==1?accent:ice);
                c.hit(Action::GarageCommand,E::select_gear+i,xx,yy,cell,step-6);
            }
            const int stock=trail::stock_teeth[gear];
            row(2,fmt("%d 挡",gear+1),fmt("从动轮 %d 齿",drive.teeth[gear]),
                fmt("原厂 %d 齿    ¥%d",stock,stock==drive.teeth[gear]?0:trail::gear_price),
                E::tooth_less,E::tooth_more,E::tooth_reset,"复原",true);
            if(drive.final_teeth && g.params) {
                const double scale=drive.reduction(gear);
                const double speed=g.params->traction.stock_redline_speed(gear)/scale;
                hint(3,"当前挡",fmt("传动比 ×%.3f    红线 %.1f km/h",scale,speed*3.6));
            } else hint(3,"终传","未安装后链轮");
            hint(4,"换挡方式",kit.engaged?(touch?"仪表旁点减挡或加挡":"逗号、句号键或手柄左右肩键"):"根据车速自动升降挡");
        }
    } else if(!motor && e.page==0) {
        for(int i=0;i<4;++i)mount(i);
        hint(4,fmt("已装 %d 件",int(kit.items.size())),m.rideable && m.chain && !m.sprint?
             "没有冲刺组件，仍可正常踩踏":"前后轮可混装，箭头切换型号");
    } else if(motor || e.page==1) {
        if(motor) { motor_mount(10); motor_mount(11); }
        else { mount(4); mount(5); }
        const bool front=!m.front_brake.empty(), rear=!m.rear_brake.empty();
        if(front && rear)
            row(2,"分配",t.front_brake_share?fmt("前 %.0f%%   后 %.0f%%",100*t.front_brake_share,100*(1-t.front_brake_share)):"自动",
                "",E::brake_less,E::brake_more,E::brake_auto,"自动",true);
        else hint(2,"制动力",front?"仅前轮制动":rear?"仅后轮制动":"无制动");
        if(g.tested && g.tested->brake_30_m>=0) {
            hint(3,"干地刹停",fmt("%.2f 米",g.tested->brake_30_m));
            hint(4,"雨天刹停",g.tested->wet_brake_30_m>=0?fmt("%.2f 米",g.tested->wet_brake_30_m):"未刹停");
        } else if(!g.show_bench && motor) {
            button(c,G::toggle_bench,x,top+step*3,w,step-6,"整车实测   查看干湿地刹停距离",selected);
        } else hint(3,"刹停测试",g.tested?"未完成":"测试中");
    } else {
        auto ring=find("ring");
        row(0,"牙盘",ring?fmt("%d 齿",m.ring):"空",ring?fmt("¥%d",component_price(*ring)):"",
            E::ring_less,E::ring_more,E::toggle_ring,ring?"拆下":"装上",ring);
        const bool chain=find("chain");
        const float line=top+step;
        button(c,E::toggle_chain,x,line,126,step-6,chain?"拆下链条":"装上链条",chain?slate:selected);
        c.text(right,line+step/2+2,16,m.chain?fmt("当前齿比 %.3f    共 %d 挡",m.ratio,int(m.cogs.size())):"传动未接通",m.chain?ice:warning,Face::Bold,1,w-138);
        const float cell=(w-25)/6;
        for(int i=0;i<12;++i) {
            float xx=x+(i%6)*(cell+5),yy=top+(2+i/6)*step;
            if(i<int(m.cogs.size())) {
                auto teeth=m.cogs[i];
                button(c,E::pick+i,xx,yy,cell,step-6,fmt("%d 齿",teeth),m.cog==teeth?selected:slate);
                if(m.cog==teeth) c.rect(xx+9,yy+step-10,cell-18,3,ice);
            } else c.box(xx,yy,cell,step-6,ink);
        }
        float yy=top+4*step;
        button(c,E::add_cog,x,yy,third,step-6,"加一片飞轮",selected);
        button(c,E::cog_less,x+third+6,yy,(third-6)/2,step-6,"−1 齿",slate,action(m.cog));
        button(c,E::cog_more,x+third*1.5f+9,yy,(third-6)/2,step-6,"+1 齿",slate,action(m.cog));
        button(c,E::remove_cog,x+2*third+12,yy,third,step-6,"拆下所选",slate,action(m.cog));
    }
    float unit=(w-18)/4;
    button(c,E::blank,x,foot,unit,40,"全部拆下");
    button(c,E::undo,x+unit+6,foot,unit,40,"撤销",slate,action(g.draft?!e.past.empty():!g.undo.empty()));
    button(c,E::redo,x+unit*2+12,foot,unit,40,"重做",slate,action(g.draft?!e.future.empty():!g.redo.empty()));
    button(c,E::save_copy,right-unit,foot,unit,40,m.rideable?"另存配装":"保存草稿",selected);
    string missing;
    if(!m.frame)missing+="车架 ";
    if(!m.front_wheel)missing+="前轮 ";
    if(!m.rear_wheel)missing+="后轮 ";
    if(motor && m.motor.fork.empty())missing+="前叉 ";
    if(motor && m.motor.shock.empty())missing+="后减震 ";
    string note=!missing.empty()?"上路还缺 "+missing:!m.chain?(motor?
        "只能滑行，请装好引擎、变速箱、链条和终传。":"只能滑行，请装好牙盘、飞轮和链条。"):"";
    if(m.rideable && m.front_brake.empty() && m.rear_brake.empty())note+=" 没有刹车。";
    if(note.empty() && !allowed)note=party?"这组零件只能在派对组使用。":"超出预算，可以先另存配装。";
    const char* motor_notes[]={"前胎管转向，后胎管驱动。软悬挂增加行程，硬悬挂提升支撑。",
        "低转适合起步，高转适合直道。后链轮越大，起步推力越强。",
        "增加齿数可提高轮上推力，红线车速随之降低。","制动分配决定前后轮各自承担的制动力。",
        "硬度提高会缩短行程。增大阻尼能减小震荡，也会减慢回弹。"};
    const auto why=motor?motor_notes[e.page]:room?"房间会重新核算整车价格和组装合法性。":e.page==2?(touch?"点选飞轮设定起步挡，后齿越大越省力。":"点选起步挡，上路后用逗号和句号键换挡。"):
        bench_note(g,change,e.page?2:0);
    c.text(x,foot+(feedback?61:73),15,note.empty()?why:note,note.empty()?dim:warning,Face::Body,0,w);
    button(c,E::discard,x,bottom-49,third,49,"放弃更改");
    bool ready=allowed && m.rideable;
    primary_button(c,E::install,x+third+6,bottom-49,third,49,!m.rideable?"缺少部件":!allowed?party?"派对限定":"超出预算":"确认装车",
                   action(ready));
    button(c,G::test_section,right-third,bottom-49,third,49,!g.can_test?"先骑一段路":g.repeat?"重试原路段":"临时试骑",
        m.rideable && g.can_test?selected:slate,action(m.rideable && g.can_test));
}
