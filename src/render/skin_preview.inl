// Independent turntable. Preview never advances the paused simulation.
void draw_skin_preview(Canvas& c,const HudState& state,float x,float y,float w,float h) {
    const auto& skin=*state.skin_preview;
    const auto now=std::chrono::steady_clock::now().time_since_epoch();
    const double clock=std::chrono::duration<double>(now).count();
    const bool trail=skin.trail&&(!skin.bike||state.vehicle==VehicleId::Trail);
    const auto* studio=state.skin_studio;
    const int view=studio ? studio->angle() : -1;
    const bool frozen=studio && studio->frozen();
    const double angle=view<0 ? clock*.55 : skin_angles[view];
    const bool full=h>220;
    const float pad=full?39:5;
    c.box(x,y,w,h,{.165f,.239f,.325f,1},14);
    for(const auto& v:project_skin(skin,trail,angle,frozen?.7:clock,view==5,w-22,h-2*pad,
                                   state.skin_vehicle,state.skin_grip))
        c.verts.push_back(c.point(x+11+v.x,y+pad+v.y,{v.r,v.g,v.b,v.a}));
    if(full) {
        c.text(x+18,y+26,14,trail?"摩托车坐姿":"自行车踩踏",ice,Face::Bold);
        if(frozen)c.text(x+w-18,y+26,14,"已定格",ice,Face::Bold,1);
        c.text(x+w*.5f,y+h-16,16,skin.label,white,Face::Bold,.5f,w-28);
    }
}
