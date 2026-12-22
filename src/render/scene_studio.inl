void draw_scene_studio(Canvas& c,const HudState& state) {
    using T=SceneTool;
    const auto& studio=*state.studio;
    const auto& scene=studio.project();
    const auto* item=studio.selection();
    const bool narrow=c.w<720;
    const float pad=narrow?10:20, w=std::min(912.f,c.w-2*pad), x=(c.w-w)/2;
    const float gap=narrow?4:7, row=narrow?50:48;
    const float bottom=c.h-pad, tools=bottom-row*3-10;
    const Color slate{.1f,.15f,.23f,.94f};
    c.hit(Action::SceneGround,0,0,0,c.w,c.h);
    auto key=[&](float xx,float yy,float ww,float hh,std::string_view name,T tool,
                 bool usable=true,Color color=Color{0,0,0,0},float font=16) {
        c.box(xx,yy,ww,hh,color.a>0?color:slate,8);
        c.text(xx+ww/2,yy+hh*.5f+font*.33f,font,name,usable?white:dim,Face::Bold,.5f,ww-7);
        c.hit(usable?Action::SceneTool:Action::SceneGround,usable?int(tool):-1,xx,yy,ww,hh);
    };
    if(studio.marker) {
        const auto& p=state.studio_marker;
        float mx=float(p.x)*c.w,my=float(p.y)*c.h;
        if(mx>0 && mx<c.w && my>pad+56 && my<tools) {
            for(float d:{-1.f,1.f}) {
                c.line(mx+9*d,my,mx+21*d,my,3,ice);
                c.line(mx,my+9*d,mx,my+21*d,3,ice);
            }
            c.box(mx-4,my-4,8,8,white,4);
            const auto text=Scenery::label(item->kind)+" "+std::to_string(item->id);
            const auto width=c.measure(text,14,Face::Bold)+20;
            const auto left=std::clamp(mx-width*.5f,pad,c.w-width-pad);
            c.box(left,my-60,width,30,ink,7);
            c.text(left+10,my-40,14,text,ice,Face::Bold);
        }
    } else {
        const float cx=c.w*float(state.studio_marker.x),cy=c.h*float(state.studio_marker.y);
        c.line(cx-12,cy,cx+12,cy,2,ice);
        c.line(cx,cy-12,cx,cy+12,2,ice);
    }

    c.box(x,pad,w,57,ink,12);
    c.hit(Action::SceneGround,-1,x,pad,w,57);
    const float kw=narrow?51:76;
    key(x+6,pad+6,kw,45,"返回",T::Back);
    const float info=x+kw+17;
    const auto title=std::string("地图布置")+(studio.dirty()?" *":"");
    c.text(info,pad+24,18,title,white,Face::Bold);
    c.text(info,pad+44,13,std::to_string(scene.items.size())+" 件  "+std::to_string(studio.triangles())+" 面",
           dim,Face::Body,0,w-kw*4-50);
    float tx=x+w-kw*3-2*gap-6;
    key(tx,pad+6,kw,45,studio.file_menu?"工具":"文件",T::Files,true,studio.file_menu?blue:slate);
    key(tx+kw+gap,pad+6,kw,45,"分享",T::Share);
    key(tx+(kw+gap)*2,pad+6,kw,45,narrow?"试骑":"保存试骑",T::Play,true,blue);
    if(!narrow) {
        const std::string detail=scene.enabled?"自由骑行中展示":"布置已隐藏";
        c.text(tx-16,pad+25,16,detail,ice,Face::Bold,1);
        c.text(tx-16,pad+44,13,"比赛使用原地图",dim,Face::Body,1);
    }

    c.box(x,tools,w,bottom-tools,ink,14);
    c.hit(Action::SceneGround,-1,x,tools,w,bottom-tools);
    auto cell=[&](int r,int i,int count,std::string_view label,T action,bool enabled=true,bool active=false) {
        const float width=(w-16-(count-1)*gap)/count;
        key(x+8+i*(width+gap),tools+8+r*row,width,row-6,label,action,enabled,active?blue:slate,narrow?14:16);
    };
    if(studio.file_menu) {
        cell(0,0,2,"导入场景文件",T::ImportScene);
        cell(0,1,2,"导入 GLB 模型",T::ImportModel);
        cell(1,0,2,"另存场景文件",T::ExportScene);
        cell(1,1,2,"粘贴场景",T::Paste);
        cell(2,0,1,"返回布置工具",T::Files,true,true);
    } else {
        constexpr std::array short_names{"拱门","路锥","长椅","松树","花箱","路障"};
        for(int i=0;i<int(Scenery::catalog.size());++i)
            cell(0,i,int(Scenery::catalog.size()),short_names[i],T(int(T::Add)+i),true,item && item->kind==Scenery::catalog[i]);
        cell(1,0,6,"上一件",T::Previous,item);
        cell(1,1,6,"下一件",T::Next,item);
        cell(1,2,6,"左转",T::TurnLeft,item);
        cell(1,3,6,"右转",T::TurnRight,item);
        cell(1,4,6,"缩小",T::Smaller,item);
        cell(1,5,6,"放大",T::Larger,item);
        cell(2,0,6,"复制",T::Duplicate,item);
        cell(2,1,6,"移除",T::Remove,item);
        cell(2,2,6,"撤销",T::Undo,studio.can_undo());
        cell(2,3,6,"重做",T::Redo,studio.can_redo());
        cell(2,4,6,item && !item->solid?"装饰":"碰撞",T::Solid,item,item && item->solid);
        cell(2,5,6,scene.enabled?"显示":"隐藏",T::Toggle,true,scene.enabled);
    }
    const float side=narrow?54:78;
    key(x+w-side,pad+66,side,42,"环视",T::Orbit,true,ink);
    key(x+w-side,pad+114,side,42,"远近",T::Zoom,true,ink);
    key(x+w-side,pad+162,side,42,"定位",T::Recenter,true,ink);
    if(item) {
        const float pw=narrow?164:234;
        c.box(x,pad+66,pw,53,ink,9);
        c.text(x+10,pad+87,15,fmt("X %.1f    Z %.1f",item->x,item->z),white,Face::Bold,0,pw-20);
        c.text(x+10,pad+107,14,fmt("%.0f°    %.0f%%",item->yaw*180/kPi,item->scale*100),ice,Face::Body);
    }
    const string tip=studio.file_menu?"导入后可撤销，保存试骑后生效":!studio.notice().empty()?studio.notice():state.touch_ui?
        "点物件选中，点地面移动，试骑时保存":"点物件选中，点地面移动   WASD 微调   拖入 GLB 或场景文件";
    const float tip_w=std::min(w,c.measure(tip,15,Face::Body)+32);
    c.box((c.w-tip_w)/2,tools-44,tip_w,36,panel,9);
    c.text(c.w/2,tools-21,15,tip,studio.notice().empty()?white:ice,Face::Body,.5f,tip_w-20);
}
